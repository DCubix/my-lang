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
            "<Point instance>\n"
            "<Point instance>\n"
            "<Pair instance>\n"
            "<Trailing instance>\n"
            "<Empty instance>\n"
            "<EmptyMultiline instance>\n")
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
        "    print(before, after, type(b1), type(b2))\n"
        "}\n"
        "run()\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("10 20 LocalBox LocalBox\n"));
}

TEST_CASE("Phase 7: Struct declaration compile errors")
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
}

TEST_CASE("Phase 7: Struct instantiation runtime errors")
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
}
