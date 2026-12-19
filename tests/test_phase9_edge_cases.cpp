#include "test_harness.hpp"

TEST_CASE("Phase 9: IEEE-754 NaN and Infinity constants, predicates, and ops")
{
    auto out = test::RunSource(
        "import \"math\"\n"
        "print(math.is_nan(math.nan))\n"
        "print(math.is_nan(math.sqrt(-1)))\n"
        "print(math.is_nan(42))\n"
        "print(math.is_inf(math.inf))\n"
        "print(math.is_inf(-math.inf))\n"
        "print(math.is_inf(math.nan))\n"
        "print(math.is_finite(1.5))\n"
        "print(math.is_finite(math.inf))\n"
        "print(math.is_finite(math.nan))\n"
        "print(math.nan == math.nan)\n"
        "print(math.nan != math.nan)\n"
        "print(math.nan < 1, math.nan > 1, math.nan <= 1, math.nan >= 1)\n"
        "print(math.inf == math.inf, -math.inf < math.inf)\n"
        "print(!!math.nan, !!math.inf)\n"
    );
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str("true\ntrue\nfalse\n"
            "true\ntrue\nfalse\n"
            "true\nfalse\nfalse\n"
            "false\ntrue\n"
            "false false false false\n"
            "true true\n"
            "true true\n")
    );
}

TEST_CASE("Phase 9: NaN and Infinity as Map keys")
{
    auto out = test::RunSource(
        "import \"math\"\n"
        "let m = {}\n"
        "m[math.nan] = 1\n"
        "m[math.nan] = 2\n"
        "m[math.sqrt(-1)] = 3\n"
        "m[math.inf] = \"pos\"\n"
        "m[-math.inf] = \"neg\"\n"
        "print(len(m))\n"
        "print(m[math.nan])\n"
        "print(has(m, math.nan))\n"
        "print(m[math.inf], m[-math.inf])\n"
    );
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("3\n3\ntrue\npos neg\n"));
}

TEST_CASE("Phase 9: NaN and Infinity rejected as list/string indices")
{
    {
        auto out = test::RunSource(
            "import \"math\"\n"
            "let xs = [1, 2, 3]\n"
            "print(xs[math.nan])\n"
        );
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("integers"));
    }
    {
        auto out = test::RunSource(
            "import \"math\"\n"
            "let xs = [1, 2, 3]\n"
            "print(xs[math.inf])\n"
        );
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("integers"));
    }
    {
        auto out = test::RunSource(
            "import \"math\"\n"
            "print(\"abc\"[math.nan])\n"
        );
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("integers"));
    }
}

TEST_CASE("Phase 9: bytes() and chars() on ASCII and UTF-8 strings")
{
    auto out = test::RunSource(
        "let s = \"café€🚀\"\n"
        "print(len(s))\n"
        "let cs = chars(s)\n"
        "print(len(cs))\n"
        "print(cs)\n"
        "print(bytes(\"Aé\"))\n"
        "print(bytes(\"\"), chars(\"\"))\n"
    );
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str("12\n6\n[c, a, f, é, €, 🚀]\n[65, 195, 169]\n[] []\n")
    );
}

TEST_CASE("Phase 9: chars() safely handles invalid/truncated UTF-8 bytes")
{
    // "\xC3" is a truncated 2-byte lead byte; "\xFF" is invalid UTF-8
    auto out = test::RunSource(
        "let bad = \"\\xC3a\\xFF\"\n"
        "print(len(chars(bad)))\n"
        "print(bytes(bad))\n"
    );
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("3\n[195, 97, 255]\n"));
}

TEST_CASE("Phase 9: bytes() and chars() reject non-string arguments")
{
    {
        auto out = test::RunSource("bytes(123)\n");
        CHECK(out.result == InterpretResult::RuntimeError);
    }
    {
        auto out = test::RunSource("chars([1, 2])\n");
        CHECK(out.result == InterpretResult::RuntimeError);
    }
}
