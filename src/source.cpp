#include "koda/source.hpp"

#include <algorithm>

namespace koda
{
SourceFile::SourceFile(Str path, Str source)
    : m_path(std::move(path)), m_source(std::move(source))
{
    for (usize i = 0; i < m_source.size(); i++)
    {
        if (m_source[i] == '\n')
        {
            m_lineOffsets.push_back(i);
        }
    }
}

SourceLocation SourceFile::GetLocation(const SourceSpan& s) const
{
    // use std::lower_bound on m_lineOffsets to find the 0-based line index
    // and return a string_view with the full source line on demand
    const usize offset = std::min<usize>(s.offset, m_source.size());
    auto it =
        std::lower_bound(m_lineOffsets.begin(), m_lineOffsets.end(), offset);
    auto line = static_cast<size_t>(std::distance(m_lineOffsets.begin(), it));
    auto start = (line == 0) ? 0 : m_lineOffsets[line - 1] + 1;
    auto end =
        (line == m_lineOffsets.size()) ? m_source.size() : m_lineOffsets[line];

    // Handle CRLF
    if (end > start && m_source[end - 1] == '\r')
        --end;

    return {
        .line = line + 1,
        .column = offset - start + 1,
        .text = GetSource().substr(start, end - start),
    };
}
} // namespace koda
