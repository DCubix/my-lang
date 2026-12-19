#include "test_harness.hpp"

#include <filesystem>
#include <fstream>

namespace
{

struct TempModDir
{
    std::filesystem::path root;

    explicit TempModDir(StrView suffix)
        : root(
              std::filesystem::temp_directory_path() /
              fmt::format("koda_phase9_mod_{}", suffix)
          )
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
    }

    ~TempModDir() { std::filesystem::remove_all(root); }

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

TEST_CASE("Phase 9: Circular import a -> b -> a reports clear error")
{
    TempModDir dir("cycle_ab");
    dir.WriteFile("b.koda", "import \"./a.koda\"\nconst B = 2\n");
    dir.WriteFile("a.koda", "import \"./b.koda\"\nconst A = 1\n");
    auto mainPath = dir.WriteFile("main.koda", "import \"./a.koda\"\n");

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Circular import detected"));
    CHECK(out.HasDiagnosticContaining("a.koda"));
    CHECK(out.HasDiagnosticContaining("b.koda"));
}

TEST_CASE("Phase 9: Circular import involving main script is detected")
{
    TempModDir dir("cycle_main");
    dir.WriteFile("child.koda", "import \"./main.koda\"\n");
    auto mainPath = dir.WriteFile("main.koda", "import \"./child.koda\"\n");

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Circular import detected"));
    CHECK(out.HasDiagnosticContaining("main.koda"));
}

TEST_CASE("Phase 9: Self-import is detected as circular")
{
    TempModDir dir("cycle_self");
    auto mainPath = dir.WriteFile("self.koda", "import \"./self.koda\"\n");

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::RuntimeError);
    CHECK(out.HasDiagnosticContaining("Circular import detected"));
}

TEST_CASE("Phase 9: Diamond dependency is NOT a circular import")
{
    TempModDir dir("diamond");
    dir.WriteFile(
        "shared.koda",
        "print(\"init shared\")\n"
        "const VAL = 10\n"
    );
    dir.WriteFile(
        "left.koda",
        "import \"./shared.koda\"\n"
        "const L = shared.VAL + 1\n"
    );
    dir.WriteFile(
        "right.koda",
        "import \"./shared.koda\"\n"
        "const R = shared.VAL + 2\n"
    );
    auto mainPath = dir.WriteFile(
        "main.koda",
        "import \"./left.koda\"\n"
        "import \"./right.koda\"\n"
        "print(left.L + right.R)\n"
    );

    auto out = RunFile(mainPath);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("init shared\n23\n"));
}

TEST_CASE("Phase 9: Module private _symbols work internally but fail externally")
{
    TempModDir dir("privacy");
    dir.WriteFile(
        "secret.koda",
        "const _key = 40\n"
        "fn _addTwo(x) { return x + 2 }\n"
        "fn answer() { return _addTwo(_key) }\n"
    );

    {
        auto p = dir.WriteFile(
            "ok.koda",
            "import \"./secret.koda\"\n"
            "print(secret.answer())\n"
        );
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::Ok);
        CHECK_EQ(out.output, Str("42\n"));
    }

    {
        auto p = dir.WriteFile(
            "bad_var.koda",
            "import \"./secret.koda\"\n"
            "print(secret._key)\n"
        );
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("private symbol '_key'"));
    }

    {
        auto p = dir.WriteFile(
            "bad_fn.koda",
            "import \"./secret.koda\"\n"
            "print(secret._addTwo(1))\n"
        );
        auto out = RunFile(p);
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("private symbol '_addTwo'"));
    }
}
