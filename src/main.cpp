#include <iostream>
#include <fmt/core.h>

#include <argparse/argparse.hpp>

#include "koda/engine.hpp"

int main(int argc, char** argv)
{
    using namespace koda;
    argparse::ArgumentParser args("koda");

    args.add_argument("--disasm", "-d").flag().help("Disassemble the bytecode");
    args.add_argument("--trace", "-t").flag().help("Trace the execution");
    args.add_argument("--eval", "-e")
        .default_value("")
        .help("Evaluate the given expression");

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
    Str file = args.get<Str>("file");

    if (eval && !file.empty())
    {
        fmt::println(stderr, "Error: Cannot evaluate and compile a file");
        return 1;
    }

    koda::Engine engine{};
    engine.SetTrace(trace);
    engine.SetDisasm(disasm);

    Vec<Str> scriptArgs(argv + 1, argv + argc);
    engine.SetArgs(scriptArgs);

    if (!file.empty())
    {
        auto result = engine.RunFile(file);
        if (engine.HasErrors())
            engine.PrintDiagnostics();
        return result == InterpretResult::Ok && !engine.HasErrors() ? 0 : 1;
    }

    if (eval)
    {
        auto result = engine.Eval(args.get<Str>("eval"), "<eval>", false);
        if (engine.HasErrors())
            engine.PrintDiagnostics();
        return result == InterpretResult::Ok && !engine.HasErrors() ? 0 : 1;
    }

    // REPL
    while (true)
    {
        fmt::print("koda> ");
        Str line;
        if (!std::getline(std::cin, line))
            break;
        if (line == "exit")
            break;
        if (line.empty())
            continue;

        engine.Eval(line, "<repl>", true);
        if (engine.HasErrors())
            engine.PrintDiagnostics();
    }

    return 0;
}
