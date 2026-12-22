#include "koda/compiler.hpp"
#include "koda/struct.hpp"

#include <cassert>
#include <unordered_map>
#include <charconv>
#include <limits>
#include <unordered_set>
#include <utility>
#include <algorithm>
#include <filesystem>

namespace koda
{
using ParseFn = void (Compiler::*)(bool canAssign);

struct ParseRule
{
    ParseFn prefix{ nullptr };
    ParseFn infix{ nullptr };
    Precedence precedence{ Precedence::None };
};

struct StackGuard
{
    Vec<FunctionContext>& fnStack;
    usize fnIdx;
    usize count{ 0 };

    explicit StackGuard(Vec<FunctionContext>& stack, usize initial = 0)
        : fnStack(stack), fnIdx(stack.size() - 1), count(initial)
    {
        fnStack[fnIdx].stackDepth += initial;
    }

    ~StackGuard() { fnStack[fnIdx].stackDepth -= count; }

    StackGuard(const StackGuard&) = delete;
    StackGuard& operator=(const StackGuard&) = delete;
    StackGuard(StackGuard&&) = delete;
    StackGuard& operator=(StackGuard&&) = delete;

    void Push(usize n = 1)
    {
        fnStack[fnIdx].stackDepth += n;
        count += n;
    }
};

Compiler::Compiler(DiagnosticEngine& diagnostics)
    : m_diagnostics(diagnostics), m_tokens(nullptr)
{
}

const Token& Compiler::Current() const
{
    assert(m_tokens && m_current < m_tokens->size());
    return (*m_tokens)[m_current];
}

const Token& Compiler::Previous() const
{
    assert(m_tokens && m_previous < m_tokens->size());
    return (*m_tokens)[m_previous];
}

bool Compiler::IsAtEnd() const { return Current().type == TokenType::Eof; }

bool Compiler::Check(TokenType type) const { return Current().type == type; }
bool Compiler::Match(TokenType type)
{
    if (!Check(type))
        return false;
    Advance();
    return true;
}

const Token& Compiler::Advance()
{
    m_previous = m_current;
    if (!IsAtEnd())
        m_current++;
    return Previous();
}

void Compiler::Consume(TokenType type, StrView message)
{
    if (!Check(type))
    {
        ErrorAtCurrent(message);
        return;
    }
    Advance();
}

void Compiler::ErrorAt(const Token& token, StrView message)
{
    if (m_panicMode)
        return;
    m_panicMode = true;
    m_diagnostics.Error(token.span, "{}", message);
}

void Compiler::ErrorAtCurrent(StrView message) { ErrorAt(Current(), message); }
void Compiler::Error(StrView message) { ErrorAt(Previous(), message); }

void Compiler::EmitOp(Op op, SourceSpan span)
{
    CurrentChunk().WriteOp(op, span);
}

void Compiler::EmitConstant(Value value, SourceSpan span)
{
    CurrentChunk().WriteConstant(std::move(value), span);
}

std::shared_ptr<Function> Compiler::Compile(
    const Vec<Token>& tokens, bool isRepl
)
{
    m_functionStack.clear();

    // Push and reserve <script> since it occupies stack[0] now
    PushFunction("", FunctionType::Script);
    auto script = CurrentFn().function;

    m_tokens = &tokens;
    m_current = 0;
    m_previous = 0;
    m_panicMode = false;
    m_isRepl = isRepl;

    SkipTerminators();

    if (IsAtEnd())
    {
        EmitOp(Op::Nil, Previous().span);
        EmitOp(Op::Return, Previous().span);
        m_functionStack.clear();
        m_tokens = nullptr;
        return !m_diagnostics.HasErrors() ? script : nullptr;
    }

    while (!IsAtEnd())
    {
        Declaration();
        if (m_panicMode)
            Synchronize();
        SkipTerminators();
    }
    EmitOp(Op::Nil, Previous().span);
    EmitOp(Op::Return, Previous().span);

    m_functionStack.clear();
    m_tokens = nullptr;
    return !m_diagnostics.HasErrors() ? script : nullptr;
}

static const std::unordered_map<TokenType, ParseRule> kParseRules = {
    { TokenType::Number, { &Compiler::Number, nullptr, Precedence::None } },
    { TokenType::KwTrue, { &Compiler::Literal, nullptr, Precedence::None } },
    { TokenType::KwFalse, { &Compiler::Literal, nullptr, Precedence::None } },
    { TokenType::KwNil, { &Compiler::Literal, nullptr, Precedence::None } },
    { TokenType::LParen,
      { &Compiler::Grouping, &Compiler::Call, Precedence::Call } },
    {
        TokenType::Minus,
        { &Compiler::Unary, &Compiler::Binary, Precedence::Term },
    },
    { TokenType::Bang, { &Compiler::Unary, nullptr, Precedence::None } },
    { TokenType::BitNot, { &Compiler::Unary, nullptr, Precedence::None } },
    { TokenType::Plus, { nullptr, &Compiler::Binary, Precedence::Term } },
    { TokenType::Star, { nullptr, &Compiler::Binary, Precedence::Factor } },
    { TokenType::Slash, { nullptr, &Compiler::Binary, Precedence::Factor } },
    { TokenType::Percent, { nullptr, &Compiler::Binary, Precedence::Factor } },
    { TokenType::LShift, { nullptr, &Compiler::Binary, Precedence::Shift } },
    { TokenType::RShift, { nullptr, &Compiler::Binary, Precedence::Shift } },
    { TokenType::Less, { nullptr, &Compiler::Binary, Precedence::Comparison } },
    {
        TokenType::LessEqual,
        { nullptr, &Compiler::Binary, Precedence::Comparison },
    },
    {
        TokenType::Greater,
        { nullptr, &Compiler::Binary, Precedence::Comparison },
    },
    {
        TokenType::GreaterEqual,
        { nullptr, &Compiler::Binary, Precedence::Comparison },
    },
    {
        TokenType::EqualEqual,
        { nullptr, &Compiler::Binary, Precedence::Equality },
    },
    {
        TokenType::BangEqual,
        { nullptr, &Compiler::Binary, Precedence::Equality },
    },
    { TokenType::BitAnd, { nullptr, &Compiler::Binary, Precedence::BitAnd } },
    { TokenType::BitOr, { nullptr, &Compiler::Binary, Precedence::BitOr } },
    {
        TokenType::BitXor,
        { nullptr, &Compiler::Binary, Precedence::BitXor },
    },
    { TokenType::AmpAmp, { nullptr, &Compiler::And, Precedence::And } },
    { TokenType::PipePipe, { nullptr, &Compiler::Or, Precedence::Or } },
    {
        TokenType::String,
        { &Compiler::StringLiteral, nullptr, Precedence::None },
    },
    {
        TokenType::StringPart,
        { &Compiler::StringInterpolation, nullptr, Precedence::None },
    },
    {
        TokenType::Identifier,
        { &Compiler::Variable, nullptr, Precedence::None },
    },
    {
        TokenType::QuestionQuestion,
        { nullptr, &Compiler::NullCoalesce, Precedence::NullCoalesce },
    },
    {
        TokenType::KwMatch,
        { &Compiler::MatchExpr, nullptr, Precedence::None },
    },
    {
        TokenType::LBracket,
        { &Compiler::ListLiteral, &Compiler::Subscript, Precedence::Call },
    },
    {
        TokenType::LBrace,
        { &Compiler::MapLiteral, &Compiler::StructLiteral, Precedence::Call },
    },
    { TokenType::Dot, { nullptr, &Compiler::Dot, Precedence::Call } },
    { TokenType::KwFn, { &Compiler::FnExpr, nullptr, Precedence::None } },
    { TokenType::KwCatch, { &Compiler::CatchExpr, nullptr, Precedence::None } },
    { TokenType::Question,
      { nullptr, &Compiler::Ternary, Precedence::Ternary } },
};

static const std::unordered_map<TokenType, Op> kCompundAssignmentOps = {
    { TokenType::PlusEqual, Op::Add },
    { TokenType::MinusEqual, Op::Sub },
    { TokenType::StarEqual, Op::Mul },
    { TokenType::SlashEqual, Op::Div },
    { TokenType::PercentEqual, Op::Mod },
    { TokenType::LShiftEqual, Op::BitShiftLeft },
    { TokenType::RShiftEqual, Op::BitShiftRight },
    { TokenType::BitAndEqual, Op::BitAnd },
    { TokenType::BitOrEqual, Op::BitOr },
    { TokenType::BitXorEqual, Op::BitXor },
};

#pragma region Helper Methods
static ParseRule HmGetRule(TokenType type)
{
    auto it = kParseRules.find(type);
    if (it == kParseRules.end())
        return { nullptr, nullptr, Precedence::None };
    return it->second;
}

#pragma endregion

void Compiler::ParsePrecedence(Precedence minPrec)
{
    bool canAssign = minPrec <= Precedence::Assignment;
    Advance();

    auto prefix = HmGetRule(Previous().type).prefix;
    if (!prefix)
    {
        Error("Expected an expression");
        return;
    }
    (this->*prefix)(canAssign);

    while (minPrec <= HmGetRule(Current().type).precedence)
    {
        Advance();
        auto infix = HmGetRule(Previous().type).infix;
        (this->*infix)(canAssign);
    }

    if (canAssign && Match(TokenType::Equal))
    {
        Error("Invalid assignment target");
    }

    if (canAssign && kCompundAssignmentOps.find(Current().type) !=
                         kCompundAssignmentOps.end())
    {
        Advance();
        Error("Invalid assignment target");
        return;
    }
}

void Compiler::Number([[maybe_unused]] bool canAssign)
{
    auto sv = Previous().lexeme;

    // based numbers
    if (sv.size() > 2 && sv[0] == '0')
    {
        int base = 0;
        switch (sv[1])
        {
            case 'x':
            case 'X':
                base = 16;
                break;
            case 'o':
            case 'O':
                base = 8;
                break;
            case 'b':
            case 'B':
                base = 2;
                break;
            default:
                break;
        }

        if (base != 0)
        {
            auto dg = sv.substr(2);
            u64 intVal{ 0 };
            auto [ptr, ec] =
                std::from_chars(dg.data(), dg.data() + dg.size(), intVal, base);
            if (ec != std::errc{} || ptr != dg.data() + dg.size())
            {
                Error(
                    ec == std::errc::result_out_of_range
                        ? "Number out of range"
                        : "Invalid number literal"
                );
                return;
            }

            EmitConstant(static_cast<f64>(intVal), Previous().span);
            return;
        }
    }

    f64 value{ 0.0 };
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);

    if (ec != std::errc{} || ptr != sv.data() + sv.size())
    {
        Error("Invalid number literal");
        return;
    }

    EmitConstant(value, Previous().span);
}

void Compiler::Literal([[maybe_unused]] bool canAssign)
{
    switch (Previous().type)
    {
        case TokenType::KwFalse:
            CurrentChunk().WriteOp(Op::False, Previous().span);
            break;
        case TokenType::KwTrue:
            CurrentChunk().WriteOp(Op::True, Previous().span);
            break;
        case TokenType::KwNil:
            CurrentChunk().WriteOp(Op::Nil, Previous().span);
            break;
        default:
            break;
    }
}

void Compiler::Grouping([[maybe_unused]] bool canAssign)
{
    Expression();
    Consume(TokenType::RParen, "Expected ')' after expression");
}

void Compiler::Unary([[maybe_unused]] bool canAssign)
{
    auto op = Previous();
    ParsePrecedence(Precedence::Unary);

    switch (op.type)
    {
        case TokenType::BitNot:
            EmitOp(Op::BitNot, op.span);
            break;
        case TokenType::Minus:
            EmitOp(Op::Negate, op.span);
            break;
        case TokenType::Bang:
            EmitOp(Op::Not, op.span);
            break;
        default:
            break;
    }
}

void Compiler::Binary([[maybe_unused]] bool canAssign)
{
    auto op = Previous();
    auto prec = HmGetRule(op.type).precedence;

    StackGuard sg(m_functionStack, 1);

    // this forces left-associativity
    ParsePrecedence(static_cast<Precedence>(fmt::underlying(prec) + 1));

    switch (op.type)
    {
        case TokenType::Plus:
            EmitOp(Op::Add, op.span);
            break;
        case TokenType::Minus:
            EmitOp(Op::Sub, op.span);
            break;
        case TokenType::Star:
            EmitOp(Op::Mul, op.span);
            break;
        case TokenType::Slash:
            EmitOp(Op::Div, op.span);
            break;
        case TokenType::Percent:
            EmitOp(Op::Mod, op.span);
            break;
        case TokenType::LShift:
            EmitOp(Op::BitShiftLeft, op.span);
            break;
        case TokenType::RShift:
            EmitOp(Op::BitShiftRight, op.span);
            break;
        case TokenType::Less:
            EmitOp(Op::Lt, op.span);
            break;
        case TokenType::LessEqual:
            EmitOp(Op::Le, op.span);
            break;
        case TokenType::Greater:
            EmitOp(Op::Gt, op.span);
            break;
        case TokenType::GreaterEqual:
            EmitOp(Op::Ge, op.span);
            break;
        case TokenType::EqualEqual:
            EmitOp(Op::Eq, op.span);
            break;
        case TokenType::BangEqual:
            EmitOp(Op::Neq, op.span);
            break;
        case TokenType::BitAnd:
            EmitOp(Op::BitAnd, op.span);
            break;
        case TokenType::BitOr:
            EmitOp(Op::BitOr, op.span);
            break;
        case TokenType::BitXor:
            EmitOp(Op::BitXor, op.span);
            break;
        default:
            break;
    }
}

usize Compiler::EmitJump(Op op, SourceSpan span)
{
    EmitOp(op, span);
    CurrentChunk().WriteU16(0xFFFF, span);
    return CurrentChunk().GetSize() - 2;
}

void Compiler::PatchJump(usize offset)
{
    usize jump = CurrentChunk().GetSize() - offset - 2;
    if (jump > std::numeric_limits<u16>::max())
    {
        Error("Jump offset too large");
        return;
    }
    CurrentChunk().PatchU16(offset, static_cast<u16>(jump));
}

void Compiler::And([[maybe_unused]] bool canAssign)
{
    // this skips evaluating the rhs when lhs decides the result,
    // while ToBool and False ensures that the expression has
    // a boolean value regardless of the lhs and rhs types
    auto span = Previous().span;
    usize falseJump = EmitJump(Op::JumpIfFalse, span);

    ParsePrecedence(Precedence::BitOr);
    EmitOp(Op::ToBool, span);
    usize endJump = EmitJump(Op::Jump, span);

    PatchJump(falseJump);
    EmitOp(Op::False, span);
    PatchJump(endJump);
}

void Compiler::Or([[maybe_unused]] bool canAssign)
{
    // almost identical to And, but with the opposite logic
    auto span = Previous().span;
    usize trueJump = EmitJump(Op::JumpIfTrue, span);

    ParsePrecedence(Precedence::And);
    EmitOp(Op::ToBool, span);
    usize endJump = EmitJump(Op::Jump, span);

    PatchJump(trueJump);
    EmitOp(Op::True, span);
    PatchJump(endJump);
}

void Compiler::ConsumeAll(TokenType type)
{
    while (Match(type))
    {
    }
}

Str Compiler::UnescapeString(StrView raw, bool stripStart, bool stripEnd)
{
    if (stripStart && !raw.empty())
        raw.remove_prefix(1);
    if (stripEnd && !raw.empty())
        raw.remove_suffix(1);

    Str out;
    out.reserve(raw.size());

    auto fnPush = [&](u32 cp) -> void
    {
        if (cp <= 0x7F)
            out.push_back(static_cast<char>(cp));
        else if (cp <= 0x7FF)
        {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else if (cp <= 0xFFFF)
        {
            if (cp >= 0xD800 && cp <= 0xDFFF)
            {
                Error("Invalid unicode escape sequence: surrogate code point");
                return;
            }
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else if (cp <= 0x10FFFF)
        {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else
            Error("Invalid unicode escape sequence");
    };

    for (usize i = 0; i < raw.size(); i++)
    {
        if (raw[i] != '\\')
        {
            out.push_back(raw[i]);
            continue;
        }

        if (++i >= raw.size())
            break;

        char esc = raw[i];
        if (auto it = kEscapeSequences.find(esc); it != kEscapeSequences.end())
        {
            out.push_back(it->second);
            continue;
        }

        auto fnParseHex = [&](usize digits) -> u32
        {
            auto dgStr = raw.substr(i + 1, digits);
            if (dgStr.size() != digits)
            {
                Error("Invalid hex escape sequence: incomplete digits");
                return 0;
            }

            u32 val{ 0 };
            auto [ptr, ec] = std::from_chars(
                dgStr.data(), dgStr.data() + dgStr.size(), val, 16
            );
            if (ec != std::errc{} || ptr != dgStr.data() + dgStr.size())
            {
                Error("Invalid hex escape sequence: not a hex digit");
                return 0;
            }

            i += digits;
            return val;
        };

        switch (esc)
        {
            case 'u':
            case 'U':
                fnPush(fnParseHex(esc == 'u' ? 4 : 8));
                break;
            case 'x':
                out.push_back(static_cast<char>(fnParseHex(2)));
                break;

            default:
                break;
        }
    }

    return out;
}

void Compiler::StringLiteral([[maybe_unused]] bool canAssign)
{
    Str decoded = UnescapeString(Previous().lexeme, true, true);
    EmitConstant(MakeObject<String>(std::move(decoded)), Previous().span);
}

void Compiler::StringInterpolation([[maybe_unused]] bool canAssign)
{
    u16 partCount = 0;
    auto span = Previous().span;

    StackGuard sg(m_functionStack);

    auto opening = UnescapeString(Previous().lexeme, true, false);
    if (!opening.empty())
    {
        EmitConstant(MakeObject<String>(std::move(opening)), span);
        partCount++;
        sg.Push();
    }

    while (Match(TokenType::InterpStart))
    {
        Expression();
        partCount++;
        sg.Push();

        Consume(
            TokenType::InterpEnd, "Expected '}' after interpolated expression"
        );

        if (Match(TokenType::StringPart))
        {
            bool isMiddle = Check(TokenType::InterpStart);
            auto mid = UnescapeString(Previous().lexeme, false, !isMiddle);
            if (!mid.empty())
            {
                EmitConstant(
                    MakeObject<String>(std::move(mid)), Previous().span
                );
                partCount++;
                sg.Push();
            }
        }
    }

    if (partCount == 0)
    {
        EmitConstant(MakeObject<String>(Str{ "" }), span);
    }
    else // partCount > 0
    {
        EmitOp(Op::BuildString, span);
        CurrentChunk().WriteU16(partCount, span);
    }
}

void Compiler::ConsumeEndOfStatement()
{
    if (Match(TokenType::Semicolon) || Match(TokenType::Newline))
        return;
    if (IsAtEnd() || Check(TokenType::RBrace))
        return;
    ErrorAtCurrent("Expected newline or ';' after statement");
}

void Compiler::SkipTerminators()
{
    while (Match(TokenType::Semicolon) || Match(TokenType::Newline))
    {
    }
}

void Compiler::Declaration()
{
    usize depthBefore = CurrentStackDepth();
    usize localsBefore = CurrentLocals().size();

    if (Match(TokenType::KwLet))
        VarDeclaration(false);
    else if (Match(TokenType::KwConst))
        VarDeclaration(true);
    else if (Check(TokenType::KwFn) && m_current + 1 < m_tokens->size() &&
             (*m_tokens)[m_current + 1].type == TokenType::Identifier)
    {
        Advance();
        FnDeclaration();
    }
    else if (Match(TokenType::KwStruct))
        StructDeclaration();
    else if (Match(TokenType::KwImport))
        ImportDeclaration();
    else
        Statement();

    if (!m_panicMode && CurrentStackDepth() - depthBefore !=
                            CurrentLocals().size() - localsBefore)
    {
        Error("Internal compiler error: stack depth mismatch");
    }
}

void Compiler::Statement()
{
    if (Match(TokenType::LBrace))
        Block();
    else if (Match(TokenType::KwIf))
        IfStatement();
    else if (Match(TokenType::KwFor))
        ForStatement();
    else if (Match(TokenType::KwContinue))
        ContinueStatement();
    else if (Match(TokenType::KwBreak))
        BreakStatement();
    else if (Match(TokenType::KwReturn))
        ReturnStatement();
    else
        ExprStatement();
}

void Compiler::ExprStatement()
{
    Expression();
    ConsumeEndOfStatement();
    EmitOp(
        m_isRepl && CurrentScopeDepth() == 0 &&
                CurrentFn().type == FunctionType::Script
            ? Op::Print
            : Op::Pop,
        Previous().span
    );
}

void Compiler::Synchronize()
{
    m_panicMode = false;
    while (!IsAtEnd())
    {
        if (Previous().type == TokenType::Semicolon ||
            Previous().type == TokenType::Newline)
            return;

        switch (Current().type)
        {
            // starts a statement or declaration?
            case TokenType::KwLet:
            case TokenType::KwConst:
            case TokenType::KwFn:
            case TokenType::KwStruct:
            case TokenType::KwIf:
            case TokenType::KwFor:
            case TokenType::KwReturn:
            case TokenType::KwMatch:
            case TokenType::KwImport:
            case TokenType::RBrace:
                return;
            default:
                break;
        }

        Advance();
    }
}

u16 Compiler::IdentifierConstant(StrView name)
{
    return CurrentChunk().AddConstant(MakeObject<String>(Str{ name }));
}

void Compiler::VarDeclaration(bool isConst)
{
    if (!Match(TokenType::Identifier))
    {
        ErrorAtCurrent("Expected variable name");
        return;
    }

    auto nameTok = Previous();
    Str name{ nameTok.lexeme };

    if (CurrentScopeDepth() > 0)
        DeclareLocal(nameTok, isConst);

    if (Match(TokenType::Equal))
    {
        Expression();
    }
    else if (isConst)
    {
        ErrorAtCurrent("Constant declaration must have an initializer");
        return;
    }
    else
    {
        EmitOp(Op::Nil, nameTok.span);
    }

    ConsumeEndOfStatement();

    if (CurrentScopeDepth() == 0)
    {
        if (m_globals.contains(name))
        {
            ErrorAt(nameTok, "Variable redeclaration");
            return;
        }

        if (!m_panicMode)
            m_globals[name] = isConst;

        EmitOp(Op::DefineGlobal, nameTok.span);
        CurrentChunk().WriteU16(IdentifierConstant(name), nameTok.span);
    }
    else
    {
        CurrentStackDepth()++;
        if (!m_panicMode)
            CurrentLocals().back().initialized = true;
    }
}

void Compiler::Variable(bool canAssign)
{
    auto nameTok = Previous();

    Op getOp{}, setOp{};
    u16 arg{ 0 };
    bool isConst{ false };

    if (auto slot = ResolveLocal(nameTok))
    {
        getOp = Op::GetLocal;
        setOp = Op::SetLocal;
        arg = *slot;
        isConst = CurrentLocals()[arg].isConst;
    }
    else if (auto uv = ResolveUpvalue(nameTok, m_functionStack.size() - 1))
    {
        getOp = Op::GetUpvalue;
        setOp = Op::SetUpvalue;
        arg = *uv;
        isConst = CurrentUpvalues()[arg].isConst;
    }
    else
    {
        getOp = Op::GetGlobal;
        setOp = Op::SetGlobal;
        arg = IdentifierConstant(nameTok.lexeme);
        if (auto it = m_globals.find(Str{ nameTok.lexeme });
            it != m_globals.end())
        {
            isConst = it->second;
        }
    }

    if (canAssign && Match(TokenType::Equal))
    {
        if (isConst)
        {
            ErrorAt(
                nameTok,
                fmt::format(
                    "Cannot assign to const variable '{}'", nameTok.lexeme
                )
            );
            return;
        }
        Expression();
        EmitOp(setOp, nameTok.span);
        CurrentChunk().WriteU16(arg, nameTok.span);
    }
    else if (auto it = kCompundAssignmentOps.find(Current().type);
             it != kCompundAssignmentOps.end() && canAssign)
    {
        Advance();
        if (isConst)
        {
            ErrorAt(
                nameTok,
                fmt::format(
                    "Cannot assign to const variable '{}'", nameTok.lexeme
                )
            );
            return;
        }
        EmitOp(getOp, nameTok.span);
        CurrentChunk().WriteU16(arg, nameTok.span);

        CurrentStackDepth()++;
        Expression();
        CurrentStackDepth()--;

        EmitOp(it->second, nameTok.span);
        EmitOp(setOp, nameTok.span);
        CurrentChunk().WriteU16(arg, nameTok.span);
    }
    else
    {
        EmitOp(getOp, nameTok.span);
        CurrentChunk().WriteU16(arg, nameTok.span);
    }
}

void Compiler::BeginScope() { CurrentScopeDepth()++; }

void Compiler::EndScope()
{
    CurrentScopeDepth()--;
    while (!CurrentLocals().empty() &&
           CurrentLocals().back().depth > CurrentScopeDepth())
    {
        EmitOp(
            CurrentLocals().back().isCaptured ? Op::CloseUpvalue : Op::Pop,
            Previous().span
        );
        CurrentLocals().pop_back();
        CurrentStackDepth()--;
    }
}

void Compiler::DeclareLocal(const Token& nameTok, bool isConst)
{
    for (isize i = static_cast<isize>(CurrentLocals().size()) - 1; i >= 0; --i)
    {
        const auto& local = CurrentLocals()[i];
        if (local.depth < CurrentScopeDepth())
            break; // entered outer scope; shadowing is ok

        if (local.name == nameTok.lexeme)
        {
            ErrorAt(nameTok, "Variable already declared in this scope");
            return;
        }
    }

    CurrentLocals().push_back({
        .name = Str{ nameTok.lexeme },
        .depth = CurrentScopeDepth(),
        .isConst = isConst,
        .initialized = false,
        .slot = static_cast<u16>(CurrentStackDepth()),
    });
}

Opt<u16> Compiler::ResolveLocal(const Token& nameTok, Opt<usize> fnIdx)
{
    usize idx = fnIdx ? *fnIdx : m_functionStack.size() - 1;
    const auto& locals = m_functionStack[idx].locals;

    for (isize i = static_cast<isize>(locals.size()) - 1; i >= 0; --i)
    {
        const auto& local = locals[i];
        if (local.name == nameTok.lexeme)
        {
            if (!local.initialized)
            {
                ErrorAt(
                    nameTok, "Cannot read local variable in its own initializer"
                );
            }
            return local.slot;
        }
    }
    return std::nullopt;
}

void Compiler::Block()
{
    BeginScope();
    SkipTerminators();

    while (!Check(TokenType::RBrace) && !IsAtEnd())
    {
        Declaration();
        if (m_panicMode)
            Synchronize();
        SkipTerminators();
    }
    Consume(TokenType::RBrace, "Expected '}' after block");
    EndScope();
}

void Compiler::IfStatement()
{
    auto span = Previous().span;

    Consume(TokenType::LParen, "Expected '(' after 'if'");
    Expression();
    Consume(TokenType::RParen, "Expected ')' after condition");

    usize thenJump = EmitJump(Op::JumpIfFalse, span);

    Statement();
    ConsumeAll(TokenType::Newline);

    if (Match(TokenType::KwElse))
    {
        usize elseJump = EmitJump(Op::Jump, Previous().span);
        PatchJump(thenJump);
        Statement();
        PatchJump(elseJump);
    }
    else
    {
        PatchJump(thenJump);
    }
}

void Compiler::NullCoalesce([[maybe_unused]] bool canAssign)
{
    auto span = Previous().span;
    usize endJump = EmitJump(Op::JumpIfNotNil, span);
    EmitOp(Op::Pop, span); // discard LHS because it's nil
    ParsePrecedence(Precedence::Or);
    PatchJump(endJump);
}

void Compiler::EmitLoop(usize loopStart, SourceSpan span)
{
    EmitOp(Op::Loop, span);
    usize offset =
        CurrentChunk().GetSize() - loopStart + 2; // +2 for the u16 operand
    if (offset > std::numeric_limits<u16>::max())
    {
        Error("Loop body too large");
        return;
    }
    CurrentChunk().WriteU16(static_cast<u16>(offset), span);
}

void Compiler::EmitPopLocalsAbove(i32 targetDepth, SourceSpan span)
{
    for (isize i = static_cast<isize>(CurrentLocals().size()) - 1; i >= 0; --i)
    {
        if (CurrentLocals()[i].depth <= targetDepth)
            break;
        EmitOp(
            CurrentLocals()[i].isCaptured ? Op::CloseUpvalue : Op::Pop, span
        );
    }
}

void Compiler::BreakStatement()
{
    ConsumeEndOfStatement();
    if (CurrentLoops().empty())
    {
        Error("Cannot use 'break' outside of a loop");
        return;
    }
    EmitPopLocalsAbove(CurrentLoops().back().scopeDepth, Previous().span);
    CurrentLoops().back().breakJumps.push_back(
        EmitJump(Op::Jump, Previous().span)
    );
}

void Compiler::ContinueStatement()
{
    ConsumeEndOfStatement();
    if (CurrentLoops().empty())
    {
        Error("Cannot use 'continue' outside of a loop");
        return;
    }
    EmitPopLocalsAbove(CurrentLoops().back().scopeDepth, Previous().span);
    EmitLoop(CurrentLoops().back().continueTarget, Previous().span);
}

void Compiler::ForStatement()
{
    // for { ... }
    if (Check(TokenType::LBrace))
    {
        ForInfLoop();
        return;
    }

    Consume(TokenType::LParen, "Expected '(' or '{' after 'for'");
    if (m_panicMode)
        return;

    // for () { ... }
    if (Match(TokenType::RParen))
    {
        ForInfLoop();
        return;
    }

    // for (let/const ...)
    if (Match(TokenType::KwLet) || Match(TokenType::KwConst))
    {
        ForInLoop();
        return;
    }

    // for (cond)
    ForCondLoop();
}

void Compiler::ForInfLoop()
{
    usize loopStart = CurrentChunk().GetSize();
    CurrentLoops().push_back({
        .continueTarget = loopStart,
        .scopeDepth = CurrentScopeDepth(),
    });
    Statement();
    EmitLoop(loopStart, Previous().span);
    PatchAllBreakJumps();
    CurrentLoops().pop_back();
}

u16 Compiler::GetLocalSlot() const
{
    return !m_panicMode ? static_cast<u16>(CurrentLocals().back().slot)
                        : static_cast<u16>(0);
}

Local& Compiler::LastLocal() { return CurrentLocals().back(); }

void Compiler::PushAnonLocal(bool isConst)
{
    CurrentLocals().push_back({
        .name = Str{},
        .depth = CurrentScopeDepth(),
        .isConst = isConst,
        .initialized = true,
        .slot = static_cast<u16>(CurrentStackDepth()),
    });
}

void Compiler::PatchAllBreakJumps()
{
    for (usize offset : CurrentLoops().back().breakJumps)
    {
        PatchJump(offset);
    }
}

void Compiler::MatchExpr([[maybe_unused]] bool canAssign)
{
    auto fnAbortMatch = [&]()
    {
        EndScope();
        CurrentLocals().pop_back();
        CurrentStackDepth()--;
    };

    EmitOp(Op::Nil, Previous().span);

    auto resultSlot = BindAnonLocal(false); // resultSlot

    BeginScope();

    Consume(TokenType::LParen, "Expected '(' before expression");
    if (m_panicMode)
    {
        fnAbortMatch();
        return;
    }

    Expression();

    Consume(TokenType::RParen, "Expected ')' before expression");
    if (m_panicMode)
    {
        fnAbortMatch();
        return;
    }

    auto subjectSlot = BindAnonLocal(true); // subjectSlot

    Consume(TokenType::LBrace, "Expected match body");
    if (m_panicMode)
    {
        fnAbortMatch();
        return;
    }

    SkipTerminators();

    Vec<usize> endJumps;
    bool hasWildcard{ false };
    while (!Check(TokenType::RBrace) && !IsAtEnd())
    {
        Opt<usize> nextArmJump{};

        if (hasWildcard)
        {
            ErrorAtCurrent("Wildcard must be the last match arm");
            fnAbortMatch();
            return;
        }

        if (Match(TokenType::Underscore))
        {
            hasWildcard = true;
            Consume(TokenType::Arrow, "Expected '=>' after pattern");
            if (m_panicMode)
            {
                fnAbortMatch();
                return;
            }
        }
        else
        {
            EmitOp(Op::GetLocal, Previous().span);
            CurrentChunk().WriteU16(subjectSlot, Previous().span);
            CurrentStackDepth()++;

            // TODO: This can be a range, a single value, variable, array...
            // AND can have multiple patterns separated by |
            Expression();
            Consume(TokenType::Arrow, "Expected '=>' after pattern");
            if (m_panicMode)
            {
                fnAbortMatch();
                return;
            }

            EmitOp(Op::Eq, Previous().span);
            CurrentStackDepth()--;

            nextArmJump = EmitJump(Op::JumpIfFalse, Previous().span);
        }

        bool isBlock = Match(TokenType::LBrace);
        if (isBlock)
        {
            MatchBlockArm(resultSlot);
        }
        else
        {
            Expression();
            EmitOp(Op::SetLocal, Previous().span);
            CurrentChunk().WriteU16(resultSlot, Previous().span);
            EmitOp(Op::Pop, Previous().span);
        }

        endJumps.push_back(EmitJump(Op::Jump, Previous().span));
        if (nextArmJump)
            PatchJump(*nextArmJump);

        ConsumeAll(TokenType::Newline);
        if (Match(TokenType::Comma) || isBlock)
        {
            SkipTerminators();
        }
        else if (!Check(TokenType::RBrace))
        {
            ErrorAtCurrent("Expected ',' or '}' after match arm");
            fnAbortMatch();
            return;
        }
    }

    Consume(TokenType::RBrace, "Expected '}' after match expression");
    if (m_panicMode)
    {
        fnAbortMatch();
        return;
    }

    for (auto offset : endJumps)
        PatchJump(offset);

    fnAbortMatch();
}

void Compiler::MatchBlockArm(u16 resultSlot)
{
    static constexpr Arr<TokenType, 7> declarationStartTokens{
        TokenType::KwLet,      TokenType::KwConst, TokenType::LBrace,
        TokenType::KwIf,       TokenType::KwFor,   TokenType::KwBreak,
        TokenType::KwContinue,
    };

    BeginScope();
    SkipTerminators();

    bool hasValue{ false };

    while (!Check(TokenType::RBrace) && !IsAtEnd())
    {
        if (hasValue)
        {
            EmitOp(Op::Pop, Previous().span);
            hasValue = false;
        }

        if (std::ranges::contains(declarationStartTokens, Current().type))
        {
            Declaration();
        }
        else
        {
            Expression();
            ConsumeEndOfStatement();
            hasValue = true;
        }

        if (m_panicMode)
            Synchronize();
        SkipTerminators();
    }

    Consume(TokenType::RBrace, "Expected '}' after match block arm");
    if (m_panicMode)
    {
        EndScope();
        return;
    }

    if (!hasValue)
        EmitOp(Op::Nil, Previous().span);

    EmitOp(Op::SetLocal, Previous().span);
    CurrentChunk().WriteU16(resultSlot, Previous().span);

    EmitOp(Op::Pop, Previous().span);
    EndScope();
}

void Compiler::Call([[maybe_unused]] bool canAssign)
{
    auto span = Previous().span;
    StackGuard sg(m_functionStack, 1);

    u8 argCount{ 0 };
    while (!Check(TokenType::RParen) && !IsAtEnd())
    {
        Expression();
        sg.Push();

        if (argCount == std::numeric_limits<u8>::max())
        {
            Error("Too many arguments");
            return;
        }
        argCount++;

        if (!Check(TokenType::RParen) && !IsAtEnd())
            Consume(TokenType::Comma, "Expected ',' or ')' after argument");

        if (m_panicMode)
            return;
    }

    Consume(TokenType::RParen, "Expected ')' after arguments");
    if (m_panicMode)
        return;

    EmitOp(Op::Call, span);
    CurrentChunk().WriteByte(argCount, span);
}

void Compiler::FnDeclaration()
{
    // TODO: lambdas/anon functions
    Consume(TokenType::Identifier, "Expected function name");
    if (m_panicMode)
        return;

    auto nameTok = Previous();
    auto name = Str{ nameTok.lexeme };

    // local function
    if (CurrentScopeDepth() > 0)
    {
        DeclareLocal(nameTok, true);
        CurrentLocals().back().initialized = true;
        CurrentStackDepth()++;
    }
    else
    {
        // global function
        if (m_globals.contains(name))
        {
            ErrorAt(nameTok, "Function already defined");
            return;
        }
        m_globals[name] = true;
    }

    if (CompileFnBody(name))
        ConsumeEndOfStatement();

    if (CurrentScopeDepth() == 0)
    {
        EmitOp(Op::DefineGlobal, Previous().span);
        CurrentChunk().WriteU16(IdentifierConstant(name), nameTok.span);
    }
}

void Compiler::ReturnStatement()
{
    if (CurrentFn().type == FunctionType::Script)
    {
        ErrorAtCurrent("Cannot return from top-level code");
        return;
    }

    // bare return?
    if (Check(TokenType::Newline) || Check(TokenType::Eof) ||
        Check(TokenType::Semicolon) || Check(TokenType::RBrace) || IsAtEnd())
    {
        EmitOp(Op::Nil, Previous().span);
        ConsumeEndOfStatement();
        EmitOp(Op::Return, Previous().span);
    }
    else
    {
        Expression();
        ConsumeEndOfStatement();
        EmitOp(Op::Return, Previous().span);
    }
}

bool Compiler::CompileFnBody(Str name)
{
    PushFunction(name, FunctionType::Function);

    // following methods will now act on the newly pushed function
    BeginScope();

    // function args
    Consume(TokenType::LParen, "Expected '(' after 'fn' name");
    if (m_panicMode)
    {
        m_functionStack.pop_back();
        return false;
    }

    u8 arity{ 0 }, minArity{ 0 };
    bool seenDefaults{ false };
    Vec<usize> defaultOffsets{};
    while (!Check(TokenType::RParen) && !IsAtEnd())
    {
        if (arity == std::numeric_limits<u8>::max())
        {
            m_functionStack.pop_back();
            Error("Too many parameters");
            return false;
        }

        Consume(TokenType::Identifier, "Expected parameter name");
        if (m_panicMode)
        {
            m_functionStack.pop_back();
            return false;
        }

        auto paramTok = Previous();

        if (Match(TokenType::Equal))
        {
            seenDefaults = true;
            defaultOffsets.push_back(CurrentChunk().GetSize());
            Expression();

            if (m_panicMode)
            {
                m_functionStack.pop_back();
                return false;
            }
        }
        else
        {
            if (seenDefaults)
            {
                Error("Required parameter cannot follow a default parameter");
                m_functionStack.pop_back();
                return false;
            }

            minArity++;
        }

        DeclareLocal(paramTok, false);
        LastLocal().initialized = true;
        CurrentStackDepth()++;
        arity++;

        if (!Check(TokenType::RParen) && !IsAtEnd())
        {
            Consume(TokenType::Comma, "Expected ',' or ')' after parameter");
            if (m_panicMode)
            {
                m_functionStack.pop_back();
                return false;
            }
        }
    }

    if (seenDefaults)
        defaultOffsets.push_back(CurrentChunk().GetSize());

    CurrentFn().function->SetArity(arity);
    CurrentFn().function->SetMinArity(minArity);
    CurrentFn().function->SetDefaultOffsets(std::move(defaultOffsets));

    Consume(TokenType::RParen, "Expected ')' after parameters");
    if (m_panicMode)
    {
        m_functionStack.pop_back();
        return false;
    }

    ConsumeAll(TokenType::Newline);

    // function body

    bool isArrow{ false };
    if (Match(TokenType::Arrow))
    {
        Expression();
        EmitOp(Op::Return, Previous().span);
        isArrow = true;
    }
    else
    {
        Consume(TokenType::LBrace, "Expected '{' after function parameters");
        if (m_panicMode)
        {
            m_functionStack.pop_back();
            return false;
        }

        SkipTerminators();

        while (!Check(TokenType::RBrace) && !IsAtEnd())
        {
            Declaration();
            if (m_panicMode)
                Synchronize();
            SkipTerminators();
        }
        Consume(TokenType::RBrace, "Expected '}' after block");

        EmitOp(Op::Nil, Previous().span);
        EmitOp(Op::Return, Previous().span);

        isArrow = false;
    }

    PopFunction();

    return isArrow;
}

void Compiler::PushFunction(Str name, FunctionType type)
{
    m_functionStack.push_back({
        .function = std::make_shared<Function>(name),
        .type = type,
    });
    BindAnonLocal(true);
}

void Compiler::PopFunction()
{
    auto upvalues = std::move(m_functionStack.back().upvalues);
    auto fn = std::move(m_functionStack.back().function);
    fn->SetUpvalueCount(static_cast<u16>(upvalues.size()));

    m_functionStack.pop_back();

    EmitOp(Op::Closure, Previous().span);
    CurrentChunk().WriteU16(CurrentChunk().AddConstant(fn), Previous().span);

    for (auto uv : upvalues)
    {
        CurrentChunk().WriteByte(uv.isLocal ? 1 : 0, Previous().span);
        CurrentChunk().WriteU16(uv.index, Previous().span);
    }
}

Opt<u16> Compiler::ResolveUpvalue(const Token& nameTok, usize fnIdx)
{
    if (fnIdx == 0)
        return std::nullopt;

    auto slot = ResolveLocal(nameTok, fnIdx - 1);
    if (slot)
    {
        auto& locals = m_functionStack[fnIdx - 1].locals;
        auto it = std::find_if(
            locals.begin(), locals.end(),
            [&](Local& l) { return l.slot == *slot; }
        );
        if (it == locals.end())
        {
            Error("Local not found for upvalue");
            return std::nullopt;
        }

        it->isCaptured = true;
        return AddUpvalue(fnIdx, it->slot, true, it->isConst);
    }
    else
    {
        if (auto uv = ResolveUpvalue(nameTok, fnIdx - 1))
        {
            auto isConst = m_functionStack[fnIdx - 1].upvalues[*uv].isConst;
            return AddUpvalue(fnIdx, *uv, false, isConst);
        }
    }
    return std::nullopt;
}

Opt<u16> Compiler::AddUpvalue(
    usize fnIdx, u16 index, bool isLocal, bool isConst
)
{
    auto& upvalues = m_functionStack[fnIdx].upvalues;
    for (usize i = 0; i < upvalues.size(); i++)
    {
        auto uv = upvalues[i];
        if (uv.index == index && uv.isLocal == isLocal)
            return i;
    }

    // guard u16 overflow
    if (upvalues.size() == std::numeric_limits<u16>::max())
    {
        Error("Too many upvalues");
        return std::nullopt;
    }

    upvalues.push_back({
        .index = index,
        .isLocal = isLocal,
        .isConst = isConst,
    });
    return static_cast<u16>(upvalues.size() - 1);
}

void Compiler::ListLiteral([[maybe_unused]] bool canAssign)
{
    StackGuard sg(m_functionStack);

    auto bracketTok = Previous();

    ConsumeAll(TokenType::Newline);

    u16 count{ 0 };
    while (!Check(TokenType::RBracket) && !IsAtEnd())
    {
        Expression();
        count++;

        if (count == std::numeric_limits<u16>::max())
        {
            Error("Too many elements in list literal");
            return;
        }

        sg.Push();
        ConsumeAll(TokenType::Newline);

        if (!Match(TokenType::Comma))
            break;

        ConsumeAll(TokenType::Newline);
    }

    Consume(TokenType::RBracket, "Expected ']' after list elements");
    if (m_panicMode)
        return;

    EmitOp(Op::BuildList, bracketTok.span);
    CurrentChunk().WriteU16(count, bracketTok.span);
}

void Compiler::Subscript(bool canAssign)
{
    StackGuard sg(m_functionStack, 1);

    // parse index expr
    Expression();

    Consume(TokenType::RBracket, "Expected ']' after index");
    if (m_panicMode)
        return;

    if (canAssign && Match(TokenType::Equal))
    {
        sg.Push();
        // parse the rhs expr
        Expression();
        EmitOp(Op::SetIndex, Previous().span);
    }
    else if (auto it = kCompundAssignmentOps.find(Current().type);
             it != kCompundAssignmentOps.end() && canAssign)
    {
        Advance();
        // compound assignment
        EmitOp(Op::Dup2, Previous().span);
        EmitOp(Op::GetIndex, Previous().span);

        sg.Push(2);
        Expression();

        EmitOp(it->second, Previous().span);
        EmitOp(Op::SetIndex, Previous().span);
    }
    else
    {
        EmitOp(Op::GetIndex, Previous().span);
    }
}

void Compiler::MapLiteral([[maybe_unused]] bool canAssign)
{
    StackGuard sg(m_functionStack);

    auto braceTok = Previous();

    ConsumeAll(TokenType::Newline);

    u16 pairCount{ 0 };
    while (!Check(TokenType::RBrace) && !IsAtEnd())
    {
        // key expr
        Expression();
        sg.Push();

        Consume(TokenType::Colon, "Expected ':' after map key");
        if (m_panicMode)
            return;

        ConsumeAll(TokenType::Newline);

        // value expr
        Expression();
        sg.Push();

        pairCount++;
        if (pairCount == std::numeric_limits<u16>::max())
        {
            Error("Too many elements in map literal");
            return;
        }

        ConsumeAll(TokenType::Newline);

        if (!Match(TokenType::Comma))
            break;

        ConsumeAll(TokenType::Newline);
    }

    Consume(TokenType::RBrace, "Expected '}' after map entries");
    if (m_panicMode)
        return;

    EmitOp(Op::BuildMap, braceTok.span);
    CurrentChunk().WriteU16(pairCount, braceTok.span);
}

void Compiler::ForInLoop()
{
    bool isConst = (Previous().type == TokenType::KwConst);
    Consume(TokenType::Identifier, "Expected an identifier");
    if (m_panicMode)
        return;

    auto nameTok = Previous();
    auto span = nameTok.span;

    Opt<Token> valueTok;
    if (Match(TokenType::Comma))
    {
        Consume(TokenType::Identifier, "Expected second loop variable");
        if (m_panicMode)
            return;

        valueTok = Previous();
        if (nameTok.lexeme == valueTok->lexeme)
        {
            Error("Duplicate loop variable");
            return;
        }
    }

    // for (... in ...)
    if (!Match(TokenType::KwIn))
    {
        ErrorAtCurrent("Expected 'in' after loop variable");
        return;
    }

    BeginScope();

    // parse first expr
    Expression();
    if (m_panicMode)
    {
        EndScope();
        return;
    }

    u16 counterSlot{ 0 };
    u16 endSlot{ 0 };
    Opt<u16> collSlot{};
    Opt<u16> var1Slot{};
    Opt<u16> var2Slot{};
    Opt<u16> keysSlot{};

    // range
    if (Match(TokenType::DotDot))
    {
        if (valueTok)
        {
            Error("Unexpected second loop variable in a range loop");
            EndScope();
            return;
        }

        CurrentStackDepth()++;
        Expression();
        CurrentStackDepth()--;

        if (m_panicMode)
        {
            EndScope();
            return;
        }

        DeclareLocal(nameTok, isConst);
        if (!m_panicMode)
            LastLocal().initialized = true;

        counterSlot = GetLocalSlot();
        CurrentStackDepth()++;

        endSlot = BindAnonLocal(true);
    }
    else
    {
        // collection
        if (!valueTok)
        {
            EmitOp(Op::IterPrepare, span);

            collSlot = BindAnonLocal(true); // iterable
            endSlot = BindAnonLocal(true);  // len

            EmitConstant(0.0, span);
            counterSlot = BindAnonLocal(false); // idx = 0

            EmitOp(Op::Nil, span);
            DeclareLocal(nameTok, isConst);
            if (!m_panicMode)
                LastLocal().initialized = true;

            var1Slot = GetLocalSlot();
            CurrentStackDepth()++;
        }
        else
        {
            // double variable: k, v / i, elem
            EmitOp(Op::IterPreparePair, span);

            keysSlot = BindAnonLocal(true); // keysOrNil
            collSlot = BindAnonLocal(true); // valsOrTarget
            endSlot = BindAnonLocal(true);  // len

            EmitConstant(0.0, span);
            counterSlot = BindAnonLocal(false); // idx = 0

            // var1
            EmitOp(Op::Nil, span);
            DeclareLocal(nameTok, isConst);
            if (!m_panicMode)
                LastLocal().initialized = true;
            var1Slot = GetLocalSlot();
            CurrentStackDepth()++;

            // var2
            EmitOp(Op::Nil, span);
            DeclareLocal(*valueTok, isConst);
            if (!m_panicMode)
                LastLocal().initialized = true;
            var2Slot = GetLocalSlot();
            CurrentStackDepth()++;
        }
    }

    Consume(TokenType::RParen, "Expected ')' after 'for' loop");

    if (m_panicMode)
    {
        EndScope();
        return;
    }

    // loopStart:
    auto loopStart = CurrentChunk().GetSize();

    EmitOp(Op::GetLocal, span);
    CurrentChunk().WriteU16(counterSlot, span);

    EmitOp(Op::GetLocal, span);
    CurrentChunk().WriteU16(endSlot, span);

    EmitOp(Op::Lt, span);
    usize exitJump = EmitJump(Op::JumpIfFalse, span);

    if (keysSlot && collSlot && var1Slot && var2Slot)
    {
        EmitOp(Op::GetLocal, span);
        CurrentChunk().WriteU16(*keysSlot, span);

        EmitOp(Op::GetLocal, span);
        CurrentChunk().WriteU16(*collSlot, span);

        EmitOp(Op::GetLocal, span);
        CurrentChunk().WriteU16(counterSlot, span);

        EmitOp(Op::IterGetPair, span);

        EmitOp(Op::SetLocal, span);
        CurrentChunk().WriteU16(*var2Slot, span);

        EmitOp(Op::Pop, span);

        EmitOp(Op::SetLocal, span);
        CurrentChunk().WriteU16(*var1Slot, span);

        EmitOp(Op::Pop, span);
    }
    else if (collSlot && var1Slot)
    {
        EmitOp(Op::GetLocal, span);
        CurrentChunk().WriteU16(*collSlot, span);

        EmitOp(Op::GetLocal, span);
        CurrentChunk().WriteU16(counterSlot, span);

        EmitOp(Op::GetIndex, span);
        EmitOp(Op::SetLocal, span);
        CurrentChunk().WriteU16(*var1Slot, span);
        EmitOp(Op::Pop, span);
    }

    usize bodyJump = EmitJump(Op::Jump, span);

    // incrementStart:
    auto incrementStart = CurrentChunk().GetSize();

    EmitOp(Op::GetLocal, span);
    CurrentChunk().WriteU16(counterSlot, span);

    CurrentChunk().WriteConstant(1.0, span);

    EmitOp(Op::Add, span);

    EmitOp(Op::SetLocal, span);
    CurrentChunk().WriteU16(counterSlot, span);

    EmitOp(Op::Pop, span);
    EmitLoop(loopStart, span);

    // bodyStart:
    PatchJump(bodyJump);
    CurrentLoops().push_back({
        .continueTarget = incrementStart,
        .scopeDepth = CurrentScopeDepth(),
    });
    Statement();
    EmitLoop(incrementStart, span);

    // exit:
    PatchJump(exitJump);
    PatchAllBreakJumps();
    CurrentLoops().pop_back();
    EndScope();
}

u16 Compiler::BindAnonLocal(bool isConst)
{
    PushAnonLocal(isConst);
    u16 slot = GetLocalSlot();
    CurrentStackDepth()++;
    return slot;
}

void Compiler::ForCondLoop()
{
    usize loopStart = CurrentChunk().GetSize();
    Expression();

    Consume(TokenType::RParen, "Expected ')' after condition");

    usize exitJump = EmitJump(Op::JumpIfFalse, Previous().span);
    CurrentLoops().push_back({
        .continueTarget = loopStart,
        .scopeDepth = CurrentScopeDepth(),
    });
    Statement();
    EmitLoop(loopStart, Previous().span);
    PatchJump(exitJump);
    PatchAllBreakJumps();
    CurrentLoops().pop_back();
}

void Compiler::StructDeclaration()
{

    Consume(TokenType::Identifier, "Expected struct name");
    if (m_panicMode)
        return;

    auto tok = Previous();
    ConsumeAll(TokenType::Newline);

    Consume(TokenType::LBrace, "Expected '{' after struct name");
    if (m_panicMode)
        return;

    Vec<Str> fieldNames;
    while (!Check(TokenType::RBrace) && !IsAtEnd())
    {
        ConsumeAll(TokenType::Newline);

        if (Check(TokenType::RBrace))
            break;

        // field name
        Consume(TokenType::Identifier, "Expected field name");
        if (m_panicMode)
            return;

        auto name = Str{ Previous().lexeme };
        if (std::find(fieldNames.begin(), fieldNames.end(), name) !=
            fieldNames.end())
        {
            ErrorAt(Previous(), "Duplicate field name in struct");
            return;
        }

        fieldNames.push_back(std::move(name));

        bool hasSep{ false };
        if (Match(TokenType::Comma))
            hasSep = true;
        else if (Match(TokenType::Newline))
        {
            hasSep = true;
            ConsumeAll(TokenType::Newline);
        }

        if (!hasSep && !Check(TokenType::RBrace))
        {
            Error("Expected ',' or newline between fields");
            return;
        }
    }

    Consume(TokenType::RBrace, "Expected '}' after struct body");
    if (m_panicMode)
        return;

    ConsumeEndOfStatement();
    if (m_panicMode)
        return;

    u16 idx = CurrentChunk().AddConstant(
        MakeObject<StructType>(Str{ tok.lexeme }, std::move(fieldNames))
    );
    EmitOp(Op::Struct, tok.span);
    CurrentChunk().WriteU16(idx, tok.span);

    if (CurrentScopeDepth() == 0)
    {
        if (m_globals.contains(Str{ tok.lexeme }))
        {
            ErrorAt(tok, "Duplicate declaration in global scope");
            return;
        }
        m_globals[Str{ tok.lexeme }] = true;
        EmitOp(Op::DefineGlobal, tok.span);
        CurrentChunk().WriteU16(IdentifierConstant(tok.lexeme), tok.span);
    }
    else
    {
        DeclareLocal(tok, true);
        CurrentStackDepth()++;
        if (!m_panicMode)
            LastLocal().initialized = true;
    }
}

void Compiler::ImportDeclaration()
{
    Consume(TokenType::String, "Expected module path");
    if (m_panicMode)
        return;

    auto tok = Previous();
    auto specifier = UnescapeString(tok.lexeme, true, true);
    auto bindingName = std::filesystem::path(specifier).stem().string();

    if (Check(TokenType::Identifier) && Current().lexeme == "as")
    {
        Advance(); // consume "as"
        Consume(TokenType::Identifier, "Expected module alias name");
        if (m_panicMode)
            return;
        bindingName = Previous().lexeme;
    }

    if (bindingName.empty())
    {
        Error("Invalid module path");
        return;
    }

    EmitOp(Op::Import, tok.span);
    CurrentChunk().WriteU16(IdentifierConstant(specifier), tok.span);

    // define a bindingName global like VarDeclaration or local at depth > 0
    if (CurrentScopeDepth() == 0)
    {
        if (m_globals.contains(Str{ bindingName }))
        {
            ErrorAt(tok, "Duplicate declaration in global scope");
            return;
        }
        m_globals[Str{ bindingName }] = true;
        EmitOp(Op::DefineGlobal, tok.span);
        CurrentChunk().WriteU16(IdentifierConstant(bindingName), tok.span);
    }
    else
    {
        DeclareLocal(
            Token{ TokenType::Identifier, tok.span, bindingName }, true
        );
        CurrentStackDepth()++;
        if (!m_panicMode)
            LastLocal().initialized = true;
    }
    ConsumeEndOfStatement();
}

void Compiler::Dot(bool canAssign)
{
    StackGuard sg(m_functionStack);

    Consume(TokenType::Identifier, "Expected field name after '.'");
    if (m_panicMode)
        return;

    auto nameTok = Previous();
    u16 nameIdx = IdentifierConstant(nameTok.lexeme);

    if (canAssign && Match(TokenType::Equal))
    {
        sg.Push();
        Expression();

        EmitOp(Op::SetProperty, nameTok.span);
        CurrentChunk().WriteU16(nameIdx, nameTok.span);
    }
    else if (auto it = kCompundAssignmentOps.find(Current().type);
             it != kCompundAssignmentOps.end() && canAssign)
    {
        Advance();

        EmitOp(Op::Dup, nameTok.span);
        EmitOp(Op::GetProperty, nameTok.span);
        CurrentChunk().WriteU16(nameIdx, nameTok.span);

        sg.Push(2);
        Expression();
        EmitOp(it->second, nameTok.span);

        EmitOp(Op::SetProperty, nameTok.span);
        CurrentChunk().WriteU16(nameIdx, nameTok.span);
    }
    else
    {
        EmitOp(Op::GetProperty, nameTok.span);
        CurrentChunk().WriteU16(nameIdx, nameTok.span);
    }
}

void Compiler::FnExpr([[maybe_unused]] bool canAssign)
{
    CompileFnBody("<anon>");
}

void Compiler::CatchExpr([[maybe_unused]] bool canAssign)
{
    auto span = Previous().span;
    usize catchJump = EmitJump(Op::PushCatch, span);
    ParsePrecedence(Precedence::Or);
    EmitOp(Op::PopCatch, span);
    PatchJump(catchJump);
}

void Compiler::Ternary([[maybe_unused]] bool canAssign)
{
    auto span = Previous().span;
    auto elseLabel = EmitJump(Op::JumpIfFalse, span);

    Expression();

    auto endLabel = EmitJump(Op::Jump, span);
    PatchJump(elseLabel);

    Consume(TokenType::Colon, "Expected ':' in ternary expression");
    if (m_panicMode)
        return;

    ParsePrecedence(Precedence::Ternary);
    PatchJump(endLabel);
}

void Compiler::StructLiteral([[maybe_unused]] bool canAssign)
{
    StackGuard sg(m_functionStack, 1);

    ConsumeAll(TokenType::Newline);

    std::unordered_set<Str> seenFields{};
    while (!Check(TokenType::RBrace) && !IsAtEnd())
    {
        Consume(TokenType::Identifier, "Expected field name");
        if (m_panicMode)
            return;

        auto fieldName = Str{ Previous().lexeme };
        if (seenFields.count(fieldName))
        {
            Error("Duplicate field name in struct literal");
            return;
        }
        seenFields.insert(fieldName);

        EmitConstant(MakeObject<String>(fieldName), Previous().span);
        sg.Push();

        Consume(TokenType::Colon, "Expected ':' after field name");
        if (m_panicMode)
            return;

        ConsumeAll(TokenType::Newline);

        Expression();
        sg.Push();

        if (seenFields.size() >= std::numeric_limits<u16>::max())
        {
            Error("Struct literal has too many entries");
            return;
        }

        bool hasSep{ false };
        if (Match(TokenType::Comma))
            hasSep = true;
        else if (Match(TokenType::Newline))
            hasSep = true;
        ConsumeAll(TokenType::Newline);

        if (!hasSep && !Check(TokenType::RBrace))
        {
            Error("Expected ',' or newline between struct entries");
            return;
        }
    }

    Consume(TokenType::RBrace, "Expected '}' after struct fields");
    if (m_panicMode)
        return;

    u16 fieldCount = static_cast<u16>(seenFields.size());
    EmitOp(Op::BuildStruct, Previous().span);
    CurrentChunk().WriteU16(fieldCount, Previous().span);
}
} // namespace koda
