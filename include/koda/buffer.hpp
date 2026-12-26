#pragma once

#include "object.hpp"
#include "vm.hpp"

#include <expected>
#include <cstring>

namespace koda
{
constexpr usize kMaxBufferAllocSize = 256 * 1024 * 1024;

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

    template <typename T>
    std::expected<T, Str> ReadTyped(i64 offset) const
    {
        if (offset < 0 || sizeof(T) > m_size ||
            static_cast<usize>(offset) > m_size - sizeof(T))
            return std::unexpected("Out of bounds");
        T val{};
        std::memcpy(&val, m_data + offset, sizeof(T));
        return val;
    }

    template <typename T>
    std::expected<void, Str> WriteTyped(i64 offset, T val)
    {
        if (offset < 0 || sizeof(T) > m_size ||
            static_cast<usize>(offset) > m_size - sizeof(T))
            return std::unexpected("Out of bounds");
        std::memcpy(m_data + offset, &val, sizeof(T));
        return {};
    }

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

namespace buffer
{
void RegisterModule(VM& vm);
} // namespace buffer
} // namespace koda
