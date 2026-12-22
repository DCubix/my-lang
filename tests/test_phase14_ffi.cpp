#include "test_harness.hpp"

#include "koda/ffi.hpp"

namespace
{

constexpr const char* kSystemLib =
#if defined(KODA_OS_LINUX)
    "libm.so.6";
#elif defined(KODA_OS_MACOS)
    "libSystem.B.dylib";
#elif defined(KODA_OS_WINDOWS)
    "kernel32.dll";
#endif

constexpr const char* kSystemSym =
#if defined(KODA_OS_WINDOWS)
    "GetTickCount";
#else
    "sin";
#endif

} // namespace

TEST_CASE("phase14: ffi open, lookup, and close lifecycle")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let lib = ffi.open(\"{0}\")\n"
        "let sym = ffi.lookup(lib, \"{1}\")\n"
        "// Closing while a symbol is alive must fail\n"
        "let busy = catch ffi.close(lib)\n"
        "print(busy.ok)\n"
        "// Once the symbol is released, close succeeds\n"
        "sym = nil\n"
        "let closed = catch ffi.close(lib)\n"
        "print(closed.ok)\n"
        "// Subsequent lookup on a closed library fails\n"
        "let after_close = catch ffi.lookup(lib, \"{1}\")\n"
        "print(after_close.ok)\n"
        "// Closing an already closed library is idempotent\n"
        "let close_again = catch ffi.close(lib)\n"
        "print(close_again.ok)\n",
        kSystemLib, kSystemSym
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false\n"
            "true\n"
            "false\n"
            "true\n"
        )
    );
}

TEST_CASE("phase14: ffi symbol keeps library alive after library handle dropped")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let lib = ffi.open(\"{0}\")\n"
        "let sym = ffi.lookup(lib, \"{1}\")\n"
        "lib = nil\n"
        "print(sym != nil)\n",
        kSystemLib, kSystemSym
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(out.output, Str("true\n"));
}

TEST_CASE("phase14: ffi open and lookup errors")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let bad_lib = catch ffi.open(\"koda_nonexistent_library_98765.so\")\n"
        "print(bad_lib.ok)\n"
        "print(len(bad_lib.error) > 0)\n"
        "let lib = ffi.open(\"{0}\")\n"
        "let bad_sym = catch ffi.lookup(lib, \"koda_definitely_missing_sym\")\n"
        "print(bad_sym.ok)\n"
        "print(len(bad_sym.error) > 0)\n",
        kSystemLib
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false\n"
            "true\n"
            "false\n"
            "true\n"
        )
    );
}

TEST_CASE("phase14: ffi type errors on wrong handle types")
{
    auto badClose = test::RunSource(
        "import \"ffi\"\n"
        "ffi.close(123)\n"
    );
    CHECK(badClose.result == InterpretResult::RuntimeError);

    auto badLookup = test::RunSource(
        "import \"ffi\"\n"
        "ffi.lookup(\"not_a_lib\", \"sin\")\n"
    );
    CHECK(badLookup.result == InterpretResult::RuntimeError);
}
