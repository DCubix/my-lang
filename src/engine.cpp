#include "koda/engine.hpp"

#include "koda/source.hpp"
#include "koda/lexer.hpp"

#include <fmt/core.h>
#include <fstream>

namespace koda
{
InterpretResult Engine::EvalInternal(
    StrView code, StrView sourceName, StrView scriptPath, bool isRepl
)
{
    m_diagnostics.Clear();
    m_lastSource = std::make_shared<SourceFile>(Str{ sourceName }, Str{ code });

    Lexer lexer{ *m_lastSource, m_diagnostics };
    auto tokens = lexer.Tokenize();

    if (m_diagnostics.HasErrors())
    {
        if (m_diagnostics.HasSink())
            PrintDiagnostics();
        return InterpretResult::CompileError;
    }

    auto fn = m_compiler.Compile(tokens, isRepl, m_lastSource);
    if (!fn || m_diagnostics.HasErrors())
    {
        if (m_diagnostics.HasSink())
            PrintDiagnostics();
        return InterpretResult::CompileError;
    }

    if (m_disasm)
    {
        fn->GetChunk().Disassemble(m_lastSource->GetPath(), &*m_lastSource);
    }

    auto res = m_vm.Interpret(fn, scriptPath);
    if (m_diagnostics.HasErrors() && m_diagnostics.HasSink())
        PrintDiagnostics();
    return res;
}

InterpretResult Engine::Eval(StrView code, StrView sourceName, bool isRepl)
{
    return EvalInternal(code, sourceName, StrView{}, isRepl);
}

InterpretResult Engine::RunFile(const std::filesystem::path& path)
{
    m_diagnostics.Clear();
    m_lastSource.reset();

    std::error_code ec;
    if (std::filesystem::is_directory(path, ec))
    {
        m_diagnostics.Error(
            SourceSpan{}, "Cannot run directory: {}", path.string()
        );
        if (m_diagnostics.HasSink())
            PrintDiagnostics();
        return InterpretResult::CompileError;
    }

    std::ifstream file{ path };
    if (!file.is_open())
    {
        m_diagnostics.Error(
            SourceSpan{}, "Failed to open file: {}", path.string()
        );
        if (m_diagnostics.HasSink())
            PrintDiagnostics();
        return InterpretResult::CompileError;
    }

    Str contents{
        std::istreambuf_iterator<char>{ file },
        std::istreambuf_iterator<char>{},
    };
    auto pathStr = path.string();
    return EvalInternal(contents, pathStr, pathStr, false);
}

void Engine::PrintDiagnostics() const
{
    m_diagnostics.Emit(FormatDiagnostics());
}

Str Engine::FormatDiagnostics() const
{
    if (m_lastSource)
    {
        return m_diagnostics.FormatAll(*m_lastSource);
    }

    Str out;
    for (const auto& d : m_diagnostics.Diagnostics())
    {
        out.append(fmt::format("error: {}\n", d.message));
    }
    return out;
}

void Engine::SetGlobal(Str name, Value value)
{
    m_vm.SetGlobal(std::move(name), std::move(value));
}

Opt<Value> Engine::GetGlobal(StrView name) const
{
    return m_vm.FindGlobal(name);
}

ModuleBuilder Engine::RegisterModule(Str name)
{
    return m_vm.RegisterModule(std::move(name));
}

FunctionResult Engine::CallValue(StrView fnName, std::span<const Value> args)
{
    auto fn = GetGlobal(fnName);
    if (!fn)
        return std::unexpected(
            fmt::format("No function named '{}' found in global scope", fnName)
        );
    return CallValue(*fn, args);
}

FunctionResult Engine::CallValue(Value callable, std::span<const Value> args)
{
    m_diagnostics.Clear();
    auto res = m_vm.CallValue(callable, args);
    if (m_diagnostics.HasErrors() && m_diagnostics.HasSink())
        PrintDiagnostics();
    return res;
}
} // namespace koda
