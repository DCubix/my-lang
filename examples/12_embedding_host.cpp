#include <fmt/core.h>

#include "koda/engine.hpp"

int main()
{
    koda::Engine engine{};

    // 1. Capture script stdout and diagnostics into host buffers
    Str capturedOut{};
    Str capturedErr{};
    engine.SetOutputSink([&](StrView text) { capturedOut.append(text); });
    engine.SetDiagnosticSink([&](StrView text) { capturedErr.append(text); });

    // 2. Configure sandbox: step budget, timeout, and disable sensitive modules
    engine.SetSandboxConfig({
        .maxInstructions = 10'000,
        .maxTimeMs = 100,
        .maxStackSize = 256,
        .allowFileImports = false,
    });
    engine.DisableModule("io");
    engine.DisableModule("sys");

    // 3. Expose host state, global functions, and a custom C++ module
    engine.SetGlobal("app_name", MakeObject<String>("KodaHost"));
    engine.BindFn("clamp", [](f64 v, f64 lo, f64 hi) {
        if (v < lo)
            return lo;
        if (v > hi)
            return hi;
        return v;
    });
    engine.RegisterModule("host")
        .Const("VERSION", 1.0)
        .Fn("tag", [](Str msg) { return "[host] " + msg; });

    // 4. Evaluate a script and invoke a Koda function from C++
    auto res = engine.Eval(
        R"(
        import "host"
        import "math"

        fn score(raw) {
            let clamped = clamp(raw, 0, 100)
            print(host.tag("{app_name} v{host.VERSION}: score = {clamped}"))
            return math.round(clamped)
        }
        )",
        "plugin.koda"
    );

    if (res != InterpretResult::Ok)
    {
        fmt::println(stderr, "Script load failed:\n{}", capturedErr);
        return 1;
    }

    auto scored = engine.Call("score", 142.6);
    if (!scored)
    {
        fmt::println(stderr, "Call failed: {}", scored.error());
        return 1;
    }

    fmt::println("Returned from Koda: {}", FormatValue(*scored));
    fmt::print("Captured output: {}", capturedOut);

    // 5. Verify sandbox blocks infinite loops and disabled modules
    capturedErr.clear();
    engine.Eval("for { }", "untrusted_loop.koda");
    fmt::println("Blocked runaway script:\n{}", capturedErr);

    capturedErr.clear();
    engine.Eval("import \"io\"", "untrusted_io.koda");
    fmt::println("Blocked sensitive import:\n{}", capturedErr);

    return 0;
}
