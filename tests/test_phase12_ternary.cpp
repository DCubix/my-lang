#include "test_harness.hpp"

TEST_CASE("phase12: ternary operator basics, chaining, and short-circuit")
{
    auto out = test::RunSource(
        "print(true ? \"yes\" : \"no\")\n"
        "print(false ? \"yes\" : \"no\")\n"
        "const r = catch int(\"bad\")\n"
        "print(r.ok ? r.value : -1)\n"
        "let side = 0\n"
        "const a = true ? 10 : (side = 1)\n"
        "const b = false ? (side = 2) : 20\n"
        "print(a, b, side)\n"
        "fn classify(n) => n < 0 ? \"neg\" : n == 0 ? \"zero\" : \"pos\"\n"
        "print(classify(-5), classify(0), classify(7))\n"
        "const nested = true ? (false ? 1 : 2) : 3\n"
        "print(nested)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "yes\n"
            "no\n"
            "-1\n"
            "10 20 0\n"
            "neg zero pos\n"
            "2\n"
        )
    );
}

TEST_CASE("phase12: ternary stack-depth balance with subsequent locals")
{
    auto out = test::RunSource(
        "fn compute(flag) {\n"
        "    let a = flag ? 10 : 20\n"
        "    let b = 99\n"
        "    let c = !flag ? a + 1 : b + 1\n"
        "    let d = 5\n"
        "    return a + b + c + d\n"
        "}\n"
        "print(compute(true))\n"
        "print(compute(false))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("214\n145\n"));
}

TEST_CASE("phase12: ternary compile error on missing colon")
{
    auto err = test::RunSource("let x = true ? 1\n");
    CHECK(err.result == InterpretResult::CompileError);
}
