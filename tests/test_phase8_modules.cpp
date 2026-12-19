#include "test_harness.hpp"
#include "koda/native_binder.hpp"

#include <filesystem>
#include <fstream>

namespace
{

struct TempModuleDir
{
    std::filesystem::path root;

    explicit TempModuleDir(StrView suffix)
        : root(
              std::filesystem::temp_directory_path() /
              fmt::format("koda_mod_test_{}", suffix)
          )
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
    }

    ~TempModuleDir() { std::filesystem::remove_all(root); }

    std::filesystem::path WriteFile(StrView relPath, StrView content) const
    {
        auto full = root / relPath;
        std::filesystem::create_directories(full.parent_path());
        std::ofstream ofs(full);
        ofs << content;
        return full;
    }
};

test::RunOutcome RunFile(const std::filesystem::path& filePath)
{
    test::RunOutcome out{};
    std::ifstream ifs(filePath);
    Str content(
        (std::istreambuf_iterator<char>(ifs)),
        std::istreambuf_iterator<char>()
    );
    SourceFile source(filePath.string(), std::move(content));
    DiagnosticEngine diagnostics{};

    Lexer lexer(source, diagnostics);
    auto tokens = lexer.Tokenize();
    if (diagnostics.HasErrors())
    {
        out.lexError = true;
        out.result = InterpretResult::CompileError;
        out.diagnostics = diagnostics.Diagnostics();
        return out;
    }

    Compiler compiler(diagnostics);
    auto script = compiler.Compile(tokens, false);
    if (!script || diagnostics.HasErrors())
    {
        out.compileError = true;
        out.result = InterpretResult::CompileError;
        out.diagnostics = diagnostics.Diagnostics();
        return out;
    }

    int pipeFd[2];
    if (pipe(pipeFd) != 0)
    {
        throw std::runtime_error("pipe() failed in test harness");
    }

    std::fflush(stdout);
    int savedStdout = dup(STDOUT_FILENO);
    dup2(pipeFd[1], STDOUT_FILENO);
    close(pipeFd[1]);

    VM vm(diagnostics);
    out.result = vm.Interpret(script, source.GetPath());

    std::fflush(stdout);
    dup2(savedStdout, STDOUT_FILENO);
    close(savedStdout);

    char buf[4096];
    ssize_t n = 0;
    while ((n = read(pipeFd[0], buf, sizeof(buf))) > 0)
    {
        out.output.append(buf, static_cast<usize>(n));
    }
    close(pipeFd[0]);

    out.diagnostics = diagnostics.Diagnostics();
    return out;
}

} // namespace

TEST_CASE("phase8: basic module import, functions, constants, and structs")
{
    TempModuleDir dir("basic");
    dir.WriteFile(
        "helper.koda",
        "const FACTOR = 10\n"
        "struct Pair { a, b }\n"
        "fn scaleAdd(x, y) {\n"
        "    return (x + y) * FACTOR\n"
        "}\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./helper.koda\"\n"
        "print(helper.FACTOR)\n"
        "print(helper.scaleAdd(2, 3))\n"
        "let p = helper.Pair(4, 5)\n"
        "print(p.a + p.b)\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("10\n50\n9\n"));
}

TEST_CASE("phase8: import with alias and without extension")
{
    TempModuleDir dir("alias");
    dir.WriteFile(
        "utils.koda",
        "fn double(n) { return n * 2 }\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./utils\" as u\n"
        "print(u.double(21))\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("42\n"));
}

TEST_CASE("phase8: module caching executes top-level code only once")
{
    TempModuleDir dir("cache");
    dir.WriteFile(
        "counter.koda",
        "print(\"loaded\")\n"
        "let n = 0\n"
        "fn next() {\n"
        "    n += 1\n"
        "    return n\n"
        "}\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./counter.koda\"\n"
        "import \"./counter\" as c2\n"
        "print(counter.next())\n"
        "print(c2.next())\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("loaded\n1\n2\n"));
}

TEST_CASE("phase8: module globals are isolated from importer globals")
{
    TempModuleDir dir("isolation");
    dir.WriteFile(
        "mod_a.koda",
        "let x = 99\n"
        "fn getX() { return x }\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "let x = 1\n"
        "import \"./mod_a.koda\"\n"
        "print(x)\n"
        "print(mod_a.x)\n"
        "print(mod_a.getX())\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("1\n99\n99\n"));
}

TEST_CASE("phase8: nested relative imports resolve relative to importer")
{
    TempModuleDir dir("nested");
    dir.WriteFile(
        "sub/leaf.koda",
        "const VAL = 7\n"
    );
    dir.WriteFile(
        "sub/mid.koda",
        "import \"./leaf.koda\"\n"
        "fn get() { return leaf.VAL * 3 }\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./sub/mid.koda\"\n"
        "print(mid.get())\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("21\n"));
}

TEST_CASE("phase8: local scoped import binds module in local scope")
{
    TempModuleDir dir("local");
    dir.WriteFile(
        "tiny.koda",
        "const K = 123\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "fn run() {\n"
        "    import \"./tiny.koda\" as t\n"
        "    return t.K\n"
        "}\n"
        "print(run())\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("123\n"));
}

TEST_CASE("phase8: circular imports do not infinitely recurse")
{
    TempModuleDir dir("circular");
    dir.WriteFile(
        "b.koda",
        "import \"./a.koda\"\n"
        "const B_VAL = 2\n"
    );
    dir.WriteFile(
        "a.koda",
        "const A_VAL = 1\n"
        "import \"./b.koda\"\n"
        "fn sum() { return A_VAL + b.B_VAL }\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./a.koda\"\n"
        "print(a.sum())\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Circular import detected"));
}

TEST_CASE("phase8: module import error cases")
{
    TempModuleDir dir("errors");
    dir.WriteFile("good.koda", "const X = 1\n");
    dir.WriteFile("broken.koda", "let = \n");

    {
        auto p = dir.WriteFile("missing.koda", "import \"./nope.koda\"\n");
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Failed to open module"));
    }

    {
        auto p = dir.WriteFile(
            "bad_export.koda",
            "import \"./good.koda\"\n"
            "print(good.MISSING)\n"
        );
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("no export named"));
    }

    {
        auto p = dir.WriteFile(
            "mutate_mod.koda",
            "import \"./good.koda\"\n"
            "good.X = 2\n"
        );
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Cannot modify a module"));
    }

    {
        auto p = dir.WriteFile(
            "reassign_binding.koda",
            "import \"./good.koda\"\n"
            "good = 42\n"
        );
        auto out = RunFile(p);
        CHECK(out.compileError);
    }

    {
        auto p = dir.WriteFile("bad_mod.koda", "import \"./broken.koda\"\n");
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Failed to compile module"));
    }
}

TEST_CASE("phase8: ModuleBuilder and BindNative template marshalling")
{
    SourceFile source(
        "<test>",
        "import \"demo\"\n"
        "print(demo.VERSION)\n"
        "print(demo.zero())\n"
        "print(demo.add(3, 4))\n"
        "print(demo.greet(\"koda\"))\n"
        "print(demo.noop())\n"
        "print(demo.safeDiv(10, 2))\n"
    );
    DiagnosticEngine diagnostics{};
    Lexer lexer(source, diagnostics);
    auto tokens = lexer.Tokenize();
    Compiler compiler(diagnostics);
    auto script = compiler.Compile(tokens, false);
    CHECK(script != nullptr);

    VM vm(diagnostics);
    vm.RegisterModule("demo")
        .Const("VERSION", MakeObject<String>("1.0"))
        .Fn("zero", []() -> i64 { return 42; })
        .Fn("add", [](f64 a, f64 b) -> f64 { return a + b; })
        .Fn("greet", [](Str s) -> Str { return "hi " + s; })
        .Fn("noop", []() {})
        .Fn("safeDiv", [](f64 a, f64 b) -> std::expected<f64, Str> {
            if (b == 0)
                return std::unexpected(Str("div by zero"));
            return a / b;
        });

    int pipeFd[2];
    CHECK(pipe(pipeFd) == 0);
    std::fflush(stdout);
    int savedStdout = dup(STDOUT_FILENO);
    dup2(pipeFd[1], STDOUT_FILENO);
    close(pipeFd[1]);

    auto res = vm.Interpret(script);

    std::fflush(stdout);
    dup2(savedStdout, STDOUT_FILENO);
    close(savedStdout);

    Str output;
    char buf[4096];
    ssize_t n = 0;
    while ((n = read(pipeFd[0], buf, sizeof(buf))) > 0)
        output.append(buf, static_cast<usize>(n));
    close(pipeFd[0]);

    CHECK(res == InterpretResult::Ok);
    CHECK_EQ(output, Str("1.0\n42\n7\nhi koda\nnil\n5\n"));

    // Verify expected<T, Str> error propagation + type/arity checks
    SourceFile errSrc("<test>", "import \"demo\"\ndemo.safeDiv(1, 0)\n");
    DiagnosticEngine errDiag{};
    Lexer errLex(errSrc, errDiag);
    Compiler errComp(errDiag);
    auto errScript = errComp.Compile(errLex.Tokenize(), false);
    VM errVm(errDiag);
    errVm.RegisterModule("demo").Fn(
        "safeDiv",
        [](f64 a, f64 b) -> std::expected<f64, Str>
        {
            if (b == 0)
                return std::unexpected(Str("div by zero"));
            return a / b;
        }
    );
    CHECK(errVm.Interpret(errScript) == InterpretResult::RuntimeError);
    CHECK(!errDiag.Diagnostics().empty());
    CHECK(errDiag.Diagnostics()[0].message.find("div by zero") != Str::npos);
}
