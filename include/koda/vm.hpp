#pragma once

#include "diagnostic.hpp"
#include "function.hpp"
#include "struct.hpp"

#include <unordered_map>
#include <unordered_set>
#include <expected>
#include <span>
#include <functional>

#include <chrono>
#include <utility>

namespace koda
{
static constexpr usize kMaxFrames = 256;

class ModuleBuilder;
using OutputSink = std::function<void(StrView)>;

enum class InterpretResult
{
    Ok,
    CompileError,
    RuntimeError,
};

enum class RunResult
{
    Ok,
    Caught,
    RuntimeError,
};

struct CallFrame
{
    std::shared_ptr<Closure> closure;
    usize ip{ 0 };
    // index in the call stack where this function's values start
    usize stackBase{ 0 };
};

struct CatchFrame
{
    usize frameCount{ 0 };
    usize stackDepth{ 0 };
    usize handlerIp{ 0 };
};

struct SandboxConfig
{
    Opt<u64> maxInstructions{};    // e.g, 10000 bytecode ops per run
    Opt<u64> maxTimeMs{};          // wall-clock timeout in milliseconds
    Opt<usize> maxStackSize{};     // cap on VM value stack depth
    bool allowFileImports{ true }; // whether Op::Import may read disk files
};

class VM
{
    friend class NativeContext;

public:
    explicit VM(DiagnosticEngine& diagnostics);

    InterpretResult Interpret(
        std::shared_ptr<Function> script, StrView sourcePath = ""
    );
    FunctionResult CallValue(const Value& callee, std::span<const Value> args);
    void SetTrace(bool enabled) { m_trace = enabled; }

    const Vec<Value>& GetStack() const { return m_stack; }

    ModuleBuilder RegisterModule(Str name);

    const Vec<Str>& GetArgs() const { return m_args; }
    void SetArgs(std::span<const Str> args)
    {
        m_args.assign(args.begin(), args.end());
    }

    Opt<Value> FindGlobal(StrView name) const;
    void SetGlobal(Str name, Value value);

    void SetOutputSink(OutputSink sink) { m_outputSink = std::move(sink); }
    void WriteOutput(StrView text) const;

    void SetSandboxConfig(SandboxConfig config) { m_sandboxConfig = config; }
    const SandboxConfig& GetSandboxConfig() const { return m_sandboxConfig; }

    void DisableModule(Str name);

    bool HasCallbackError() const { return m_callbackError.has_value(); }
    Opt<Str> TakeCallbackError()
    {
        return std::exchange(m_callbackError, std::nullopt);
    }
    void SetCallbackError(Str error) { m_callbackError = std::move(error); }

private:
    DiagnosticEngine& m_diagnostics;
    Vec<Value> m_stack{};
    bool m_trace{ false };

    Vec<CallFrame> m_frames{};
    Vec<SP<Upvalue>> m_openUpvalues{};
    std::unordered_map<Str, Value> m_globals{};
    Vec<CatchFrame> m_catchStack{};
    usize m_baseFrameCount{ 0 };
    Str m_pendingError{};
    Opt<Str> m_callbackError{};
    SP<const ErrorOrigin> m_pendingOrigin{ nullptr };

    SP<Module> m_mainModule{};
    std::unordered_map<Str, SP<Module>> m_modules{};
    std::unordered_set<Str> m_disabledModules{};
    Vec<Str> m_loadingModules{};

    Vec<Str> m_args{};

    OutputSink m_outputSink{};

    SandboxConfig m_sandboxConfig{};
    u64 m_instructionCount{ 0 };
    std::chrono::steady_clock::time_point m_runStart{};

    SP<StructType> m_resultType;

    void Push(Value value);
    void PushI64(i64 i);
    Value Pop();
    const Value& Peek(usize offset = 0) const;

    Vec<StackFrame> BuildStackTrace(usize opOffset) const;
    RunResult RuntimeError(
        usize opOffset, StrView message, bool catchable = true
    );

    CallFrame& CurrentFrame() { return m_frames.back(); }
    const CallFrame& CurrentFrame() const { return m_frames.back(); }

    Chunk& CurrentChunk()
    {
        return CurrentFrame().closure->GetFunction()->GetChunk();
    }
    const Chunk& CurrentChunk() const
    {
        return CurrentFrame().closure->GetFunction()->GetChunk();
    }
    const Vec<Value>& ChunkConstants() const
    {
        return CurrentChunk().GetConstants();
    }
    SP<Module> CurrentModule() const
    {
        return CurrentFrame().closure->GetModule();
    }
    std::expected<Str, Str> ResolveModulePath(StrView specifier) const;
    Value* GetGlobal(StrView name);

    usize IP() const { return CurrentFrame().ip; }
    usize StackBase() const { return CurrentFrame().stackBase; }
    usize& IP() { return CurrentFrame().ip; }
    usize& StackBase() { return CurrentFrame().stackBase; }

    u8 ReadByte() { return CurrentChunk().ReadByte(IP()++); }
    u16 ReadU16();

    SP<StructInstance> MakeOk(Value val);
    SP<StructInstance> MakeErr(Str msg, SP<const ErrorOrigin> origin = nullptr);

    void RegisterCore();

    std::shared_ptr<Upvalue> CaptureUpvalue(usize stackIndex);
    void CloseUpvalues(usize lastStackIndex);

    Opt<usize> ResolveIndex(f64 raw, usize size);

    RunResult RunInner(usize baseFrameCount = 0);
    InterpretResult Run(usize baseFrameCount = 0);
};
} // namespace koda
