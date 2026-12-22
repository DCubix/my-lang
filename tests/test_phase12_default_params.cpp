#include "test_harness.hpp"

TEST_CASE("phase12: default parameters basics, explicit nil, and lambdas")
{
    auto out = test::RunSource(
        "fn log(msg, level = \"info\") => \"[{level}] {msg}\"\n"
        "print(log(\"started\"))\n"
        "print(log(\"oops\", \"error\"))\n"
        "print(log(\"explicit nil\", nil))\n"
        "const add = fn(a, b = 10, c = 20) => a + b + c\n"
        "print(add(1), add(1, 2), add(1, 2, 3))\n"
        "fn allDefault(x = 7, y = 8) => x * y\n"
        "print(allDefault(), allDefault(2), allDefault(2, 3))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "[info] started\n"
            "[error] oops\n"
            "[nil] explicit nil\n"
            "31 23 6\n"
            "56 16 6\n"
        )
    );
}

TEST_CASE("phase12: default parameters referencing earlier params, fresh evaluation, and higher-order calls")
{
    auto out = test::RunSource(
        "fn rect(w, h = w) => w * h\n"
        "print(rect(5), rect(5, 3))\n"
        "fn fresh(xs = []) {\n"
        "    push(xs, 1)\n"
        "    return len(xs)\n"
        "}\n"
        "print(fresh(), fresh())\n"
        "fn scale(x, factor = 10) => x * factor\n"
        "print(map([1, 2, 3], scale))\n"
        "fn withLocals(a, b = a + 1) {\n"
        "    let c = b * 2\n"
        "    return a + b + c\n"
        "}\n"
        "print(withLocals(4), withLocals(4, 10))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "25 15\n"
            "1 1\n"
            "[10, 20, 30]\n"
            "19 34\n"
        )
    );
}

TEST_CASE("phase12: default parameter compile and runtime errors")
{
    auto reqAfterDefault = test::RunSource("fn bad(a = 1, b) => a + b\n");
    CHECK(reqAfterDefault.result == InterpretResult::CompileError);

    auto selfRefNoOuter = test::RunSource(
        "fn bad(a = a) => a\n"
        "bad()\n"
    );
    CHECK(selfRefNoOuter.result == InterpretResult::RuntimeError);

    auto shadowOuter = test::RunSource(
        "const x = 5\n"
        "fn f(x = x) => x\n"
        "print(f(), f(99))\n"
    );
    CHECK(shadowOuter.result == InterpretResult::Ok);
    CHECK_EQ(shadowOuter.output, Str("5 99\n"));

    auto tooFew = test::RunSource(
        "fn f(a, b = 2) => a + b\n"
        "const r = catch f()\n"
        "print(r.ok, r.error)\n"
    );
    CHECK(tooFew.result == InterpretResult::Ok);
    CHECK_EQ(
        tooFew.output,
        Str("false 'f' expects 1..2 arguments but got 0\n")
    );

    auto tooMany = test::RunSource(
        "fn f(a, b = 2) => a + b\n"
        "const r = catch f(1, 2, 3)\n"
        "print(r.ok, r.error)\n"
    );
    CHECK(tooMany.result == InterpretResult::Ok);
    CHECK_EQ(
        tooMany.output,
        Str("false 'f' expects 1..2 arguments but got 3\n")
    );
}
