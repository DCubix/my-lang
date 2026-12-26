#pragma once

#include "diagnostic.hpp"
#include "token.hpp"

namespace koda
{
class Lexer
{
    friend struct DispCtx;

public:
    Lexer(const SourceFile& source, DiagnosticEngine& diagnostics);

    Vec<Token> Tokenize();

protected:
    struct InterpState
    {
        char quote{ '"' };
        i32 braceDepth{ 0 };
    };

    StrView m_source;
    DiagnosticEngine& m_diagnostics;
    u32 m_start{ 0 }, m_current{ 0 };

    Vec<InterpState> m_interpStack;
    Vec<char> m_delimStack;

    bool IsEof() const noexcept;
    char Peek() const noexcept;
    char PeekNext() const noexcept;
    char Advance() noexcept;
    bool Match(char expected) noexcept;
    void SkipWhitespaceAndComments() noexcept;
    Token MakeToken(TokenType type) const noexcept;

    Token ScanNumber();
    Token ScanIdentifier();
    void ScanString(char quote, Vec<Token>& tokens, bool isResuming = false);

    SourceSpan GetCurrentSpan() const noexcept
    {
        return { m_start, m_current - m_start };
    }

    friend struct DispCtx;
};
} // namespace koda
