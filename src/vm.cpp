#include "koda/vm.hpp"
#include "koda/collection.hpp"
#include "koda/struct.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "koda/builtins.hpp"
#include "koda/native_context.hpp"
#include "koda/value.hpp"
#include "koda/compiler.hpp"
#include "koda/lexer.hpp"
#include "koda/native_binder.hpp"
#include "koda/stdlib.hpp"
#include "koda/ffi.hpp"
#include "koda/buffer.hpp"
#include "koda/json.hpp"
#include "koda/utils.hpp"
#include "koda/socket.hpp"
#include "koda/http.hpp"

#include "fmt/format.h"
#include "fmt/ranges.h"

namespace koda
{
namespace ch = std::chrono;

VM::VM(DiagnosticEngine& diagnostics) : m_diagnostics(diagnostics)
{
    m_mainModule = std::make_shared<Module>("<main>", "");

    RegisterCore();
    stdlib::RegisterAll(*this);
    ffi::RegisterModule(*this);
    buffer::RegisterModule(*this);
    json::RegisterModule(*this);
    net::RegisterModule(*this);
    http::RegisterModule(*this);
}

void VM::Push(Value value) { m_stack.push_back(std::move(value)); }

void VM::PushI64(i64 i) { Push(static_cast<f64>(i)); }

Value VM::Pop()
{
    assert(!m_stack.empty());
    auto v = std::move(m_stack.back());
    m_stack.pop_back();
    return v;
}

const Value& VM::Peek(usize offset) const
{
    assert(offset < m_stack.size());
    return m_stack[m_stack.size() - 1 - offset];
}

Vec<StackFrame> VM::BuildStackTrace(usize opOffset) const
{
    Vec<StackFrame> stackTrace;
    stackTrace.reserve(m_frames.size());

    for (usize i = m_frames.size(); i-- > 0;)
    {
        const auto& frame = m_frames[i];
        Str name = frame.closure->GetFunction()->GetName().empty()
                       ? "<script>"
                       : frame.closure->GetFunction()->GetName();

        // topmost frame?
        if (i == m_frames.size() - 1)
        {
            // failing instruction is at opOffset
            stackTrace.emplace_back(
                name,
                frame.closure->GetFunction()->GetChunk().GetSpan(opOffset),
                frame.closure->GetFunction()->GetSource()
            );
        }
        else
        {
            // otherwise, frame.ip points one byte past the call instruction
            stackTrace.emplace_back(
                name,
                frame.closure->GetFunction()->GetChunk().GetSpan(
                    frame.ip > 0 ? frame.ip - 1 : 0
                ),
                frame.closure->GetFunction()->GetSource()
            );
        }
    }

    return stackTrace;
}

u16 VM::ReadU16()
{
    u16 value = CurrentChunk().ReadU16(IP());
    IP() += 2;
    return value;
}

SP<StructInstance> VM::MakeOk(Value val)
{
    auto instance = std::make_shared<StructInstance>(m_resultType);
    auto& fields = instance->GetFields();
    fields[0] = Value{ true };
    fields[1] = std::move(val);
    fields[2] = std::monostate{};
    return instance;
}

SP<StructInstance> VM::MakeErr(Str msg, SP<const ErrorOrigin> origin)
{
    auto instance = std::make_shared<StructInstance>(m_resultType);
    auto& fields = instance->GetFields();
    fields[0] = Value{ false };
    fields[1] = std::monostate{};
    fields[2] = MakeObject<String>(std::move(msg));
    instance->SetErrorOrigin(std::move(origin));
    return instance;
}

RunResult VM::RuntimeError(usize opOffset, StrView message, bool catchable)
{
    auto origin = std::exchange(m_pendingOrigin, nullptr);
    if (!origin)
    {
        origin = std::make_shared<ErrorOrigin>(
            CurrentChunk().GetSpan(opOffset),
            CurrentFrame().closure->GetFunction()->GetSource(),
            BuildStackTrace(opOffset)
        );
    }

    if (catchable && !m_catchStack.empty())
    {
        if (m_catchStack.back().frameCount > m_baseFrameCount)
        {
            CatchFrame cf = m_catchStack.back();
            m_catchStack.pop_back();
            CloseUpvalues(cf.stackDepth);
            m_frames.resize(cf.frameCount);
            m_stack.resize(cf.stackDepth);
            Push(MakeErr(Str{ message }, std::move(origin)));
            IP() = cf.handlerIp;
            return RunResult::Caught;
        }

        m_pendingError = Str{ message };
        m_pendingOrigin = std::move(origin);
        m_callbackError.reset();
        return RunResult::RuntimeError;
    }

    m_diagnostics.ErrorWithTrace(
        origin->span, origin->stackTrace, origin->source, "{}", message
    );

    CloseUpvalues(0);
    m_stack.clear();
    m_frames.clear();
    m_catchStack.clear();
    m_pendingError.clear();
    m_openUpvalues.clear();
    m_pendingOrigin = nullptr;
    m_callbackError.reset();
    return RunResult::RuntimeError;
}

InterpretResult VM::Interpret(
    std::shared_ptr<Function> script, StrView scriptPath
)
{
    assert(script != nullptr);
    m_frames.clear();
    m_stack.clear();
    m_openUpvalues.clear();
    m_loadingModules.clear();
    m_catchStack.clear();
    m_pendingError.clear();
    m_instructionCount = 0;
    m_runStart = ch::steady_clock::now();
    m_pendingOrigin = nullptr;
    m_callbackError.reset();

    if (!scriptPath.empty())
    {
        std::error_code ec;
        auto canon = std::filesystem::weakly_canonical(scriptPath, ec);
        m_loadingModules.push_back(ec ? Str{ scriptPath } : canon.string());
        m_mainModule = std::make_shared<Module>("<main>", Str{ scriptPath });
    }

    auto closure = std::make_shared<Closure>(std::move(script), m_mainModule);

    m_stack.push_back(closure);
    m_frames.push_back({ .closure = std::move(closure), .stackBase = 0 });

    auto result = Run();

    CloseUpvalues(0);
    m_stack.clear();
    m_frames.clear();
    m_loadingModules.clear();

    return result;
}

RunResult VM::RunInner(usize baseFrameCount)
{
    while (IP() < CurrentChunk().GetSize())
    {
        usize opOffset = IP();

        if (m_sandboxConfig.maxStackSize &&
            m_stack.size() > *m_sandboxConfig.maxStackSize)
        {
            return RuntimeError(opOffset, "Stack limit exceeded", false);
        }

        m_instructionCount++;
        if (m_sandboxConfig.maxInstructions &&
            m_instructionCount > *m_sandboxConfig.maxInstructions)
        {
            return RuntimeError(
                opOffset,
                fmt::format(
                    "Instruction limit of {} exceeded",
                    *m_sandboxConfig.maxInstructions
                ),
                false
            );
        }

        if (m_sandboxConfig.maxTimeMs && (m_instructionCount & 0x3FF) == 0)
        {
            auto elapsed = ch::duration_cast<ch::milliseconds>(
                ch::steady_clock::now() - m_runStart
            );
            if (static_cast<u64>(elapsed.count()) > *m_sandboxConfig.maxTimeMs)
            {
                return RuntimeError(opOffset, "Execution timed out", false);
            }
        }

        Op op = static_cast<Op>(ReadByte());

        if (m_trace)
        {
            // dump stack and ip
            fmt::print("Stack: ");
            for (const auto& v : m_stack)
                fmt::print("{} ", FormatValue(v));
            fmt::println("\nIP: {}", IP());
            CurrentChunk().DisassembleInstruction(opOffset);
        }

        switch (op)
        {
            case Op::Constant:
                Push(ChunkConstants()[ReadU16()]);
                break;
            case Op::Nil:
                Push(std::monostate{});
                break;
            case Op::True:
                Push(true);
                break;
            case Op::False:
                Push(false);
                break;
            case Op::Negate:
                if (!IsNumber(Peek()))
                    return RuntimeError(opOffset, "Operand must be a number");
                Push(-AsNumber(Pop()));
                break;
            case Op::Not:
                Push(!IsTruthy(Pop()));
                break;
            case Op::ToBool:
                Push(IsTruthy(Pop()));
                break;
            // Binary arithmetic
            case Op::Add:
            {
                auto rawRhs = Pop();
                auto rawLhs = Pop();
                if (IsNumber(rawRhs) && IsNumber(rawLhs))
                {
                    Push(AsNumber(rawLhs) + AsNumber(rawRhs));
                }
                else if (IsString(rawRhs) && IsString(rawLhs))
                {
                    auto result = AsString(rawLhs) + AsString(rawRhs);
                    Push(MakeObject<String>(std::move(result)));
                }
                else
                {
                    return RuntimeError(
                        opOffset, "Operands must be numbers or strings"
                    );
                }
            }
            break;
            case Op::Sub:
            case Op::Mul:
            case Op::Div:
            case Op::Mod:
            case Op::BitAnd:
            case Op::BitOr:
            case Op::BitXor:
            case Op::BitShiftLeft:
            case Op::BitShiftRight:
                if (!IsNumber(Peek(0)) || !IsNumber(Peek(1)))
                    return RuntimeError(opOffset, "Operands must be numbers");

                {
                    auto rhs = AsNumber(Pop());
                    auto lhs = AsNumber(Pop());
                    switch (op)
                    {
                        case Op::Sub:
                            Push(lhs - rhs);
                            break;
                        case Op::Mul:
                            Push(lhs * rhs);
                            break;
                        case Op::Div:
                            if (rhs == 0.0)
                                return RuntimeError(
                                    opOffset, "Division by zero"
                                );
                            Push(lhs / rhs);
                            break;
                        case Op::Mod:
                            if (rhs == 0.0)
                                return RuntimeError(opOffset, "Modulo by zero");
                            Push(std::fmod(lhs, rhs));
                            break;
                        case Op::BitAnd:
                            PushI64(
                                static_cast<i64>(lhs) & static_cast<i64>(rhs)
                            );
                            break;
                        case Op::BitOr:
                            PushI64(
                                static_cast<i64>(lhs) | static_cast<i64>(rhs)
                            );
                            break;
                        case Op::BitXor:
                            PushI64(
                                static_cast<i64>(lhs) ^ static_cast<i64>(rhs)
                            );
                            break;
                        case Op::BitShiftLeft:
                        {
                            auto shift = static_cast<i64>(rhs);
                            if (shift < 0 || shift >= 64)
                                return RuntimeError(
                                    opOffset,
                                    "Shift amount must be between 0 and 63"
                                );
                            PushI64(static_cast<i64>(lhs) << shift);
                        }
                        break;
                        case Op::BitShiftRight:
                        {
                            auto shift = static_cast<i64>(rhs);
                            if (shift < 0 || shift >= 64)
                                return RuntimeError(
                                    opOffset,
                                    "Shift amount must be between 0 and 63"
                                );
                            PushI64(static_cast<i64>(lhs) >> shift);
                        }
                        break;
                        default:
                            break;
                    }
                }
                break;
            case Op::BitNot:
                if (!IsNumber(Peek()))
                    return RuntimeError(opOffset, "Operand must be a number");
                PushI64(~static_cast<i64>(AsNumber(Pop())));
                break;
            // Comparisons
            case Op::Eq:
            {
                auto rhs = Pop();
                auto lhs = Pop();
                Push(ValueEqual(lhs, rhs));
            }
            break;
            case Op::Neq:
            {
                auto rhs = Pop();
                auto lhs = Pop();
                Push(!ValueEqual(lhs, rhs));
            }
            break;
            // case Op::And:
            // {
            //     auto rhs = Pop();
            //     auto lhs = Pop();
            //     Push(IsTruthy(lhs) && IsTruthy(rhs));
            // }
            // break;
            // case Op::Or:
            // {
            //     auto rhs = Pop();
            //     auto lhs = Pop();
            //     Push(IsTruthy(lhs) || IsTruthy(rhs));
            // }
            // break;
            case Op::Gt:
            case Op::Lt:
            case Op::Ge:
            case Op::Le:
                if (!IsNumber(Peek(0)) || !IsNumber(Peek(1)))
                    return RuntimeError(opOffset, "Operands must be numbers");
                {
                    auto rhs = AsNumber(Pop());
                    auto lhs = AsNumber(Pop());
                    switch (op)
                    {
                        case Op::Gt:
                            Push(lhs > rhs);
                            break;
                        case Op::Lt:
                            Push(lhs < rhs);
                            break;
                        case Op::Ge:
                            Push(lhs >= rhs);
                            break;
                        case Op::Le:
                            Push(lhs <= rhs);
                            break;
                        default:
                            break;
                    }
                }
                break;
            // Control flow
            case Op::Jump:
            {
                auto offset = ReadU16();
                IP() += offset;
            }
            break;
            case Op::JumpIfFalse:
            {
                auto offset = ReadU16();
                if (!IsTruthy(Pop()))
                    IP() += offset;
            }
            break;
            case Op::JumpIfTrue:
            {
                auto offset = ReadU16();
                if (IsTruthy(Pop()))
                    IP() += offset;
            }
            break;
            case Op::JumpIfNotNil:
            {
                auto offset = ReadU16();
                if (!IsNil(Peek(0)))
                    IP() += offset;
            }
            break;
            case Op::BuildString:
            {
                u16 count = ReadU16();
                Str out{};

                assert(m_stack.size() >= count);

                for (u16 i = 0; i < count; i++)
                {
                    const auto& value = Peek(count - 1 - i);
                    out += FormatValue(value);
                }
                m_stack.resize(m_stack.size() - count);

                Push(MakeObject<String>(std::move(out)));
            }
            break;
            case Op::DefineGlobal:
            {
                auto name = AsString(ChunkConstants()[ReadU16()]);
                auto& globs = CurrentModule()->GetGlobals();
                globs[name] = Pop();
            }
            break;
            case Op::GetGlobal:
            {
                auto name = AsString(ChunkConstants()[ReadU16()]);
                auto glob = GetGlobal(name);
                if (!glob)
                    return RuntimeError(
                        opOffset, fmt::format("Undefined variable '{}'", name)
                    );
                Push(*glob);
            }
            break;
            case Op::SetGlobal:
            {
                auto name = AsString(ChunkConstants()[ReadU16()]);
                auto glob = GetGlobal(name);
                if (!glob)
                    return RuntimeError(
                        opOffset, fmt::format("Undefined variable '{}'", name)
                    );
                *glob = Peek(0);
            }
            break;
            case Op::GetLocal:
            {
                usize slot = ReadU16() + StackBase();
                assert(slot < m_stack.size());
                Push(m_stack[slot]);
            }
            break;
            case Op::SetLocal:
            {
                usize slot = ReadU16() + StackBase();
                assert(slot < m_stack.size());
                m_stack[slot] = Peek(0);
            }
            break;
            case Op::Loop:
            {
                auto offset = ReadU16();
                IP() -= offset;
            }
            break;
            case Op::Closure:
            {
                auto fn = std::static_pointer_cast<Function>(
                    AsObject(ChunkConstants()[ReadU16()])
                );
                auto closure = std::make_shared<Closure>(fn, CurrentModule());
                for (int i = 0; i < fn->GetUpvalueCount(); i++)
                {
                    bool isLocal = ReadByte() != 0;
                    u16 index = ReadU16();
                    if (isLocal)
                    {
                        closure->GetUpvalues().push_back(
                            CaptureUpvalue(StackBase() + index)
                        );
                    }
                    else
                    {
                        closure->GetUpvalues().push_back(
                            CurrentFrame().closure->GetUpvalues()[index]
                        );
                    }
                }
                Push(std::move(closure));
            }
            break;
            case Op::GetUpvalue:
            {
                u16 slot = ReadU16();
                const auto& uv = CurrentFrame().closure->GetUpvalues()[slot];
                Push(
                    uv->IsClosed() ? uv->GetClosed()
                                   : m_stack[uv->GetStackIndex()]
                );
            }
            break;
            case Op::SetUpvalue:
            {
                u16 slot = ReadU16();
                const auto& uv = CurrentFrame().closure->GetUpvalues()[slot];
                if (uv->IsClosed())
                {
                    uv->SetClosed(Peek(0));
                }
                else
                {
                    m_stack[uv->GetStackIndex()] = Peek(0);
                }
            }
            break;
            case Op::CloseUpvalue:
            {
                CloseUpvalues(m_stack.size() - 1);
                Pop();
            }
            break;
            case Op::Call:
            {
                u8 argCount = ReadByte();
                const Value& callee = Peek(argCount);

                if (IsNative(callee))
                {
                    const auto& native = AsObject(callee)->As<NativeFunction>();
                    if (native.GetArity() && argCount != *native.GetArity())
                    {
                        return RuntimeError(
                            opOffset,
                            fmt::format(
                                "'{}' expects {} arguments but got {}",
                                native.GetName(), *native.GetArity(), argCount
                            )
                        );
                    }

                    NativeContext nctx{ *this, m_stack.size() - argCount,
                                        argCount, native.GetName() };
                    auto result = native.Call(nctx);
                    if (!result)
                    {
                        if (result.error().empty())
                            return RunResult::RuntimeError;
                        return RuntimeError(opOffset, result.error());
                    }

                    m_stack.resize(m_stack.size() - argCount - 1);
                    Push(std::move(*result));
                }
                else if (IsStructType(callee))
                {
                    const auto& type =
                        std::static_pointer_cast<StructType>(AsObject(callee));

                    if (argCount != type->GetFieldCount() && argCount != 0)
                    {
                        return RuntimeError(
                            opOffset,
                            fmt::format(
                                "'{}' expects {} or no arguments but got {}",
                                type->GetName(), type->GetFieldCount(), argCount
                            )
                        );
                    }

                    auto inst = std::static_pointer_cast<StructInstance>(
                        MakeObject<StructInstance>(type)
                    );

                    if (argCount > 0)
                    {
                        for (usize i = 0; i < argCount; i++)
                        {
                            inst->GetFields()[i] =
                                std::move(m_stack[m_stack.size() - argCount + i]
                                );
                        }
                    }
                    m_stack.resize(m_stack.size() - argCount - 1);
                    Push(std::move(inst));
                }
                else if (IsClosure(callee))
                {
                    auto closure =
                        std::static_pointer_cast<Closure>(AsObject(callee));
                    const auto& fn = closure->GetFunction();
                    if (argCount < fn->GetMinArity() ||
                        argCount > fn->GetArity())
                    {
                        if (fn->GetArity() != fn->GetMinArity())
                        {
                            return RuntimeError(
                                opOffset,
                                fmt::format(
                                    "'{}' expects {}..{} arguments but got {}",
                                    fn->GetName(), fn->GetMinArity(),
                                    fn->GetArity(), argCount
                                )
                            );
                        }
                        else
                        {
                            return RuntimeError(
                                opOffset,
                                fmt::format(
                                    "'{}' expects {} arguments but got {}",
                                    fn->GetName(), fn->GetArity(), argCount
                                )
                            );
                        }
                    }

                    if (m_frames.size() >= kMaxFrames)
                        return RuntimeError(opOffset, "Stack overflow");

                    m_frames.push_back({
                        .closure = std::move(closure),
                        .ip = fn->GetEntryIp(argCount),
                        .stackBase = m_stack.size() - argCount - 1,
                    });
                }
                else
                {
                    return RuntimeError(
                        opOffset, fmt::format(
                                      "An object of type '{}' is not callable",
                                      ValueTypeName(callee)
                                  )
                    );
                }
            }
            break;
            case Op::Return:
            {
                auto result = Pop();
                usize base = StackBase();

                CloseUpvalues(base);

                m_frames.pop_back();

                m_stack.resize(base);
                Push(std::move(result));

                if (m_frames.size() == baseFrameCount)
                    return RunResult::Ok;
            }
            break;
            case Op::BuildList:
            {
                auto count = ReadU16();
                assert(m_stack.size() >= count);

                Vec<Value> elements{};
                elements.reserve(count);

                for (usize i = 0; i < count; i++)
                    elements.push_back(m_stack[m_stack.size() - count + i]);
                m_stack.resize(m_stack.size() - count);

                Push(MakeObject<List>(std::move(elements)));
            }
            break;
            case Op::GetIndex:
            {
                auto index = Pop();
                auto target = Pop();

                if (IsList(target))
                {
                    if (!IsInteger(index))
                        return RuntimeError(
                            opOffset, "List indices must be integers"
                        );

                    const auto& list = AsList(target);
                    f64 num = AsNumber(index);
                    auto idx = ResolveIndex(num, list.size());
                    if (!idx)
                        return RuntimeError(
                            opOffset, "List index out of bounds"
                        );

                    Push(list[*idx]);
                }
                else if (IsString(target))
                {
                    if (!IsInteger(index))
                        return RuntimeError(
                            opOffset, "String indices must be integers"
                        );

                    f64 num = AsNumber(index);
                    const Str& str = AsString(target);
                    auto idx = ResolveIndex(num, str.size());
                    if (!idx)
                        return RuntimeError(
                            opOffset, "String index out of bounds"
                        );

                    char chr = str[*idx];
                    Push(MakeObject<String>(Str(1, chr)));
                }
                else if (IsMap(target))
                {
                    const auto& entries = AsMap(target);
                    auto it = entries.find(index);
                    Push(
                        it != entries.end() ? it->second
                                            : Value{ std::monostate{} }
                    );
                }
                else if (IsBuffer(target))
                {
                    if (!IsInteger(index))
                        return RuntimeError(
                            opOffset, "Buffer indices must be integers"
                        );

                    const auto& buff = AsBuffer(target);
                    f64 num = AsNumber(index);
                    auto idx = ResolveIndex(num, buff.GetSize());
                    if (!idx)
                        return RuntimeError(
                            opOffset, "Buffer index out of bounds"
                        );

                    Push(static_cast<f64>(buff.GetData()[*idx]));
                }
                else
                {
                    return RuntimeError(opOffset, "Object is not indexable");
                }
            }
            break;
            case Op::SetIndex:
            {
                auto value = Pop();
                auto index = Pop();
                auto target = Pop();

                if (IsList(target))
                {
                    if (!IsInteger(index))
                        return RuntimeError(
                            opOffset, "List indices must be integers"
                        );

                    auto& elements = AsObject(target)->As<List>().GetElements();

                    f64 num = AsNumber(index);
                    auto idx = ResolveIndex(num, elements.size());

                    if (!idx)
                        return RuntimeError(
                            opOffset, "List index out of bounds"
                        );

                    elements[*idx] = value;
                    Push(value);
                }
                else if (IsMap(target))
                {
                    auto& entries = AsObject(target)->As<Map>().GetEntries();

                    entries[std::move(index)] = value;
                    Push(std::move(value));
                }
                else if (IsBuffer(target))
                {
                    if (!IsInteger(index))
                        return RuntimeError(
                            opOffset, "Buffer indices must be integers"
                        );

                    auto& buff = AsObject(target)->As<Buffer>();
                    f64 num = AsNumber(index);
                    auto idx = ResolveIndex(num, buff.GetSize());
                    if (!idx)
                        return RuntimeError(
                            opOffset, "Buffer index out of bounds"
                        );

                    if (!IsInteger(value))
                        return RuntimeError(
                            opOffset, "Value must be an integer"
                        );

                    auto val = AsInteger(value);
                    if (val < 0 || val > 255)
                        return RuntimeError(
                            opOffset, "Buffer value out of bounds (0-255)"
                        );

                    buff.GetData()[*idx] = static_cast<u8>(val);
                    Push(value);
                }
                else
                {
                    return RuntimeError(opOffset, "Object is not indexable");
                }
            }
            break;
            case Op::BuildMap:
            {
                u16 pairCount = ReadU16();
                usize slotCount = static_cast<usize>(pairCount) * 2;
                assert(m_stack.size() >= slotCount);

                usize base = m_stack.size() - slotCount;
                MapTable entries{};

                for (u16 i = 0; i < pairCount; i++)
                {
                    entries[std::move(m_stack[base + 2 * i])] =
                        std::move(m_stack[base + 2 * i + 1]);
                }
                m_stack.resize(base);

                Push(MakeObject<Map>(std::move(entries)));
            }
            break;
            case Op::IterPrepare:
            {
                auto collection = Peek(0);
                if (IsList(collection))
                    Push(static_cast<f64>(AsList(collection).size()));
                else if (IsString(collection))
                    Push(static_cast<f64>(AsString(collection).size()));
                else if (IsBuffer(collection))
                    Push(static_cast<f64>(AsBuffer(collection).GetSize()));
                else if (IsMap(collection))
                {
                    const auto& map = AsMap(collection);

                    usize keyCount = map.size();
                    Vec<Value> keys;
                    keys.reserve(keyCount);
                    for (auto& [key, _] : map)
                        keys.push_back(key);

                    Pop();
                    Push(MakeObject<List>(std::move(keys)));
                    Push(static_cast<f64>(keyCount));
                }
                else
                    return RuntimeError(opOffset, "Object is not iterable");
            }
            break;
            case Op::Struct:
            {
                u16 idx = ReadU16();
                Push(ChunkConstants()[idx]);
            }
            break;
            case Op::Dup:
                Push(Peek(0));
                break;
            case Op::Dup2:
            {
                Value a = Peek(1);
                Value b = Peek(0);
                Push(std::move(a));
                Push(std::move(b));
            }
            break;
            case Op::GetProperty:
            {
                u16 nameIdx = ReadU16();
                const auto& fieldName = AsString(ChunkConstants()[nameIdx]);

                auto target = Pop();
                if (IsStructInstance(target))
                {
                    const auto& inst = AsObject(target)->As<StructInstance>();
                    auto idx = inst.GetStructType()->FindField(fieldName);
                    if (!idx)
                    {
                        return RuntimeError(
                            opOffset,
                            fmt::format(
                                "Struct '{}' has no field '{}'",
                                inst.GetStructType()->GetName(), fieldName
                            )
                        );
                    }

                    Push(inst.GetFields()[*idx]);
                }
                else if (IsModule(target))
                {
                    const auto& mod = AsObject(target)->As<Module>();
                    const auto& globals = mod.GetGlobals();

                    if (fieldName.starts_with("_"))
                    {
                        return RuntimeError(
                            opOffset, fmt::format(
                                          "Cannot access private symbol '{}' "
                                          "of module '{}'",
                                          fieldName, mod.GetName()
                                      )
                        );
                    }

                    auto it = globals.find(fieldName);
                    if (it == globals.end())
                    {
                        return RuntimeError(
                            opOffset,
                            fmt::format(
                                "Module '{}' has no export named '{}'",
                                mod.GetName(), fieldName
                            )
                        );
                    }

                    Push(it->second);
                }
                else
                {
                    return RuntimeError(
                        opOffset,
                        fmt::format(
                            "Cannot access property '{}' on value of type '{}'",
                            fieldName, ValueTypeName(target)
                        )
                    );
                }
            }
            break;
            case Op::SetProperty:
            {
                u16 nameIdx = ReadU16();
                const auto& fieldName = AsString(ChunkConstants()[nameIdx]);

                auto value = Pop();
                auto target = Pop();

                if (IsModule(target))
                {
                    return RuntimeError(
                        opOffset, "Cannot modify a module object"
                    );
                }

                if (!IsStructInstance(target))
                {
                    return RuntimeError(
                        opOffset,
                        fmt::format(
                            "Cannot set property '{}' on value of type '{}'",
                            fieldName, ValueTypeName(target)
                        )
                    );
                }

                auto& inst = AsObject(target)->As<StructInstance>();
                auto idx = inst.GetStructType()->FindField(fieldName);
                if (!idx)
                {
                    return RuntimeError(
                        opOffset, fmt::format(
                                      "Struct '{}' has no field '{}'",
                                      inst.GetStructType()->GetName(), fieldName
                                  )
                    );
                }

                inst.GetFields()[*idx] = value;
                Push(std::move(value));
            }
            break;
            case Op::Import:
            {
                auto idx = ReadU16();
                const auto& specifier = AsString(ChunkConstants()[idx]);

                if (m_disabledModules.contains(specifier))
                {
                    return RuntimeError(
                        opOffset,
                        fmt::format("Module '{}' is disabled", specifier)
                    );
                }

                auto key = ResolveModulePath(specifier);
                if (!key)
                    return RuntimeError(opOffset, key.error());

                if (m_modules.contains(*key))
                {
                    Push(m_modules[*key]);
                    break;
                }

                if (!m_sandboxConfig.allowFileImports)
                {
                    return RuntimeError(
                        opOffset,
                        fmt::format(
                            "File imports are disabled: '{}'", specifier
                        )
                    );
                }

                if (std::find(
                        m_loadingModules.cbegin(), m_loadingModules.cend(), *key
                    ) != m_loadingModules.cend())
                {
                    return RuntimeError(
                        opOffset, fmt::format(
                                      "Circular import detected: {} -> *{}*",
                                      fmt::join(m_loadingModules, " -> "), *key
                                  )
                    );
                }

                std::error_code ec;
                if (std::filesystem::is_directory(*key, ec))
                    return RuntimeError(
                        opOffset,
                        fmt::format("Cannot import directory '{}'", specifier)
                    );

                std::ifstream file(*key);
                if (!file.is_open())
                {
                    return RuntimeError(
                        opOffset,
                        fmt::format("Failed to open module '{}'", specifier)
                    );
                }

                Str src(
                    (std::istreambuf_iterator<char>(file)),
                    std::istreambuf_iterator<char>()
                );
                auto modSrc =
                    std::make_shared<SourceFile>(*key, std::move(src));
                DiagnosticEngine modDiag{};

                Lexer lexer{ *modSrc, modDiag };
                auto tokens = lexer.Tokenize();
                if (modDiag.HasErrors())
                {
                    modDiag.PrintAll(*modSrc);
                    return RuntimeError(
                        opOffset,
                        fmt::format("Failed to parse module '{}'", specifier)
                    );
                }

                Compiler compiler{ modDiag };
                auto fn = compiler.Compile(tokens, false, modSrc);
                if (!fn || modDiag.HasErrors())
                {
                    modDiag.PrintAll(*modSrc);
                    return RuntimeError(
                        opOffset,
                        fmt::format("Failed to compile module '{}'", specifier)
                    );
                }

                auto mod = std::make_shared<Module>(
                    std::filesystem::path(*key).stem().string(), *key
                );

                if (m_frames.size() >= kMaxFrames)
                {
                    return RuntimeError(opOffset, "Stack overflow");
                }

                auto closure = std::make_shared<Closure>(std::move(fn), mod);
                usize baseFrameCount = m_frames.size();

                Push(closure);
                m_frames.push_back({
                    .closure = std::move(closure),
                    .ip = 0,
                    .stackBase = m_stack.size() - 1,
                });

                m_loadingModules.push_back(*key);

                if (Run(baseFrameCount) != InterpretResult::Ok)
                {
                    m_loadingModules.pop_back();
                    if (!m_pendingError.empty())
                    {
                        auto err = std::move(m_pendingError);
                        m_pendingError.clear();
                        return RuntimeError(opOffset, err);
                    }
                    return RunResult::RuntimeError;
                }

                m_loadingModules.pop_back();
                m_modules[*key] = mod;

                Pop();
                Push(std::move(mod));
            }
            break;
            case Op::PushCatch:
            {
                u16 offset = ReadU16();
                m_catchStack.push_back({
                    .frameCount = m_frames.size(),
                    .stackDepth = m_stack.size(),
                    .handlerIp = IP() + offset,
                });
            }
            break;
            case Op::PopCatch:
            {
                m_catchStack.pop_back();
                Value val = Pop();
                Push(MakeOk(std::move(val)));
            }
            break;
            case Op::BuildStruct:
            {
                u16 fieldCount = ReadU16();
                usize base = (m_stack.size() - 1) - 2 * fieldCount;
                auto typeValue = m_stack[base];
                if (!IsStructType(typeValue))
                {
                    return RuntimeError(
                        opOffset, "Expected struct type before '{'"
                    );
                }

                auto type =
                    std::static_pointer_cast<StructType>(AsObject(typeValue));
                auto inst = std::make_shared<StructInstance>(type);

                for (usize i = 0; i < fieldCount; i++)
                {
                    auto fieldName = AsString(m_stack[base + 1 + 2 * i]);
                    auto idx = type->FindField(fieldName);
                    if (!idx)
                    {
                        return RuntimeError(
                            opOffset, fmt::format(
                                          "Struct '{}' has no field '{}'",
                                          type->GetName(), fieldName
                                      )
                        );
                    }

                    inst->GetFields()[*idx] =
                        std::move(m_stack[base + 2 + 2 * i]);
                }

                m_stack.resize(base);
                Push(std::move(inst));
            }
            break;
            case Op::IterPreparePair:
            {
                auto target = Pop();
                if (IsList(target))
                {
                    auto size = AsList(target).size();
                    Push(std::monostate{});
                    Push(std::move(target));
                    Push(static_cast<f64>(size));
                }
                else if (IsString(target))
                {
                    auto size = AsString(target).size();
                    Push(std::monostate{});
                    Push(std::move(target));
                    Push(static_cast<f64>(size));
                }
                else if (IsBuffer(target))
                {
                    auto size = AsBuffer(target).GetSize();
                    Push(std::monostate{});
                    Push(std::move(target));
                    Push(static_cast<f64>(size));
                }
                else if (IsMap(target))
                {
                    const auto& map = AsMap(target);
                    usize keyCount = map.size();

                    // snapshot keys List
                    Vec<Value> keys, values;
                    keys.reserve(keyCount);
                    values.reserve(keyCount);
                    for (auto& [key, value] : map)
                    {
                        keys.push_back(key);
                        values.push_back(value);
                    }

                    Push(MakeObject<List>(std::move(keys)));
                    Push(MakeObject<List>(std::move(values)));
                    Push(static_cast<f64>(keyCount));
                }
                else
                    return RuntimeError(opOffset, "Object is not iterable");
            }
            break;
            case Op::IterGetPair:
            {
                auto idxVal = Pop();

                usize idx = static_cast<usize>(AsNumber(idxVal));
                auto valsOrTarget = Pop();
                auto keysOrNil = Pop();

                if (IsNil(keysOrNil))
                {
                    if (IsList(valsOrTarget))
                    {
                        const auto& list = AsList(valsOrTarget);
                        if (idx >= list.size())
                            return RuntimeError(
                                opOffset, "List modified during iteration"
                            );
                        Push(idxVal);
                        Push(list[idx]);
                    }
                    else if (IsBuffer(valsOrTarget))
                    {
                        const auto& buf = AsBuffer(valsOrTarget);
                        if (idx >= buf.GetSize())
                            return RuntimeError(
                                opOffset, "Buffer modified during iteration"
                            );
                        Push(idxVal);
                        Push(static_cast<f64>(
                            AsBuffer(valsOrTarget).GetData()[idx]
                        ));
                    }
                    else if (IsString(valsOrTarget))
                    {
                        const auto& str = AsString(valsOrTarget);
                        if (idx >= str.size())
                            return RuntimeError(
                                opOffset, "String modified during iteration"
                            );
                        Push(idxVal);
                        Push(MakeObject<String>(
                            Str(1, AsString(valsOrTarget)[idx])
                        ));
                    }
                }
                else
                {
                    const auto& keys = AsList(keysOrNil);
                    if (idx >= keys.size())
                        return RuntimeError(
                            opOffset, "Map modified during iteration"
                        );
                    Push(keys[idx]);
                    Push(AsList(valsOrTarget)[idx]);
                }
            }
            break;
            // Stack and I/O
            case Op::Pop:
                Pop();
                break;
            case Op::Print:
                WriteOutput(fmt::format("{}\n", FormatValue(Pop())));
                break;
        }
    }
    return RunResult::Ok;
}

InterpretResult VM::Run(usize baseFrameCount)
{
    usize prevBase = m_baseFrameCount;
    m_baseFrameCount = baseFrameCount;
    while (true)
    {
        auto res = RunInner(baseFrameCount);
        if (res == RunResult::Caught)
            continue;

        m_baseFrameCount = prevBase;
        return res == RunResult::RuntimeError ? InterpretResult::RuntimeError
                                              : InterpretResult::Ok;
    }
}

std::shared_ptr<Upvalue> VM::CaptureUpvalue(usize stackIndex)
{
    for (auto& upvalue : m_openUpvalues)
    {
        if (upvalue->GetStackIndex() == stackIndex)
        {
            return upvalue;
        }
    }

    auto uv = std::make_shared<Upvalue>(stackIndex);
    m_openUpvalues.push_back(std::move(uv));
    return m_openUpvalues.back();
}

void VM::CloseUpvalues(usize lastStackIndex)
{
    for (auto& uv : m_openUpvalues)
    {
        if (uv->GetStackIndex() >= lastStackIndex)
        {
            uv->Close(m_stack[uv->GetStackIndex()]);
        }
    }

    std::erase_if(
        m_openUpvalues,
        [&](auto& uv) { return uv->GetStackIndex() >= lastStackIndex; }
    );
}

Opt<usize> VM::ResolveIndex(f64 raw, usize size)
{
    isize iRaw = static_cast<isize>(raw);
    isize idx =
        static_cast<isize>(iRaw < 0 ? static_cast<isize>(size) + iRaw : iRaw);
    if (idx < 0 || static_cast<usize>(idx) >= size)
        return std::nullopt;
    return static_cast<usize>(idx);
}

FunctionResult VM::CallValue(const Value& callee, std::span<const Value> args)
{
    if (m_frames.empty())
    {
        m_instructionCount = 0;
        m_runStart = ch::steady_clock::now();
    }

    if (IsNative(callee))
    {
        const auto& fn = AsObject(callee)->As<NativeFunction>();

        if (fn.GetArity() && args.size() != *fn.GetArity())
        {
            return std::unexpected{ fmt::format(
                "'{}' expects {} arguments but got {}", fn.GetName(),
                *fn.GetArity(), args.size()
            ) };
        }

        for (auto v : args)
            Push(std::move(v));

        NativeContext nctx{ *this, m_stack.size() - args.size(), args.size(),
                            fn.GetName() };
        auto res = fn.Call(nctx);
        if (m_stack.size() >= nctx.GetArgBase())
        {
            CloseUpvalues(nctx.GetArgBase());
            m_stack.resize(nctx.GetArgBase());
        }
        return res;
    }
    else if (IsClosure(callee))
    {
        auto closure = std::static_pointer_cast<Closure>(AsObject(callee));
        auto fn = closure->GetFunction();

        if (args.size() < fn->GetMinArity() || args.size() > fn->GetArity())
        {
            if (fn->GetArity() != fn->GetMinArity())
            {
                return std::unexpected(fmt::format(
                    "'{}' expects {}..{} arguments but got {}", fn->GetName(),
                    fn->GetMinArity(), fn->GetArity(), args.size()
                ));
            }
            else
            {
                return std::unexpected(fmt::format(
                    "'{}' expects {} arguments but got {}", fn->GetName(),
                    fn->GetArity(), args.size()
                ));
            }
        }

        if (m_frames.size() >= kMaxFrames)
            return std::unexpected("Stack overflow");

        usize callStackBase = m_stack.size();

        Push(callee);
        for (auto v : args)
            Push(std::move(v));

        usize baseFrameCount = m_frames.size();
        m_frames.push_back({
            .closure = std::move(closure),
            .ip = fn->GetEntryIp(args.size()),
            .stackBase = m_stack.size() - args.size() - 1,
        });
        if (Run(baseFrameCount) != InterpretResult::Ok)
        {
            if (m_stack.size() > callStackBase)
            {
                CloseUpvalues(callStackBase);
                m_stack.resize(callStackBase);
            }

            if (m_frames.size() > baseFrameCount)
                m_frames.resize(baseFrameCount);

            if (!m_pendingError.empty())
            {
                auto err = std::move(m_pendingError);
                m_pendingError.clear();
                return std::unexpected(std::move(err));
            }
            return std::unexpected(Str{});
        }
        return Pop();
    }
    else if (IsStructType(callee))
    {
        auto type = std::static_pointer_cast<StructType>(AsObject(callee));
        if (args.size() != 0 && args.size() != type->GetFieldCount())
        {
            return std::unexpected(fmt::format(
                "Struct constructor expects {} arguments, got {}",
                type->GetFieldCount(), args.size()
            ));
        }

        auto inst = std::static_pointer_cast<StructInstance>(
            MakeObject<StructInstance>(type)
        );
        for (usize i = 0; i < args.size(); i++)
        {
            inst->GetFields()[i] = std::move(args[i]);
        }

        return inst;
    }

    return std::unexpected(Str{
        "Attempted to call something that's not callable" });
}

ModuleBuilder VM::RegisterModule(Str name)
{
    if (name.empty())
        return ModuleBuilder(m_globals);

    auto mod = std::make_shared<Module>(name, "");
    m_modules[name] = mod;
    return ModuleBuilder(mod->GetGlobals());
}

Opt<Value> VM::FindGlobal(StrView name) const
{
    auto it = m_mainModule->GetGlobals().find(Str{ name });
    if (it != m_mainModule->GetGlobals().end())
        return it->second;

    auto it2 = m_globals.find(Str{ name });
    if (it2 != m_globals.end())
        return it2->second;

    return std::nullopt;
}

void VM::SetGlobal(Str name, Value value)
{
    auto it = m_mainModule->GetGlobals().find(name);
    if (it != m_mainModule->GetGlobals().end())
    {
        it->second = std::move(value);
        return;
    }
    m_globals[std::move(name)] = std::move(value);
}

void VM::WriteOutput(StrView text) const
{
    if (m_outputSink)
    {
        m_outputSink(text);
        return;
    }
    fmt::print("{}", text);
    std::fflush(stdout);
}

void VM::DisableModule(Str name)
{
    m_disabledModules.insert(name);
    if (m_modules.contains(name))
        m_modules.erase(name);
}

Value* VM::GetGlobal(StrView name)
{
    auto& globs = CurrentModule()->GetGlobals();
    auto it = globs.find(Str{ name });
    if (it != globs.end())
        return &it->second;

    auto it2 = m_globals.find(Str{ name });
    if (it2 != m_globals.end())
        return &it2->second;

    return nullptr;
}

std::expected<Str, Str> VM::ResolveModulePath(StrView specifier) const
{
    auto spec = Str{ specifier };
    if (m_modules.contains(spec))
        return spec;

    std::error_code ec;
    auto baseDir =
        CurrentModule()->GetPath().empty()
            ? std::filesystem::current_path(ec)
            : std::filesystem::path(CurrentModule()->GetPath()).parent_path();
    if (ec)
        return std::unexpected(ec.message());

    auto joined = baseDir / specifier;
    if (!joined.has_extension())
        joined += ".koda";

    auto path = std::filesystem::weakly_canonical(joined, ec);
    if (ec)
        return std::unexpected(ec.message());
    return path.string();
}

void VM::RegisterCore()
{
    auto fnNum = [](NativeContext& ctx) -> FunctionResult
    {
        auto ac = ctx.CheckArgCount(1);
        if (!ac)
            return std::unexpected(ac.error());

        auto v = ctx.GetArg(0);
        if (IsNumber(v))
            return v;
        if (IsBool(v))
            return Value{ AsBool(v) ? 1.0 : 0.0 };
        if (IsString(v))
        {
            const auto& str = AsString(v);
            if (str.empty())
                return std::monostate{};
            auto val = utils::StringToNumber(StrView{ str });
            if (!val)
                return std::monostate{};
            return Value{ val.value() };
        }
        return std::monostate{};
    };

    m_resultType = std::static_pointer_cast<StructType>(
        MakeObject<StructType>("Result", Vec<Str>{ "ok", "value", "error" })
    );
    RegisterModule("") // empty = global builtins
        .Const("Result", m_resultType)
        .Fn("ok", [this](Value value) { return MakeOk(std::move(value)); })
        .Fn("err", [this](Str err) { return MakeErr(std::move(err)); })

        .Fn("print",
            [this](Rest<Value> args)
            {
                Str out{};
                for (usize i = 0; i < args.size(); ++i)
                {
                    out.append(FormatValue(args[i]));
                    if (i + 1 < args.size())
                        out.append(" ");
                }
                out.append("\n");
                WriteOutput(out);
            })
        .RawFn("input", std::nullopt, builtin::Input)
        .RawFn("clock", 0, builtin::Clock)
        .RawFn("len", 1, builtin::Len)
        .RawFn("type", 1, builtin::Type)

        // lists
        .RawFn("as_map", 1, builtin::ListAsMap)
        .Fn("push",
            [](SP<List> list, Value first, Rest<Value> more)
            {
                auto& elements = list->GetElements();
                elements.push_back(std::move(first));
                for (auto& val : more)
                    elements.push_back(std::move(val));
            })
        .RawFn("pop", 1, builtin::ListPop)
        .RawFn("insert", 3, builtin::ListInsert)
        .RawFn("sort", 1, builtin::ListSort)
        .RawFn("reverse", 1, builtin::ListReverse)
        .RawFn("flatten", 1, builtin::ListFlatten)
        .RawFn("map", 2, builtin::ListMap)
        .RawFn("where", 2, builtin::ListWhere)
        .RawFn("reduce", 3, builtin::ListReduce)
        .RawFn("any", 2, builtin::ListAny)
        .RawFn("all", 2, builtin::ListAll)
        .RawFn("unique", 1, builtin::ListUnique)
        .RawFn("zip", 2, builtin::ListZip)

        // maps
        .RawFn("as_list", 1, builtin::MapAsList)
        .RawFn("has", 2, builtin::MapHas)
        .RawFn("keys", 1, builtin::MapKeys)
        .RawFn("values", 1, builtin::MapValues)

        // strings
        .RawFn("trim", 1, builtin::StrTrim)
        .RawFn("join", 2, builtin::StrJoin)
        .RawFn("split", 2, builtin::StrSplit)
        .RawFn("contains", 2, builtin::StrContains)
        .RawFn("replace", 3, builtin::StrReplace)
        .RawFn("lower", 1, builtin::StrLower)
        .RawFn("upper", 1, builtin::StrUpper)
        .RawFn("bytes", 1, builtin::StrBytes)
        .RawFn("chars", 1, builtin::StrChars)

        // overloads
        .RawFn("find", 2, builtin::Find)
        .RawFn("remove", 2, builtin::Remove)
        .RawFn("slice", 3, builtin::Slice)

        // conversion
        .RawFn(
            "str", 1,
            [](NativeContext& ctx) -> FunctionResult
            {
                auto ac = ctx.CheckArgCount(1);
                if (!ac)
                    return std::unexpected(ac.error());
                return MakeObject<String>(FormatValue(ctx.GetArg(0)));
            }
        )
        .RawFn(
            "bool", 1,
            [](NativeContext& ctx) -> FunctionResult
            {
                auto ac = ctx.CheckArgCount(1);
                if (!ac)
                    return std::unexpected(ac.error());
                return Value{ IsTruthy(ctx.GetArg(0)) };
            }
        )
        .RawFn("num", 1, fnNum)
        .RawFn(
            "int", 1,
            [fnNum](NativeContext& ctx) -> FunctionResult
            {
                auto res = fnNum(ctx);
                if (!res)
                    return res;
                if (!IsNumber(res.value()))
                    return std::unexpected(Str{ "Not a number" });
                auto n = AsNumber(res.value());
                if (std::isnan(n) || std::isinf(n))
                    return std::unexpected(Str{ "Not a finite number" });
                return Value{ std::trunc(n) };
            }
        )
        .Fn("assert",
            [](const Value& cond, Opt<Value> msg) -> std::expected<void, Str>
            {
                if (IsTruthy(cond))
                    return {};

                if (msg)
                    return std::unexpected(FormatValue(*msg));

                return std::unexpected(
                    fmt::format("Assertion failed: {}", FormatValue(cond))
                );
            })
        .Fn("unwrap",
            [this](const Value& v) -> FunctionResult
            {
                if (!IsStructInstance(v))
                    return std::unexpected(fmt::format(
                        "Value should be a struct instance of type Result, not "
                        "'{}'",
                        ValueTypeName(v)
                    ));

                const auto& si = AsObject(v)->As<StructInstance>();
                if (si.GetStructType() != m_resultType)
                    return std::unexpected(fmt::format(
                        "Value should be a struct instance of type Result, not "
                        "'{}'",
                        ValueTypeName(v)
                    ));

                auto ok = si.Get("ok");
                bool isTrue = ok.has_value() && IsTruthy(*ok);
                if (isTrue)
                    return si.Get("value");

                m_pendingOrigin = si.GetErrorOrigin();

                auto err = si.Get("error");
                assert(err.has_value());

                auto errMsg =
                    IsString(*err) ? AsString(*err) : FormatValue(*err);

                if (errMsg.empty())
                    errMsg = "Unwrapped an error Result";

                return std::unexpected(errMsg);
            });
}
} // namespace koda
