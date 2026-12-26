#pragma once

#include <filesystem>

#include "compiler.hpp"
#include "diagnostic.hpp"
#include "source.hpp"
#include "vm.hpp"
#include "native_binder.hpp"

namespace koda
{
class Engine
{
public:
    InterpretResult Eval(
        StrView code, StrView sourceName = "<eval>", bool isRepl = false
    );
    InterpretResult RunFile(const std::filesystem::path& path);

    Opt<Value> GetGlobal(StrView name) const;
    void SetGlobal(Str name, Value value);

    void SetTrace(bool enabled) { m_vm.SetTrace(enabled); }
    void SetDisasm(bool enabled) { m_disasm = enabled; }
    void SetArgs(std::span<const Str> args) { m_vm.SetArgs(args); }
    void SetOutputSink(std::function<void(StrView)> sink)
    {
        m_vm.SetOutputSink(std::move(sink));
    }
    void SetDiagnosticSink(std::function<void(StrView)> sink)
    {
        m_diagnostics.SetSink(std::move(sink));
    }

    DiagnosticEngine& GetDiagnostics() { return m_diagnostics; }
    const DiagnosticEngine& GetDiagnostics() const { return m_diagnostics; }
    bool HasErrors() const { return m_diagnostics.HasErrors(); }
    void PrintDiagnostics() const;
    Str FormatDiagnostics() const;

    ModuleBuilder RegisterModule(Str name);
    FunctionResult CallValue(StrView fnName, std::span<const Value> args = {});
    FunctionResult CallValue(Value callable, std::span<const Value> args = {});

    const SandboxConfig& GetSandboxConfig() const
    {
        return m_vm.GetSandboxConfig();
    }
    void SetSandboxConfig(SandboxConfig config)
    {
        m_vm.SetSandboxConfig(config);
    }
    void DisableModule(Str name) { m_vm.DisableModule(name); }

    template <typename... Args>
    FunctionResult Call(Value callable, Args&&... args)
    {
        Arr<FunctionResult, sizeof...(Args)> converted{
            native::ToValue(std::forward<Args>(args))...
        };
        Arr<Value, sizeof...(Args)> values{};
        for (usize i = 0; i < sizeof...(Args); i++)
        {
            if (!converted[i])
                return std::unexpected(std::move(converted[i].error()));
            values[i] = std::move(*converted[i]);
        }
        return CallValue(callable, std::span{ values });
    }

    template <typename... Args>
    FunctionResult Call(StrView fnName, Args&&... args)
    {
        auto fn = GetGlobal(fnName);
        if (!fn)
            return std::unexpected(
                fmt::format("Function '{}' not found", fnName)
            );
        return Call(*fn, std::forward<Args>(args)...);
    }

    template <typename Fn>
    void BindFn(Str name, Fn&& fn)
    {
        m_vm.RegisterModule("").Fn(std::move(name), std::forward<Fn>(fn));
    }

private:
    DiagnosticEngine m_diagnostics{};
    Compiler m_compiler{ m_diagnostics };
    VM m_vm{ m_diagnostics };
    SP<SourceFile> m_lastSource{ nullptr };
    bool m_disasm{ false };

    InterpretResult EvalInternal(
        StrView code, StrView sourceName, StrView scriptPath, bool isRepl
    );
};

} // namespace koda
