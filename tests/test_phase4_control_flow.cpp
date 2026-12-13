#include "test_harness.hpp"

TEST_CASE("Phase 4: Lexical block scopes and shadowing")
{
    auto res = test::RunSource(
        "let x = \"global\"\n"
        "{\n"
        "    let x = \"outer\"\n"
        "    print(x)\n"
        "    {\n"
        "        let x = \"inner\"\n"
        "        print(x)\n"
        "    }\n"
        "    print(x)\n"
        "}\n"
        "print(x)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("outer\ninner\nouter\nglobal\n"));
}

TEST_CASE("Phase 4: if / else / else if and ?? null-coalescing")
{
    auto res = test::RunSource(
        "fn classify(n) {\n"
        "    if (n < 0) {\n"
        "        return \"neg\"\n"
        "    } else if (n == 0) {\n"
        "        return \"zero\"\n"
        "    } else {\n"
        "        return \"pos\"\n"
        "    }\n"
        "}\n"
        "print(classify(-5), classify(0), classify(7))\n"
        "print(nil ?? \"default\")\n"
        "print(false ?? \"default\")\n"
        "print(0 ?? \"default\")\n"
        "print(\"\" ?? \"default\")\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("neg zero pos\n"
            "default\n"
            "false\n"
            "0\n"
            "\n")
    );
}

TEST_CASE("Phase 4: Infinite for, condition for, break, and continue")
{
    auto res = test::RunSource(
        "let i = 0\n"
        "let sum = 0\n"
        "for {\n"
        "    i += 1\n"
        "    if (i % 2 == 0) { continue }\n"
        "    if (i > 9) { break }\n"
        "    sum += i\n"
        "}\n"
        "print(sum)\n"
        "let n = 5\n"
        "let fact = 1\n"
        "for (n > 1) {\n"
        "    fact *= n\n"
        "    n -= 1\n"
        "}\n"
        "print(fact)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("25\n120\n"));
}

TEST_CASE("Phase 4: Range for loops (exclusive, empty, continue, nested)")
{
    auto res = test::RunSource(
        "let sum = 0\n"
        "for (let i in 0..5) {\n"
        "    if (i == 2) { continue }\n"
        "    sum += i\n"
        "}\n"
        "print(sum)\n"
        "let ran = 0\n"
        "for (let i in 5..5) {\n"
        "    ran += 1\n"
        "}\n"
        "print(ran)\n"
        "let pairs = 0\n"
        "for (let a in 0..3) {\n"
        "    for (let b in 0..2) {\n"
        "        pairs += 1\n"
        "    }\n"
        "}\n"
        "print(pairs)\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("8\n0\n6\n"));
}

TEST_CASE("Phase 4: for (let ...) without 'in' is a compile error")
{
    auto res = test::RunSource("for (let i = 0) { break }\n");
    CHECK(res.compileError);
    CHECK(res.result == InterpretResult::CompileError);
    CHECK(res.HasDiagnosticContaining("in"));
}

TEST_CASE("Phase 4: Compound assignments on globals and locals")
{
    auto res = test::RunSource(
        "let g = 10\n"
        "g += 5\n"
        "g -= 3\n"
        "g *= 2\n"
        "g /= 4\n"
        "g %= 4\n"
        "print(g)\n"
        "{\n"
        "    let x = 6\n"
        "    x |= 1\n"
        "    x &= 3\n"
        "    x ^= 5\n"
        "    x <<= 2\n"
        "    x >>= 1\n"
        "    print(x)\n"
        "}\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("2\n12\n"));
}

TEST_CASE("Phase 4: match expressions (value arms, wildcard, block arms)")
{
    auto res = test::RunSource(
        "fn label(x) {\n"
        "    return match (x) {\n"
        "        1 => \"one\",\n"
        "        2 => {\n"
        "            let tmp = \"two\"\n"
        "            tmp + \"!\"\n"
        "        },\n"
        "        _ => \"other\"\n"
        "    }\n"
        "}\n"
        "print(label(1), label(2), label(99))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(res.output, Str("one two! other\n"));
}
