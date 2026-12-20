#include "test_harness.hpp"

TEST_CASE("phase12: anonymous functions and arrow bodies")
{
    auto out = test::RunSource(
        "fn square(x) => x * x\n"
        "print(square(5))\n"
        "const double = fn(x) => x * 2\n"
        "print(double(21))\n"
        "const greet = fn(name) {\n"
        "    return \"Hi, {name}!\"\n"
        "}\n"
        "print(greet(\"Koda\"))\n"
        "const zero = fn() => 99\n"
        "print(zero())\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("25\n42\nHi, Koda!\n99\n"));
}

TEST_CASE("phase12: lambdas with higher-order builtins and closures")
{
    auto out = test::RunSource(
        "const nums = [1, 2, 3, 4, 5, 6]\n"
        "const evens = where(nums, fn(x) => x % 2 == 0)\n"
        "const scaled = map(evens, fn(x) { return x * 10 })\n"
        "const total = reduce(scaled, 0, fn(acc, x) => acc + x)\n"
        "print(evens)\n"
        "print(scaled)\n"
        "print(total)\n"
        "const makeAdder = fn(n) => fn(x) => x + n\n"
        "const add10 = makeAdder(10)\n"
        "print(add10(32))\n"
        "const makeCounter = fn() {\n"
        "    let count = 0\n"
        "    return fn() {\n"
        "        count += 1\n"
        "        return count\n"
        "    }\n"
        "}\n"
        "const c = makeCounter()\n"
        "print(c(), c(), c())\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "[2, 4, 6]\n"
            "[20, 40, 60]\n"
            "120\n"
            "42\n"
            "1 2 3\n"
        )
    );
}

TEST_CASE("phase12: IIFE and statement-level anonymous functions")
{
    auto out = test::RunSource(
        "print((fn(a, b) => a * b)(6, 7))\n"
        "fn(x) { print(x + 1) }(41)\n"
        "fn a() { return 1 } fn b() { return 2 }\n"
        "print(a() + b())\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("42\n42\n3\n"));
}

TEST_CASE("phase12: lambda stack-depth balance with subsequent locals")
{
    auto out = test::RunSource(
        "fn outer() {\n"
        "    const f = fn(x) => x + 1\n"
        "    let y = 41\n"
        "    return f(y)\n"
        "}\n"
        "print(outer())\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("42\n"));
}

TEST_CASE("phase12: lambda compile and runtime errors")
{
    auto badBody = test::RunSource("const f = fn(x) 123\n");
    CHECK(badBody.result == InterpretResult::CompileError);

    auto badArity = test::RunSource(
        "const f = fn(x, y) => x + y\n"
        "f(1)\n"
    );
    CHECK(badArity.result == InterpretResult::RuntimeError);
}
