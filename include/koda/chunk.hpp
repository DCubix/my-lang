#pragma once

#include "aliasing.hpp"
#include "value.hpp"
#include "source.hpp"
#include "collection.hpp"
#include <expected>

namespace koda
{
enum class Op : u8
{
    // Literals and Constants
    Constant, // 2 bytes (u16 index)
    Nil,
    True,
    False,

    // Unary
    Negate,
    Not,
    ToBool,

    // Arithmetic
    Add,
    Sub,
    Mul,
    Div,
    Mod,

    // Comparison
    Eq,
    Neq,
    Gt,
    Ge,
    Lt,
    Le,

    // Logical
    // And,
    // Or,

    // Bitwise
    BitAnd,
    BitOr,
    BitXor,
    BitShiftLeft,
    BitShiftRight,
    BitNot,

    // Control Flow (u16 fwd offset)
    Jump,
    JumpIfFalse,
    JumpIfTrue,
    JumpIfNotNil,

    // Stack and I/O
    Pop,
    Print,
    Return,

    BuildString,

    // Globals
    DefineGlobal,
    GetGlobal,
    SetGlobal,

    // Locals
    GetLocal,
    SetLocal,

    // Loops
    Loop,

    // Functions
    Call,
    Closure,
    GetUpvalue,
    SetUpvalue,
    CloseUpvalue,

    // Lists
    BuildList,
    GetIndex,
    SetIndex,

    // Maps
    BuildMap,

    // Iterators
    IterPrepare,
    IterPreparePair,
    IterGetPair,

    // Structs
    Struct,
    GetProperty,
    SetProperty,
    Dup,
    Dup2,
    BuildStruct,

    // Modules
    Import,

    // Error handling
    PushCatch,
    PopCatch,
};

class Chunk
{
public:
    const Vec<u8>& GetCode() const { return m_code; }
    const Vec<Value>& GetConstants() const { return m_constants; }
    const SourceSpan& GetSpan(usize offset) const { return m_spans[offset]; }
    usize GetSize() const { return m_code.size(); }

    void Disassemble(StrView name, const SourceFile* source = nullptr) const;
    usize DisassembleInstruction(
        usize offset, const SourceFile* source = nullptr
    ) const;

    void WriteOp(Op op, SourceSpan span);
    void WriteByte(u8 byte, SourceSpan span);
    u8 ReadByte(usize offset) const;
    void WriteU16(u16 value, SourceSpan span);
    u16 ReadU16(usize offset) const;
    void PatchU16(usize offset, u16 value);
    Opt<u16> AddConstant(Value value);
    std::expected<void, Str> WriteConstant(Value value, SourceSpan span);

private:
    Vec<u8> m_code{};
    Vec<Value> m_constants{};
    Vec<SourceSpan> m_spans{};
    KodaMap<u16> m_constantMap{};
};
} // namespace koda
