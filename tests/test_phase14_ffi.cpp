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

constexpr const char* kLibC =
#if defined(KODA_OS_LINUX)
    "libc.so.6";
#elif defined(KODA_OS_MACOS)
    "libSystem.B.dylib";
#elif defined(KODA_OS_WINDOWS)
    "ucrtbase.dll";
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

TEST_CASE("phase14: ffi bind and call math and libc functions")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let libm = ffi.open(\"{0}\")\n"
        "let libc = ffi.open(\"{1}\")\n"
        "let sin_fn = ffi.bind(ffi.lookup(libm, \"sin\"), \"f64\", [\"f64\"])\n"
        "let cos_fn = ffi.bind(ffi.lookup(libm, \"cos\"), \"f64\", [\"f64\"])\n"
        "let pow_fn = ffi.bind(ffi.lookup(libm, \"pow\"), \"f64\", [\"f64\", \"f64\"])\n"
        "print(sin_fn(0.0))\n"
        "print(cos_fn(0.0))\n"
        "print(pow_fn(2.0, 10.0))\n"
        "let strlen_fn = ffi.bind(ffi.lookup(libc, \"strlen\"), \"u64\", [\"cstr\"])\n"
        "let strcmp_fn = ffi.bind(ffi.lookup(libc, \"strcmp\"), \"i32\", [\"cstr\", \"cstr\"])\n"
        "let abs_fn = ffi.bind(ffi.lookup(libc, \"abs\"), \"i32\", [\"i32\"])\n"
        "let getenv_fn = ffi.bind(ffi.lookup(libc, \"getenv\"), \"cstr\", [\"cstr\"])\n"
        "print(strlen_fn(\"hello koda\"))\n"
        "print(strcmp_fn(\"abc\", \"abc\"))\n"
        "print(strcmp_fn(\"a\", \"b\") < 0)\n"
        "print(abs_fn(-42))\n"
        "print(getenv_fn(\"KODA_DEFINITELY_UNSET_ENV_VAR_99999\") == nil)\n",
        kSystemLib, kLibC
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "0\n"
            "1\n"
            "1024\n"
            "10\n"
            "0\n"
            "true\n"
            "42\n"
            "true\n"
        )
    );
}

TEST_CASE("phase14: ffi pointer roundtrip and void return (malloc/free)")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let libc = ffi.open(\"{0}\")\n"
        "let malloc_fn = ffi.bind(ffi.lookup(libc, \"malloc\"), \"ptr\", [\"u64\"])\n"
        "let free_fn = ffi.bind(ffi.lookup(libc, \"free\"), \"void\", [\"ptr\"])\n"
        "let p = malloc_fn(32)\n"
        "print(p != nil)\n"
        "print(free_fn(p) == nil)\n"
        "print(free_fn(nil) == nil)\n",
        kLibC
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "true\n"
            "true\n"
            "true\n"
        )
    );
}

TEST_CASE("phase14: ffi bound function keeps library alive and blocks close")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let libm = ffi.open(\"{0}\")\n"
        "let sym = ffi.lookup(libm, \"pow\")\n"
        "let pow_fn = ffi.bind(sym, \"f64\", [\"f64\", \"f64\"])\n"
        "sym = nil\n"
        "// Bound function still holds SharedLib, so close must fail\n"
        "let busy = catch ffi.close(libm)\n"
        "print(busy.ok)\n"
        "// Dropping libm still leaves pow_fn valid and callable\n"
        "libm = nil\n"
        "print(pow_fn(3.0, 4.0))\n",
        kSystemLib
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false\n"
            "81\n"
        )
    );
}

TEST_CASE("phase14: ffi bind and invocation error cases")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let libc = ffi.open(\"{0}\")\n"
        "let free_sym = ffi.lookup(libc, \"free\")\n"
        "// Unknown return or argument type\n"
        "let bad_ret = catch ffi.bind(free_sym, \"bogus\", [\"ptr\"])\n"
        "print(bad_ret.ok)\n"
        "let bad_arg_type = catch ffi.bind(free_sym, \"void\", [\"bogus\"])\n"
        "print(bad_arg_type.ok)\n"
        "// void is not allowed as an argument type\n"
        "let void_arg = catch ffi.bind(free_sym, \"void\", [\"void\"])\n"
        "print(void_arg.ok)\n"
        "// Wrong arity when calling bound function\n"
        "let free_fn = ffi.bind(free_sym, \"void\", [\"ptr\"])\n"
        "let bad_arity = catch free_fn()\n"
        "print(bad_arity.ok)\n"
        "// Wrong userdata type passed for ptr must fail cleanly (not crash)\n"
        "let wrong_ud = catch free_fn(libc)\n"
        "print(wrong_ud.ok)\n"
        "// Wrong type passed for cstr\n"
        "let strlen_fn = ffi.bind(ffi.lookup(libc, \"strlen\"), \"u64\", [\"cstr\"])\n"
        "let wrong_str = catch strlen_fn(123)\n"
        "print(wrong_str.ok)\n",
        kLibC
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
        )
    );
}

TEST_CASE("phase14: ffi struct_type, sizeof, and padding")
{
    Str code =
        "import \"ffi\"\n"
        "const Color = ffi.struct_type(\"Color\", [\n"
        "    [\"r\", \"u8\"], [\"g\", \"u8\"], [\"b\", \"u8\"], [\"a\", \"u8\"]\n"
        "])\n"
        "const Padded = ffi.struct_type(\"Padded\", [\n"
        "    [\"tag\", \"u8\"], [\"value\", \"f64\"]\n"
        "])\n"
        "const Vec2 = ffi.struct_type(\"Vec2\", [[\"x\", \"f32\"], [\"y\", \"f32\"]])\n"
        "const Camera2D = ffi.struct_type(\"Camera2D\", [\n"
        "    [\"offset\", Vec2], [\"target\", Vec2],\n"
        "    [\"rotation\", \"f32\"], [\"zoom\", \"f32\"]\n"
        "])\n"
        "print(ffi.sizeof(\"u8\"))\n"
        "print(ffi.sizeof(\"i32\"))\n"
        "print(ffi.sizeof(\"f64\"))\n"
        "print(ffi.sizeof(Color))\n"
        "print(ffi.sizeof(Padded))\n"
        "print(ffi.sizeof(Vec2))\n"
        "print(ffi.sizeof(Camera2D))\n"
        "// Error cases\n"
        "print((catch ffi.sizeof(\"void\")).ok)\n"
        "print((catch ffi.struct_type(\"Empty\", [])).ok)\n"
        "print((catch ffi.struct_type(\"Dup\", [[\"a\", \"i32\"], [\"a\", \"i32\"]])).ok)\n"
        "print((catch ffi.struct_type(\"VoidField\", [[\"a\", \"void\"]])).ok)\n";

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "1\n"
            "4\n"
            "8\n"
            "4\n"
            "16\n"
            "8\n"
            "24\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
        )
    );
}

TEST_CASE("phase14: ffi returning C struct by value (libc div_t)")
{
    Str code = fmt::format(
        "import \"ffi\"\n"
        "let libc = ffi.open(\"{0}\")\n"
        "const DivT = ffi.struct_type(\"div_t\", [[\"quot\", \"i32\"], [\"rem\", \"i32\"]])\n"
        "let div_fn = ffi.bind(ffi.lookup(libc, \"div\"), DivT, [\"i32\", \"i32\"])\n"
        "let res = div_fn(17, 5)\n"
        "print(res.quot)\n"
        "print(res.rem)\n",
        kLibC
    );

    auto out = test::RunSource(code);
    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "3\n"
            "2\n"
        )
    );
}
