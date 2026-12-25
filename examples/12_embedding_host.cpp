#include <fmt/core.h>

#include "koda/engine.hpp"

int main()
{
    koda::Engine engine{};

    // 1. Capture script stdout and diagnostics into host buffers
    koda::Str capturedOut{};
    koda::Str capturedErr{};
    engine.SetOutputSink([&](koda::StrView text) { capturedOut.append(text); });
    engine.SetDiagnosticSink([&](koda::StrView text) {
        capturedErr.append(text);
    });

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
    engine.SetGlobal("app_name", koda::MakeObject<koda::String>("KodaHost"));
    engine.BindFn("clamp", [](koda::f64 v, koda::f64 lo, koda::f64 hi) {
        if (v < lo)
            return lo;
        if (v > hi)
            return hi;
        return v;
    });
    engine.RegisterModule("host")
        .Const("VERSION", 1.0)
        .Fn("tag", [](koda::Str msg, koda::Str prefix = "host") {
            return "[" + prefix + "] " + msg;
        });

    // 4. Evaluate a script and invoke a Koda function from C++
    auto res = engine.Eval(
        R"(
        import "host"
        import "math"

        fn score(raw) {
            let clamped = clamp(raw, 0, 100)
            print(host.tag("{app_name} v{host.VERSION}: score = {clamped}"))
            print(host.tag("done", "ok"))
            return math.round(clamped)
        }
        )",
        "plugin.koda"
    );

    if (res != koda::InterpretResult::Ok)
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

    fmt::println("Returned from Koda: {}", koda::FormatValue(*scored));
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
