#include "test_harness.hpp"

#include "koda/engine.hpp"

#include <iostream>
#include <sstream>

namespace
{

struct StreamRedirect
{
    std::ios& stream;
    std::streambuf* saved;

    StreamRedirect(std::ios& target, std::streambuf* replacement)
        : stream(target), saved(target.rdbuf(replacement))
    {
        stream.clear();
    }

    ~StreamRedirect()
    {
        stream.rdbuf(saved);
        stream.clear();
    }
};

} // namespace

TEST_CASE("phase11: input() with prompt, multiple lines, and EOF")
{
    std::istringstream fakeIn("Alice\n42\n");
    StreamRedirect redirectIn(std::cin, fakeIn.rdbuf());

    Engine engine;
    Str captured;
    engine.SetOutputSink([&](StrView s) { captured += s; });
    engine.SetDiagnosticSink([](StrView) {});

    auto res = engine.Eval(
        "const a = input(\"Name: \")\n"
        "const b = input()\n"
        "const c = input()\n"
        "print(a)\n"
        "print(b)\n"
        "print(c == nil)\n"
    );

    CHECK(res == InterpretResult::Ok);
    CHECK_EQ(captured, Str("Name: Alice\n42\ntrue\n"));
}

TEST_CASE("phase11: input() arity error")
{
    auto err = test::RunSource("input(\"a\", \"b\")\n");
    CHECK(err.result == InterpretResult::RuntimeError);
}

TEST_CASE("phase11: io.stdin, io.stdout, and io.stderr")
{
    std::istringstream fakeIn("first line\nsecond line\n");
    std::ostringstream fakeOut;
    std::ostringstream fakeErr;

    StreamRedirect redirectIn(std::cin, fakeIn.rdbuf());
    StreamRedirect redirectOut(std::cout, fakeOut.rdbuf());
    StreamRedirect redirectErr(std::cerr, fakeErr.rdbuf());

    Engine engine;
    Str sinkOut;
    engine.SetOutputSink([&](StrView s) { sinkOut += s; });
    engine.SetDiagnosticSink([](StrView) {});

    auto res = engine.Eval(
        "import \"io\"\n"
        "import \"buffer\"\n"
        "print(io.is_open(io.stdin))\n"
        "print(io.is_open(io.stdout))\n"
        "print(io.is_open(io.stderr))\n"
        "const l1 = io.read_line(io.stdin)\n"
        "const rest = io.read_string(io.stdin)\n"
        "const eof = io.read_line(io.stdin)\n"
        "print(l1)\n"
        "print(rest)\n"
        "print(eof == nil)\n"
        "io.write_string(io.stdout, \"out-text\")\n"
        "io.write_string(io.stderr, \"err-text\")\n"
        "io.write_bytes(io.stderr, buffer.from_string(\"!\"))\n"
    );

    CHECK(res == InterpretResult::Ok);
    CHECK_EQ(
        sinkOut,
        Str("true\ntrue\ntrue\nfirst line\nsecond line\n\ntrue\n")
    );
    CHECK_EQ(fakeOut.str(), Str("out-text"));
    CHECK_EQ(fakeErr.str(), Str("err-text!"));
}

TEST_CASE("phase11: standard stream error guards")
{
    auto closeStdin = test::RunSource(
        "import \"io\"\n"
        "io.close(io.stdin)\n"
    );
    CHECK(closeStdin.result == InterpretResult::RuntimeError);

    auto closeStderr = test::RunSource(
        "import \"io\"\n"
        "io.close(io.stderr)\n"
    );
    CHECK(closeStderr.result == InterpretResult::RuntimeError);

    auto writeStdin = test::RunSource(
        "import \"io\"\n"
        "io.write_string(io.stdin, \"nope\")\n"
    );
    CHECK(writeStdin.result == InterpretResult::RuntimeError);

    auto readStderr = test::RunSource(
        "import \"io\"\n"
        "io.read_line(io.stderr)\n"
    );
    CHECK(readStderr.result == InterpretResult::RuntimeError);

    auto readStdout = test::RunSource(
        "import \"io\"\n"
        "io.read_string(io.stdout)\n"
    );
    CHECK(readStdout.result == InterpretResult::RuntimeError);
}
