#include "koda/chunk.hpp"

#include "koda/function.hpp"

#include <limits>
#include <cassert>
#include <fmt/format.h>

namespace koda
{
// LE
void Chunk::WriteU16(u16 value, SourceSpan span)
{
    WriteByte(static_cast<u8>(value & 0xFF), span);
    WriteByte(static_cast<u8>((value >> 8) & 0xFF), span);
}

// LE
u16 Chunk::ReadU16(usize offset) const
{
    u16 b1 = static_cast<u16>(ReadByte(offset));
    u16 b2 = static_cast<u16>(ReadByte(offset + 1));
    return b1 | (b2 << 8);
}

void Chunk::WriteOp(Op op, SourceSpan span)
{
    WriteByte(static_cast<u8>(op), span);
}

void Chunk::WriteByte(u8 byte, SourceSpan span)
{
    m_code.push_back(byte);
    m_spans.push_back(span);
}

u8 Chunk::ReadByte(usize offset) const { return m_code[offset]; }

void Chunk::PatchU16(usize offset, u16 value)
{
    assert(offset + 1 < m_code.size());
    // overwrites the 2-byte jump operand at offset
    // once the jump target is known (leaving m_spans intact)
    m_code[offset] = static_cast<u8>(value & 0xFF);
    m_code[offset + 1] = static_cast<u8>((value >> 8) & 0xFF);
}

static bool HmIsValueDedupeEligible(const Value& v)
{
    if (IsNil(v) || IsBool(v) || IsString(v))
        return true;

    if (IsNumber(v))
        return !std::signbit(AsNumber(v));

    return false;
}

Opt<u16> Chunk::AddConstant(Value value)
{
    const bool dedupe = HmIsValueDedupeEligible(value);
    if (dedupe)
    {
        auto it = m_constantMap.find(value);
        if (it != m_constantMap.end())
            return it->second;
    }

    if (m_constants.size() > std::numeric_limits<u16>::max())
        return std::nullopt;

    m_constants.push_back(std::move(value));
    u16 idx = static_cast<u16>(m_constants.size() - 1);

    if (dedupe)
        m_constantMap.emplace(m_constants.back(), idx);

    return idx;
}

std::expected<void, Str> Chunk::WriteConstant(Value value, SourceSpan span)
{
    auto index = AddConstant(std::move(value));
    if (!index)
        return std::unexpected{ "Constant pool full" };

    WriteOp(Op::Constant, span);
    WriteU16(*index, span);
    return {};
}

#pragma region Helper Methods
static usize HmSimpleInstruction(StrView name, usize offset)
{
    fmt::println("{}", name);
    return offset + 1;
}

static usize HmConstantInstruction(
    StrView name, const Chunk& chunk, usize offset
)
{
    if (offset + 2 >= chunk.GetSize())
    {
        fmt::println("Invalid constant instruction at offset {}", offset);
        return chunk.GetSize();
    }
    u16 index = chunk.ReadU16(offset + 1);
    if (index >= chunk.GetConstants().size())
    {
        fmt::println("Invalid constant index {}", index);
        return chunk.GetSize();
    }
    fmt::println(
        "{:<16} {:4d} '{}'", name, index,
        FormatValue(chunk.GetConstants()[index])
    );
    return offset + 3;
}

static usize HmJumpInstruction(StrView name, const Chunk& chunk, usize offset)
{
    if (offset + 2 >= chunk.GetSize())
    {
        fmt::println("Invalid jump instruction at offset {}", offset);
        return chunk.GetSize();
    }
    u16 jump = chunk.ReadU16(offset + 1);
    usize target = offset + 3 + jump;
    fmt::println("{:<16} {:4d} -> {:4d}", name, offset, target);
    return offset + 3;
}

static usize HmBuildStringInstruction(const Chunk& chunk, usize offset)
{
    if (offset + 2 >= chunk.GetSize())
    {
        fmt::println("Invalid build string instruction at offset {}", offset);
        return chunk.GetSize();
    }
    u16 count = chunk.ReadU16(offset + 1);
    fmt::println("BuildString {:4d}", count);
    return offset + 3;
}

static usize HmU16Instruction(StrView name, const Chunk& chunk, usize offset)
{
    if (offset + 2 >= chunk.GetSize())
    {
        fmt::println("Invalid instruction at offset {}", offset);
        return chunk.GetSize();
    }
    u16 index = chunk.ReadU16(offset + 1);
    fmt::println("{:<16} {:4d}", name, index);
    return offset + 3;
}

static usize HmU8Instruction(StrView name, const Chunk& chunk, usize offset)
{
    if (offset + 1 >= chunk.GetSize())
    {
        fmt::println("Invalid instruction at offset {}", offset);
        return chunk.GetSize();
    }
    u8 index = chunk.ReadByte(offset + 1);
    fmt::println("{:<16} {:4d}", name, index);
    return offset + 2;
}

#pragma endregion Helper Methods

void Chunk::Disassemble(StrView name, const SourceFile* source) const
{
    fmt::println("== {} ==", name);
    for (usize offset = 0; offset < m_code.size();)
    {
        offset = DisassembleInstruction(offset, source);
    }
}

usize Chunk::DisassembleInstruction(usize offset, const SourceFile* source)
    const
{
    fmt::print("{:04d} ", offset);
    if (source == nullptr)
    {
        fmt::print("   ? ");
    }
    else
    {
        usize line = source->GetLocation(GetSpan(offset)).line;
        if (offset > 0 && source->GetLocation(GetSpan(offset - 1)).line == line)
        {
            fmt::print("   | ");
        }
        else
        {
            fmt::print("{:4d} ", line);
        }
    }

    Op op = static_cast<Op>(ReadByte(offset));
    switch (op)
    {
        case Op::Constant:
            return HmConstantInstruction("Constant", *this, offset);
        case Op::Nil:
            return HmSimpleInstruction("Nil", offset);
        case Op::True:
            return HmSimpleInstruction("True", offset);
        case Op::False:
            return HmSimpleInstruction("False", offset);
        case Op::Negate:
            return HmSimpleInstruction("Negate", offset);
        case Op::Not:
            return HmSimpleInstruction("Not", offset);
        case Op::ToBool:
            return HmSimpleInstruction("ToBool", offset);
        case Op::Add:
            return HmSimpleInstruction("Add", offset);
        case Op::Sub:
            return HmSimpleInstruction("Sub", offset);
        case Op::Mul:
            return HmSimpleInstruction("Mul", offset);
        case Op::Div:
            return HmSimpleInstruction("Div", offset);
        case Op::Mod:
            return HmSimpleInstruction("Mod", offset);
        case Op::Eq:
            return HmSimpleInstruction("Eq", offset);
        case Op::Neq:
            return HmSimpleInstruction("Neq", offset);
        case Op::Gt:
            return HmSimpleInstruction("Gt", offset);
        case Op::Ge:
            return HmSimpleInstruction("Ge", offset);
        case Op::Lt:
            return HmSimpleInstruction("Lt", offset);
        case Op::Le:
            return HmSimpleInstruction("Le", offset);
        // case Op::And:
        //     return HmSimpleInstruction("And", offset);
        // case Op::Or:
        //     return HmSimpleInstruction("Or", offset);
        case Op::BitAnd:
            return HmSimpleInstruction("BitAnd", offset);
        case Op::BitOr:
            return HmSimpleInstruction("BitOr", offset);
        case Op::BitXor:
            return HmSimpleInstruction("BitXor", offset);
        case Op::BitShiftLeft:
            return HmSimpleInstruction("BitShiftLeft", offset);
        case Op::BitShiftRight:
            return HmSimpleInstruction("BitShiftRight", offset);
        case Op::BitNot:
            return HmSimpleInstruction("BitNot", offset);
        case Op::Jump:
            return HmJumpInstruction("Jump", *this, offset);
        case Op::JumpIfFalse:
            return HmJumpInstruction("JumpIfFalse", *this, offset);
        case Op::JumpIfTrue:
            return HmJumpInstruction("JumpIfTrue", *this, offset);
        case Op::JumpIfNotNil:
            return HmJumpInstruction("JumpIfNotNil", *this, offset);
        case Op::Pop:
            return HmSimpleInstruction("Pop", offset);
        case Op::Print:
            return HmSimpleInstruction("Print", offset);
        case Op::Return:
            return HmSimpleInstruction("Return", offset);
        case Op::BuildString:
            return HmBuildStringInstruction(*this, offset);
        case Op::DefineGlobal:
            return HmConstantInstruction("DefineGlobal", *this, offset);
        case Op::GetGlobal:
            return HmConstantInstruction("GetGlobal", *this, offset);
        case Op::SetGlobal:
            return HmConstantInstruction("SetGlobal", *this, offset);
        case Op::GetLocal:
            return HmU16Instruction("GetLocal", *this, offset);
        case Op::SetLocal:
            return HmU16Instruction("SetLocal", *this, offset);
        case Op::Loop:
            return HmJumpInstruction("Loop", *this, offset);
        case Op::Call:
            return HmU8Instruction("Call", *this, offset);
        case Op::GetUpvalue:
            return HmU16Instruction("GetUpvalue", *this, offset);
        case Op::SetUpvalue:
            return HmU16Instruction("SetUpvalue", *this, offset);
        case Op::CloseUpvalue:
            return HmSimpleInstruction("CloseUpvalue", offset);
        case Op::Closure:
        {
            // In DisassembleInstruction, read fnConstIdx, grab
            // Function::GetUpvalueCount(), and print each (local|upvalue,
            // index) pair.
            assert(offset + 2 < GetSize());
            u16 constIdx = ReadU16(offset + 1);
            fmt::println(
                "{:<16} {:4d} '{}'", "Closure", constIdx,
                FormatValue(GetConstants()[constIdx])
            );
            offset += 3;

            assert(constIdx < m_constants.size());

            const auto& val = m_constants[constIdx];
            if (!IsFunction(val))
            {
                fmt::println("Invalid closure: not a function");
                return offset;
            }

            const auto& fn = AsObject(val)->As<Function>();
            for (u16 i = 0; i < fn.GetUpvalueCount(); i++)
            {
                assert(offset + 2 < GetSize());

                u8 isLocal = ReadByte(offset);
                u16 index = ReadU16(offset + 1);
                // print continuation like so:
                //   0003    |                     local 1
                fmt::println(
                    "{:04d}    |                     {} {}", offset,
                    isLocal ? "local" : "upvalue", index
                );
                offset += 3;
            }

            return offset;
        }
        break;
        case Op::BuildList:
            return HmU16Instruction("BuildList", *this, offset);
        case Op::GetIndex:
            return HmSimpleInstruction("GetIndex", offset);
        case Op::SetIndex:
            return HmSimpleInstruction("SetIndex", offset);
        case Op::BuildMap:
            return HmU16Instruction("BuildMap", *this, offset);
        case Op::IterPrepare:
            return HmSimpleInstruction("IterPrepare", offset);
        case Op::Struct:
            return HmConstantInstruction("Struct", *this, offset);
        case Op::GetProperty:
            return HmConstantInstruction("GetProperty", *this, offset);
        case Op::SetProperty:
            return HmConstantInstruction("SetProperty", *this, offset);
        case Op::Dup:
            return HmSimpleInstruction("Dup", offset);
        case Op::Dup2:
            return HmSimpleInstruction("Dup2", offset);
        case Op::Import:
            return HmConstantInstruction("Import", *this, offset);
        case Op::PushCatch:
            return HmJumpInstruction("PushCatch", *this, offset);
        case Op::PopCatch:
            return HmSimpleInstruction("PopCatch", offset);
        case Op::BuildStruct:
            return HmU16Instruction("BuildStruct", *this, offset);
        case Op::IterPreparePair:
            return HmSimpleInstruction("IterPreparePair", offset);
        case Op::IterGetPair:
            return HmSimpleInstruction("IterGetPair", offset);
    }

    fmt::println("Unknown opcode {}", fmt::underlying(op));
    return offset + 1;
}
} // namespace koda
