#pragma once

#include "aliasing.hpp"
#include <unordered_set>

namespace koda
{
class Object;
}

namespace koda::utils
{
template <class... Ts>
struct Overloaded : Ts...
{
    using Ts::operator()...;
};

using ActiveObjectSet = std::unordered_set<const koda::Object*>;
struct ActiveGuard
{
    ActiveObjectSet& active;
    const koda::Object* ptr;

    ActiveGuard(ActiveObjectSet& set, const koda::Object* p)
        : active(set), ptr(p)
    {
        active.insert(ptr);
    }
    ~ActiveGuard() { active.erase(ptr); }

    ActiveGuard(const ActiveGuard&) = delete;
    ActiveGuard(ActiveGuard&&) = delete;
    ActiveGuard& operator=(const ActiveGuard&) = delete;
    ActiveGuard& operator=(ActiveGuard&&) = delete;
};

constexpr bool IsWhitespace(char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

constexpr bool IsAlphabetic(char c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

constexpr bool IsBinary(char c) noexcept { return c == '0' || c == '1'; }

constexpr bool IsOctal(char c) noexcept { return c >= '0' && c <= '7'; }

constexpr bool IsDecimal(char c) noexcept { return c >= '0' && c <= '9'; }

constexpr bool IsHexadecimal(char c) noexcept
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

Opt<u32> ParseHex(StrView sv) noexcept;
bool AppendUtf8(Str& out, u32 codepoint);
Opt<f64> StringToNumber(StrView sv);

// string utils
Str ToLower(const Str& s);
Str ToUpper(const Str& s);
Str LTrim(const Str& s);
Str RTrim(const Str& s);
Str Trim(const Str& s);

} // namespace koda::utils
