#pragma once

#include "aliasing.hpp"

namespace koda
{
struct SourceSpan
{
    u32 offset{ 0 }, length{ 0 };
};

struct SourceLocation
{
    usize line{ 1 }, column{ 1 };
    StrView text{};
};

class SourceFile
{
public:
    SourceFile() = default;
    SourceFile(Str path, Str source);

    SourceLocation GetLocation(const SourceSpan& s) const;

    StrView GetPath() const { return m_path; }
    StrView GetSource() const { return m_source; }

private:
    Str m_path{}, m_source{};
    Vec<usize> m_lineOffsets{};
};
} // namespace koda
