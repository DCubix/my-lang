#include <fstream>
#include <iostream>
#include <fmt/core.h>

#include <argparse/argparse.hpp>

#include "koda/diagnostic.hpp"
#include "koda/lexer.hpp"
#include "koda/source.hpp"
#include "koda/vm.hpp"
#include "koda/compiler.hpp"

static bool RunSource(
    Compiler& compiler, VM& vm, DiagnosticEngine& diagnostics,
    const SourceFile& source, bool disasm, bool isRepl
)
{
    Lexer lexer(source, diagnostics);
    auto tokens = lexer.Tokenize();

    if (diagnostics.HasErrors())
    {
        diagnostics.PrintAll(source);
        return false;
    }

    auto script = compiler.Compile(tokens, isRepl);

    if (!script)
    {
        diagnostics.PrintAll(source);
        return false;
    }

    if (disasm)
    {
        script->GetChunk().Disassemble(source.GetPath(), &source);
    }

    auto result = vm.Interpret(script, isRepl ? StrView{} : source.GetPath());
    if (diagnostics.HasErrors())
    {
        diagnostics.PrintAll(source);
    }

    return result == InterpretResult::Ok && !diagnostics.HasErrors();
}

int main(int argc, char** argv)
{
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

    if (eval && !args.get<Str>("file").empty())
    {
        fmt::println(stderr, "Error: Cannot evaluate and compile a file");
        return 1;
    }

    DiagnosticEngine diagnostics{};
    Compiler compiler(diagnostics);
    VM vm(diagnostics);
    vm.SetTrace(trace);

    Vec<Str> scriptArgs(argv + 1, argv + argc);
    vm.SetArgs(scriptArgs);

    if (!args.get<std::string>("file").empty())
    {
        std::ifstream ifs(args.get<std::string>("file"));
        if (!ifs)
        {
            fmt::println(
                stderr, "Error: Could not open file {}",
                args.get<std::string>("file")
            );
            return 1;
        }

        std::string fileContent(
            std::istreambuf_iterator<char>{ ifs },
            std::istreambuf_iterator<char>{}
        );

        auto source = SourceFile(args.get<std::string>("file"), fileContent);
        return RunSource(compiler, vm, diagnostics, source, disasm, false) ? 0
                                                                           : 1;
    }
    else if (eval)
    {
        auto source = SourceFile("<eval>", args.get<std::string>("eval"));
        return RunSource(compiler, vm, diagnostics, source, disasm, false) ? 0
                                                                           : 1;
    }

    // REPL
    while (true)
    {
        fmt::print("koda> ");
        std::string line;
        if (!std::getline(std::cin, line))
            break;
        if (line == "exit")
            break;
        if (line.empty())
            continue;

        diagnostics.Clear();
        RunSource(
            compiler, vm, diagnostics, SourceFile("<repl>", std::move(line)),
            disasm, true
        );
    }

    return 0;
}
