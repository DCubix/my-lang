#include "test_harness.hpp"

#include "koda/engine.hpp"

#include <filesystem>

namespace
{

struct CwdGuard
{
    std::filesystem::path original;

    CwdGuard() : original(std::filesystem::current_path()) {}
    ~CwdGuard()
    {
        std::error_code ec;
        std::filesystem::current_path(original, ec);
    }
};

struct TempDir
{
    std::filesystem::path root;

    explicit TempDir(StrView suffix)
        : root(
              std::filesystem::temp_directory_path() /
              fmt::format("koda_phase11_os_test_{}", suffix)
          )
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
    }

    ~TempDir() { std::filesystem::remove_all(root); }
};

} // namespace

TEST_CASE("phase11: os module basics")
{
    CwdGuard cwdGuard;
    TempDir tmp("chdir");
    Str targetDir = std::filesystem::canonical(tmp.root).string();

    Str code = fmt::format(
        "import \"os\"\n"
        "print(len(os.platform) > 0)\n"
        "print(os.time() > 1700000000)\n"
        "const t0 = clock()\n"
        "os.sleep(0.02)\n"
        "print(clock() - t0 >= 0.015)\n"
        "const orig = os.cwd()\n"
        "print(len(orig) > 0)\n"
        "os.chdir(\"{}\")\n"
        "print(os.cwd() == \"{}\")\n"
        "os.chdir(orig)\n"
        "print(os.cwd() == orig)\n",
        targetDir, targetDir
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "true\n"
            "true\n"
            "true\n"
            "true\n"
            "true\n"
            "true\n"
        )
    );
}

TEST_CASE("phase11: os module errors and sandboxing")
{
    auto badChdir = test::RunSource(
        "import \"os\"\n"
        "os.chdir(\"/this/directory/definitely/does/not/exist/koda\")\n"
    );
    CHECK(badChdir.result == InterpretResult::RuntimeError);

    auto negSleep = test::RunSource(
        "import \"os\"\n"
        "os.sleep(-1)\n"
    );
    CHECK(negSleep.result == InterpretResult::RuntimeError);

    auto zeroSleep = test::RunSource(
        "import \"os\"\n"
        "os.sleep(0)\n"
    );
    CHECK(zeroSleep.result == InterpretResult::RuntimeError);

    auto nanSleep = test::RunSource(
        "import \"os\"\n"
        "import \"math\"\n"
        "os.sleep(math.nan)\n"
    );
    CHECK(nanSleep.result == InterpretResult::RuntimeError);

    auto infSleep = test::RunSource(
        "import \"os\"\n"
        "import \"math\"\n"
        "os.sleep(math.inf)\n"
    );
    CHECK(infSleep.result == InterpretResult::RuntimeError);

    Engine engine;
    engine.SetDiagnosticSink([](StrView) {});
    engine.DisableModule("os");

    CHECK(engine.Eval("import \"os\"\n") == InterpretResult::RuntimeError);
}
