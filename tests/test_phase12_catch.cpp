#include "test_harness.hpp"

#include "koda/engine.hpp"

TEST_CASE("phase12: catch happy path and error capture")
{
    auto out = test::RunSource(
        "import \"fs\"\n"
        "const r1 = catch (10 + 32)\n"
        "print(r1.ok, r1.value, r1.error == nil)\n"
        "const r2 = catch fs.read_file(\"/definitely/does/not/exist/koda.txt\")\n"
        "print(r2.ok, r2.value == nil, len(r2.error) > 0)\n"
        "const r3 = catch int(\"not_a_number\")\n"
        "print(r3.ok, r3.error)\n"
        "const r4 = catch ([1, 2][99])\n"
        "print(r4.ok, len(r4.error) > 0)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "true 42 true\n"
            "false true true\n"
            "false Not a number\n"
            "false true\n"
        )
    );
}

TEST_CASE("phase12: catch multi-frame unwind, upvalues, and nesting")
{
    auto out = test::RunSource(
        "fn inner() {\n"
        "    assert(false, \"boom\")\n"
        "}\n"
        "fn outer() {\n"
        "    return inner()\n"
        "}\n"
        "const r1 = catch outer()\n"
        "print(r1.ok, r1.error)\n"
        "let captured = nil\n"
        "fn makeAndFail() {\n"
        "    let x = 99\n"
        "    captured = fn() => x\n"
        "    assert(false, \"after capture\")\n"
        "}\n"
        "const r2 = catch makeAndFail()\n"
        "print(r2.ok, r2.error, captured())\n"
        "const r3 = catch (catch int(\"bad\"))\n"
        "print(r3.ok, r3.value.ok, r3.value.error)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false boom\n"
            "false after capture 99\n"
            "true false Not a number\n"
        )
    );
}

TEST_CASE("phase12: catch with re-entrant higher-order builtins")
{
    auto out = test::RunSource(
        "const oks = map([\"10\", \"bad\", \"20\"], fn(s) => (catch int(s)).ok)\n"
        "print(oks)\n"
        "const r = catch map([\"10\", \"bad\"], fn(s) => int(s))\n"
        "print(r.ok, r.error)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "[true, false, true]\n"
            "false Not a number\n"
        )
    );
}

TEST_CASE("phase12: ok(), err(), and Result struct")
{
    auto out = test::RunSource(
        "fn safeDiv(a, b) {\n"
        "    if (b == 0) { return err(\"division by zero\") }\n"
        "    return ok(a / b)\n"
        "}\n"
        "const a = safeDiv(10, 2)\n"
        "const b = safeDiv(10, 0)\n"
        "print(type(a), a.ok, a.value, a.error == nil)\n"
        "print(type(b), b.ok, b.value == nil, b.error)\n"
        "const manual = Result(true, \"hi\", nil)\n"
        "print(manual.ok, manual.value)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "Result true 5 true\n"
            "Result false true division by zero\n"
            "true hi\n"
        )
    );
}

TEST_CASE("phase12: catch cannot swallow sandbox limits")
{
    Engine engine;
    engine.SetDiagnosticSink([](StrView) {});
    engine.SetSandboxConfig({ .maxInstructions = 500 });

    auto res = engine.Eval(
        "let i = 0\n"
        "for {\n"
        "    const r = catch (i += 1)\n"
        "}\n"
    );
    CHECK(res == InterpretResult::RuntimeError);
}
