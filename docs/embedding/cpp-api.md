# C++ Embedding API

Koda's core engine is packaged as the `koda_core` static library so C++23 host applications can embed scripting in a few lines of code via `koda::Engine` (`#include "koda/engine.hpp"`).

## Quick Example

```cpp
#include <fmt/core.h>
#include "koda/engine.hpp"

int main()
{
    koda::Engine engine{};

    // Expose a global variable and a C++ function
    engine.SetGlobal("app_name", koda::MakeObject<koda::String>("KodaHost"));
    engine.BindFn("clamp", [](koda::f64 v, koda::f64 lo, koda::f64 hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    });

    // Register a custom native module
    engine.RegisterModule("host")
        .Const("VERSION", 1.0)
        .Fn("tag", [](koda::Str msg, koda::Str prefix = "host") {
            return "[" + prefix + "] " + msg;
        });

    // Evaluate Koda source
    auto res = engine.Eval(R"(
        import "host"

        fn score(raw) {
            let c = clamp(raw, 0, 100)
            print(host.tag("{app_name} v{host.VERSION}: {c}"))
            print(host.tag("done", "ok"))
            return c
        }
    )", "plugin.koda");

    if (res != koda::InterpretResult::Ok)
    {
        engine.PrintDiagnostics();
        return 1;
    }

    // Call a Koda function directly from C++
    auto scored = engine.Call("score", 142.6);
    if (scored)
    {
        fmt::println("Returned: {}", koda::FormatValue(*scored));
    }
}
```

You can build and run the full bundled embedding example with:

```bash
xmake run koda_embed_example
```

## Using the Prebuilt Embedding SDK

Every GitHub Release (and CI run) publishes a self-contained `koda-sdk-<os>-<arch>` archive containing `libkoda_core.a` (or `koda_core.lib` on Windows), public headers, bundled `fmt` / `libffi` static libs, `pkg-config` metadata, and a CMake package config.

On Linux and macOS you can install both the CLI and SDK together:

```bash
./scripts/install.sh --sdk
```

Or link directly against an unpacked `koda-sdk` archive:

=== "g++ / clang++"

    ```bash
    # Omit -ldl on macOS
    g++ -std=c++23 -I./include examples/12_embedding_host.cpp \
        -L./lib -lkoda_core -lfmt -lffi -ldl -o host
    ./host
    ```

=== "pkg-config"

    ```bash
    export PKG_CONFIG_PATH="$PWD/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
    g++ -std=c++23 examples/12_embedding_host.cpp \
        $(pkg-config --cflags --libs koda_core) -o host
    ```

=== "CMake"

    ```cmake
    list(APPEND CMAKE_PREFIX_PATH "/path/to/koda-sdk/cmake")
    find_package(Koda REQUIRED)
    add_executable(host main.cpp)
    target_link_libraries(host PRIVATE Koda::koda_core)
    ```

## `koda::Engine` API

### Evaluating Scripts

- `InterpretResult Eval(StrView code, StrView sourceName = "<eval>", bool isRepl = false)` — Lexes, compiles, and executes a source string.
- `InterpretResult RunFile(const std::filesystem::path& path)` — Loads and executes a `.koda` file from disk.

`InterpretResult` is one of `Ok`, `CompileError`, or `RuntimeError`.

### Globals & Calling Koda from C++

- `void SetGlobal(Str name, Value value)` — Inserts or updates a global variable.
- `Opt<Value> GetGlobal(StrView name) const` — Looks up a global variable by name.
- `template <typename... Args> FunctionResult Call(StrView fnName, Args&&... args)` — Converts C++ arguments to `Value` and invokes a named Koda global function.
- `template <typename... Args> FunctionResult Call(Value callable, Args&&... args)` — Invokes any Koda `Value` callable directly.

### Binding Native C++ Functions & Modules

- `engine.BindFn(name, callable)` — Binds a C++ lambda or function pointer into the global namespace with automatic argument type checking and return-value marshalling.
- `engine.RegisterModule(name)` — Returns a `ModuleBuilder` supporting `.Const(name, value)`, `.Fn(name, callable)`, and `.RawFn(name, arity, rawCallback)`.

Native functions can return `std::expected<T, Str>` to signal clean Koda runtime errors without C++ exceptions.

#### Optional & Variadic Arguments

Both `engine.BindFn(...)` and `ModuleBuilder::Fn(...)` support optional and variadic parameters:

- **C++ default parameter values (lambdas/functors):** Declare defaults directly on the lambda signature, and Koda callers can omit those trailing arguments. Plain function pointers do not carry default arguments in C++, so use a lambda when you need defaults.

  ```cpp
  engine.RegisterModule("net")
      .Fn("connect", [](koda::Str host, koda::i64 port = 80) {
          // connect("localhost") -> port == 80
          // connect("localhost", 8080) -> port == 8080
      });
  ```

- **Nullable / optional arguments with `koda::Opt<T>`:** Trailing `koda::Opt<T>` parameters may be omitted, and any `koda::Opt<T>` parameter (including middle positions or elements of `koda::Vec<koda::Opt<T>>`) maps Koda `nil` to `std::nullopt`. Passing a non-`nil` value of the wrong type still raises a type error instead of falling back to `std::nullopt`.
- **Variadic arguments with `koda::Rest<T>`:** Use `koda::Rest<T>` as the **last** parameter to collect zero or more trailing positional arguments into `values` (iterable with range-`for`, `.size()`, `.empty()`, and `operator[]`), type-checking each element as `T`. This is distinct from `koda::Vec<T>`, which expects a single Koda list argument.

  ```cpp
  engine.RegisterModule("path")
      .Fn("join", [](koda::Str first, koda::Str second, koda::Rest<koda::Str> more) {
          // join("a", "b") -> more is empty
          // join("a", "b", "c", "d") -> more contains {"c", "d"}
      });
  ```

- **Optional return values:** Returning `koda::Opt<T>` converts `std::nullopt` to Koda `nil` and populated values to their corresponding Koda type.
- **Combining them:** You can mix `koda::Opt<T>`, C++ defaults, and a trailing `koda::Rest<T>` (e.g., `[](koda::Str a, koda::Opt<koda::i64> b, koda::Rest<koda::Str> extra)`). Nested `Opt<Opt<T>>`, `Opt<Rest<T>>`, `Rest<Rest<T>>`, and non-trailing `Rest<T>` parameters are rejected at compile time.

### Redirecting Output & Diagnostics

Embedded hosts rarely want script output going straight to `std::cout` or `std::cerr`. Redirect both streams via callbacks:

```cpp
koda::Str outBuf;
koda::Str errBuf;

engine.SetOutputSink([&](koda::StrView text) { outBuf.append(text); });
engine.SetDiagnosticSink([&](koda::StrView text) { errBuf.append(text); });
```

You can also inspect diagnostics programmatically with `engine.HasErrors()`, `engine.FormatDiagnostics()`, and `engine.GetDiagnostics()`.

### Debugging Flags

- `engine.SetDisasm(true)` — Prints disassembled bytecode before execution.
- `engine.SetTrace(true)` — Prints each VM instruction and stack state as it executes.
- `engine.SetArgs(args)` — Populates the list returned by `sys.args()`.
