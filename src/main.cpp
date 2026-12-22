#include <fmt/core.h>

#include <argparse/argparse.hpp>

#include "koda/engine.hpp"
#include "koda/version.hpp"
#include "repl.hpp"

int main(int argc, char** argv)
{
    using namespace koda;
    argparse::ArgumentParser args("koda", Str(kVersion));

    args.add_argument("--disasm", "-d").flag().help("Disassemble the bytecode");
    args.add_argument("--trace", "-t").flag().help("Trace the execution");
    args.add_argument("--eval", "-e")
        .default_value("")
        .help("Evaluate the given expression");
    args.add_argument("--no-banner")
        .flag()
        .help("Suppress the REPL splash banner");
    args.add_argument("--no-color")
        .flag()
        .help("Disable ANSI colors in the REPL");

    args.add_argument("file").nargs(1).default_value("").help(
        "The source file to compile"
    );

    try
    {
        args.parse_args(argc, argv);
    }
    catch (const std::exception& e)
    {
        fmt::println(stderr, "Error: {}", e.what());
        return 1;
    }

    bool disasm = args.get<bool>("disasm");
    bool trace = args.get<bool>("trace");
    bool eval = args.is_used("eval");
    bool noBanner = args.get<bool>("no-banner");
    bool noColor = args.get<bool>("no-color");
    Str file = args.get<Str>("file");

    if (eval && !file.empty())
    {
        fmt::println(stderr, "Error: Cannot evaluate and compile a file");
        return 1;
    }

    Vec<Str> scriptArgs(argv + 1, argv + argc);

    if (!file.empty())
    {
        koda::Engine engine{};
        engine.SetTrace(trace);
        engine.SetDisasm(disasm);
        engine.SetArgs(scriptArgs);

        auto result = engine.RunFile(file);
        if (engine.HasErrors())
            engine.PrintDiagnostics();
        return result == InterpretResult::Ok && !engine.HasErrors() ? 0 : 1;
    }

    if (eval)
    {
        koda::Engine engine{};
        engine.SetTrace(trace);
        engine.SetDisasm(disasm);
        engine.SetArgs(scriptArgs);

        auto result = engine.Eval(args.get<Str>("eval"), "<eval>", false);
        if (engine.HasErrors())
            engine.PrintDiagnostics();
        return result == InterpretResult::Ok && !engine.HasErrors() ? 0 : 1;
    }

    return repl::RunRepl({
        .trace = trace,
        .disasm = disasm,
        .noBanner = noBanner,
        .noColor = noColor,
        .args = std::move(scriptArgs),
    });
}
