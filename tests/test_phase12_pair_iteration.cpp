#include "test_harness.hpp"

TEST_CASE("phase12: pair iteration over list, string, and map")
{
    auto out = test::RunSource(
        "for (let i, x in [\"a\", \"b\", \"c\"]) {\n"
        "    print(i, x)\n"
        "}\n"
        "for (const i, ch in \"hi\") {\n"
        "    print(i, ch)\n"
        "}\n"
        "const m = {\"x\": 10, \"y\": 20}\n"
        "let keySum = 0\n"
        "let valSum = 0\n"
        "for (let k, v in m) {\n"
        "    if (k == \"x\" || k == \"y\") { keySum += 1 }\n"
        "    valSum += v\n"
        "}\n"
        "print(keySum, valSum)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "0 a\n"
            "1 b\n"
            "2 c\n"
            "0 h\n"
            "1 i\n"
            "2 30\n"
        )
    );
}

TEST_CASE("phase12: pair iteration break, continue, nesting, and empty collections")
{
    auto out = test::RunSource(
        "for (let i, x in []) { print(\"never\") }\n"
        "for (let k, v in {}) { print(\"never\") }\n"
        "let picked = []\n"
        "for (let i, x in [10, 20, 30, 40, 50]) {\n"
        "    if (i == 1) { continue }\n"
        "    if (i == 4) { break }\n"
        "    push(picked, i * 100 + x)\n"
        "}\n"
        "print(picked)\n"
        "fn sumPairs(xs) {\n"
        "    let total = 0\n"
        "    for (let i, x in xs) {\n"
        "        let extra = i + x\n"
        "        total += extra\n"
        "    }\n"
        "    let after = 1\n"
        "    return total + after\n"
        "}\n"
        "print(sumPairs([5, 6, 7]))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "[10, 230, 340]\n"
            "22\n"
        )
    );
}

TEST_CASE("phase12: pair iteration compile and runtime errors")
{
    auto dupVar = test::RunSource("for (let x, x in [1, 2]) {}\n");
    CHECK(dupVar.result == InterpretResult::CompileError);

    auto rangePair = test::RunSource("for (let i, x in 0..5) {}\n");
    CHECK(rangePair.result == InterpretResult::CompileError);

    auto constAssign = test::RunSource(
        "for (const i, x in [1, 2]) {\n"
        "    x = 99\n"
        "}\n"
    );
    CHECK(constAssign.result == InterpretResult::CompileError);

    auto nonIterable = test::RunSource("for (let i, x in 123) {}\n");
    CHECK(nonIterable.result == InterpretResult::RuntimeError);
}
