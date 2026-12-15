#include "test_harness.hpp"

TEST_CASE("Phase 7: Struct declarations (newline, comma, trailing comma, empty)")
{
    auto res = test::RunSource(
        "struct Point {\n"
        "    x\n"
        "    y\n"
        "}\n"
        "struct Pair { a, b }\n"
        "struct Trailing { a, b, }\n"
        "struct Empty {}\n"
        "struct EmptyMultiline {\n"
        "}\n"
        "let p = Point(10, 20)\n"
        "let p0 = Point()\n"
        "let pair = Pair(\"hi\", true)\n"
        "let tr = Trailing(1, 2)\n"
        "let e1 = Empty()\n"
        "let e2 = EmptyMultiline()\n"
        "print(Point)\n"
        "print(p)\n"
        "print(p0)\n"
        "print(pair)\n"
        "print(tr)\n"
        "print(e1)\n"
        "print(e2)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("<struct Point>\n"
            "Point{ x: 10, y: 20 }\n"
            "Point{ x: nil, y: nil }\n"
            "Pair{ a: hi, b: true }\n"
            "Trailing{ a: 1, b: 2 }\n"
            "Empty{  }\n"
            "EmptyMultiline{  }\n")
    );
}

TEST_CASE("Phase 7: Struct type(), truthiness, equality, and first-class usage")
{
    auto res = test::RunSource(
        "struct Point { x, y }\n"
        "fn make(ctor, a, b) {\n"
        "    return ctor(a, b)\n"
        "}\n"
        "let p1 = make(Point, 1, 2)\n"
        "let p2 = Point(1, 2)\n"
        "let alias = p1\n"
        "print(type(Point), type(p1))\n"
        "print(!!Point, !!p1)\n"
        "print(p1 == alias, p1 == p2, p1 != p2)\n"
        "print(Point == Point)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("Point Point\n"
            "true true\n"
            "true false true\n"
            "true\n")
    );
}

TEST_CASE("Phase 7: Local struct declarations and stack slot alignment")
{
    auto res = test::RunSource(
        "fn run() {\n"
        "    let before = 10\n"
        "    struct LocalBox {\n"
        "        value\n"
        "    }\n"
        "    let after = 20\n"
        "    let b1 = LocalBox(42)\n"
        "    let b2 = LocalBox()\n"
        "    print(before, after, b1.value, b2.value, type(b1))\n"
        "}\n"
        "run()\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("10 20 42 nil LocalBox\n"));
}

TEST_CASE("Phase 7: Field access, mutation, and compound assignment")
{
    auto res = test::RunSource(
        "struct Counter {\n"
        "    count\n"
        "}\n"
        "fn inc(c) {\n"
        "    c.count += 1\n"
        "    return c.count\n"
        "}\n"
        "let c = Counter(0)\n"
        "print(c.count, inc(c), inc(c))\n"
        "let assigned = c.count = 10\n"
        "print(assigned, c.count)\n"
        "c.count *= 3\n"
        "c.count -= 5\n"
        "c.count /= 5\n"
        "print(c.count, c)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("0 1 2\n"
            "10 10\n"
            "5 Counter{ count: 5 }\n")
    );
}

TEST_CASE("Phase 7: Chained field access, nested structs, and single-eval compound ops")
{
    auto res = test::RunSource(
        "struct Inner { val }\n"
        "struct Outer { inner }\n"
        "let o = Outer(Inner(5))\n"
        "print(o.inner.val)\n"
        "o.inner.val = 12\n"
        "o.inner.val += 8\n"
        "print(o.inner.val, o)\n"
        "let list = [Inner(1), Inner(2)]\n"
        "list[1].val += 10\n"
        "print(list[0].val, list[1].val)\n"
        "let calls = 0\n"
        "fn getInner() {\n"
        "    calls += 1\n"
        "    return list[0]\n"
        "}\n"
        "getInner().val += 99\n"
        "print(calls, list[0].val)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("5\n"
            "20 Outer{ inner: Inner{ val: 20 } }\n"
            "1 12\n"
            "1 100\n")
    );
}

TEST_CASE("Phase 7: Field assignment with match RHS preserves local slots")
{
    auto res = test::RunSource(
        "struct Box { x }\n"
        "fn run() {\n"
        "    let b = Box(10)\n"
        "    let k = 2\n"
        "    b.x = match (k) { 1 => 100, 2 => 200, _ => 0 }\n"
        "    b.x += match (k) { 2 => 50, _ => 0 }\n"
        "    let after = 77\n"
        "    print(b.x, after)\n"
        "}\n"
        "run()\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("250 77\n"));
}

TEST_CASE("Phase 7: Struct declaration and field compile errors")
{
    {
        auto res = test::RunSource("struct Bad { x, x }\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource("struct Bad { x y }\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x, y }\n"
            "Point = 42\n"
        );
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource(
            "struct Dup { x }\n"
            "struct Dup { y }\n"
        );
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource("struct { x }\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource("struct Unclosed { x\n");
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x }\n"
            "let p = Point(1)\n"
            "print(p.)\n"
        );
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x }\n"
            "let p = Point(1)\n"
            "p.x + 1 = 2\n"
        );
        CHECK(res.compileError);
        CHECK(res.result == InterpretResult::CompileError);
    }
}

TEST_CASE("Phase 7: Struct instantiation and field runtime errors")
{
    {
        auto res = test::RunSource(
            "struct Point { x, y }\n"
            "let p = Point(1)\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x, y }\n"
            "let p = Point(1, 2, 3)\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "struct Empty {}\n"
            "let e = Empty(1)\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x, y }\n"
            "let p = Point(1, 2)\n"
            "p()\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x, y }\n"
            "let p = Point(1, 2)\n"
            "print(p.z)\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x, y }\n"
            "let p = Point(1, 2)\n"
            "p.z = 10\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource("print((123).x)\n");
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "struct Point { x }\n"
            "print(Point.x)\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource(
            "let xs = [1, 2]\n"
            "xs.x = 3\n"
        );
        CHECK(!res.compileError);
        CHECK(res.result == InterpretResult::RuntimeError);
    }
}
