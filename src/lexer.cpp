#include "koda/lexer.hpp"
#include "koda/utils.hpp"

#include <functional>
#include <unordered_map>
#include <cctype>

namespace koda
{
Lexer::Lexer(const SourceFile& source, DiagnosticEngine& diagnostics)
    : m_source(source.GetSource()), m_diagnostics(diagnostics)
{
}

bool Lexer::IsEof() const noexcept { return m_current >= m_source.size(); }

char Lexer::Peek() const noexcept
{
    if (IsEof())
    {
        return '\0';
    }
    return m_source[m_current];
}

char Lexer::PeekNext() const noexcept
{
    if (m_current + 1 >= m_source.size())
    {
        return '\0';
    }
    return m_source[m_current + 1];
}

char Lexer::Advance() noexcept
{
    if (IsEof())
    {
        return '\0';
    }
    return m_source[m_current++];
}

bool Lexer::Match(char expected) noexcept
{
    if (IsEof())
    {
        return false;
    }
    if (m_source[m_current] != expected)
    {
        return false;
    }
    m_current++;
    return true;
}

void Lexer::SkipWhitespaceAndComments() noexcept
{
    while (!IsEof())
    {
        char c = Peek();
        switch (c)
        {
            case ' ':  // Space
            case '\t': // Tab
            case '\r': // Carriage Return
                Advance();
                break;
            case '/':
            {
                auto commentStart = m_current;
                if (PeekNext() == '/')
                {
                    while (!IsEof() && Peek() != '\n')
                    {
                        Advance();
                    }
                }
                else if (PeekNext() == '*')
                {
                    Advance(); // '/'
                    Advance(); // '*'
                    while (!IsEof() && !(Peek() == '*' && PeekNext() == '/'))
                    {
                        Advance();
                    }
                    if (IsEof())
                    {
                        m_diagnostics.Error(
                            { commentStart, 2 }, "Unterminated block comment"
                        );
                        return;
                    }
                    Advance(); // '*'
                    Advance(); // '/'
                }
                else
                {
                    return;
                }
                break;
            }
            default:
                return;
        }
    }
}

Token Lexer::MakeToken(TokenType type) const noexcept
{
    return Token{
        .type = type,
        .span = { .offset = m_start, .length = m_current - m_start },
        .lexeme = m_source.substr(m_start, m_current - m_start),
    };
}

struct DispCtx
{
    Lexer& lexer;
    Vec<Token>& tokens;

    void PutToken(TokenType type) { tokens.push_back(lexer.MakeToken(type)); }
    void PutToken(const Token& token) { tokens.push_back(token); }
    bool Match(char expected) { return lexer.Match(expected); }
    char Peek() const { return lexer.Peek(); }
    Vec<Lexer::InterpState>& GetInterpStack() { return lexer.m_interpStack; }
    void Relocate() { lexer.m_start = lexer.m_current; }

    Token ScanNumber() { return lexer.ScanNumber(); }
    void ScanString(char quote, bool isResuming)
    {
        lexer.ScanString(quote, tokens, isResuming);
    }

    void PushDelim(char delim) { lexer.m_delimStack.push_back(delim); }
    void PopDelim(char expected)
    {
        if (!lexer.m_delimStack.empty() &&
            lexer.m_delimStack.back() == expected)
            lexer.m_delimStack.pop_back();
    }
    bool ShouldSuppressNewline() const
    {
        return !lexer.m_delimStack.empty() &&
               (lexer.m_delimStack.back() == '(' ||
                lexer.m_delimStack.back() == '[');
    }
};

using CaseHandler = std::function<void(DispCtx context)>;
using DispatchTable = std::unordered_map<char, CaseHandler>;

#pragma region Helper Methods
static bool HmIsIdentStart(char c)
{
    return c == '_' || utils::IsAlphabetic(c);
}
static bool HmIsIdentContinue(char c)
{
    return HmIsIdentStart(c) || utils::IsDecimal(c);
}
static bool HmIsStringStart(char c) { return c == '"' || c == '\''; }
#pragma endregion

#pragma region Dispatch Methods
static void DmNewLine(DispCtx context)
{
    if (context.ShouldSuppressNewline())
        return;

    auto& tokens = context.tokens;
    if (!tokens.empty() && tokens.back().type != TokenType::Newline)
    {
        context.PutToken(TokenType::Newline);
    }
}

static CaseHandler DmSinglePunctuationBuilder(TokenType type)
{
    return [=](DispCtx ctx) { ctx.PutToken(type); };
}

static CaseHandler DmOpenDelim(char delim, TokenType type)
{
    return [=](DispCtx ctx)
    {
        ctx.PushDelim(delim);
        ctx.PutToken(type);
    };
}

static CaseHandler DmCloseDelim(char expectedOpen, TokenType type)
{
    return [=](DispCtx ctx)
    {
        ctx.PopDelim(expectedOpen);
        ctx.PutToken(type);
    };
}

static CaseHandler DmWithEqualBuilder(TokenType base, TokenType withEqual)
{
    return [=](DispCtx ctx)
    { ctx.PutToken(ctx.Match('=') ? withEqual : base); };
}

static CaseHandler DmRepeatBuilder(char ch, TokenType base, TokenType doubled)
{
    return [=](DispCtx ctx) { ctx.PutToken(ctx.Match(ch) ? doubled : base); };
}

static CaseHandler DmRepeatOrEqualBuilder(
    char ch, TokenType base, TokenType doubled, TokenType withEqual
)
{
    return [=](DispCtx ctx)
    {
        if (ctx.Match(ch))
        {
            ctx.PutToken(doubled);
        }
        else if (ctx.Match('='))
        {
            ctx.PutToken(withEqual);
        }
        else
        {
            ctx.PutToken(base);
        }
    };
}

static CaseHandler DmShiftOrCompareBuilder(
    char ch, TokenType base, TokenType equal, TokenType shift,
    TokenType shiftEqual
)
{
    return [=](DispCtx ctx)
    {
        if (ctx.Match(ch))
        {
            ctx.PutToken(ctx.Match('=') ? shiftEqual : shift);
        }
        else if (ctx.Match('='))
        {
            ctx.PutToken(equal);
        }
        else
        {
            ctx.PutToken(base);
        }
    };
}

static void DmEqual(DispCtx ctx)
{
    if (ctx.Match('='))
    {
        ctx.PutToken(TokenType::EqualEqual);
    }
    else if (ctx.Match('>'))
    {
        ctx.PutToken(TokenType::Arrow);
    }
    else
    {
        ctx.PutToken(TokenType::Equal);
    }
}

static void DmDot(DispCtx ctx)
{
    if (utils::IsDecimal(ctx.Peek()))
    {
        ctx.PutToken(ctx.ScanNumber());
    }
    else if (ctx.Match('.'))
    {
        ctx.PutToken(TokenType::DotDot);
    }
    else
    {
        ctx.PutToken(TokenType::Dot);
    }
}

static void DmOpenBrace(DispCtx ctx)
{
    auto& is = ctx.GetInterpStack();
    if (!is.empty())
    {
        is.back().braceDepth++;
    }
    ctx.PutToken(TokenType::LBrace);
    ctx.PushDelim('{');
}

static void DmCloseBrace(DispCtx ctx)
{
    auto& is = ctx.GetInterpStack();
    if (!is.empty())
    {
        if (is.back().braceDepth == 0)
        {
            auto quote = is.back().quote;
            is.pop_back();
            ctx.PutToken(TokenType::InterpEnd);
            ctx.Relocate();
            ctx.ScanString(quote, true);
        }
        else
        {
            is.back().braceDepth--;
            ctx.PutToken(TokenType::RBrace);
            ctx.PopDelim('{');
        }
    }
    else
    {
        ctx.PutToken(TokenType::RBrace);
        ctx.PopDelim('{');
    }
}
#pragma endregion

static const DispatchTable kLexerDispatch = {
    { '\n', DmNewLine },
    { '+', DmWithEqualBuilder(TokenType::Plus, TokenType::PlusEqual) },
    { '-', DmWithEqualBuilder(TokenType::Minus, TokenType::MinusEqual) },
    { '*', DmWithEqualBuilder(TokenType::Star, TokenType::StarEqual) },
    { '/', DmWithEqualBuilder(TokenType::Slash, TokenType::SlashEqual) },
    { '%', DmWithEqualBuilder(TokenType::Percent, TokenType::PercentEqual) },
    { '&', DmRepeatOrEqualBuilder(
               '&', TokenType::BitAnd, TokenType::AmpAmp, TokenType::BitAndEqual
           ) },
    { '|', DmRepeatOrEqualBuilder(
               '|', TokenType::BitOr, TokenType::PipePipe, TokenType::BitOrEqual
           ) },
    { '^', DmWithEqualBuilder(TokenType::BitXor, TokenType::BitXorEqual) },
    { '~', DmSinglePunctuationBuilder(TokenType::BitNot) },
    { '(', DmOpenDelim('(', TokenType::LParen) },
    { ')', DmCloseDelim('(', TokenType::RParen) },
    { '{', DmOpenBrace },
    { '}', DmCloseBrace },
    { '[', DmOpenDelim('[', TokenType::LBracket) },
    { ']', DmCloseDelim('[', TokenType::RBracket) },
    { ',', DmSinglePunctuationBuilder(TokenType::Comma) },
    { '.', DmDot },
    { ';', DmSinglePunctuationBuilder(TokenType::Semicolon) },
    { ':', DmSinglePunctuationBuilder(TokenType::Colon) },
    { '?',
      DmRepeatBuilder('?', TokenType::Question, TokenType::QuestionQuestion) },
    { '=', DmEqual },
    { '!', DmWithEqualBuilder(TokenType::Bang, TokenType::BangEqual) },
    { '<', DmShiftOrCompareBuilder(
               '<', TokenType::Less, TokenType::LessEqual, TokenType::LShift,
               TokenType::LShiftEqual
           ) },
    { '>', DmShiftOrCompareBuilder(
               '>', TokenType::Greater, TokenType::GreaterEqual,
               TokenType::RShift, TokenType::RShiftEqual
           ) },
};

static const std::unordered_map<StrView, TokenType> kKeywords = {
    { "let", TokenType::KwLet },
    { "const", TokenType::KwConst },
    { "fn", TokenType::KwFn },
    { "struct", TokenType::KwStruct },
    { "self", TokenType::KwSelf },
    { "if", TokenType::KwIf },
    { "else", TokenType::KwElse },
    { "in", TokenType::KwIn },
    { "for", TokenType::KwFor },
    { "break", TokenType::KwBreak },
    { "continue", TokenType::KwContinue },
    { "return", TokenType::KwReturn },
    { "match", TokenType::KwMatch },
    { "true", TokenType::KwTrue },
    { "false", TokenType::KwFalse },
    { "nil", TokenType::KwNil },
    { "import", TokenType::KwImport },
    { "catch", TokenType::KwCatch },
    { "_", TokenType::Underscore },
};

Vec<Token> Lexer::Tokenize()
{
    Vec<Token> tokens;

    // Shebang handling
    if (Peek() == '#' && PeekNext() == '!')
    {
        while (!IsEof() && Peek() != '\n')
        {
            Advance();
        }
        if (Peek() == '\n')
            Advance();
    }

    while (!IsEof())
    {
        SkipWhitespaceAndComments();
        if (IsEof())
            break;

        m_start = m_current;
        char c = Advance();

        auto handler = kLexerDispatch.find(c);
        if (handler == kLexerDispatch.end())
        {
            // TODO: more complex cases
            if (utils::IsDecimal(c))
            {
                tokens.push_back(ScanNumber());
            }
            else if (HmIsIdentStart(c))
            {
                tokens.push_back(ScanIdentifier());
            }
            else if (HmIsStringStart(c))
            {
                ScanString(c, tokens, false);
            }
            else
            {
                m_diagnostics.Error(
                    GetCurrentSpan(), "Unexpected character: '{}'", c
                );
            }
        }
        else
            handler->second({ *this, tokens });
    }

    m_start = m_current;
    tokens.push_back(MakeToken(TokenType::Eof));
    return tokens;
}

Token Lexer::ScanNumber()
{
    bool hasBasePrefix = false;
    if (m_source[m_start] == '0')
    {
        char type = std::tolower(Peek());
        if (type == 'b')
        {
            hasBasePrefix = true;
            Advance();
            if (!utils::IsBinary(Peek()))
            {
                m_diagnostics.Error(
                    GetCurrentSpan(), "Invalid binary number literal"
                );
                return MakeToken(TokenType::Number);
            }
            while (utils::IsBinary(Peek()))
            {
                Advance();
            }
        }
        else if (type == 'x')
        {
            hasBasePrefix = true;
            Advance();
            if (!utils::IsHexadecimal(Peek()))
            {
                m_diagnostics.Error(
                    GetCurrentSpan(), "Invalid hexadecimal number literal"
                );
                return MakeToken(TokenType::Number);
            }
            while (utils::IsHexadecimal(Peek()))
            {
                Advance();
            }
        }
        else if (type == 'o')
        {
            hasBasePrefix = true;
            Advance();
            if (!utils::IsOctal(Peek()))
            {
                m_diagnostics.Error(
                    GetCurrentSpan(), "Invalid octal number literal"
                );
                return MakeToken(TokenType::Number);
            }
            while (utils::IsOctal(Peek()))
            {
                Advance();
            }
        }
    }

    if (hasBasePrefix)
    {
        return MakeToken(TokenType::Number);
    }

    // Decimal case
    while (utils::IsDecimal(Peek()))
    {
        Advance();
    }

    if (Peek() == '.' && utils::IsDecimal(PeekNext()))
    {
        Advance();
        while (utils::IsDecimal(Peek()))
        {
            Advance();
        }
    }

    // Scientific notation
    if (std::tolower(Peek()) == 'e')
    {
        Advance();
        if (Peek() == '+' || Peek() == '-')
        {
            Advance();
        }
        if (!utils::IsDecimal(Peek()))
        {
            m_diagnostics.Error(
                GetCurrentSpan(), "Invalid scientific number literal"
            );
            return MakeToken(TokenType::Number);
        }
        while (utils::IsDecimal(Peek()))
        {
            Advance();
        }
    }

    return MakeToken(TokenType::Number);
}

Token Lexer::ScanIdentifier()
{
    while (HmIsIdentContinue(Peek()))
    {
        Advance();
    }

    auto lexeme = m_source.substr(m_start, m_current - m_start);
    auto it = kKeywords.find(lexeme);
    if (it != kKeywords.end())
    {
        return MakeToken(it->second);
    }
    return MakeToken(TokenType::Identifier);
}

void Lexer::ScanString(char quote, Vec<Token>& tokens, bool isResuming)
{
    auto scanHexEscape = [&](u32 escStart, usize digits, StrView name)
    {
        for (usize i = 0; i < digits; ++i)
        {
            if (!utils::IsHexadecimal(Peek()))
            {
                m_diagnostics.Error(
                    { escStart, m_current - escStart },
                    "Invalid {} escape sequence", name
                );
                return;
            }
            Advance();
        }
    };

    while (!IsEof() && Peek() != quote)
    {
        // Escapes
        if (Peek() == '\\')
        {
            u32 escStart = m_current;
            Advance(); // consume '\'
            if (IsEof())
            {
                m_diagnostics.Error(
                    GetCurrentSpan(), "Unterminated string literal"
                );
                break;
            }

            char esc = Advance();
            if (kEscapeSequences.contains(esc))
            {
                continue;
            }

            switch (esc)
            {
                case 'x':
                    scanHexEscape(escStart, 2, "hex");
                    break;
                case 'u':
                    scanHexEscape(escStart, 4, "unicode");
                    break;
                case 'U':
                    scanHexEscape(escStart, 8, "unicode");
                    break;
                default:
                    m_diagnostics.Error(
                        { escStart, 2 }, "Unknown escape sequence '\\{}'", esc
                    );
                    break;
            }
            continue;
        }

        // Interpolation
        if (Peek() == '{')
        {
            if (m_current > m_start)
            {
                tokens.push_back(MakeToken(TokenType::StringPart));
            }
            m_start = m_current;
            Advance();
            tokens.push_back(MakeToken(TokenType::InterpStart));
            m_interpStack.push_back({ quote, 0 });
            return;
        }
        Advance();
    }

    if (IsEof())
    {
        m_diagnostics.Error(GetCurrentSpan(), "Unterminated string literal");
        return;
    }

    if (Advance() != quote)
    {
        m_diagnostics.Error(GetCurrentSpan(), "Unterminated string literal");
    }
    tokens.push_back(
        MakeToken(isResuming ? TokenType::StringPart : TokenType::String)
    );
}
} // namespace koda
