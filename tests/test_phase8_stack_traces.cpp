#include "test_harness.hpp"
#include "koda/engine.hpp"

#include <filesystem>
#include <fstream>

TEST_CASE("phase8: multi-frame runtime error stack trace")
{
    constexpr StrView code =
        "fn divide(a, b) {\n"
        "    return a / b\n"
        "}\n"
        "\n"
        "fn compute(x) {\n"
        "    return divide(x, 0)\n"
        "}\n"
        "\n"
        "compute(10)\n";

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Division by zero"));
    CHECK_EQ(out.diagnostics.size(), static_cast<usize>(1));

    const auto& trace = out.diagnostics[0].stackTrace;
    CHECK_EQ(trace.size(), static_cast<usize>(3));

    SourceFile source("<test>", Str(code));
    CHECK_EQ(trace[0].functionName, Str("divide"));
    CHECK_EQ(source.GetLocation(trace[0].span).line, static_cast<usize>(2));

    CHECK_EQ(trace[1].functionName, Str("compute"));
    CHECK_EQ(source.GetLocation(trace[1].span).line, static_cast<usize>(6));

    CHECK_EQ(trace[2].functionName, Str("<script>"));
    CHECK_EQ(source.GetLocation(trace[2].span).line, static_cast<usize>(9));
}

TEST_CASE("phase8: top-level runtime error has single script frame")
{
    constexpr StrView code = "let x = 1 / 0\n";

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK_EQ(out.diagnostics.size(), static_cast<usize>(1));

    const auto& trace = out.diagnostics[0].stackTrace;
    CHECK_EQ(trace.size(), static_cast<usize>(1));

    SourceFile source("<test>", Str(code));
    CHECK_EQ(trace[0].functionName, Str("<script>"));
    CHECK_EQ(source.GetLocation(trace[0].span).line, static_cast<usize>(1));
}

TEST_CASE("phase8: stack trace crosses re-entrant native callback")
{
    constexpr StrView code =
        "fn reciprocal(x) {\n"
        "    return 10 / x\n"
        "}\n"
        "\n"
        "fn process(xs) {\n"
        "    return map(xs, reciprocal)\n"
        "}\n"
        "\n"
        "process([2, 0])\n";

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Division by zero"));
    CHECK_EQ(out.diagnostics.size(), static_cast<usize>(1));

    const auto& trace = out.diagnostics[0].stackTrace;
    CHECK_EQ(trace.size(), static_cast<usize>(3));

    SourceFile source("<test>", Str(code));
    CHECK_EQ(trace[0].functionName, Str("reciprocal"));
    CHECK_EQ(source.GetLocation(trace[0].span).line, static_cast<usize>(2));

    CHECK_EQ(trace[1].functionName, Str("process"));
    CHECK_EQ(source.GetLocation(trace[1].span).line, static_cast<usize>(6));

    CHECK_EQ(trace[2].functionName, Str("<script>"));
    CHECK_EQ(source.GetLocation(trace[2].span).line, static_cast<usize>(9));
}

TEST_CASE("phase8: stack trace works with closures")
{
    constexpr StrView code =
        "fn makeDivider(d) {\n"
        "    fn inner(n) {\n"
        "        return n / d\n"
        "    }\n"
        "    return inner\n"
        "}\n"
        "\n"
        "let divZero = makeDivider(0)\n"
        "divZero(5)\n";

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK_EQ(out.diagnostics.size(), static_cast<usize>(1));

    const auto& trace = out.diagnostics[0].stackTrace;
    CHECK_EQ(trace.size(), static_cast<usize>(2));

    SourceFile source("<test>", Str(code));
    CHECK_EQ(trace[0].functionName, Str("inner"));
    CHECK_EQ(source.GetLocation(trace[0].span).line, static_cast<usize>(3));

    CHECK_EQ(trace[1].functionName, Str("<script>"));
    CHECK_EQ(source.GetLocation(trace[1].span).line, static_cast<usize>(9));
}

TEST_CASE("phase8: stack overflow produces full trace without crashing")
{
    constexpr StrView code =
        "fn boom() {\n"
        "    boom()\n"
        "}\n"
        "boom()\n";

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Stack overflow"));
    CHECK_EQ(out.diagnostics.size(), static_cast<usize>(1));

    const auto& trace = out.diagnostics[0].stackTrace;
    CHECK_EQ(trace.size(), kMaxFrames);
    CHECK_EQ(trace.front().functionName, Str("boom"));
    CHECK_EQ(trace.back().functionName, Str("<script>"));
}

TEST_CASE("phase8: compile errors do not attach stack traces")
{
    auto out = test::RunSource("let x =\n");
    CHECK(out.compileError);
    CHECK(!out.diagnostics.empty());
    CHECK(out.diagnostics[0].stackTrace.empty());
}

TEST_CASE(
    "phase8: cross-module runtime error formats each frame in its own file"
)
{
    struct TempDir
    {
        std::filesystem::path root;

        TempDir()
            : root(
                  std::filesystem::temp_directory_path() /
                  "koda_stack_trace_cross_mod_test"
              )
        {
            std::filesystem::remove_all(root);
            std::filesystem::create_directories(root);
        }

        ~TempDir() { std::filesystem::remove_all(root); }

        std::filesystem::path WriteFile(StrView relPath, StrView content) const
        {
            auto full = root / relPath;
            std::filesystem::create_directories(full.parent_path());
            std::ofstream ofs(full);
            ofs << content;
            return full;
        }
    };

    TempDir dir{};
    dir.WriteFile(
        "helper.koda",
        "// pad 1\n"
        "// pad 2\n"
        "// pad 3\n"
        "// pad 4\n"
        "// pad 5\n"
        "// pad 6\n"
        "// pad 7\n"
        "// pad 8\n"
        "// pad 9\n"
        "// pad 10\n"
        "fn fail_with(v) {\n"
        "    return v.missing\n"
        "}\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./helper\" as helper\n"
        "import \"buffer\"\n"
        "helper.fail_with(buffer.alloc(4))\n"
    );

    Engine engine{};
    Str diagText{};
    engine.SetDiagnosticSink([&](StrView s) { diagText.append(s); });

    auto res = engine.RunFile(mainPath);
    CHECK(res == InterpretResult::RuntimeError);
    CHECK(diagText.find("helper.koda:12:") != Str::npos);
    CHECK(
        diagText.find(
            "Cannot access property 'missing' on value of type 'buffer'"
        ) != Str::npos
    );
    CHECK(diagText.find("at fail_with() (helper.koda:12:") != Str::npos);
    CHECK(diagText.find("at <script> (main.koda:3:") != Str::npos);
    CHECK(diagText.find("main.koda:4:") == Str::npos);
}

TEST_CASE("phase8: property get/set errors include field name and value type")
{
    auto getOut = test::RunSource("let n = 42\nlet v = n.foo\n");
    CHECK(getOut.result == InterpretResult::RuntimeError);
    CHECK(getOut.HasDiagnosticContaining(
        "Cannot access property 'foo' on value of type 'number'"
    ));

    auto setOut = test::RunSource("let xs = [1, 2]\nxs.bar = 3\n");
    CHECK(setOut.result == InterpretResult::RuntimeError);
    CHECK(setOut.HasDiagnosticContaining("'bar'"));
    CHECK(setOut.HasDiagnosticContaining("'list'"));
}
