#include "test_harness.hpp"

TEST_CASE("Phase 6: List literals, formatting, nesting, and trailing commas")
{
    auto res = test::RunSource(
        "let empty = []\n"
        "let nums = [1, 2, 3]\n"
        "let trailing = [10, 20,]\n"
        "let nested = [\n"
        "    [1, 2],\n"
        "    [\"a\", true, nil],\n"
        "]\n"
        "print(empty)\n"
        "print(nums)\n"
        "print(trailing)\n"
        "print(nested)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("[]\n"
            "[1, 2, 3]\n"
            "[10, 20]\n"
            "[[1, 2], [a, true, nil]]\n")
    );
}

TEST_CASE("Phase 6: List type(), len(), truthiness, and reference equality")
{
    auto res = test::RunSource(
        "let a = [1, 2]\n"
        "let b = [1, 2]\n"
        "let c = a\n"
        "print(type(a), len([]), len(a))\n"
        "print(![], !![0], !![nil], !!a)\n"
        "print(a == c, a == b, a != b)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("list 0 2\n"
            "true true true true\n"
            "true false true\n")
    );
}

TEST_CASE("Phase 6: List elements with match expressions and function calls")
{
    auto res = test::RunSource(
        "fn double(x) { return x * 2 }\n"
        "let k = 2\n"
        "let xs = [\n"
        "    double(5),\n"
        "    match (k) {\n"
        "        1 => 100,\n"
        "        2 => {\n"
        "            let tmp = 20\n"
        "            tmp + 5\n"
        "        },\n"
        "        _ => 0,\n"
        "    },\n"
        "    double(15),\n"
        "]\n"
        "print(xs, len(xs))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("[10, 25, 30] 3\n"));
}

TEST_CASE("Phase 6: List literal compile errors")
{
    {
        auto res = test::RunSource("let a = [1, 2\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource("let a = [1 2]\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
}
