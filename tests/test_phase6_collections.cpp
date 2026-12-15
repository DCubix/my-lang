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

TEST_CASE("Phase 6: Map literals, formatting, truthiness, len(), and duplicate keys")
{
    auto res = test::RunSource(
        "let empty = {}\n"
        "let single = { \"k\": 42 }\n"
        "let trailing = {\n"
        "    \"a\": 1,\n"
        "}\n"
        "let dup = { \"x\": 1, \"x\": 2 }\n"
        "let zero = { 0: \"pos\", -0: \"neg\" }\n"
        "let same = single\n"
        "let other = { \"k\": 42 }\n"
        "print(empty, type(empty), len(empty), !empty)\n"
        "print(single, len(single), !!single)\n"
        "print(trailing, len(trailing))\n"
        "print(dup, len(dup))\n"
        "print(zero, len(zero))\n"
        "print(single == same, single == other)\n"
        "{ let blockVar = 99\n print(blockVar) }\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("{} map 0 true\n"
            "{k: 42} 1 true\n"
            "{a: 1} 1\n"
            "{x: 2} 1\n"
            "{0: neg} 1\n"
            "true false\n"
            "99\n")
    );
}

TEST_CASE("Phase 6: Map literal with match expressions and compile errors")
{
    {
        auto res = test::RunSource(
            "fn testMapLocals() {\n"
            "    let m = {\n"
            "        \"v\": match (1) { 1 => 10, _ => 0 },\n"
            "    }\n"
            "    let after = 7\n"
            "    print(m, after)\n"
            "}\n"
            "testMapLocals()\n"
        );
        CHECK(res.result == InterpretResult::Ok);
        CHECK_EQ(res.output, Str("{v: 10} 7\n"));
    }
    {
        auto res = test::RunSource("let m = { \"a\" 1 }\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource("let m = { \"a\": 1\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
}

TEST_CASE("Phase 6: Map indexing, mutation, missing keys, and diverse key types")
{
    auto res = test::RunSource(
        "let cfg = { \"host\": \"localhost\" }\n"
        "print(cfg[\"host\"], cfg[\"missing\"], cfg[\"port\"] ?? 8080)\n"
        "let v = cfg[\"port\"] = 3000\n"
        "cfg[\"host\"] = \"127.0.0.1\"\n"
        "print(v, cfg[\"host\"], cfg[\"port\"], len(cfg))\n"
        "let mixed = { 1: [10, 20], true: \"yes\", nil: \"nothing\" }\n"
        "mixed[1][0] = 99\n"
        "let k = [1]\n"
        "mixed[k] = \"by-ref\"\n"
        "print(mixed[1], mixed[true], mixed[nil], mixed[k], mixed[[1]])\n"
        "let zeros = {}\n"
        "zeros[0] = \"zero\"\n"
        "print(zeros[-0])\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("localhost nil 8080\n"
            "3000 127.0.0.1 3000 2\n"
            "[99, 20] yes nothing by-ref nil\n"
            "zero\n")
    );
}

TEST_CASE("Phase 6: Collection iteration over lists, strings, and maps")
{
    auto res = test::RunSource(
        "let sum = 0\n"
        "for (let n in [10, 20, 30]) {\n"
        "    sum += n\n"
        "}\n"
        "let chars = \"\"\n"
        "for (const ch in \"abc\") {\n"
        "    chars = \"{chars}-{ch}\"\n"
        "}\n"
        "let m = { \"a\": 1, \"b\": 2, \"c\": 3 }\n"
        "let total = 0\n"
        "for (let k in m) {\n"
        "    m[k] = m[k] * 10\n"
        "    total += m[k]\n"
        "}\n"
        "print(sum, chars, total)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("60 -a-b-c 60\n"));
}

TEST_CASE("Phase 6: Collection iteration edge cases (empty, break/continue, nested, closures)")
{
    auto res = test::RunSource(
        "let count = 0\n"
        "for (let x in []) { count += 1 }\n"
        "for (let x in \"\") { count += 1 }\n"
        "for (let x in {}) { count += 1 }\n"
        "let acc = 0\n"
        "for (let n in [1, 2, 3, 4, 5]) {\n"
        "    if (n == 2) { continue }\n"
        "    if (n == 5) { break }\n"
        "    acc += n\n"
        "}\n"
        "let pairs = 0\n"
        "for (let row in [[1, 2], [3, 4]]) {\n"
        "    for (let v in row) {\n"
        "        pairs += v\n"
        "    }\n"
        "}\n"
        "let after = 77\n"
        "print(count, acc, pairs, after)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("0 8 10 77\n"));
}

TEST_CASE("Phase 6: Collection iteration errors")
{
    // Non-iterable runtime errors
    CHECK(test::RunSource("for (let x in 123) {}\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("for (let x in nil) {}\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("for (let x in true) {}\n").result ==
          InterpretResult::RuntimeError);

    // Reassigning const loop variable is a compile error
    {
        auto res = test::RunSource("for (const x in [1, 2]) { x = 9 }\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
}

TEST_CASE("Phase 6: Compound subscript assignment on lists and maps")
{
    auto res = test::RunSource(
        "let xs = [10, 20, 30]\n"
        "xs[1] += 5\n"
        "xs[-1] *= 2\n"
        "xs[0] -= 3\n"
        "print(xs)\n"
        "let m = { \"a\": 10, \"s\": \"hi\" }\n"
        "m[\"a\"] += 32\n"
        "m[\"s\"] += \"!\"\n"
        "print(m[\"a\"], m[\"s\"])\n"
        "let tCalls = 0\n"
        "let iCalls = 0\n"
        "fn getList() { tCalls += 1; return xs }\n"
        "fn getIdx() { iCalls += 1; return 0 }\n"
        "let v = getList()[getIdx()] += 100\n"
        "print(v, xs[0], tCalls, iCalls)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("[7, 25, 60]\n"
            "42 hi!\n"
            "107 107 1 1\n")
    );
}

TEST_CASE("Phase 6: Compound subscript assignment with match RHS and error cases")
{
    {
        auto res = test::RunSource(
            "fn run() {\n"
            "    let xs = [10, 20]\n"
            "    let k = 1\n"
            "    xs[0] += match (k) { 1 => 5, _ => 0 }\n"
            "    let after = 99\n"
            "    print(xs[0], after)\n"
            "}\n"
            "run()\n"
        );
        CHECK(res.result == InterpretResult::Ok);
        CHECK_EQ(res.output, Str("15 99\n"));
    }
    // Missing map key (nil + 1) -> runtime error
    CHECK(test::RunSource("let m = {}\nm[\"missing\"] += 1\n").result ==
          InterpretResult::RuntimeError);
    // String subscript is immutable -> runtime error
    CHECK(test::RunSource("let s = \"abc\"\ns[0] += \"x\"\n").result ==
          InterpretResult::RuntimeError);
}
