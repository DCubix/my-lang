#include "test_harness.hpp"

#include "koda/lexer.hpp"
#include "koda/source.hpp"
#include "koda/token.hpp"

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
    SourceFile src("test.koda", "let a = 1\nlet b = 2\nfoo");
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

TEST_CASE("Phase 1: Lexer suppresses newlines inside () and [] but not {}")
{
    {
        DiagnosticEngine diag{};
        auto tokens = LexAll(
            "foo(\n"
            "    1,\n"
            "    fn() {\n"
            "        a\n"
            "        b\n"
            "    }\n"
            ")\n",
            diag
        );
        CHECK(!diag.HasErrors());

        Vec<TokenType> expected = {
            TokenType::Identifier, // foo
            TokenType::LParen,
            TokenType::Number,     // 1
            TokenType::Comma,
            TokenType::KwFn,
            TokenType::LParen,
            TokenType::RParen,
            TokenType::LBrace,
            TokenType::Newline,
            TokenType::Identifier, // a
            TokenType::Newline,
            TokenType::Identifier, // b
            TokenType::Newline,
            TokenType::RBrace,
            TokenType::RParen,
            TokenType::Newline,
            TokenType::Eof,
        };

        CHECK_EQ(tokens.size(), expected.size());
        for (usize i = 0; i < expected.size(); ++i)
        {
            CHECK(tokens[i].type == expected[i]);
        }
    }

    {
        DiagnosticEngine diag{};
        auto tokens = LexAll("xs[\n    0\n]\n", diag);
        CHECK(!diag.HasErrors());

        Vec<TokenType> expected = {
            TokenType::Identifier, // xs
            TokenType::LBracket,
            TokenType::Number,     // 0
            TokenType::RBracket,
            TokenType::Newline,
            TokenType::Eof,
        };

        CHECK_EQ(tokens.size(), expected.size());
        for (usize i = 0; i < expected.size(); ++i)
        {
            CHECK(tokens[i].type == expected[i]);
        }
    }

    {
        DiagnosticEngine diag{};
        auto tokens = LexAll(
            "foo(\n"
            "    \"v={1 + 2}\",\n"
            "    3\n"
            ")\n",
            diag
        );
        CHECK(!diag.HasErrors());

        Vec<TokenType> expected = {
            TokenType::Identifier,  // foo
            TokenType::LParen,
            TokenType::StringPart,  // "v=
            TokenType::InterpStart, // {
            TokenType::Number,      // 1
            TokenType::Plus,        // +
            TokenType::Number,      // 2
            TokenType::InterpEnd,   // }
            TokenType::StringPart,  // "
            TokenType::Comma,
            TokenType::Number,      // 3
            TokenType::RParen,
            TokenType::Newline,
            TokenType::Eof,
        };

        CHECK_EQ(tokens.size(), expected.size());
        for (usize i = 0; i < expected.size(); ++i)
        {
            CHECK(tokens[i].type == expected[i]);
        }
    }
}

TEST_CASE(
    "Phase 1: Multiline calls, params, grouping, subscripts, and error cases"
)
{
    {
        auto res = test::RunSource(
            "fn sum3(\n"
            "    a,\n"
            "    b,\n"
            "    c = 10,\n"
            ") {\n"
            "    return a + b + c\n"
            "}\n"
            "const r = sum3(\n"
            "    1 + 2,\n"
            "    3 * 4,\n"
            ")\n"
            "fn run(cb) { return cb() }\n"
            "const total = run(\n"
            "    fn() {\n"
            "        let x = r\n"
            "        x += 5\n"
            "        return x\n"
            "    }\n"
            ")\n"
            "const grouped = (\n"
            "    2 +\n"
            "    3 * 4\n"
            ")\n"
            "const picked = [10, 20, 30][\n"
            "    1\n"
            "]\n"
            "print(r, total, grouped, picked)\n"
        );
        CHECK(res.result == InterpretResult::Ok);
        CHECK_EQ(res.output, Str("25 30 14 20\n"));
    }

    {
        auto res = test::RunSource("fn f(a) { return a }\nf(1]\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }

    {
        auto res = test::RunSource(
            "fn f(a, b) { return a + b }\n"
            "f(\n"
            "    1,\n"
            "    2\n"
        );
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
}
