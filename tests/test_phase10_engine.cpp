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
