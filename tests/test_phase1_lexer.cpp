#include "test_harness.hpp"

#include "lang/lexer.hpp"
#include "lang/source.hpp"
#include "lang/token.hpp"

namespace
{

Vec<Token> LexAll(StrView code, DiagnosticEngine& diag)
{
    SourceFile src("<lex>", Str(code));
    Lexer lexer(src, diag);
    return lexer.Tokenize();
}

} // namespace

TEST_CASE("Phase 1: SourceFile line and column mapping")
{
    SourceFile src("test.lang", "let a = 1\nlet b = 2\nfoo");
    auto loc1 = src.GetLocation({ 0, 3 });
    CHECK_EQ(loc1.line, usize{ 1 });
    CHECK_EQ(loc1.column, usize{ 1 });
    CHECK_EQ(loc1.text, StrView("let a = 1"));

    auto loc2 = src.GetLocation({ 14, 1 });
    CHECK_EQ(loc2.line, usize{ 2 });
    CHECK_EQ(loc2.column, usize{ 5 });
    CHECK_EQ(loc2.text, StrView("let b = 2"));

    auto loc3 = src.GetLocation({ 20, 3 });
    CHECK_EQ(loc3.line, usize{ 3 });
    CHECK_EQ(loc3.column, usize{ 1 });
    CHECK_EQ(loc3.text, StrView("foo"));
}

TEST_CASE("Phase 1: Lexer tokens, comments, and newlines")
{
    DiagnosticEngine diag{};
    auto tokens = LexAll(
        "// line comment\n"
        "let /* block comment */ x = 42.5\n"
        "const ok = true && !false\n",
        diag
    );
    CHECK(!diag.HasErrors());

    Vec<TokenType> types{};
    for (const auto& t : tokens)
    {
        if (t.type != TokenType::Newline)
            types.push_back(t.type);
    }

    CHECK_EQ(types.size(), usize{ 12 });
    CHECK(types[0] == TokenType::KwLet);
    CHECK(types[1] == TokenType::Identifier);
    CHECK(types[2] == TokenType::Equal);
    CHECK(types[3] == TokenType::Number);
    CHECK(types[4] == TokenType::KwConst);
    CHECK(types[5] == TokenType::Identifier);
    CHECK(types[6] == TokenType::Equal);
    CHECK(types[7] == TokenType::KwTrue);
    CHECK(types[8] == TokenType::AmpAmp);
    CHECK(types[9] == TokenType::Bang);
    CHECK(types[10] == TokenType::KwFalse);
    CHECK(types[11] == TokenType::Eof);
}

TEST_CASE("Phase 1: Lexer string interpolation and nested braces")
{
    DiagnosticEngine diag{};
    auto tokens = LexAll("\"a {1 + 2} b\"", diag);
    CHECK(!diag.HasErrors());

    Vec<TokenType> types{};
    for (const auto& t : tokens)
        types.push_back(t.type);

    CHECK_EQ(types.size(), usize{ 8 });
    CHECK(types[0] == TokenType::StringPart);
    CHECK(types[1] == TokenType::InterpStart);
    CHECK(types[2] == TokenType::Number);
    CHECK(types[3] == TokenType::Plus);
    CHECK(types[4] == TokenType::Number);
    CHECK(types[5] == TokenType::InterpEnd);
    CHECK(types[6] == TokenType::StringPart);
    CHECK(types[7] == TokenType::Eof);
}

TEST_CASE("Phase 1: Lexer operators and compound assignments")
{
    DiagnosticEngine diag{};
    auto tokens = LexAll(
        ".. => ?? += -= *= /= %= &= |= ^= <<= >>= == != <= >=", diag
    );
    CHECK(!diag.HasErrors());

    Vec<TokenType> expected = {
        TokenType::DotDot,
        TokenType::Arrow,
        TokenType::QuestionQuestion,
        TokenType::PlusEqual,
        TokenType::MinusEqual,
        TokenType::StarEqual,
        TokenType::SlashEqual,
        TokenType::PercentEqual,
        TokenType::BitAndEqual,
        TokenType::BitOrEqual,
        TokenType::BitXorEqual,
        TokenType::LShiftEqual,
        TokenType::RShiftEqual,
        TokenType::EqualEqual,
        TokenType::BangEqual,
        TokenType::LessEqual,
        TokenType::GreaterEqual,
        TokenType::Eof,
    };

    CHECK_EQ(tokens.size(), expected.size());
    for (usize i = 0; i < expected.size(); ++i)
    {
        CHECK(tokens[i].type == expected[i]);
    }
}

TEST_CASE("Phase 1: Lexer reports unterminated string and invalid char")
{
    {
        DiagnosticEngine diag{};
        LexAll("\"unterminated", diag);
        CHECK(diag.HasErrors());
    }
    {
        DiagnosticEngine diag{};
        LexAll("@", diag);
        CHECK(diag.HasErrors());
    }
}
