#include "test_harness.hpp"

TEST_CASE("Phase 3: String concatenation, escapes, and single/double quotes")
{
    auto res = test::RunSource(
        "let a = \"hello\"\n"
        "let b = 'world'\n"
        "print(a + \", \" + b + \"!\")\n"
        "print(\"line1\\nline2\")\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("hello, world!\nline1\nline2\n"));
}

TEST_CASE("Phase 3: Braces-only {expr} string interpolation")
{
    auto res = test::RunSource(
        "const name = \"Koda\"\n"
        "let n = 3\n"
        "print(\"Hello, {name}! {n} + {n * 2} = {n + n * 2}\")\n"
        "print('single {name} {nil} {true}')\n"
        "print(\"{1 + 2}\")\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("Hello, Koda! 3 + 6 = 9\n"
            "single Koda nil true\n"
            "3\n")
    );
}

TEST_CASE("Phase 3: Global let/const and semicolon/newline termination")
{
    auto res = test::RunSource(
        "let x = 10; const y = 20\n"
        "x = x + y;\n"
        "let z\n"
        "print(x, y, z)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("30 20 nil\n"));
}

TEST_CASE("Phase 3: Const reassignment is a compile error")
{
    auto res = test::RunSource(
        "const pi = 3.14\n"
        "pi = 3\n"
    );
    CHECK(res.compileError);
    CHECK(res.result == InterpretResult::CompileError);
}

TEST_CASE("Phase 3: Reading undefined global is a runtime error")
{
    auto res = test::RunSource("print(doesNotExist)\n");
    CHECK(res.result == InterpretResult::RuntimeError);
}
