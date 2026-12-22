#include "koda/buffer.hpp"

namespace koda
{
SP<Buffer> Buffer::Alloc(usize size)
{
    auto owner = std::make_shared<Vec<u8>>(size, u8{ 0 });
    u8* data = owner->data();
    return std::make_shared<Buffer>(PassKey{}, std::move(owner), data, size);
}

SP<Buffer> Buffer::FromBytes(Vec<u8> bytes)
{
    auto owner = std::make_shared<Vec<u8>>(std::move(bytes));
    u8* data = owner->data();
    usize size = owner->size();
    return std::make_shared<Buffer>(PassKey{}, std::move(owner), data, size);
}

SP<Buffer> Buffer::View(u8* data, usize size)
{
    return std::make_shared<Buffer>(PassKey{}, nullptr, data, data ? size : 0);
}

std::expected<SP<Buffer>, Str> Buffer::Slice(usize offset, usize len) const
{
    if (offset > m_size || len > m_size - offset)
        return std::unexpected{ "Slice out of bounds" };

    return std::make_shared<Buffer>(
        PassKey{}, m_owner, m_data ? m_data + offset : nullptr, len
    );
}

Buffer::Buffer(Buffer::PassKey, SP<Vec<u8>> owner, u8* data, usize size)
    : Object(ObjectType::Buffer), m_owner(std::move(owner)), m_data(data),
      m_size(size)
{
}
} // namespace koda
