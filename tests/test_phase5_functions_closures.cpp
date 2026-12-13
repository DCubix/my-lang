#include "test_harness.hpp"

TEST_CASE("Phase 5: Functions, recursion, and implicit/bare returns")
{
    auto res = test::RunSource(
        "fn fib(n) {\n"
        "    if (n <= 1) { return n }\n"
        "    return fib(n - 1) + fib(n - 2)\n"
        "}\n"
        "fn bare() {\n"
        "    return\n"
        "}\n"
        "fn implicitNil() {\n"
        "    let x = 1\n"
        "}\n"
        "print(fib(10), bare(), implicitNil())\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("55 nil nil\n"));
}

TEST_CASE("Phase 5: Top-level return is a compile error")
{
    auto res = test::RunSource("return 1\n");
    CHECK(res.compileError);
    CHECK(res.result == InterpretResult::CompileError);
}

TEST_CASE("Phase 5: Native builtins (print, clock, type, len) and first-class use")
{
    auto res = test::RunSource(
        "print(type(1), type(\"a\"), type(nil), type(true), type(print))\n"
        "fn f() {}\n"
        "print(type(f))\n"
        "print(len(\"hello\"), len(\"\"))\n"
        "let t0 = clock()\n"
        "print(type(t0))\n"
        "let p = print\n"
        "p(\"first\", \"class\")\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("number string nil bool native\n"
            "function\n"
            "5 0\n"
            "number\n"
            "first class\n")
    );
}

TEST_CASE("Phase 5: Arity and callability runtime errors")
{
    {
        auto res = test::RunSource(
            "fn add(a, b) { return a + b }\n"
            "add(1)\n"
        );
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource("len(123)\n");
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource("let x = 42\nx()\n");
        CHECK(res.result == InterpretResult::RuntimeError);
    }
}

TEST_CASE("Phase 5: Stateful closures and independent instances")
{
    auto res = test::RunSource(
        "fn makeCounter() {\n"
        "    let count = 0\n"
        "    fn inc() {\n"
        "        count += 1\n"
        "        return count\n"
        "    }\n"
        "    return inc\n"
        "}\n"
        "let c1 = makeCounter()\n"
        "let c2 = makeCounter()\n"
        "print(c1(), c1(), c2(), c1())\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("1 2 1 3\n"));
}

TEST_CASE("Phase 5: Shared upvalues, multi-level nesting, and loop-break closing")
{
    auto res = test::RunSource(
        "let get = nil\n"
        "let set = nil\n"
        "{\n"
        "    let x = 10\n"
        "    fn g() { return x }\n"
        "    fn s(v) { x = v }\n"
        "    get = g\n"
        "    set = s\n"
        "}\n"
        "set(20)\n"
        "print(get())\n"
        "fn outer(a) {\n"
        "    fn mid(b) {\n"
        "        fn inner(c) { return a + b + c }\n"
        "        return inner\n"
        "    }\n"
        "    return mid\n"
        "}\n"
        "print(outer(3)(10)(1))\n"
        "let saved = nil\n"
        "for (let i in 0..5) {\n"
        "    let v = i * 100\n"
        "    if (i == 3) {\n"
        "        fn grab() { return v }\n"
        "        saved = grab\n"
        "        break\n"
        "    }\n"
        "}\n"
        "print(saved())\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("20\n14\n300\n"));
}

TEST_CASE("Phase 5: Stack-depth tracking across binary, compound, call, and range")
{
    auto res = test::RunSource(
        "let sum = 0\n"
        "for (let i in 0..2) {\n"
        "    let x = 10\n"
        "    x += match (i) { 0 => 1, _ => 2 }\n"
        "    sum += x\n"
        "}\n"
        "print(sum)\n"
        "fn id(a, b) { return a + \" \" + b }\n"
        "print(id(\"a\", match (1) { 1 => \"ok\", _ => \"no\" }))\n"
        "let n = 0\n"
        "for (let i in 0..match (1) { 1 => 3, _ => 1 }) {\n"
        "    n += 1\n"
        "}\n"
        "print(n)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("23\na ok\n3\n"));
}
