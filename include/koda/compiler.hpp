#pragma once

#include "token.hpp"
#include "diagnostic.hpp"
#include "chunk.hpp"
#include "function.hpp"

namespace koda
{
enum class Precedence : u8
{
    None = 0,
    Assignment,
    Ternary,
    NullCoalesce,
    Or,
    And,
    BitOr,
    BitXor,
    BitAnd,
    Equality,
    Comparison,
    Shift,
    Term,
    Factor,
    Unary,
    Call,
    Primary
};

struct Local
{
    Str name{};
    i32 depth{ -1 };
    bool isConst{ false };
    bool initialized{ false };
    u16 slot{ 0 };
    bool isCaptured{ false };
};

struct LoopContext
{
    usize continueTarget{ 0 };
    i32 scopeDepth{ 0 };
    Vec<usize> breakJumps{};
};

enum class FunctionType : u8
{
    Script,
    Function,
};

struct UpvalueDesc
{
    u16 index;
    bool isLocal;
    bool isConst;
};

struct FunctionContext
{
    std::shared_ptr<Function> function;
    FunctionType type;
    Vec<Local> locals{};
    i32 scopeDepth{ 0 };
    usize stackDepth{ 0 };
    Vec<LoopContext> loops{};
    Vec<UpvalueDesc> upvalues{};
};

class Compiler
{
public:
    Compiler(DiagnosticEngine& diagnostics);
    std::shared_ptr<Function> Compile(
        const Vec<Token>& tokens, bool isRepl,
        SP<const SourceFile> source = nullptr
    );

    void Number(bool canAssign);
    void Literal(bool canAssign);
    void StringLiteral(bool canAssign);
    void StringInterpolation(bool canAssign);
    void Grouping(bool canAssign);
    void Call(bool canAssign);
    void Unary(bool canAssign);
    void Binary(bool canAssign);
    void And(bool canAssign);
    void Or(bool canAssign);
    void ExprStatement();
    void Statement();
    void Declaration();
    void Variable(bool canAssign);
    void IfStatement();
    void NullCoalesce(bool canAssign);
    void BreakStatement();
    void ContinueStatement();
    void ForStatement();
    void MatchExpr(bool canAssign);
    void ListLiteral(bool canAssign);
    void Subscript(bool canAssign);
    void MapLiteral(bool canAssign);
    void Dot(bool canAssign);
    void FnExpr(bool canAssign);
    void CatchExpr(bool canAssign);
    void Ternary(bool canAssign);
    void StructLiteral(bool canAssign);

private:
    DiagnosticEngine& m_diagnostics;

    const Vec<Token>* m_tokens{ nullptr };
    SP<const SourceFile> m_source{ nullptr };

    usize m_current{ 0 }, m_previous{ 0 };
    bool m_panicMode{ false };
    bool m_isRepl{ false };

    std::unordered_map<Str, bool> m_globals{};
    Vec<FunctionContext> m_functionStack{};

    const Token& Current() const;
    const Token& Previous() const;

    const FunctionContext& CurrentFn() const { return m_functionStack.back(); }
    FunctionContext& CurrentFn() { return m_functionStack.back(); }

    const Chunk& CurrentChunk() const
    {
        return CurrentFn().function->GetChunk();
    }
    Chunk& CurrentChunk() { return CurrentFn().function->GetChunk(); }

    const Vec<Local>& CurrentLocals() const { return CurrentFn().locals; }
    Vec<Local>& CurrentLocals() { return CurrentFn().locals; }

    const Vec<LoopContext>& CurrentLoops() const { return CurrentFn().loops; }
    Vec<LoopContext>& CurrentLoops() { return CurrentFn().loops; }

    Vec<UpvalueDesc>& CurrentUpvalues() { return CurrentFn().upvalues; }
    const Vec<UpvalueDesc>& CurrentUpvalues() const
    {
        return CurrentFn().upvalues;
    }

    i32 CurrentScopeDepth() const { return CurrentFn().scopeDepth; }
    usize CurrentStackDepth() const { return CurrentFn().stackDepth; }

    i32& CurrentScopeDepth() { return CurrentFn().scopeDepth; }
    usize& CurrentStackDepth() { return CurrentFn().stackDepth; }

    bool IsAtEnd() const;
    bool Check(TokenType type) const;
    bool Match(TokenType type);

    const Token& Advance();
    void Consume(TokenType type, StrView message);

    void ErrorAt(const SourceSpan& token, StrView message);
    void ErrorAtCurrent(StrView message);
    void Error(StrView message);

    void EmitOp(Op op, SourceSpan span);
    void EmitConstant(Value value, SourceSpan span);
    usize EmitJump(Op op, SourceSpan span);
    void EmitLoop(usize loopStart, SourceSpan span);

    /**
     * @brief Patches a jump instruction at the given offset to jump to the
     * current position.
     */
    void PatchJump(usize offset);
    void PatchAllBreakJumps();

    void EmitPopLocalsAbove(i32 targetDepth, SourceSpan span);

    u16 GetLocalSlot() const;

    void ParsePrecedence(Precedence minPrec);
    void Expression() { ParsePrecedence(Precedence::Assignment); }
    u16 IdentifierConstant(StrView name);
    void VarDeclaration(bool isConst);
    void Block();

    void DeclareLocal(const Token& nameTok, bool isConst);
    Local& LastLocal();
    void PushAnonLocal(bool isConst);
    Opt<u16> ResolveLocal(
        const Token& nameTok, Opt<usize> fnIdx = std::nullopt
    );
    Opt<u16> ResolveUpvalue(const Token& nameTok, usize fnIdx);
    Opt<u16> AddUpvalue(usize fnIdx, u16 index, bool isLocal, bool isConst);

    u16 AddConstant(Value value, SourceSpan span);

    void BeginScope();
    void EndScope();

    // Loops
    void ForInfLoop();
    void ForInLoop();
    void ForCondLoop();

    // Match
    void MatchBlockArm(u16 resultSlot);

    // Fn decl
    void FnDeclaration();
    void ReturnStatement();
    bool CompileFnBody(Str name);

    // Struct
    void StructDeclaration();

    void ImportDeclaration();

    void PushFunction(Str name, FunctionType type);
    void PopFunction();

    void ConsumeAll(TokenType type);
    void ConsumeEndOfStatement();
    void SkipTerminators();

    void Synchronize();
    u16 BindAnonLocal(bool isConst);

    Str UnescapeString(StrView raw, bool stripStart, bool stripEnd);
};
} // namespace koda
