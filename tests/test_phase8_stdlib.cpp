#include "test_harness.hpp"

#include <filesystem>

namespace
{

struct TempDir
{
    std::filesystem::path root;

    explicit TempDir(StrView suffix)
        : root(
              std::filesystem::temp_directory_path() /
              fmt::format("koda_stdlib_test_{}", suffix)
          )
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
    }

    ~TempDir() { std::filesystem::remove_all(root); }
};

} // namespace

TEST_CASE("phase8: math stdlib module")
{
    auto out = test::RunSource(
        "import \"math\"\n"
        "print(math.pi > 3.14 && math.pi < 3.15)\n"
        "print(math.e > 2.71 && math.e < 2.72)\n"
        "print(math.sqrt(16))\n"
        "print(math.pow(2, 10))\n"
        "print(math.abs(-42))\n"
        "print(math.floor(3.9))\n"
        "print(math.ceil(3.1))\n"
        "print(math.round(3.6))\n"
        "print(math.hypot(3, 4))\n"
        "print(math.log10(1000))\n"
        "print(math.log2(8))\n"
        "print(math.cos(0))\n"
        "print(math.sin(0))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str("true\ntrue\n4\n1024\n42\n3\n4\n4\n5\n3\n3\n1\n0\n")
    );

    auto err = test::RunSource(
        "import \"math\"\n"
        "math.sqrt(\"nope\")\n"
    );
    CHECK(err.result == InterpretResult::RuntimeError);
}

TEST_CASE("phase8: math min, max, clamp, and lerp")
{
    auto out = test::RunSource(
        "import \"math\"\n"
        "print(math.min(7))\n"
        "print(math.min(3, -1, 5, 0))\n"
        "print(math.min(1.5, 1.25, 1.75))\n"
        "print(math.min(4, 4))\n"
        "print(math.max(-7))\n"
        "print(math.max(3, -1, 5, 0))\n"
        "print(math.max(-2.5, -1.25, -3))\n"
        "print(math.max(4, 4))\n"
        "print(math.clamp(-5, 0, 10))\n"
        "print(math.clamp(4, 0, 10))\n"
        "print(math.clamp(15, 0, 10))\n"
        "print(math.clamp(0, 0, 10))\n"
        "print(math.clamp(10, 0, 10))\n"
        "print(math.clamp(5, 3, 3))\n"
        "print(math.clamp(-10, -5, -1))\n"
        "print(math.lerp(10, 20, 0))\n"
        "print(math.lerp(10, 20, 1))\n"
        "print(math.lerp(10, 20, 0.5))\n"
        "print(math.lerp(0, 100, 0.25))\n"
        "print(math.lerp(20, 10, 0.25))\n"
        "print(math.lerp(-10, 10, 0.5))\n"
        "print(math.min(math.inf) == math.inf)\n"
        "print(math.min(-math.inf, 0) == -math.inf)\n"
        "print(math.is_nan(math.min(math.nan)))\n"
        "print(math.is_nan(math.min(1, math.nan, 2)))\n"
        "print(math.max(-math.inf) == -math.inf)\n"
        "print(math.max(math.inf, 0) == math.inf)\n"
        "print(math.is_nan(math.max(math.nan)))\n"
        "print(math.is_nan(math.max(1, math.nan, 2)))\n"
        "print(math.is_nan(math.clamp(math.nan, 0, 10)))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str("7\n-1\n1.25\n4\n"
            "-7\n5\n-1.25\n4\n"
            "0\n4\n10\n0\n10\n3\n-5\n"
            "10\n20\n15\n25\n17.5\n0\n"
            "true\ntrue\ntrue\ntrue\n"
            "true\ntrue\ntrue\ntrue\ntrue\n")
    );

    {
        auto err = test::RunSource("import \"math\"\nmath.min()\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining("min requires at least one argument")
        );
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.max()\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining("max requires at least one argument")
        );
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.min(1, \"bad\")\n");
        CHECK(err.result == InterpretResult::RuntimeError);
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.max(\"bad\")\n");
        CHECK(err.result == InterpretResult::RuntimeError);
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.clamp(5, 10, 0)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining(
            "low must be less than or equal to high"
        ));
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.clamp(5, 0)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.clamp(\"x\", 0, 10)\n"
        );
        CHECK(err.result == InterpretResult::RuntimeError);
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.lerp(0, 10, -0.1)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining("t must be between 0.0 and 1.0"));
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.lerp(0, 10, 1.1)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining("t must be between 0.0 and 1.0"));
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.lerp(0, 10)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
    }

    {
        auto err = test::RunSource("import \"math\"\nmath.lerp(0, \"10\", 0.5)\n"
        );
        CHECK(err.result == InterpretResult::RuntimeError);
    }

    {
        auto err =
            test::RunSource("import \"math\"\nmath.clamp(5, math.nan, 10)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining(
            "low must be less than or equal to high"
        ));
    }

    {
        auto err =
            test::RunSource("import \"math\"\nmath.clamp(5, 0, math.nan)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining(
            "low must be less than or equal to high"
        ));
    }

    {
        auto err =
            test::RunSource("import \"math\"\nmath.lerp(0, 10, math.nan)\n");
        CHECK(err.result == InterpretResult::RuntimeError);
        CHECK(err.HasDiagnosticContaining("t must be between 0.0 and 1.0"));
    }
}

TEST_CASE("phase8: random stdlib module")
{
    auto out = test::RunSource(
        "import \"random\"\n"
        "let r = random.random()\n"
        "print(r >= 0 && r < 1)\n"
        "let n = random.randint(5, 10)\n"
        "print(n >= 5 && n <= 10)\n"
        "let u = random.uniform(2.5, 5.5)\n"
        "print(u >= 2.5 && u <= 5.5)\n"
        "let xs = [10, 20, 30]\n"
        "let c = random.choice(xs)\n"
        "print(c == 10 || c == 20 || c == 30)\n"
        "random.shuffle(xs)\n"
        "print(len(xs))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("true\ntrue\ntrue\ntrue\n3\n"));

    auto badRange = test::RunSource(
        "import \"random\"\n"
        "random.randint(10, 5)\n"
    );
    CHECK(badRange.result == InterpretResult::RuntimeError);

    auto badUniform = test::RunSource(
        "import \"random\"\n"
        "random.uniform(5.0, 1.0)\n"
    );
    CHECK(badUniform.result == InterpretResult::RuntimeError);

    auto emptyChoice = test::RunSource(
        "import \"random\"\n"
        "random.choice([])\n"
    );
    CHECK(emptyChoice.result == InterpretResult::RuntimeError);
}

TEST_CASE("phase8: sys stdlib module")
{
    SourceFile source(
        "<test>",
        "import \"sys\"\n"
        "print(sys.args())\n"
        "print(sys.env(\"KODA_DEFINITELY_UNSET_ENV_VAR_99999\") == nil)\n"
    );
    DiagnosticEngine diagnostics{};
    Lexer lexer(source, diagnostics);
    Compiler compiler(diagnostics);
    auto script = compiler.Compile(lexer.Tokenize(), false);
    CHECK(script != nullptr);

    VM vm(diagnostics);
    Vec<Str> args{ "script.koda", "--flag", "42" };
    vm.SetArgs(args);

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
    CHECK_EQ(output, Str("[script.koda, --flag, 42]\ntrue\n"));
}

TEST_CASE("phase8: io stdlib text and binary file handles")
{
    TempDir dir("io");
    Str txtPath = (dir.root / "hello.txt").string();
    Str binPath = (dir.root / "data.bin").string();

    auto out = test::RunSource(fmt::format(
        "import \"io\"\n"
        "let wf = io.open(\"{0}\", \"w\")\n"
        "print(type(wf))\n"
        "print(io.is_open(wf))\n"
        "io.write_string(wf, \"line1\\nline2\")\n"
        "io.close(wf)\n"
        "print(io.is_open(wf))\n"
        "\n"
        "let rf = io.open(\"{0}\", \"r\")\n"
        "print(io.read_line(rf))\n"
        "print(io.read_string(rf))\n"
        "io.close(rf)\n"
        "\n"
        "import \"buffer\"\n"
        "let bf = io.open(\"{1}\", \"wb\")\n"
        "io.write_bytes(bf, buffer.from_string(\"Hi!\"))\n"
        "io.close(bf)\n"
        "\n"
        "let br = io.open(\"{1}\", \"rb\")\n"
        "let raw = io.read_bytes(br, 3)\n"
        "print(type(raw), raw[0], raw[1], raw[2])\n"
        "io.close(br)\n",
        txtPath, binPath
    ));

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str("File\ntrue\nfalse\nline1\nline2\nbuffer 72 105 33\n")
    );
}

TEST_CASE("phase8: io stdlib error handling")
{
    TempDir dir("io_err");
    Str txtPath = (dir.root / "sample.txt").string();

    // Invalid file mode
    {
        auto out = test::RunSource(fmt::format(
            "import \"io\"\n"
            "io.open(\"{}\", \"zzz\")\n",
            txtPath
        ));
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Invalid file mode"));
    }

    // Missing file
    {
        auto out = test::RunSource(fmt::format(
            "import \"io\"\n"
            "io.open(\"{}\", \"r\")\n",
            (dir.root / "does_not_exist.txt").string()
        ));
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Failed to open file"));
    }

    // Operations on a closed file
    {
        auto out = test::RunSource(fmt::format(
            "import \"io\"\n"
            "let f = io.open(\"{}\", \"w\")\n"
            "io.close(f)\n"
            "io.write_string(f, \"x\")\n",
            txtPath
        ));
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("File is closed"));
    }

    // Non-buffer passed to write_bytes
    {
        auto out = test::RunSource(fmt::format(
            "import \"io\"\n"
            "let f = io.open(\"{}\", \"wb\")\n"
            "io.write_bytes(f, [1, 2, 3])\n",
            txtPath
        ));
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("expects a buffer"));
    }

    // Wrong userdata argument type
    {
        auto out = test::RunSource(
            "import \"io\"\n"
            "io.close(123)\n"
        );
        CHECK(out.result == InterpretResult::RuntimeError);
        CHECK(out.HasDiagnosticContaining("Expected userdata"));
    }
}
