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

TEST_CASE("Phase 6: List subscripting, mutation, negative indices, and chaining")
{
    auto res = test::RunSource(
        "let xs = [10, 20, 30]\n"
        "print(xs[0], xs[2], xs[-1], xs[-3])\n"
        "let assigned = xs[1] = 99\n"
        "print(assigned, xs)\n"
        "let m = [[1, 2], [3, 4]]\n"
        "m[1][0] = 42\n"
        "print(m[1][0], m)\n"
        "fn add1(n) { return n + 1 }\n"
        "let fns = [add1]\n"
        "print(fns[0](41))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("10 30 30 10\n"
            "99 [10, 99, 30]\n"
            "42 [[1, 2], [42, 4]]\n"
            "42\n")
    );
}

TEST_CASE("Phase 6: String indexing and local slot alignment after subscript")
{
    auto res = test::RunSource(
        "fn testLocals() {\n"
        "    let s = \"hello\"\n"
        "    let a = s[0]\n"
        "    let b = s[-1]\n"
        "    let xs = [10, 20, 30]\n"
        "    let c = xs[match (1) { 1 => 2, _ => 0 }]\n"
        "    xs[0] = match (2) { 2 => 77, _ => 0 }\n"
        "    let after = 123\n"
        "    print(a, len(a), b, c, xs[0], after)\n"
        "}\n"
        "testLocals()\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("h 1 o 30 77 123\n"));
}

TEST_CASE("Phase 6: Subscript runtime and compile errors")
{
    // Out of bounds (positive & negative)
    CHECK(test::RunSource("let xs = [1, 2]\nxs[2]\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("let xs = [1, 2]\nxs[-3]\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("let xs = [1, 2]\nxs[2] = 5\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("\"hi\"[2]\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("\"hi\"[-3]\n").result ==
          InterpretResult::RuntimeError);

    // Non-integer / non-number indices
    CHECK(test::RunSource("let xs = [1, 2]\nxs[1.5]\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("let xs = [1, 2]\nxs[\"0\"]\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("let xs = [1, 2]\nxs[0.5] = 1\n").result ==
          InterpretResult::RuntimeError);

    // Non-indexable / immutable string assignment
    CHECK(test::RunSource("123[0]\n").result == InterpretResult::RuntimeError);
    CHECK(test::RunSource("let s = \"hi\"\ns[0] = \"x\"\n").result ==
          InterpretResult::RuntimeError);

    // Missing closing bracket
    {
        auto res = test::RunSource("let xs = [1]\nxs[0\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
}
