#include "test_harness.hpp"

#include "lang/object.hpp"
#include "lang/value.hpp"

TEST_CASE("Phase 2: Value truthiness, equality, and formatting")
{
    CHECK(!IsTruthy(Value{ std::monostate{} }));
    CHECK(!IsTruthy(Value{ false }));
    CHECK(IsTruthy(Value{ true }));
    CHECK(!IsTruthy(Value{ 0.0 }));
    CHECK(IsTruthy(Value{ 1.0 }));
    CHECK(IsTruthy(Value{ -42.0 }));
    CHECK(!IsTruthy(Value{ MakeObject<String>("") }));
    CHECK(IsTruthy(Value{ MakeObject<String>("hi") }));

    CHECK(ValueEqual(Value{ 3.0 }, Value{ 3.0 }));
    CHECK(!ValueEqual(Value{ 3.0 }, Value{ 4.0 }));
    CHECK(ValueEqual(
        Value{ MakeObject<String>("abc") }, Value{ MakeObject<String>("abc") }
    ));
    CHECK(!ValueEqual(Value{ 1.0 }, Value{ true }));

    CHECK_EQ(ValueTypeName(Value{ std::monostate{} }), StrView("nil"));
    CHECK_EQ(ValueTypeName(Value{ true }), StrView("bool"));
    CHECK_EQ(ValueTypeName(Value{ 1.5 }), StrView("number"));
    CHECK_EQ(ValueTypeName(Value{ MakeObject<String>("x") }), StrView("string"));

    CHECK_EQ(FormatValue(Value{ std::monostate{} }), Str("nil"));
    CHECK_EQ(FormatValue(Value{ true }), Str("true"));
    CHECK_EQ(FormatValue(Value{ 42.0 }), Str("42"));
}

TEST_CASE("Phase 2: Arithmetic, precedence, and unary operators")
{
    auto res = test::RunSource(
        "print(1 + 2 * 3)\n"
        "print((1 + 2) * 3)\n"
        "print(10 - 3 - 2)\n"
        "print(10 / 4)\n"
        "print(10 % 3)\n"
        "print(-5 + 2)\n"
        "print(!true, !false, !0, !1, !nil, !\"\")\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("7\n"
            "9\n"
            "5\n"
            "2.5\n"
            "1\n"
            "-3\n"
            "false true true false true true\n")
    );
}

TEST_CASE("Phase 2: Comparisons, equality, and bitwise operators")
{
    auto res = test::RunSource(
        "print(1 < 2, 2 < 2, 2 <= 2, 3 > 2, 2 >= 3)\n"
        "print(1 == 1, 1 != 2, nil == nil, nil == false)\n"
        "print(6 & 3, 6 | 3, 6 ^ 3, 1 << 4, 32 >> 2)\n"
        "print(~0)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("true false true true false\n"
            "true true true false\n"
            "2 7 5 16 8\n"
            "-1\n")
    );
}

TEST_CASE("Phase 2: Short-circuit logical && and ||")
{
    auto res = test::RunSource(
        "let hits = 0\n"
        "fn bump(v) {\n"
        "    hits += 1\n"
        "    return v\n"
        "}\n"
        "print(false && bump(true))\n"
        "print(hits)\n"
        "print(true || bump(false))\n"
        "print(hits)\n"
        "print(true && bump(42))\n"
        "print(hits)\n"
        "print(0 || bump(\"fallback\"))\n"
        "print(hits)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("false\n"
            "0\n"
            "true\n"
            "0\n"
            "true\n"
            "1\n"
            "true\n"
            "2\n")
    );
}

TEST_CASE("Phase 2: REPL auto-prints expression statements")
{
    auto res = test::RunSource("1 + 2 * 3", true);
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("7\n"));
}

TEST_CASE("Phase 2: Division by zero and invalid operand runtime errors")
{
    {
        auto res = test::RunSource("let x = 1 / 0\n");
        CHECK(res.result == InterpretResult::RuntimeError);
    }
    {
        auto res = test::RunSource("let x = \"a\" - 1\n");
        CHECK(res.result == InterpretResult::RuntimeError);
    }
}
