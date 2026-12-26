#include "test_harness.hpp"

#include "koda/engine.hpp"

#include <filesystem>
#include <fstream>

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

TEST_CASE("phase12: unwrap returns ok value and rethrows err values")
{
    {
        auto out = test::RunSource(
            "print(unwrap(ok(42)), unwrap(catch (10 + 5)))\n"
        );
        CHECK(out.result == InterpretResult::Ok);
        CHECK_EQ(out.output, Str("42 15\n"));
    }

    {
        auto out = test::RunSource("unwrap(err(\"bad input\"))\n");
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("bad input"));
    }

    {
        auto out = test::RunSource("unwrap(err(\"\"))\n");
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Unwrapped an error Result"));
    }

    {
        auto out = test::RunSource("unwrap(123)\n");
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Result"));
    }

    {
        auto out = test::RunSource("struct Foo { x }\nunwrap(Foo(1))\n");
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Result"));
    }
}

TEST_CASE(
    "phase12: unwrap preserves original span and stack trace across nested "
    "catch"
)
{
    struct TempDir
    {
        std::filesystem::path root;

        TempDir()
            : root(
                  std::filesystem::temp_directory_path() /
                  "koda_unwrap_trace_test"
              )
        {
            std::filesystem::remove_all(root);
            std::filesystem::create_directories(root);
        }

        ~TempDir() { std::filesystem::remove_all(root); }

        std::filesystem::path WriteFile(StrView relPath, StrView content) const
        {
            auto full = root / relPath;
            std::filesystem::create_directories(full.parent_path());
            std::ofstream ofs(full);
            ofs << content;
            return full;
        }
    };

    TempDir dir{};
    dir.WriteFile(
        "guard.koda",
        "// pad 1\n"
        "// pad 2\n"
        "// pad 3\n"
        "// pad 4\n"
        "// pad 5\n"
        "fn inner_guard(body) {\n"
        "    const res = catch body()\n"
        "    return unwrap(res)\n"
        "}\n"
        "fn outer_guard(body) {\n"
        "    const res = catch body()\n"
        "    return unwrap(res)\n"
        "}\n"
    );
    auto appPath = dir.WriteFile(
        "app.koda",
        "import \"./guard\" as guard\n"
        "fn boom() {\n"
        "    return (1).x\n"
        "}\n"
        "guard.outer_guard(fn() {\n"
        "    guard.inner_guard(fn() {\n"
        "        boom()\n"
        "    })\n"
        "})\n"
    );

    Engine engine{};
    Str diagText{};
    engine.SetDiagnosticSink([&](StrView s) { diagText.append(s); });

    auto res = engine.RunFile(appPath);
    CHECK(res == InterpretResult::RuntimeError);
    CHECK(diagText.find("app.koda:3:") != Str::npos);
    CHECK(
        diagText.find(
            "Cannot access property 'x' on value of type 'number'"
        ) != Str::npos
    );
    CHECK(diagText.find("at boom() (app.koda:3:") != Str::npos);
    CHECK(diagText.find("at inner_guard() (guard.koda:") != Str::npos);
    CHECK(diagText.find("at outer_guard() (guard.koda:") != Str::npos);
    CHECK(diagText.find("at <script> (app.koda:5:") != Str::npos);

    auto out = test::RunSource(
        "const r = catch (fn() {\n"
        "    const inner = catch (1).x\n"
        "    return unwrap(inner)\n"
        "})()\n"
        "print(r.ok, r.error)\n"
    );
    CHECK(out.result == InterpretResult::Ok);
    CHECK(out.output.find("false ") == 0);
    CHECK(out.output.find("Cannot access property 'x'") != Str::npos);
}
