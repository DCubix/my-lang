#pragma once

#include <filesystem>

#include "koda/aliasing.hpp"

namespace koda::repl
{

struct ReplOptions
{
    bool trace{ false };
    bool disasm{ false };
    bool noBanner{ false };
    bool noColor{ false };
    Vec<Str> args{};
};

class ReplHistory
{
public:
    explicit ReplHistory(usize maxSize = 500);

    void Add(Str entry);
    Opt<StrView> Prev(StrView currentInput);
    Opt<StrView> Next();
    void ResetNavigation();

    const Vec<Str>& Entries() const { return m_entries; }
    usize Size() const { return m_entries.size(); }

    void LoadFromFile(const std::filesystem::path& path);
    void SaveToFile(const std::filesystem::path& path) const;

private:
    Vec<Str> m_entries{};
    usize m_maxSize{ 500 };
    Opt<usize> m_cursor{};
    Str m_draft{};
};

bool SupportsColor();
bool IsInteractive();
std::filesystem::path DefaultHistoryPath();

Str RenderSplashBanner(bool useColor);
Str HighlightKodaLine(StrView line, bool useColor);
Str ColorizeOutput(StrView text, bool useColor);
Str ColorizeDiagnostic(StrView text, bool useColor);
bool NeedsContinuation(StrView source);

int RunRepl(const ReplOptions& options);

} // namespace koda::repl
