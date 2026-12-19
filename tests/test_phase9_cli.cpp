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

TEST_CASE("Phase 9: Shebang at start of file is skipped cleanly")
{
    auto out = test::RunSource(
        "#!/usr/bin/env koda\n"
        "let x = 21\n"
        "print(x * 2)\n"
    );
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("42\n"));
}

TEST_CASE("Phase 9: Shebang-only file without trailing newline")
{
    DiagnosticEngine diag{};
    auto tokens = LexAll("#!/usr/bin/env koda", diag);
    CHECK(!diag.HasErrors());
    CHECK_EQ(tokens.size(), usize{ 1 });
    CHECK(tokens[0].type == TokenType::Eof);

    auto out = test::RunSource("#!/usr/bin/env koda");
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str(""));
}

TEST_CASE("Phase 9: Shebang preserves line numbers for diagnostics")
{
    Str code = "#!/usr/bin/env koda\nlet x = 1 / 0\n";
    SourceFile src("shebang.koda", code);
    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(!out.diagnostics.empty());

    auto loc = src.GetLocation(out.diagnostics[0].span);
    CHECK_EQ(loc.line, usize{ 2 });
}

TEST_CASE("Phase 9: Shebang is rejected when not at byte 0")
{
    {
        auto out = test::RunSource(" #!/usr/bin/env koda\nprint(1)\n");
        CHECK(out.lexError);
        CHECK(out.HasDiagnosticContaining("Unexpected character"));
    }
    {
        auto out = test::RunSource("\n#!/usr/bin/env koda\nprint(1)\n");
        CHECK(out.lexError);
        CHECK(out.HasDiagnosticContaining("Unexpected character"));
    }
    {
        auto out = test::RunSource("# not a shebang\nprint(1)\n");
        CHECK(out.lexError);
        CHECK(out.HasDiagnosticContaining("Unexpected character"));
    }
}
