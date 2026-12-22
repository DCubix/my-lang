#include "repl.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <unordered_set>

#include <fmt/core.h>

#include "koda/diagnostic.hpp"
#include "koda/engine.hpp"
#include "koda/lexer.hpp"
#include "koda/source.hpp"
#include "koda/version.hpp"

#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
#include <termios.h>
#include <unistd.h>
#elif defined(KODA_OS_WINDOWS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <conio.h>
#include <io.h>
#include <windows.h>
#endif

namespace koda::repl
{
namespace
{

constexpr StrView kReset = "\x1b[0m";
constexpr StrView kBold = "\x1b[1m";
constexpr StrView kDim = "\x1b[90m";
constexpr StrView kRedBold = "\x1b[1;31m";
constexpr StrView kGreen = "\x1b[32m";
constexpr StrView kBrightGreen = "\x1b[92m";
constexpr StrView kYellow = "\x1b[33m";
constexpr StrView kYellowBold = "\x1b[1;33m";
constexpr StrView kBlue = "\x1b[34m";
constexpr StrView kBrightBlue = "\x1b[94m";
constexpr StrView kMagenta = "\x1b[35m";
constexpr StrView kMagentaBold = "\x1b[1;35m";
constexpr StrView kCyan = "\x1b[36m";
constexpr StrView kCyanBold = "\x1b[1;36m";

constexpr StrView kMainPromptPlain = "koda> ";
constexpr StrView kContPromptPlain = "  ... ";

bool EnvNonEmpty(const char* name)
{
    const char* val = std::getenv(name);
    return val != nullptr && val[0] != '\0';
}

bool IsStdoutTty()
{
#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
    return isatty(STDOUT_FILENO) != 0;
#elif defined(KODA_OS_WINDOWS)
    return _isatty(_fileno(stdout)) != 0;
#else
    return false;
#endif
}

bool IsStdinTty()
{
#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
    return isatty(STDIN_FILENO) != 0;
#elif defined(KODA_OS_WINDOWS)
    return _isatty(_fileno(stdin)) != 0;
#else
    return false;
#endif
}

bool EnableVirtualTerminal()
{
#if defined(KODA_OS_WINDOWS)
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == INVALID_HANDLE_VALUE)
        return false;
    DWORD mode = 0;
    if (!GetConsoleMode(out, &mode))
        return false;
    mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    return SetConsoleMode(out, mode) != 0;
#else
    return true;
#endif
}

bool IsAllWhitespace(StrView text)
{
    return std::all_of(text.begin(), text.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
}

bool IsIdentStart(char ch)
{
    unsigned char u = static_cast<unsigned char>(ch);
    return std::isalpha(u) != 0 || ch == '_';
}

bool IsIdentChar(char ch)
{
    unsigned char u = static_cast<unsigned char>(ch);
    return std::isalnum(u) != 0 || ch == '_';
}

bool IsDigitChar(char ch)
{
    return std::isdigit(static_cast<unsigned char>(ch)) != 0;
}

bool IsHexDigitChar(char ch)
{
    return std::isxdigit(static_cast<unsigned char>(ch)) != 0;
}

void AppendStyled(Str& out, StrView style, StrView text)
{
    if (text.empty())
        return;
    out.append(style);
    out.append(text);
    out.append(kReset);
}

const std::unordered_set<StrView>& Keywords()
{
    static const std::unordered_set<StrView> kSet = {
        "let",      "const", "fn",     "struct", "self",
        "if",       "else",  "for",    "in",     "break",
        "continue", "return", "match", "import", "catch",
    };
    return kSet;
}

const std::unordered_set<StrView>& Literals()
{
    static const std::unordered_set<StrView> kSet = {
        "true",
        "false",
        "nil",
    };
    return kSet;
}

const std::unordered_set<StrView>& Builtins()
{
    static const std::unordered_set<StrView> kSet = {
        "print",    "len",    "type",   "clock",  "input",  "num",
        "int",      "str",    "bool",   "assert", "ok",     "err",
        "push",     "pop",    "slice",  "has",    "remove", "keys",
        "contains", "find",   "split",  "join",   "trim",   "map",
        "where",    "reduce", "any",    "all",    "sort",   "bytes",
        "chars",    "is_nan", "is_inf",
    };
    return kSet;
}

bool IsNumericOutputLine(StrView line)
{
    if (line.empty())
        return false;
    if (line == "NaN" || line == "Infinity" || line == "-Infinity")
        return true;

    usize i = 0;
    if (line[i] == '-')
    {
        ++i;
        if (i >= line.size())
            return false;
    }

    bool sawDigit = false;
    while (i < line.size() && IsDigitChar(line[i]))
    {
        sawDigit = true;
        ++i;
    }
    if (!sawDigit)
        return false;

    if (i < line.size() && line[i] == '.')
    {
        ++i;
        bool sawFrac = false;
        while (i < line.size() && IsDigitChar(line[i]))
        {
            sawFrac = true;
            ++i;
        }
        if (!sawFrac)
            return false;
    }

    if (i < line.size() && (line[i] == 'e' || line[i] == 'E'))
    {
        ++i;
        if (i < line.size() && (line[i] == '+' || line[i] == '-'))
            ++i;
        bool sawExp = false;
        while (i < line.size() && IsDigitChar(line[i]))
        {
            sawExp = true;
            ++i;
        }
        if (!sawExp)
            return false;
    }

    return i == line.size();
}

bool IsObjectTagOutput(StrView line)
{
    static constexpr Arr<StrView, 5> kPrefixes = {
        "<fn ", "<native ", "<struct ", "<module ", "<buffer ",
    };
    if (line.size() < 3 || line.back() != '>')
        return false;
    for (StrView prefix : kPrefixes)
    {
        if (line.starts_with(prefix))
            return true;
    }
    return false;
}

bool IsMetaCommandToken(StrView text)
{
    static constexpr Arr<StrView, 6> kCmds = {
        ":help", ":clear", ":history", ":reset", ":quit", ":exit",
    };
    for (StrView cmd : kCmds)
    {
        if (text == cmd)
            return true;
    }
    return false;
}

bool StartsWithNumberGutter(StrView line, usize& pipePos)
{
    usize i = 0;
    while (i < line.size() && line[i] == ' ')
        ++i;
    usize digitsStart = i;
    while (i < line.size() && IsDigitChar(line[i]))
        ++i;
    bool hasDigits = (i > digitsStart);
    if (i < line.size() && line[i] == ' ' && i + 1 < line.size() &&
        line[i + 1] == '|')
    {
        pipePos = i + 1;
        return hasDigits || digitsStart > 0;
    }
    return false;
}

bool IsCaretLine(StrView afterPipe)
{
    bool sawCaret = false;
    for (char ch : afterPipe)
    {
        if (ch == ' ' || ch == '\t')
            continue;
        if (ch == '^')
        {
            sawCaret = true;
            continue;
        }
        if (ch == '~' && sawCaret)
            continue;
        return false;
    }
    return sawCaret;
}

usize Utf8PrevBoundary(StrView text, usize pos)
{
    if (pos == 0)
        return 0;
    --pos;
    while (pos > 0 && (static_cast<unsigned char>(text[pos]) & 0xC0) == 0x80)
        --pos;
    return pos;
}

usize Utf8NextBoundary(StrView text, usize pos)
{
    if (pos >= text.size())
        return text.size();
    ++pos;
    while (pos < text.size() &&
           (static_cast<unsigned char>(text[pos]) & 0xC0) == 0x80)
        ++pos;
    return pos;
}

usize Utf8CharCount(StrView text)
{
    usize count = 0;
    for (unsigned char ch : text)
    {
        if ((ch & 0xC0) != 0x80)
            ++count;
    }
    return count;
}

usize PrevWordBoundary(StrView text, usize pos)
{
    while (pos > 0 && !IsIdentChar(text[pos - 1]))
        pos = Utf8PrevBoundary(text, pos);
    while (pos > 0 && IsIdentChar(text[pos - 1]))
        pos = Utf8PrevBoundary(text, pos);
    return pos;
}

usize NextWordBoundary(StrView text, usize pos)
{
    while (pos < text.size() && !IsIdentChar(text[pos]))
        pos = Utf8NextBoundary(text, pos);
    while (pos < text.size() && IsIdentChar(text[pos]))
        pos = Utf8NextBoundary(text, pos);
    return pos;
}

void RedrawLine(
    StrView promptRendered, usize promptVisibleLen, StrView buffer,
    usize cursor, bool useColor
)
{
    Str rendered = HighlightKodaLine(buffer, useColor);
    usize cursorCols =
        promptVisibleLen + Utf8CharCount(buffer.substr(0, cursor));

    fmt::print("\r{}{}\x1b[K", promptRendered, rendered);
    if (cursorCols > 0)
        fmt::print("\r\x1b[{}C", cursorCols);
    else
        fmt::print("\r");
    std::fflush(stdout);
}

enum class ReadStatus
{
    Line,
    Cancelled,
    Eof,
};

struct ReadResult
{
    ReadStatus status{ ReadStatus::Eof };
    Str line{};
};

void ApplyHistoryPrev(ReplHistory& history, Str& buffer, usize& cursor)
{
    if (auto prev = history.Prev(buffer))
    {
        buffer = Str{ *prev };
        cursor = buffer.size();
    }
}

void ApplyHistoryNext(ReplHistory& history, Str& buffer, usize& cursor)
{
    if (auto next = history.Next())
    {
        buffer = Str{ *next };
        cursor = buffer.size();
    }
}

void DeleteBackward(Str& buffer, usize& cursor)
{
    if (cursor == 0)
        return;
    usize prev = Utf8PrevBoundary(buffer, cursor);
    buffer.erase(prev, cursor - prev);
    cursor = prev;
}

void DeleteForward(Str& buffer, usize cursor)
{
    if (cursor >= buffer.size())
        return;
    usize next = Utf8NextBoundary(buffer, cursor);
    buffer.erase(cursor, next - cursor);
}

#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
class RawModeGuard
{
public:
    RawModeGuard()
    {
        if (tcgetattr(STDIN_FILENO, &m_orig) == -1)
            return;
        termios raw = m_orig;
        raw.c_iflag &= ~static_cast<tcflag_t>(IXON | ICRNL);
        raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | ISIG | IEXTEN);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == 0)
            m_active = true;
    }

    ~RawModeGuard()
    {
        if (m_active)
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &m_orig);
    }

    RawModeGuard(const RawModeGuard&) = delete;
    RawModeGuard& operator=(const RawModeGuard&) = delete;

    bool IsActive() const { return m_active; }

private:
    termios m_orig{};
    bool m_active{ false };
};

bool ReadByte(char& ch)
{
    return ::read(STDIN_FILENO, &ch, 1) == 1;
}

ReadResult ReadInteractiveLine(
    StrView promptRendered, usize promptVisibleLen, ReplHistory& history,
    bool useColor
)
{
    RawModeGuard guard{};
    if (!guard.IsActive())
    {
        fmt::print("{}", promptRendered);
        std::fflush(stdout);
        Str line;
        if (!std::getline(std::cin, line))
            return { ReadStatus::Eof, {} };
        return { ReadStatus::Line, std::move(line) };
    }

    history.ResetNavigation();
    Str buffer{};
    usize cursor = 0;
    RedrawLine(promptRendered, promptVisibleLen, buffer, cursor, useColor);

    while (true)
    {
        char ch = 0;
        if (!ReadByte(ch))
        {
            fmt::print("\n");
            return { ReadStatus::Eof, {} };
        }

        unsigned char u = static_cast<unsigned char>(ch);
        if (ch == '\r' || ch == '\n')
        {
            fmt::print("\r{}{}\x1b[K\n", promptRendered,
                       HighlightKodaLine(buffer, useColor));
            std::fflush(stdout);
            return { ReadStatus::Line, std::move(buffer) };
        }
        if (u == 3) // Ctrl+C
        {
            fmt::print("^C\n");
            std::fflush(stdout);
            return { ReadStatus::Cancelled, {} };
        }
        if (u == 4) // Ctrl+D
        {
            if (buffer.empty())
            {
                fmt::print("\n");
                std::fflush(stdout);
                return { ReadStatus::Eof, {} };
            }
            DeleteForward(buffer, cursor);
        }
        else if (u == 1) // Ctrl+A
        {
            cursor = 0;
        }
        else if (u == 5) // Ctrl+E
        {
            cursor = buffer.size();
        }
        else if (u == 2) // Ctrl+B
        {
            cursor = Utf8PrevBoundary(buffer, cursor);
        }
        else if (u == 6) // Ctrl+F
        {
            cursor = Utf8NextBoundary(buffer, cursor);
        }
        else if (u == 11) // Ctrl+K
        {
            buffer.erase(cursor);
        }
        else if (u == 21) // Ctrl+U
        {
            buffer.erase(0, cursor);
            cursor = 0;
        }
        else if (u == 23) // Ctrl+W
        {
            usize target = PrevWordBoundary(buffer, cursor);
            buffer.erase(target, cursor - target);
            cursor = target;
        }
        else if (u == 12) // Ctrl+L
        {
            fmt::print("\x1b[2J\x1b[H");
        }
        else if (u == 127 || u == 8) // Backspace
        {
            DeleteBackward(buffer, cursor);
        }
        else if (u == 27) // Escape sequence
        {
            char seq1 = 0;
            char seq2 = 0;
            if (!ReadByte(seq1))
                continue;
            if (seq1 == '[')
            {
                if (!ReadByte(seq2))
                    continue;
                if (seq2 == 'A')
                {
                    ApplyHistoryPrev(history, buffer, cursor);
                }
                else if (seq2 == 'B')
                {
                    ApplyHistoryNext(history, buffer, cursor);
                }
                else if (seq2 == 'C')
                {
                    cursor = Utf8NextBoundary(buffer, cursor);
                }
                else if (seq2 == 'D')
                {
                    cursor = Utf8PrevBoundary(buffer, cursor);
                }
                else if (seq2 == 'H')
                {
                    cursor = 0;
                }
                else if (seq2 == 'F')
                {
                    cursor = buffer.size();
                }
                else if (IsDigitChar(seq2))
                {
                    Str params{ seq2 };
                    char end = 0;
                    while (ReadByte(end))
                    {
                        if (end >= '@' && end <= '~')
                            break;
                        params.push_back(end);
                    }
                    if (end == '~')
                    {
                        if (params == "1" || params == "7")
                            cursor = 0;
                        else if (params == "4" || params == "8")
                            cursor = buffer.size();
                        else if (params == "3")
                            DeleteForward(buffer, cursor);
                    }
                    else if (params == "1;5")
                    {
                        if (end == 'D')
                            cursor = PrevWordBoundary(buffer, cursor);
                        else if (end == 'C')
                            cursor = NextWordBoundary(buffer, cursor);
                    }
                }
            }
            else if (seq1 == 'O')
            {
                if (!ReadByte(seq2))
                    continue;
                if (seq2 == 'H')
                    cursor = 0;
                else if (seq2 == 'F')
                    cursor = buffer.size();
            }
        }
        else if (u >= 32)
        {
            buffer.insert(cursor, 1, ch);
            ++cursor;
        }

        RedrawLine(promptRendered, promptVisibleLen, buffer, cursor, useColor);
    }
}
#elif defined(KODA_OS_WINDOWS)
ReadResult ReadInteractiveLine(
    StrView promptRendered, usize promptVisibleLen, ReplHistory& history,
    bool useColor
)
{
    history.ResetNavigation();
    Str buffer{};
    usize cursor = 0;
    RedrawLine(promptRendered, promptVisibleLen, buffer, cursor, useColor);

    while (true)
    {
        int raw = _getch();
        if (raw == 0 || raw == 0xE0)
        {
            int ext = _getch();
            switch (ext)
            {
                case 72: // Up
                    ApplyHistoryPrev(history, buffer, cursor);
                    break;
                case 80: // Down
                    ApplyHistoryNext(history, buffer, cursor);
                    break;
                case 75: // Left
                    cursor = Utf8PrevBoundary(buffer, cursor);
                    break;
                case 77: // Right
                    cursor = Utf8NextBoundary(buffer, cursor);
                    break;
                case 71: // Home
                    cursor = 0;
                    break;
                case 79: // End
                    cursor = buffer.size();
                    break;
                case 83: // Delete
                    DeleteForward(buffer, cursor);
                    break;
                case 115: // Ctrl+Left
                    cursor = PrevWordBoundary(buffer, cursor);
                    break;
                case 116: // Ctrl+Right
                    cursor = NextWordBoundary(buffer, cursor);
                    break;
                default:
                    break;
            }
        }
        else if (raw == '\r' || raw == '\n')
        {
            fmt::print("\r{}{}\x1b[K\n", promptRendered,
                       HighlightKodaLine(buffer, useColor));
            std::fflush(stdout);
            return { ReadStatus::Line, std::move(buffer) };
        }
        else if (raw == 3) // Ctrl+C
        {
            fmt::print("^C\n");
            std::fflush(stdout);
            return { ReadStatus::Cancelled, {} };
        }
        else if (raw == 4) // Ctrl+D
        {
            if (buffer.empty())
            {
                fmt::print("\n");
                std::fflush(stdout);
                return { ReadStatus::Eof, {} };
            }
            DeleteForward(buffer, cursor);
        }
        else if (raw == 1)
        {
            cursor = 0;
        }
        else if (raw == 5)
        {
            cursor = buffer.size();
        }
        else if (raw == 11)
        {
            buffer.erase(cursor);
        }
        else if (raw == 21)
        {
            buffer.erase(0, cursor);
            cursor = 0;
        }
        else if (raw == 23)
        {
            usize target = PrevWordBoundary(buffer, cursor);
            buffer.erase(target, cursor - target);
            cursor = target;
        }
        else if (raw == 12)
        {
            fmt::print("\x1b[2J\x1b[H");
        }
        else if (raw == 8)
        {
            DeleteBackward(buffer, cursor);
        }
        else if (raw >= 32 && raw <= 255)
        {
            buffer.insert(cursor, 1, static_cast<char>(raw));
            ++cursor;
        }

        RedrawLine(promptRendered, promptVisibleLen, buffer, cursor, useColor);
    }
}
#else
ReadResult ReadInteractiveLine(
    StrView promptRendered, usize /*promptVisibleLen*/,
    ReplHistory& /*history*/, bool /*useColor*/
)
{
    fmt::print("{}", promptRendered);
    std::fflush(stdout);
    Str line;
    if (!std::getline(std::cin, line))
        return { ReadStatus::Eof, {} };
    return { ReadStatus::Line, std::move(line) };
}
#endif

void ConfigureEngine(Engine& engine, const ReplOptions& options, bool useColor)
{
    engine.SetTrace(options.trace);
    engine.SetDisasm(options.disasm);
    engine.SetArgs(options.args);
    engine.SetOutputSink([useColor](StrView text) {
        fmt::print("{}", ColorizeOutput(text, useColor));
        std::fflush(stdout);
    });
    engine.SetDiagnosticSink([useColor](StrView text) {
        fmt::print(stderr, "{}", ColorizeDiagnostic(text, useColor));
        std::fflush(stderr);
    });
}

void PrintHelp(bool useColor)
{
    auto cmd = [useColor](StrView text) -> Str {
        if (!useColor)
            return fmt::format("{:<10}", text);
        return fmt::format("{}{:<10}{}", kCyanBold, text, kReset);
    };
    auto key = [useColor](StrView text) -> Str {
        if (!useColor)
            return Str{ text };
        return fmt::format("{}{}{}", kYellow, text, kReset);
    };

    fmt::println("REPL commands:");
    fmt::println("  {}  Show this help message", cmd(":help"));
    fmt::println("  {}  Show command history", cmd(":history"));
    fmt::println("  {}  Clear the terminal screen", cmd(":clear"));
    fmt::println("  {}  Reset globals and VM state", cmd(":reset"));
    fmt::println("  {}  Exit the REPL (also 'exit')", cmd(":quit"));
    fmt::println("Editing shortcuts:");
    fmt::println("  {} / {}  Navigate history", key("Up"), key("Down"));
    fmt::println(
        "  {} / {}  Move cursor ({}+arrow for word)", key("Left"), key("Right"),
        key("Ctrl")
    );
    fmt::println(
        "  {} / {}  Jump to start / end of line", key("Ctrl+A"), key("Ctrl+E")
    );
    fmt::println(
        "  {} / {}  Cancel current input / Exit on empty line", key("Ctrl+C"),
        key("Ctrl+D")
    );
}

} // namespace

ReplHistory::ReplHistory(usize maxSize) : m_maxSize(maxSize) {}

void ReplHistory::Add(Str entry)
{
    ResetNavigation();
    if (IsAllWhitespace(entry))
        return;
    if (!m_entries.empty() && m_entries.back() == entry)
        return;

    m_entries.push_back(std::move(entry));
    if (m_maxSize > 0 && m_entries.size() > m_maxSize)
    {
        usize excess = m_entries.size() - m_maxSize;
        m_entries.erase(m_entries.begin(),
                        m_entries.begin() + static_cast<isize>(excess));
    }
}

Opt<StrView> ReplHistory::Prev(StrView currentInput)
{
    if (m_entries.empty())
        return std::nullopt;

    if (!m_cursor)
    {
        m_draft = Str{ currentInput };
        m_cursor = m_entries.size() - 1;
        return StrView{ m_entries[*m_cursor] };
    }

    if (*m_cursor == 0)
        return StrView{ m_entries[0] };

    --(*m_cursor);
    return StrView{ m_entries[*m_cursor] };
}

Opt<StrView> ReplHistory::Next()
{
    if (!m_cursor)
        return std::nullopt;

    if (*m_cursor + 1 >= m_entries.size())
    {
        m_cursor.reset();
        return StrView{ m_draft };
    }

    ++(*m_cursor);
    return StrView{ m_entries[*m_cursor] };
}

void ReplHistory::ResetNavigation()
{
    m_cursor.reset();
    m_draft.clear();
}

void ReplHistory::LoadFromFile(const std::filesystem::path& path)
{
    if (path.empty())
        return;
    std::ifstream in{ path };
    if (!in.is_open())
        return;

    Str line;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        Add(std::move(line));
    }
}

void ReplHistory::SaveToFile(const std::filesystem::path& path) const
{
    if (path.empty())
        return;
    std::ofstream out{ path, std::ios::trunc };
    if (!out.is_open())
        return;

    for (const auto& entry : m_entries)
    {
        if (entry.find('\n') == Str::npos)
            out << entry << '\n';
    }
}

bool SupportsColor()
{
    if (EnvNonEmpty("NO_COLOR"))
        return false;
    const char* term = std::getenv("TERM");
    if (term != nullptr && StrView{ term } == "dumb")
        return false;
    if (EnvNonEmpty("FORCE_COLOR"))
        return true;
    return IsStdoutTty() && EnableVirtualTerminal();
}

bool IsInteractive() { return IsStdinTty() && IsStdoutTty(); }

std::filesystem::path DefaultHistoryPath()
{
#if defined(KODA_OS_WINDOWS)
    if (const char* profile = std::getenv("USERPROFILE"))
        return std::filesystem::path{ profile } / ".koda_history";
#else
    if (const char* home = std::getenv("HOME"))
        return std::filesystem::path{ home } / ".koda_history";
#endif
    return {};
}

Str RenderSplashBanner(bool useColor)
{
    static constexpr Arr<StrView, 5> kLogo = {
        R"( _  __         _       )",
        R"(| |/ /___   __| | __ _ )",
        R"(| ' // _ \ / _` |/ _` |)",
        R"(| . \ (_) | (_| | (_| |)",
        R"(|_|\_\___/ \__,_|\__,_|)",
    };

    static constexpr Arr<StrView, 5> kGradient = {
        "\x1b[38;5;63m",
        "\x1b[38;5;99m",
        "\x1b[38;5;105m",
        "\x1b[38;5;141m",
        "\x1b[38;5;147m",
    };

    const Str infoLines[5] = {
        fmt::format("Koda v{}", kVersion),
        "C++23 Bytecode VM · RC Heap",
        "",
        "Type :help for commands, exit or Ctrl+D to quit",
        "Up/Down for history · Left/Right to edit",
    };

    Str out{};
    out.push_back('\n');
    for (usize i = 0; i < kLogo.size(); ++i)
    {
        if (useColor)
        {
            out.append(kGradient[i]);
            out.append(kLogo[i]);
            out.append(kReset);
            if (!infoLines[i].empty())
            {
                out.append("   ");
                if (i == 0)
                    AppendStyled(out, kBold, infoLines[i]);
                else
                    AppendStyled(out, kDim, infoLines[i]);
            }
        }
        else
        {
            out.append(kLogo[i]);
            if (!infoLines[i].empty())
            {
                out.append("   ");
                out.append(infoLines[i]);
            }
        }
        out.push_back('\n');
    }
    out.push_back('\n');
    return out;
}

Str HighlightKodaLine(StrView line, bool useColor)
{
    if (!useColor || line.empty())
        return Str{ line };

    Str out{};
    out.reserve(line.size() + 32);

    usize i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
    {
        out.push_back(line[i]);
        ++i;
    }

    // Meta-command at start of line
    if (i < line.size() && line[i] == ':')
    {
        usize start = i;
        while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i])))
            ++i;
        StrView token = line.substr(start, i - start);
        if (IsMetaCommandToken(token))
        {
            AppendStyled(out, kCyanBold, token);
            out.append(line.substr(i));
            return out;
        }
        i = start;
    }

    while (i < line.size())
    {
        char ch = line[i];

        // Line comment
        if (ch == '/' && i + 1 < line.size() && line[i + 1] == '/')
        {
            AppendStyled(out, kDim, line.substr(i));
            break;
        }

        // Block comment
        if (ch == '/' && i + 1 < line.size() && line[i + 1] == '*')
        {
            usize start = i;
            i += 2;
            while (i + 1 < line.size() &&
                   !(line[i] == '*' && line[i + 1] == '/'))
                ++i;
            if (i + 1 < line.size())
                i += 2;
            else
                i = line.size();
            AppendStyled(out, kDim, line.substr(start, i - start));
            continue;
        }

        // Single or double quoted string
        if (ch == '"' || ch == '\'')
        {
            char quote = ch;
            usize start = i;
            ++i;
            while (i < line.size())
            {
                if (line[i] == '\\' && i + 1 < line.size())
                {
                    i += 2;
                    continue;
                }
                if (line[i] == '{')
                {
                    AppendStyled(out, kGreen, line.substr(start, i - start));
                    AppendStyled(out, kCyanBold, line.substr(i, 1));
                    ++i;
                    start = i;
                    continue;
                }
                if (line[i] == '}')
                {
                    AppendStyled(out, kGreen, line.substr(start, i - start));
                    AppendStyled(out, kCyanBold, line.substr(i, 1));
                    ++i;
                    start = i;
                    continue;
                }
                if (line[i] == quote)
                {
                    ++i;
                    break;
                }
                ++i;
            }
            AppendStyled(out, kGreen, line.substr(start, i - start));
            continue;
        }

        // Number literal
        if (IsDigitChar(ch))
        {
            usize start = i;
            if (ch == '0' && i + 1 < line.size() &&
                (line[i + 1] == 'x' || line[i + 1] == 'X'))
            {
                i += 2;
                while (i < line.size() &&
                       (IsHexDigitChar(line[i]) || line[i] == '_'))
                    ++i;
            }
            else if (ch == '0' && i + 1 < line.size() &&
                     (line[i + 1] == 'b' || line[i + 1] == 'B'))
            {
                i += 2;
                while (i < line.size() &&
                       (line[i] == '0' || line[i] == '1' || line[i] == '_'))
                    ++i;
            }
            else
            {
                while (i < line.size() &&
                       (IsDigitChar(line[i]) || line[i] == '_'))
                    ++i;
                if (i + 1 < line.size() && line[i] == '.' &&
                    IsDigitChar(line[i + 1]))
                {
                    ++i;
                    while (i < line.size() &&
                           (IsDigitChar(line[i]) || line[i] == '_'))
                        ++i;
                }
                if (i < line.size() && (line[i] == 'e' || line[i] == 'E'))
                {
                    usize expStart = i;
                    ++i;
                    if (i < line.size() && (line[i] == '+' || line[i] == '-'))
                        ++i;
                    if (i < line.size() && IsDigitChar(line[i]))
                    {
                        while (i < line.size() && IsDigitChar(line[i]))
                            ++i;
                    }
                    else
                    {
                        i = expStart;
                    }
                }
            }
            AppendStyled(out, kYellow, line.substr(start, i - start));
            continue;
        }

        // Identifier / keyword / literal / builtin
        if (IsIdentStart(ch))
        {
            usize start = i;
            ++i;
            while (i < line.size() && IsIdentChar(line[i]))
                ++i;
            StrView ident = line.substr(start, i - start);
            if (Keywords().contains(ident))
                AppendStyled(out, kMagentaBold, ident);
            else if (Literals().contains(ident))
                AppendStyled(out, kCyan, ident);
            else if (Builtins().contains(ident))
                AppendStyled(out, kBrightBlue, ident);
            else
                out.append(ident);
            continue;
        }

        // Punctuation & delimiters
        if (ch == '{' || ch == '}' || ch == '(' || ch == ')' || ch == '[' ||
            ch == ']' || ch == ',' || ch == ';')
        {
            AppendStyled(out, kDim, line.substr(i, 1));
            ++i;
            continue;
        }

        out.push_back(ch);
        ++i;
    }

    return out;
}

Str ColorizeOutput(StrView text, bool useColor)
{
    if (!useColor || text.empty())
        return Str{ text };

    Str out{};
    out.reserve(text.size() + 32);

    usize pos = 0;
    while (pos < text.size())
    {
        usize nl = text.find('\n', pos);
        bool hasNewline = (nl != StrView::npos);
        StrView line =
            hasNewline ? text.substr(pos, nl - pos) : text.substr(pos);

        if (line == "nil")
            AppendStyled(out, kDim, line);
        else if (line == "true" || line == "false")
            AppendStyled(out, kCyan, line);
        else if (IsNumericOutputLine(line))
            AppendStyled(out, kYellow, line);
        else if (IsObjectTagOutput(line))
            AppendStyled(out, kMagenta, line);
        else if (!line.empty())
            AppendStyled(out, kBrightGreen, line);

        if (hasNewline)
        {
            out.push_back('\n');
            pos = nl + 1;
        }
        else
        {
            break;
        }
    }
    return out;
}

Str ColorizeDiagnostic(StrView text, bool useColor)
{
    if (!useColor || text.empty())
        return Str{ text };

    Str out{};
    out.reserve(text.size() + 64);

    usize pos = 0;
    while (pos < text.size())
    {
        usize nl = text.find('\n', pos);
        bool hasNewline = (nl != StrView::npos);
        StrView line =
            hasNewline ? text.substr(pos, nl - pos) : text.substr(pos);

        usize pipePos = 0;
        if (StartsWithNumberGutter(line, pipePos))
        {
            AppendStyled(out, kBlue, line.substr(0, pipePos + 1));
            StrView rest = line.substr(pipePos + 1);
            if (IsCaretLine(rest))
                AppendStyled(out, kRedBold, rest);
            else
                out.append(rest);
        }
        else if (line == "Stack trace:")
        {
            AppendStyled(out, kYellowBold, line);
        }
        else if (usize errPos = line.find(": error: "); errPos != StrView::npos)
        {
            AppendStyled(out, kBold, line.substr(0, errPos + 2));
            AppendStyled(out, kRedBold, "error:");
            out.append(line.substr(errPos + 8));
        }
        else if (usize warnPos = line.find(": warning: ");
                 warnPos != StrView::npos)
        {
            AppendStyled(out, kBold, line.substr(0, warnPos + 2));
            AppendStyled(out, kYellowBold, "warning:");
            out.append(line.substr(warnPos + 10));
        }
        else if (usize infoPos = line.find(": info: ");
                 infoPos != StrView::npos)
        {
            AppendStyled(out, kBold, line.substr(0, infoPos + 2));
            AppendStyled(out, kCyanBold, "info:");
            out.append(line.substr(infoPos + 7));
        }
        else if (line.starts_with("error:"))
        {
            AppendStyled(out, kRedBold, "error:");
            out.append(line.substr(6));
        }
        else if (line.starts_with("  at "))
        {
            AppendStyled(out, kDim, line);
        }
        else
        {
            out.append(line);
        }

        if (hasNewline)
        {
            out.push_back('\n');
            pos = nl + 1;
        }
        else
        {
            break;
        }
    }

    return out;
}

bool NeedsContinuation(StrView source)
{
    if (IsAllWhitespace(source))
        return false;

    SourceFile file{ "<repl>", Str{ source } };
    DiagnosticEngine diag{};
    Lexer lexer{ file, diag };
    auto tokens = lexer.Tokenize();
    if (diag.HasErrors())
        return false;

    i32 braceDepth = 0;
    i32 parenDepth = 0;
    i32 bracketDepth = 0;

    for (const auto& tok : tokens)
    {
        switch (tok.type)
        {
            case TokenType::LBrace:
                ++braceDepth;
                break;
            case TokenType::RBrace:
                --braceDepth;
                break;
            case TokenType::LParen:
                ++parenDepth;
                break;
            case TokenType::RParen:
                --parenDepth;
                break;
            case TokenType::LBracket:
                ++bracketDepth;
                break;
            case TokenType::RBracket:
                --bracketDepth;
                break;
            default:
                break;
        }
    }

    return braceDepth > 0 || parenDepth > 0 || bracketDepth > 0;
}

int RunRepl(const ReplOptions& options)
{
    const bool interactive = IsInteractive();
    const bool useColor = !options.noColor && SupportsColor();

    auto engine = std::make_unique<Engine>();
    ConfigureEngine(*engine, options, useColor);

    ReplHistory history{};
    std::filesystem::path histPath{};
    if (interactive)
    {
        histPath = DefaultHistoryPath();
        history.LoadFromFile(histPath);
        if (!options.noBanner)
        {
            fmt::print("{}", RenderSplashBanner(useColor));
            std::fflush(stdout);
        }
    }

    Str mainPrompt = useColor
                         ? fmt::format("{}{}{}", kCyanBold, kMainPromptPlain,
                                       kReset)
                         : Str{ kMainPromptPlain };
    Str contPrompt = useColor ? fmt::format("{}{}{}", kDim, kContPromptPlain,
                                            kReset)
                              : Str{ kContPromptPlain };

    Str pending{};

    while (true)
    {
        const bool isCont = !pending.empty();
        StrView prompt = isCont ? StrView{ contPrompt } : StrView{ mainPrompt };
        usize promptLen =
            isCont ? kContPromptPlain.size() : kMainPromptPlain.size();

        Str line{};
        if (interactive)
        {
            auto res = ReadInteractiveLine(prompt, promptLen, history, useColor);
            if (res.status == ReadStatus::Eof)
                break;
            if (res.status == ReadStatus::Cancelled)
            {
                pending.clear();
                continue;
            }
            line = std::move(res.line);
        }
        else
        {
            fmt::print("{}", prompt);
            std::fflush(stdout);
            if (!std::getline(std::cin, line))
                break;
        }

        if (!isCont)
        {
            if (line == "exit" || line == ":quit" || line == ":exit")
                break;
            if (IsAllWhitespace(line))
                continue;

            if (line == ":help")
            {
                history.Add(line);
                PrintHelp(useColor);
                continue;
            }
            if (line == ":clear")
            {
                if (interactive)
                    fmt::print("\x1b[2J\x1b[H");
                continue;
            }
            if (line == ":history")
            {
                const auto& entries = history.Entries();
                for (usize i = 0; i < entries.size(); ++i)
                {
                    if (useColor)
                        fmt::println("{} {:>3} {} {}", kDim, i + 1, kReset,
                                     HighlightKodaLine(entries[i], true));
                    else
                        fmt::println(" {:>3}  {}", i + 1, entries[i]);
                }
                continue;
            }
            if (line == ":reset")
            {
                engine = std::make_unique<Engine>();
                ConfigureEngine(*engine, options, useColor);
                if (useColor)
                    fmt::println("{}State reset.{}", kDim, kReset);
                else
                    fmt::println("State reset.");
                continue;
            }
        }

        if (interactive)
            history.Add(line);

        if (!pending.empty())
            pending.push_back('\n');
        pending.append(line);

        if (NeedsContinuation(pending))
            continue;

        // Diagnostic sink is configured on engine, so Eval() prints diagnostics
        // automatically without duplicating them here.
        engine->Eval(pending, "<repl>", true);
        pending.clear();
    }

    if (interactive)
        history.SaveToFile(histPath);

    return 0;
}

} // namespace koda::repl
