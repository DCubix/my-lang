#include "test_harness.hpp"

TEST_CASE("phase12: str() and bool() conversions")
{
    auto out = test::RunSource(
        "print(str(42) + \"!\")\n"
        "print(str(true))\n"
        "print(str(nil))\n"
        "print(str([1, 2]))\n"
        "print(bool(0))\n"
        "print(bool(\"\"))\n"
        "print(bool([]))\n"
        "print(bool({}))\n"
        "print(bool(nil))\n"
        "print(bool(1))\n"
        "print(bool(\"hi\"))\n"
        "print(bool([0]))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "42!\n"
            "true\n"
            "nil\n"
            "[1, 2]\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "true\n"
            "true\n"
            "true\n"
        )
    );
}

TEST_CASE("phase12: num() and int() conversions")
{
    auto out = test::RunSource(
        "print(num(3.5))\n"
        "print(num(true))\n"
        "print(num(false))\n"
        "print(num(\"3.14\"))\n"
        "print(num(\"  -42  \"))\n"
        "print(num(\"0xff\"))\n"
        "print(num(\"0b1010\"))\n"
        "print(num(\"0o77\"))\n"
        "print(num(\"abc\") == nil)\n"
        "print(num(\"12abc\") == nil)\n"
        "print(num(\"   \") == nil)\n"
        "print(num(nil) == nil)\n"
        "print(num(\"nope\") ?? 8080)\n"
        "print(int(3.9))\n"
        "print(int(-3.9))\n"
        "print(int(\"99.7\"))\n"
        "print(int(\"  0x10 \"))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "3.5\n"
            "1\n"
            "0\n"
            "3.14\n"
            "-42\n"
            "255\n"
            "10\n"
            "63\n"
            "true\n"
            "true\n"
            "true\n"
            "true\n"
            "8080\n"
            "3\n"
            "-3\n"
            "99\n"
            "16\n"
        )
    );

    auto badStrInt = test::RunSource("int(\"nope\")\n");
    CHECK(badStrInt.result == InterpretResult::RuntimeError);

    auto nilInt = test::RunSource("int(nil)\n");
    CHECK(nilInt.result == InterpretResult::RuntimeError);

    auto nanInt = test::RunSource(
        "import \"math\"\n"
        "int(math.nan)\n"
    );
    CHECK(nanInt.result == InterpretResult::RuntimeError);

    auto infInt = test::RunSource(
        "import \"math\"\n"
        "int(math.inf)\n"
    );
    CHECK(infInt.result == InterpretResult::RuntimeError);
}

TEST_CASE("phase12: assert() builtin")
{
    auto ok = test::RunSource(
        "assert(true)\n"
        "assert(1 + 1 == 2, \"math works\")\n"
        "print(\"ok\")\n"
    );
    CHECK(ok.result == InterpretResult::Ok);
    CHECK_EQ(ok.output, Str("ok\n"));

    auto failDefault = test::RunSource("assert(false)\n");
    CHECK(failDefault.result == InterpretResult::RuntimeError);

    auto failCustom = test::RunSource("assert(1 == 2, \"bad math\")\n");
    CHECK(failCustom.result == InterpretResult::RuntimeError);

    auto tooFew = test::RunSource("assert()\n");
    CHECK(tooFew.result == InterpretResult::RuntimeError);

    auto tooMany = test::RunSource("assert(true, \"a\", \"b\")\n");
    CHECK(tooMany.result == InterpretResult::RuntimeError);
}
