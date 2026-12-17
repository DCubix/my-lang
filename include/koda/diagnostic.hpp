#pragma once

#include <fmt/format.h>
#include "source.hpp"

enum class Severity
{
    Info,
    Warning,
    Error
};

struct Diagnostic
{
    Severity severity{ Severity::Info };
    SourceSpan span{};
    Str message{};
};

class DiagnosticEngine
{
public:
    bool HasErrors() const noexcept { return m_hasErrors; }

    void Report(Severity severity, SourceSpan span, Str message);

    template <typename... Args>
    void Info(
        SourceSpan span, fmt::format_string<Args...> fmtStr, Args&&... args
    )
    {
        Report(
            Severity::Info, span,
            fmt::format(fmtStr, std::forward<Args>(args)...)
        );
    }

    template <typename... Args>
    void Warning(
        SourceSpan span, fmt::format_string<Args...> fmtStr, Args&&... args
    )
    {
        Report(
            Severity::Warning, span,
            fmt::format(fmtStr, std::forward<Args>(args)...)
        );
    }

    template <typename... Args>
    void Error(
        SourceSpan span, fmt::format_string<Args...> fmtStr, Args&&... args
    )
    {
        Report(
            Severity::Error, span,
            fmt::format(fmtStr, std::forward<Args>(args)...)
        );
    }

    void PrintAll(const SourceFile& source) const;

    void Clear()
    {
        m_diagnostics.clear();
        m_hasErrors = false;
    }

    const Vec<Diagnostic>& Diagnostics() const noexcept
    {
        return m_diagnostics;
    }

private:
    Vec<Diagnostic> m_diagnostics{};
    bool m_hasErrors{ false };
};
