#include "test_harness.hpp"

#include <filesystem>

#include "koda/version.hpp"
#include "repl.hpp"

namespace
{

Str StripAnsi(StrView input)
{
    Str out{};
    out.reserve(input.size());
    for (usize i = 0; i < input.size(); ++i)
    {
        if (input[i] == '\x1b' && i + 1 < input.size() && input[i + 1] == '[')
        {
            i += 2;
            while (i < input.size() && !(input[i] >= '@' && input[i] <= '~'))
                ++i;
            continue;
        }
        out.push_back(input[i]);
    }
    return out;
}

} // namespace

TEST_CASE("phase15: repl history add, dedupe, max size, and navigation")
{
    repl::ReplHistory history{ 3 };

    CHECK(!history.Prev("draft").has_value());
    CHECK(!history.Next().has_value());

    history.Add("");
    history.Add("   \t  ");
    CHECK_EQ(history.Size(), usize{ 0 });

    history.Add("let a = 1");
    history.Add("let a = 1"); // consecutive duplicate ignored
    CHECK_EQ(history.Size(), usize{ 1 });

    history.Add("let b = 2");
    history.Add("let c = 3");
    history.Add("let d = 4"); // evicts oldest ("let a = 1")
    CHECK_EQ(history.Size(), usize{ 3 });
    CHECK_EQ(history.Entries()[0], Str("let b = 2"));
    CHECK_EQ(history.Entries()[2], Str("let d = 4"));

    // Navigate up while saving current draft
    auto p1 = history.Prev("cur");
    auto p2 = history.Prev("ignored");
    auto p3 = history.Prev("ignored");
    auto p4 = history.Prev("ignored"); // clamp at start
    CHECK(p1 && p2 && p3 && p4);
    CHECK_EQ(*p1, StrView("let d = 4"));
    CHECK_EQ(*p2, StrView("let c = 3"));
    CHECK_EQ(*p3, StrView("let b = 2"));
    CHECK_EQ(*p4, StrView("let b = 2"));

    // Navigate back down to draft
    auto n1 = history.Next();
    auto n2 = history.Next();
    auto n3 = history.Next();
    CHECK(n1 && n2 && n3);
    CHECK_EQ(*n1, StrView("let c = 3"));
    CHECK_EQ(*n2, StrView("let d = 4"));
    CHECK_EQ(*n3, StrView("cur"));
    CHECK(!history.Next().has_value());
}

TEST_CASE("phase15: repl history save and load round-trip")
{
    auto path =
        std::filesystem::temp_directory_path() / "koda_test_repl_history";
    std::filesystem::remove(path);

    repl::ReplHistory writer{ 10 };
    writer.Add("let x = 10");
    writer.Add("print(x)");
    writer.Add("line1\nline2"); // multi-line skipped on disk
    writer.SaveToFile(path);

    repl::ReplHistory reader{ 10 };
    reader.LoadFromFile(path);
    std::filesystem::remove(path);

    CHECK_EQ(reader.Size(), usize{ 2 });
    CHECK_EQ(reader.Entries()[0], Str("let x = 10"));
    CHECK_EQ(reader.Entries()[1], Str("print(x)"));
}

TEST_CASE("phase15: repl syntax highlighter preserves visible characters")
{
    const Vec<StrView> samples = {
        "let x = 42 // answer",
        "const msg = \"hello {name}!\"",
        "fn add(a, b) { return a + b }",
        "print(true, false, nil, 0xFF, 0b1010, 3.14e-2)",
        "let unclosed = \"still typing",
        "/* block comment",
        ":help",
        ":history extra",
    };

    for (StrView sample : samples)
    {
        CHECK_EQ(repl::HighlightKodaLine(sample, false), Str(sample));
        Str colored = repl::HighlightKodaLine(sample, true);
        CHECK_EQ(StripAnsi(colored), Str(sample));
        CHECK(colored.find("\x1b[") != Str::npos);
    }
}

TEST_CASE("phase15: repl multiline continuation detection")
{
    CHECK(!repl::NeedsContinuation(""));
    CHECK(!repl::NeedsContinuation("let x = 1 + 2"));
    CHECK(!repl::NeedsContinuation("fn f(a) { return a }"));
    CHECK(!repl::NeedsContinuation("let s = \"unclosed { in string\""));
    CHECK(!repl::NeedsContinuation("let x = 1 // { in comment"));

    CHECK(repl::NeedsContinuation("fn f(a) {"));
    CHECK(repl::NeedsContinuation("let arr = [1, 2,"));
    CHECK(repl::NeedsContinuation("print(1 +"));
    CHECK(!repl::NeedsContinuation("fn f(a) {\n    return a\n}"));
}

TEST_CASE("phase15: repl colorized output, diagnostics, and splash banner")
{
    CHECK_EQ(repl::ColorizeOutput("42\n", false), Str("42\n"));
    Str numOut = repl::ColorizeOutput("42\n", true);
    CHECK_EQ(StripAnsi(numOut), Str("42\n"));
    CHECK(numOut.find("\x1b[33m") != Str::npos);

    Str boolOut = repl::ColorizeOutput("true\nfalse\nnil\n", true);
    CHECK_EQ(StripAnsi(boolOut), Str("true\nfalse\nnil\n"));
    CHECK(boolOut.find("\x1b[36m") != Str::npos);
    CHECK(boolOut.find("\x1b[90m") != Str::npos);

    Str tagOut = repl::ColorizeOutput("<fn add>\n", true);
    CHECK_EQ(StripAnsi(tagOut), Str("<fn add>\n"));
    CHECK(tagOut.find("\x1b[35m") != Str::npos);

    Str diag = "<repl>:1:5: error: Boom\n"
               " 1 | let x = 1 / 0\n"
               "   |     ^\n"
               "Stack trace:\n"
               "  at <script> (<repl>:1:5)\n";
    CHECK_EQ(repl::ColorizeDiagnostic(diag, false), diag);
    Str coloredDiag = repl::ColorizeDiagnostic(diag, true);
    CHECK_EQ(StripAnsi(coloredDiag), diag);
    CHECK(coloredDiag.find("\x1b[1;31m") != Str::npos);
    CHECK(coloredDiag.find("\x1b[34m") != Str::npos);

    Str plainSplash = repl::RenderSplashBanner(false);
    Str colorSplash = repl::RenderSplashBanner(true);
    CHECK(plainSplash.find(fmt::format("Koda v{}", kVersion)) != Str::npos);
    CHECK(plainSplash.find(":help") != Str::npos);
    CHECK_EQ(StripAnsi(colorSplash), plainSplash);
    CHECK(colorSplash.find("\x1b[38;5;") != Str::npos);
}
