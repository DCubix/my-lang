#include "koda/diagnostic.hpp"

#include <algorithm>
#include <filesystem>

namespace koda
{
void DiagnosticEngine::PrintAll(const SourceFile& source) const
{
    auto formatted = FormatAll(source);
    Emit(formatted);
}

void DiagnosticEngine::Emit(StrView text) const
{
    if (m_sink)
    {
        m_sink(text);
        return;
    }
    fmt::print(stderr, "{}", text);
}

Str DiagnosticEngine::FormatAll(const SourceFile& source) const
{
    Str out{};
    for (const auto& diagnostic : m_diagnostics)
    {
        const auto& diagSource =
            diagnostic.source ? *diagnostic.source : source;

        const Str baseNameWithExt =
            std::filesystem::path(diagSource.GetPath()).filename().string();

        auto loc = diagSource.GetLocation(diagnostic.span);
        StrView severityStr = "info";
        switch (diagnostic.severity)
        {
            case Severity::Info:
                severityStr = "info";
                break;
            case Severity::Warning:
                severityStr = "warning";
                break;
            case Severity::Error:
                severityStr = "error";
                break;
        }

        out.append(fmt::format(
            "{}:{}:{}: {}: {}\n", baseNameWithExt, loc.line, loc.column,
            severityStr, diagnostic.message
        ));

        const usize gutterWidth = fmt::formatted_size("{}", loc.line);
        const usize colIdx = (loc.column > 0) ? loc.column - 1 : 0;
        const usize maxLen =
            (colIdx < loc.text.size()) ? (loc.text.size() - colIdx) : 0;
        const usize underlineLen =
            std::max<usize>(1, std::min<usize>(diagnostic.span.length, maxLen));

        const usize prefixLen = std::min(colIdx, loc.text.size());
        Str indent;
        indent.reserve(prefixLen);
        for (usize i = 0; i < prefixLen; ++i)
        {
            indent.push_back(loc.text[i] == '\t' ? '\t' : ' ');
        }

        const Str caret = "^" + Str(underlineLen - 1, '~');

        out.append(
            fmt::format(" {:>{}} | {}\n", loc.line, gutterWidth, loc.text)
        );
        out.append(
            fmt::format(" {:>{}} | {}{}\n", "", gutterWidth, indent, caret)
        );

        if (!diagnostic.stackTrace.empty())
        {
            out.append(fmt::format("Stack trace:\n"));
            for (const auto& frame : diagnostic.stackTrace)
            {
                const auto& frameSource = frame.source ? *frame.source : source;

                const Str frameBasenameWithExt =
                    std::filesystem::path(frameSource.GetPath())
                        .filename()
                        .string();

                auto floc = frameSource.GetLocation(frame.span);
                auto funcName = frame.functionName.contains("<")
                                    ? frame.functionName
                                    : fmt::format("{}()", frame.functionName);
                out.append(fmt::format(
                    "  at {} ({}:{}:{})\n", funcName, frameBasenameWithExt,
                    floc.line, floc.column
                ));
            }
        }
    }
    return out;
}

void DiagnosticEngine::Report(
    Severity severity, SourceSpan span, Str message, Vec<StackFrame> stackTrace,
    SP<const SourceFile> source
)
{
    m_diagnostics.emplace_back(
        severity, span, std::move(message), std::move(stackTrace),
        std::move(source)
    );
    if (severity == Severity::Error)
    {
        m_hasErrors = true;
    }
}
} // namespace koda
