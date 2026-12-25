#include "test_harness.hpp"

#include "koda/engine.hpp"

#include <filesystem>
#include <fstream>

TEST_CASE("Phase 10.1: Engine Eval, SetGlobal, and GetGlobal persistence")
{
    koda::Engine engine{};

    engine.SetGlobal("base", 10.0);
    auto r1 = engine.Eval("let x = base + 5");
    CHECK(r1 == InterpretResult::Ok);
    CHECK(!engine.HasErrors());

    auto x = engine.GetGlobal("x");
    CHECK(x.has_value());
    CHECK(IsNumber(*x));
    CHECK_EQ(AsNumber(*x), 15.0);

    // Second Eval must preserve script globals from earlier Eval calls
    auto r2 = engine.Eval("let y = x * 2");
    CHECK(r2 == InterpretResult::Ok);

    auto y = engine.GetGlobal("y");
    CHECK(y.has_value());
    CHECK_EQ(AsNumber(*y), 30.0);

    // Updating an existing script global via SetGlobal
    engine.SetGlobal("x", 100.0);
    auto r3 = engine.Eval("let z = x + 1");
    CHECK(r3 == InterpretResult::Ok);
    auto z = engine.GetGlobal("z");
    CHECK(z.has_value());
    CHECK_EQ(AsNumber(*z), 101.0);

    // Missing global returns nullopt
    CHECK(!engine.GetGlobal("does_not_exist").has_value());
}

TEST_CASE("Phase 10.1: Engine BindFn and RegisterModule")
{
    koda::Engine engine{};

    engine.BindFn("double_it", [](f64 n) { return n * 2.0; });
    engine.RegisterModule("host")
        .Fn("greet", [](Str name) { return "hi " + name; })
        .Const("VERSION", 2.0);

    auto res = engine.Eval(
        "import \"host\"\n"
        "let a = double_it(21)\n"
        "let b = host.greet(\"koda\")\n"
        "let v = host.VERSION\n"
    );
    CHECK(res == InterpretResult::Ok);

    auto a = engine.GetGlobal("a");
    auto b = engine.GetGlobal("b");
    auto v = engine.GetGlobal("v");
    CHECK(a.has_value() && IsNumber(*a) && AsNumber(*a) == 42.0);
    CHECK(b.has_value() && IsString(*b) && AsString(*b) == "hi koda");
    CHECK(v.has_value() && IsNumber(*v) && AsNumber(*v) == 2.0);
}

TEST_CASE("Phase 10.1: Engine Call and CallValue from C++")
{
    koda::Engine engine{};

    auto res = engine.Eval(
        "fn add(a, b) { return a + b }\n"
        "fn zero() { return 7 }\n"
        "fn fail_rt() { return 1 / 0 }\n"
        "let not_fn = 123\n"
    );
    CHECK(res == InterpretResult::Ok);

    // Variadic Call with C++ types
    auto sum = engine.Call("add", 3.0, 4.0);
    CHECK(sum.has_value());
    CHECK(IsNumber(*sum));
    CHECK_EQ(AsNumber(*sum), 7.0);

    // Zero-arg Call
    auto z = engine.Call("zero");
    CHECK(z.has_value());
    CHECK_EQ(AsNumber(*z), 7.0);

    // CallValue by name with span
    Arr<Value, 2> args{ Value{ 10.0 }, Value{ 20.0 } };
    auto sum2 = engine.CallValue("add", args);
    CHECK(sum2.has_value());
    CHECK_EQ(AsNumber(*sum2), 30.0);

    // CallValue by Value
    auto addVal = engine.GetGlobal("add");
    CHECK(addVal.has_value());
    auto sum3 = engine.CallValue(*addVal, args);
    CHECK(sum3.has_value());
    CHECK_EQ(AsNumber(*sum3), 30.0);

    // Error: missing function
    auto missing = engine.Call("nope", 1.0);
    CHECK(!missing.has_value());

    // Error: non-callable value
    auto badCallee = engine.Call("not_fn");
    CHECK(!badCallee.has_value());

    // Error: wrong arity
    auto badArity = engine.Call("add", 1.0);
    CHECK(!badArity.has_value());

    // Error: runtime error inside Koda function
    auto rtErr = engine.Call("fail_rt");
    CHECK(!rtErr.has_value());
    CHECK(engine.HasErrors());
}

TEST_CASE("Phase 10.1: Engine RunFile, relative import, and missing file")
{
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() / "koda_test_phase10_engine";
    fs::create_directories(dir);

    auto helperPath = dir / "helper.koda";
    auto mainPath = dir / "main.koda";
    {
        std::ofstream f(helperPath);
        f << "fn square(n) { return n * n }\n";
    }
    {
        std::ofstream f(mainPath);
        f << "import \"./helper\"\n"
             "fn compute(x) { return helper.square(x) + offset }\n";
    }

    koda::Engine engine{};
    engine.SetGlobal("offset", 5.0);

    auto res = engine.RunFile(mainPath);
    CHECK(res == InterpretResult::Ok);

    auto out = engine.Call("compute", 6.0);
    CHECK(out.has_value());
    CHECK_EQ(AsNumber(*out), 41.0);

    // Missing file reports error cleanly
    auto bad = engine.RunFile(dir / "nonexistent.koda");
    CHECK(bad == InterpretResult::CompileError);
    CHECK(engine.HasErrors());

    fs::remove_all(dir);
}

TEST_CASE("Phase 10.1: Engine error recovery and SetArgs")
{
    koda::Engine engine{};

    // Lex error
    CHECK(engine.Eval("\"unterminated") == InterpretResult::CompileError);
    CHECK(engine.HasErrors());

    // Next valid Eval clears diagnostics
    CHECK(engine.Eval("let ok = 1") == InterpretResult::Ok);
    CHECK(!engine.HasErrors());

    // Compile error
    CHECK(engine.Eval("let = 123") == InterpretResult::CompileError);
    CHECK(engine.HasErrors());

    // Runtime error
    CHECK(engine.Eval("let bad = 1 / 0") == InterpretResult::RuntimeError);
    CHECK(engine.HasErrors());

    // SetArgs visible via sys.args()
    Arr<Str, 2> hostArgs{ "alpha", "beta" };
    engine.SetArgs(hostArgs);
    CHECK(
        engine.Eval("import \"sys\"\nlet a0 = sys.args()[0]\nlet a1 = sys.args()[1]") ==
        InterpretResult::Ok
    );
    auto a0 = engine.GetGlobal("a0");
    auto a1 = engine.GetGlobal("a1");
    CHECK(a0.has_value() && IsString(*a0) && AsString(*a0) == "alpha");
    CHECK(a1.has_value() && IsString(*a1) && AsString(*a1) == "beta");
}

TEST_CASE("Phase 10.2: Engine SetOutputSink captures print and REPL Op::Print")
{
    koda::Engine engine{};
    Str captured{};
    engine.SetOutputSink([&](StrView text) { captured.append(text); });

    // Multi-arg print()
    CHECK(engine.Eval("print(\"hello\", 42, true)") == InterpretResult::Ok);
    CHECK_EQ(captured, Str("hello 42 true\n"));

    // REPL expression printing (Op::Print)
    captured.clear();
    CHECK(engine.Eval("10 + 32", "<repl>", true) == InterpretResult::Ok);
    CHECK_EQ(captured, Str("42\n"));
}

TEST_CASE("Phase 10.2: Engine SetDiagnosticSink and FormatDiagnostics")
{
    koda::Engine engine{};
    Str errors{};
    engine.SetDiagnosticSink([&](StrView text) { errors.append(text); });

    // Compile error auto-emits to sink
    CHECK(engine.Eval("let = 123", "bad.koda") == InterpretResult::CompileError);
    CHECK(errors.find("bad.koda") != Str::npos);
    CHECK(errors.find("error:") != Str::npos);
    CHECK_EQ(errors, engine.FormatDiagnostics());

    // Runtime error with stack trace auto-emits to sink
    errors.clear();
    CHECK(
        engine.Eval(
            "fn boom() { return 1 / 0 }\n"
            "boom()\n",
            "rt.koda"
        ) == InterpretResult::RuntimeError
    );
    CHECK(errors.find("Division by zero") != Str::npos);
    CHECK(errors.find("Stack trace:") != Str::npos);
    CHECK(errors.find("boom()") != Str::npos);

    // Runtime error via Engine::Call auto-emits to sink
    errors.clear();
    CHECK(
        engine.Eval("fn fail_later() { return 1 / 0 }\n", "call.koda") ==
        InterpretResult::Ok
    );
    CHECK(errors.empty());
    auto res = engine.Call("fail_later");
    CHECK(!res.has_value());
    CHECK(errors.find("Division by zero") != Str::npos);

    // RunFile missing file auto-emits to sink without crashing
    errors.clear();
    CHECK(
        engine.RunFile("/tmp/koda_definitely_missing_10_2.koda") ==
        InterpretResult::CompileError
    );
    CHECK(errors.find("Failed to open file:") != Str::npos);
}

TEST_CASE("Phase 10.3: Sandbox instruction budget and budget reset")
{
    koda::Engine engine{};
    engine.SetSandboxConfig({ .maxInstructions = 500 });

    // Infinite loop hits instruction limit cleanly
    CHECK(engine.Eval("for { }") == InterpretResult::RuntimeError);
    CHECK(engine.HasErrors());
    CHECK(engine.FormatDiagnostics().find("Instruction limit") != Str::npos);

    // Next valid Eval resets the budget and succeeds
    CHECK(engine.Eval("let ok = 1 + 2") == InterpretResult::Ok);
    CHECK(!engine.HasErrors());
    auto ok = engine.GetGlobal("ok");
    CHECK(ok.has_value() && AsNumber(*ok) == 3.0);

    // Re-entrant callback (map) shares the same budget and cannot bypass it
    CHECK(
        engine.Eval(
            "fn spin(x) { for { } }\n"
            "map([1, 2, 3], spin)\n"
        ) == InterpretResult::RuntimeError
    );
    CHECK(engine.FormatDiagnostics().find("Instruction limit") != Str::npos);

    // Engine::Call also enforces and resets the budget
    CHECK(engine.Eval("fn loop_forever() { for { } }") == InterpretResult::Ok);
    auto callRes = engine.Call("loop_forever");
    CHECK(!callRes.has_value());
    CHECK(engine.FormatDiagnostics().find("Instruction limit") != Str::npos);
}

TEST_CASE("Phase 10.3: Sandbox wall-clock timeout and stack limit")
{
    // Wall-clock timeout
    {
        koda::Engine engine{};
        engine.SetSandboxConfig({ .maxTimeMs = 15 });

        CHECK(engine.Eval("for { }") == InterpretResult::RuntimeError);
        CHECK(
            engine.FormatDiagnostics().find("Execution timed out") != Str::npos
        );
    }

    // Stack limit on deep recursion
    {
        koda::Engine engine{};
        engine.SetSandboxConfig({ .maxStackSize = 32 });

        CHECK(
            engine.Eval(
                "fn deep(n) { if (n <= 0) { return 0 } return 1 + deep(n - 1) }\n"
                "deep(100)\n"
            ) == InterpretResult::RuntimeError
        );
        CHECK(
            engine.FormatDiagnostics().find("Stack limit exceeded") != Str::npos
        );
    }
}

TEST_CASE("Phase 10.3: Sandbox DisableModule and allowFileImports")
{
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() / "koda_test_phase10_sandbox";
    fs::create_directories(dir);

    auto helperPath = dir / "helper.koda";
    auto mainPath = dir / "main.koda";
    {
        std::ofstream f(helperPath);
        f << "let secret = 99\n";
    }
    {
        std::ofstream f(mainPath);
        f << "import \"./helper\"\n";
    }

    koda::Engine engine{};
    engine.DisableModule("io");
    engine.DisableModule("sys");
    engine.SetSandboxConfig({ .allowFileImports = false });
    engine.RegisterModule("host").Fn("ping", []() { return Str("pong"); });

    // Disabled stdlib modules fail with clear message
    CHECK(engine.Eval("import \"io\"") == InterpretResult::RuntimeError);
    CHECK(
        engine.FormatDiagnostics().find("Module 'io' is disabled") != Str::npos
    );

    CHECK(engine.Eval("import \"sys\"") == InterpretResult::RuntimeError);
    CHECK(
        engine.FormatDiagnostics().find("Module 'sys' is disabled") != Str::npos
    );

    // Allowed stdlib and host-registered modules still work
    CHECK(
        engine.Eval(
            "import \"math\"\n"
            "import \"host\"\n"
            "let r = math.sqrt(9)\n"
            "let p = host.ping()\n"
        ) == InterpretResult::Ok
    );
    CHECK_EQ(AsNumber(*engine.GetGlobal("r")), 3.0);
    CHECK_EQ(AsString(*engine.GetGlobal("p")), Str("pong"));

    // File imports are blocked
    CHECK(engine.RunFile(mainPath) == InterpretResult::RuntimeError);
    CHECK(
        engine.FormatDiagnostics().find("File imports are disabled") !=
        Str::npos
    );

    fs::remove_all(dir);
}

TEST_CASE("ModuleBuilder::Fn and BindFn: C++ default arguments")
{
    koda::Engine engine{};

    engine.RegisterModule("mock_net")
        .Fn(
            "connect",
            [](Str host, i64 port = 80)
            { return fmt::format("{}:{}", host, port); }
        )
        .Fn(
            "sum3",
            [](i64 a, i64 b = 10, i64 c = 20) { return a + b + c; }
        )
        .Fn("answer", [](i64 x = 42) { return x; });

    engine.BindFn("add_off", [](i64 x, i64 off = 10) { return x + off; });

    auto res = engine.Eval(
        "import \"mock_net\"\n"
        "let c1 = mock_net.connect(\"localhost\")\n"
        "let c2 = mock_net.connect(\"localhost\", 8080)\n"
        "let s1 = mock_net.sum3(1)\n"
        "let s2 = mock_net.sum3(1, 2)\n"
        "let s3 = mock_net.sum3(1, 2, 3)\n"
        "let a0 = mock_net.answer()\n"
        "let a1 = mock_net.answer(7)\n"
        "let mapped = map([1, 2, 3], add_off)\n"
    );
    CHECK(res == InterpretResult::Ok);

    CHECK_EQ(AsString(*engine.GetGlobal("c1")), Str("localhost:80"));
    CHECK_EQ(AsString(*engine.GetGlobal("c2")), Str("localhost:8080"));
    CHECK_EQ(AsNumber(*engine.GetGlobal("s1")), 31.0);
    CHECK_EQ(AsNumber(*engine.GetGlobal("s2")), 23.0);
    CHECK_EQ(AsNumber(*engine.GetGlobal("s3")), 6.0);
    CHECK_EQ(AsNumber(*engine.GetGlobal("a0")), 42.0);
    CHECK_EQ(AsNumber(*engine.GetGlobal("a1")), 7.0);

    auto mapped = engine.GetGlobal("mapped");
    CHECK(mapped.has_value() && IsList(*mapped));
    const auto& elems = AsList(*mapped);
    CHECK_EQ(elems.size(), usize{ 3 });
    CHECK_EQ(AsNumber(elems[0]), 11.0);
    CHECK_EQ(AsNumber(elems[1]), 12.0);
    CHECK_EQ(AsNumber(elems[2]), 13.0);

    // Out-of-range arity errors
    CHECK(
        engine.Eval("mock_net.connect()") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("1..2 arguments") != Str::npos
    );

    CHECK(
        engine.Eval("mock_net.connect(\"h\", 1, 2)") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("1..2 arguments") != Str::npos
    );

    CHECK(
        engine.Eval("mock_net.answer(1, 2)") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("0..1 arguments") != Str::npos
    );

    // Wrong type and explicit nil must fail (not fall back to C++ default)
    CHECK(
        engine.Eval("mock_net.connect(\"h\", \"bad\")") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.Eval("mock_net.connect(\"h\", nil)") ==
        InterpretResult::RuntimeError
    );
}

TEST_CASE("ModuleBuilder::Fn and BindFn: Opt<T> parameters and returns")
{
    koda::Engine engine{};

    engine.RegisterModule("opt")
        .Fn(
            "tag_num",
            [](Str tag, Opt<i64> n)
            {
                if (!n)
                    return tag + ":none";
                return fmt::format("{}:{}", tag, *n);
            }
        )
        .Fn(
            "greet",
            [](Opt<Str> prefix) { return prefix.value_or("hello"); }
        )
        .Fn(
            "mid",
            [](Str a, Opt<i64> b, Str c)
            {
                return fmt::format(
                    "{}:{}:{}", a, b ? std::to_string(*b) : "none", c
                );
            }
        )
        .Fn(
            "mixed",
            [](Str a, Opt<i64> b, i64 c = 10)
            {
                return fmt::format(
                    "{}:{}:{}", a, b ? std::to_string(*b) : "none", c
                );
            }
        )
        .Fn(
            "opt_default",
            [](Str a, Opt<i64> b = 42)
            { return fmt::format("{}:{}", a, b ? std::to_string(*b) : "none"); }
        )
        .Fn(
            "sum_opts",
            [](Vec<Opt<i64>> items)
            {
                i64 total = 0;
                for (const auto& item : items)
                    total += item.value_or(0);
                return total;
            }
        )
        .Fn(
            "maybe_ok",
            [](bool ok) -> Opt<Str>
            {
                if (ok)
                    return Str("ok");
                return std::nullopt;
            }
        );

    auto res = engine.Eval(
        "import \"opt\"\n"
        "let t0 = opt.tag_num(\"a\")\n"
        "let t1 = opt.tag_num(\"a\", nil)\n"
        "let t2 = opt.tag_num(\"a\", 5)\n"
        "let g0 = opt.greet()\n"
        "let g1 = opt.greet(nil)\n"
        "let g2 = opt.greet(\"hi\")\n"
        "let m1 = opt.mid(\"x\", nil, \"z\")\n"
        "let m2 = opt.mid(\"x\", 3, \"z\")\n"
        "let x1 = opt.mixed(\"x\")\n"
        "let x2 = opt.mixed(\"x\", 7)\n"
        "let x3 = opt.mixed(\"x\", nil, 99)\n"
        "let d1 = opt.opt_default(\"k\")\n"
        "let d2 = opt.opt_default(\"k\", nil)\n"
        "let d3 = opt.opt_default(\"k\", 7)\n"
        "let vo = opt.sum_opts([1, nil, 3])\n"
        "let r1 = opt.maybe_ok(true)\n"
        "let r2 = opt.maybe_ok(false)\n"
    );
    CHECK(res == InterpretResult::Ok);

    CHECK_EQ(AsString(*engine.GetGlobal("t0")), Str("a:none"));
    CHECK_EQ(AsString(*engine.GetGlobal("t1")), Str("a:none"));
    CHECK_EQ(AsString(*engine.GetGlobal("t2")), Str("a:5"));

    CHECK_EQ(AsString(*engine.GetGlobal("g0")), Str("hello"));
    CHECK_EQ(AsString(*engine.GetGlobal("g1")), Str("hello"));
    CHECK_EQ(AsString(*engine.GetGlobal("g2")), Str("hi"));

    CHECK_EQ(AsString(*engine.GetGlobal("m1")), Str("x:none:z"));
    CHECK_EQ(AsString(*engine.GetGlobal("m2")), Str("x:3:z"));

    CHECK_EQ(AsString(*engine.GetGlobal("x1")), Str("x:none:10"));
    CHECK_EQ(AsString(*engine.GetGlobal("x2")), Str("x:7:10"));
    CHECK_EQ(AsString(*engine.GetGlobal("x3")), Str("x:none:99"));

    CHECK_EQ(AsString(*engine.GetGlobal("d1")), Str("k:42"));
    CHECK_EQ(AsString(*engine.GetGlobal("d2")), Str("k:none"));
    CHECK_EQ(AsString(*engine.GetGlobal("d3")), Str("k:7"));

    CHECK_EQ(AsNumber(*engine.GetGlobal("vo")), 4.0);

    CHECK_EQ(AsString(*engine.GetGlobal("r1")), Str("ok"));
    CHECK(IsNil(*engine.GetGlobal("r2")));

    // Wrong type for Opt<T> must fail, not silently become nullopt
    CHECK(
        engine.Eval("opt.tag_num(\"a\", \"bad\")") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.Eval("opt.sum_opts([1, \"bad\"])") ==
        InterpretResult::RuntimeError
    );

    // Arity checks
    CHECK(
        engine.Eval("opt.tag_num()") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("1..2 arguments") != Str::npos
    );
    CHECK(
        engine.Eval("opt.tag_num(\"a\", 1, 2)") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("1..2 arguments") != Str::npos
    );
    CHECK(
        engine.Eval("opt.greet(\"a\", \"b\")") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("0..1 arguments") != Str::npos
    );
    CHECK(
        engine.Eval("opt.mid(\"a\", \"b\")") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.Eval("opt.mixed()") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("1..3 arguments") != Str::npos
    );
    CHECK(
        engine.Eval("opt.mixed(\"a\", 1, 2, 3)") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("1..3 arguments") != Str::npos
    );
}

TEST_CASE("ModuleBuilder::Fn and BindFn: variadic Rest<T> parameters")
{
    koda::Engine engine{};

    engine.RegisterModule("var")
        .Fn(
            "count_vals",
            [](Rest<Value> args) { return static_cast<f64>(args.size()); }
        )
        .Fn(
            "join_min2",
            [](Str first, Str second, Rest<Str> more)
            {
                Str out = first + "/" + second;
                for (const auto& part : more)
                    out += "/" + part;
                return out;
            }
        )
        .Fn(
            "opt_rest",
            [](Str tag, Opt<i64> n, Rest<Str> extra)
            {
                Str out = fmt::format(
                    "{}:{}", tag, n ? std::to_string(*n) : "none"
                );
                for (const auto& s : extra)
                    out += "," + s;
                return out;
            }
        )
        .Fn(
            "def_rest",
            [](Str tag, i64 n = 10, Rest<Str> extra = {})
            {
                Str out = fmt::format("{}:{}", tag, n);
                for (const auto& s : extra)
                    out += "," + s;
                return out;
            }
        )
        .Fn(
            "sum_rest_opt",
            [](Rest<Opt<i64>> items)
            {
                i64 total = 0;
                for (const auto& item : items)
                    total += item.value_or(0);
                return total;
            }
        );

    auto res = engine.Eval(
        "import \"var\"\n"
        "let cv0 = var.count_vals()\n"
        "let cv1 = var.count_vals(42)\n"
        "let cv3 = var.count_vals(\"a\", true, nil)\n"
        "let j2 = var.join_min2(\"a\", \"b\")\n"
        "let j4 = var.join_min2(\"a\", \"b\", \"c\", \"d\")\n"
        "let o1 = var.opt_rest(\"t\")\n"
        "let o2 = var.opt_rest(\"t\", 5)\n"
        "let o4 = var.opt_rest(\"t\", nil, \"x\", \"y\")\n"
        "let d1 = var.def_rest(\"t\")\n"
        "let d2 = var.def_rest(\"t\", 7)\n"
        "let d4 = var.def_rest(\"t\", 7, \"p\", \"q\")\n"
        "let ro = var.sum_rest_opt(1, nil, 3)\n"
    );
    CHECK(res == InterpretResult::Ok);

    CHECK_EQ(AsNumber(*engine.GetGlobal("cv0")), 0.0);
    CHECK_EQ(AsNumber(*engine.GetGlobal("cv1")), 1.0);
    CHECK_EQ(AsNumber(*engine.GetGlobal("cv3")), 3.0);

    CHECK_EQ(AsString(*engine.GetGlobal("j2")), Str("a/b"));
    CHECK_EQ(AsString(*engine.GetGlobal("j4")), Str("a/b/c/d"));

    CHECK_EQ(AsString(*engine.GetGlobal("o1")), Str("t:none"));
    CHECK_EQ(AsString(*engine.GetGlobal("o2")), Str("t:5"));
    CHECK_EQ(AsString(*engine.GetGlobal("o4")), Str("t:none,x,y"));

    CHECK_EQ(AsString(*engine.GetGlobal("d1")), Str("t:10"));
    CHECK_EQ(AsString(*engine.GetGlobal("d2")), Str("t:7"));
    CHECK_EQ(AsString(*engine.GetGlobal("d4")), Str("t:7,p,q"));

    CHECK_EQ(AsNumber(*engine.GetGlobal("ro")), 4.0);

    // Too few arguments
    CHECK(
        engine.Eval("var.join_min2(\"only_one\")") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("at least 2 arguments") != Str::npos
    );
    CHECK(
        engine.Eval("var.opt_rest()") == InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("at least 1 arguments") != Str::npos
    );
    CHECK(
        engine.Eval("var.def_rest()") == InterpretResult::RuntimeError
    );
    CHECK(
        engine.FormatDiagnostics().find("at least 1 arguments") != Str::npos
    );

    // Wrong type inside Rest<T>
    CHECK(
        engine.Eval("var.join_min2(\"a\", \"b\", 123)") ==
        InterpretResult::RuntimeError
    );
    CHECK(
        engine.Eval("var.sum_rest_opt(1, \"bad\")") ==
        InterpretResult::RuntimeError
    );
}
