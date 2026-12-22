#pragma once

#include "object.hpp"
#include <expected>

namespace koda
{
class Buffer : public Object
{
public:
    static SP<Buffer> Alloc(usize size);
    static SP<Buffer> FromBytes(Vec<u8> bytes);
    static SP<Buffer> View(u8* data, usize size);

    std::expected<SP<Buffer>, Str> Slice(usize offset, usize len) const;

    u8* GetData() { return m_data; }
    const u8* GetData() const { return m_data; }

    usize GetSize() const { return m_size; }
    bool IsOwned() const { return m_owner != nullptr; }

private:
    struct PassKey
    {
    };

    SP<Vec<u8>> m_owner; // owns backing bytes (shared across slices; nullptr
    // for ffi.view)
    u8* m_data;   // start of this buffer's view
    usize m_size; // length in bytes

public:
    explicit Buffer(PassKey, SP<Vec<u8>> owner, u8* data, usize size);
};
} // namespace koda
