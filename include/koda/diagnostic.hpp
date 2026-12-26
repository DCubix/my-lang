#pragma once

#include <fmt/format.h>
#include <functional>

#include "source.hpp"
#include "object.hpp"

namespace koda
{
using DiagnosticSink = std::function<void(StrView)>;

enum class Severity
{
    Info,
    Warning,
    Error
};

struct StackFrame
{
    Str functionName;
    SourceSpan span;
    SP<const SourceFile> source{ nullptr };
};

struct Diagnostic
{
    Severity severity{ Severity::Info };
    SourceSpan span{};
    Str message{};
    Vec<StackFrame> stackTrace{};
    SP<const SourceFile> source{ nullptr };
};

struct ErrorOrigin
{
    SourceSpan span{};
    SP<const SourceFile> source{ nullptr };
    Vec<StackFrame> stackTrace{};
};

class DiagnosticEngine
{
public:
    bool HasErrors() const noexcept { return m_hasErrors; }

    void Report(
        Severity severity, SourceSpan span, Str message,
        Vec<StackFrame> stackTrace = {}, SP<const SourceFile> source = nullptr
    );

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

    template <typename... Args>
    void ErrorWithTrace(
        SourceSpan span, Vec<StackFrame> stackTrace,
        SP<const SourceFile> source, fmt::format_string<Args...> fmtStr,
        Args&&... args
    )
    {
        Report(
            Severity::Error, span,
            fmt::format(fmtStr, std::forward<Args>(args)...),
            std::move(stackTrace), std::move(source)
        );
    }

    Str FormatAll(const SourceFile& source) const;
    void PrintAll(const SourceFile& source) const;

    void Clear()
    {
        m_diagnostics.clear();
        m_hasErrors = false;
    }

    bool HasSink() const { return (bool)m_sink; }
    void Emit(StrView text) const;

    const Vec<Diagnostic>& Diagnostics() const noexcept
    {
        return m_diagnostics;
    }

    void SetSink(DiagnosticSink sink) { m_sink = std::move(sink); }

private:
    Vec<Diagnostic> m_diagnostics{};
    DiagnosticSink m_sink{};
    bool m_hasErrors{ false };
};
} // namespace koda
