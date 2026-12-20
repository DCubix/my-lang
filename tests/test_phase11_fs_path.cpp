#include "test_harness.hpp"

#include "koda/engine.hpp"

#include <filesystem>

namespace
{

struct TempDir
{
    std::filesystem::path root;

    explicit TempDir(StrView suffix)
        : root(
              std::filesystem::temp_directory_path() /
              fmt::format("koda_phase11_test_{}", suffix)
          )
    {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
    }

    ~TempDir() { std::filesystem::remove_all(root); }
};

} // namespace

TEST_CASE("phase11: path module basics")
{
    auto out = test::RunSource(
        "import \"path\"\n"
        "print(len(path.sep) == 1)\n"
        "print(path.join(\"a\", \"b\", \"c.koda\"))\n"
        "print(path.dirname(\"/usr/local/bin/koda\"))\n"
        "print(path.basename(\"/usr/local/bin/koda.txt\"))\n"
        "print(path.ext(\"/usr/local/bin/koda.txt\"))\n"
        "print(path.ext(\"/usr/local/bin/koda\"))\n"
        "print(path.stem(\"/usr/local/bin/koda.txt\"))\n"
        "print(path.normalize(\"a/b/../c/./d.koda\"))\n"
        "const absPath = path.abs(\"hello.koda\")\n"
        "print(path.basename(absPath))\n"
        "print(len(absPath) > len(\"hello.koda\"))\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "true\n"
            "a/b/c.koda\n"
            "/usr/local/bin\n"
            "koda.txt\n"
            ".txt\n"
            "\n"
            "koda\n"
            "a/c/d.koda\n"
            "hello.koda\n"
            "true\n"
        )
    );
}

TEST_CASE("phase11: path module errors")
{
    auto tooFew = test::RunSource(
        "import \"path\"\n"
        "path.join(\"only_one\")\n"
    );
    CHECK(tooFew.result == InterpretResult::RuntimeError);

    auto zeroArgs = test::RunSource(
        "import \"path\"\n"
        "path.join()\n"
    );
    CHECK(zeroArgs.result == InterpretResult::RuntimeError);

    auto badType = test::RunSource(
        "import \"path\"\n"
        "path.join(\"a\", 42)\n"
    );
    CHECK(badType.result == InterpretResult::RuntimeError);

    auto badDirname = test::RunSource(
        "import \"path\"\n"
        "path.dirname(123)\n"
    );
    CHECK(badDirname.result == InterpretResult::RuntimeError);
}

TEST_CASE("phase11: fs module file and directory operations")
{
    TempDir tmp("ops");
    Str rootStr = tmp.root.string();

    Str code = fmt::format(
        "import \"fs\"\n"
        "import \"path\"\n"
        "const root = \"{}\"\n"
        "const nested = path.join(root, \"a\", \"b\")\n"
        "print(fs.exists(nested))\n"
        "print(fs.is_dir(nested))\n"
        "print(fs.is_file(nested))\n"
        "print(fs.mkdir(nested))\n"
        "print(fs.mkdir(nested))\n"
        "print(fs.exists(nested))\n"
        "print(fs.is_dir(nested))\n"
        "print(fs.is_file(nested))\n"
        "const f1 = path.join(nested, \"z.txt\")\n"
        "const f2 = path.join(nested, \"a.txt\")\n"
        "fs.write_file(f1, \"hello koda\")\n"
        "fs.write_file(f2, \"\")\n"
        "print(fs.is_file(f1))\n"
        "print(fs.is_dir(f1))\n"
        "print(fs.read_file(f1))\n"
        "print(len(fs.read_file(f2)))\n"
        "print(fs.list_dir(nested))\n"
        "const copied = path.join(nested, \"m.txt\")\n"
        "fs.copy(f1, copied)\n"
        "print(fs.read_file(copied))\n"
        "const renamed = path.join(nested, \"b.txt\")\n"
        "fs.rename(copied, renamed)\n"
        "print(fs.exists(copied))\n"
        "print(fs.list_dir(nested))\n"
        "print(fs.remove(f2))\n"
        "print(fs.exists(f2))\n"
        "const removedCount = fs.remove_all(path.join(root, \"a\"))\n"
        "print(removedCount >= 4)\n"
        "print(fs.exists(path.join(root, \"a\")))\n"
        "print(len(fs.current_dir()) > 0)\n",
        rootStr
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false\n"
            "false\n"
            "false\n"
            "true\n"
            "false\n"
            "true\n"
            "true\n"
            "false\n"
            "true\n"
            "false\n"
            "hello koda\n"
            "0\n"
            "[a.txt, z.txt]\n"
            "hello koda\n"
            "false\n"
            "[a.txt, b.txt, z.txt]\n"
            "true\n"
            "false\n"
            "true\n"
            "false\n"
            "true\n"
        )
    );
}

TEST_CASE("phase11: fs module error cases and sandboxing")
{
    TempDir tmp("errors");
    Str rootStr = tmp.root.string();

    auto readMissing = test::RunSource(
        fmt::format(
            "import \"fs\"\n"
            "fs.read_file(\"{}/does_not_exist.txt\")\n",
            rootStr
        )
    );
    CHECK(readMissing.result == InterpretResult::RuntimeError);

    auto readDir = test::RunSource(
        fmt::format(
            "import \"fs\"\n"
            "fs.read_file(\"{}\")\n",
            rootStr
        )
    );
    CHECK(readDir.result == InterpretResult::RuntimeError);

    auto writeBadDir = test::RunSource(
        fmt::format(
            "import \"fs\"\n"
            "fs.write_file(\"{}/no_such_dir/file.txt\", \"hi\")\n",
            rootStr
        )
    );
    CHECK(writeBadDir.result == InterpretResult::RuntimeError);

    auto listMissing = test::RunSource(
        fmt::format(
            "import \"fs\"\n"
            "fs.list_dir(\"{}/missing_dir\")\n",
            rootStr
        )
    );
    CHECK(listMissing.result == InterpretResult::RuntimeError);

    auto copyMissing = test::RunSource(
        fmt::format(
            "import \"fs\"\n"
            "fs.copy(\"{}/nope.txt\", \"{}/dst.txt\")\n",
            rootStr, rootStr
        )
    );
    CHECK(copyMissing.result == InterpretResult::RuntimeError);

    auto renameMissing = test::RunSource(
        fmt::format(
            "import \"fs\"\n"
            "fs.rename(\"{}/nope.txt\", \"{}/dst.txt\")\n",
            rootStr, rootStr
        )
    );
    CHECK(renameMissing.result == InterpretResult::RuntimeError);

    // Disabling fs via Engine sandbox blocks import "fs" while path still works
    Engine engine;
    Str captured;
    engine.SetOutputSink([&](StrView s) { captured += s; });
    engine.SetDiagnosticSink([](StrView) {});
    engine.DisableModule("fs");

    CHECK(
        engine.Eval("import \"path\"\nprint(path.basename(\"/a/b.txt\"))\n") ==
        InterpretResult::Ok
    );
    CHECK_EQ(captured, Str("b.txt\n"));

    CHECK(
        engine.Eval("import \"fs\"\n") == InterpretResult::RuntimeError
    );
}
