#include "test_harness.hpp"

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
