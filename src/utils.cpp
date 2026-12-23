#include "koda/utils.hpp"

#include <cctype>
#include <charconv>

namespace koda::utils
{
Opt<u32> ParseHex(StrView sv) noexcept
{
    if (sv.empty())
        return std::nullopt;
    for (char c : sv)
    {
        if (!IsHexadecimal(c))
            return std::nullopt;
    }

    u32 val = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val, 16);
    if (ec != std::errc{} || ptr != sv.data() + sv.size())
        return std::nullopt;
    return val;
}

bool AppendUtf8(Str& out, u32 cp)
{
    if ((cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF)
        return false;

    if (cp <= 0x7F)
    {
        out.push_back(static_cast<char>(cp));
    }
    else if (cp <= 0x7FF)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0xFFFF)
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return true;
}

Opt<f64> StringToNumber(StrView sv)
{
    // trim all spaces from around
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())))
        sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())))
        sv.remove_suffix(1);

    // based numbers
    if (sv.size() > 2 && sv[0] == '0')
    {
        int base = 0;
        switch (sv[1])
        {
            case 'x':
            case 'X':
                base = 16;
                break;
            case 'o':
            case 'O':
                base = 8;
                break;
            case 'b':
            case 'B':
                base = 2;
                break;
            default:
                break;
        }

        if (base != 0)
        {
            auto dg = sv.substr(2);
            u64 intVal{ 0 };
            auto [ptr, ec] =
                std::from_chars(dg.data(), dg.data() + dg.size(), intVal, base);
            if (ec != std::errc{} || ptr != dg.data() + dg.size())
            {
                return std::nullopt;
            }

            return static_cast<f64>(intVal);
        }
    }

    f64 value{ 0.0 };
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);

    if (ec != std::errc{} || ptr != sv.data() + sv.size())
        return std::nullopt;
    return value;
}
} // namespace koda::utils
