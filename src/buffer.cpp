#include "koda/buffer.hpp"

#include "koda/native_binder.hpp"

#include <cstring>
#include <limits>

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

void buffer::RegisterModule(VM& vm)
{
#define R_TYPED(name, T)                                                       \
    Fn("read_" #name,                                                          \
       [](SP<Buffer> b, i64 offset) -> std::expected<f64, Str>                 \
       {                                                                       \
           auto val = b->ReadTyped<T>(offset);                                 \
           if (!val)                                                           \
               return std::unexpected{ val.error() };                          \
           return static_cast<f64>(*val);                                      \
       })
#define W_TYPED(name, T)                                                       \
    Fn("write_" #name,                                                         \
       [](SP<Buffer> b, i64 offset, f64 value) -> std::expected<void, Str>     \
       {                                                                       \
           auto maxT = std::numeric_limits<T>::max();                          \
           auto minT = std::numeric_limits<T>::lowest();                       \
           if (value > maxT || value < minT)                                   \
               return std::unexpected("Value out of range for type " #T);      \
           auto val = b->WriteTyped<T>(offset, static_cast<T>(value));         \
           if (!val)                                                           \
               return std::unexpected{ val.error() };                          \
           return {};                                                          \
       })

    vm.RegisterModule("buffer")
        .Fn("alloc",
            [](i64 size) -> std::expected<SP<Buffer>, Str>
            {
                if (size < 0)
                    return std::unexpected("Size must be non-negative");
                if (static_cast<usize>(size) > kMaxBufferAllocSize)
                    return std::unexpected(fmt::format(
                        "Buffer allocation failed: out of memory (max. {} "
                        "bytes)",
                        kMaxBufferAllocSize
                    ));
                return Buffer::Alloc(size);
            })
        .Fn("from_string", [](Str s) -> SP<Buffer>
            { return Buffer::FromBytes(Vec<u8>{ s.begin(), s.end() }); })
        .Fn("to_string",
            [](SP<Buffer> b) -> Str
            {
                if (b->GetSize() == 0)
                    return Str{};
                return Str{ b->GetData(), b->GetData() + b->GetSize() };
            })
        .Fn("slice",
            [](SP<Buffer> b, i64 offset,
               i64 len) -> std::expected<SP<Buffer>, Str>
            {
                if (offset < 0 || len < 0)
                    return std::unexpected(
                        "Offset and length must be non-negative"
                    );
                return b->Slice(offset, len);
            })
        .Fn("copy",
            [](SP<Buffer> dst, isize dstOff, SP<Buffer> src, isize srcOff,
               isize len) -> std::expected<i64, Str>
            {
                if (dstOff < 0 || srcOff < 0 || len < 0)
                    return std::unexpected(
                        "Offset and length must be non-negative"
                    );

                usize dOff = static_cast<usize>(dstOff);
                usize sOff = static_cast<usize>(srcOff);
                usize l = static_cast<usize>(len);

                if (dOff > dst->GetSize() || l > dst->GetSize() - dOff)
                    return std::unexpected("Destination copy out of bounds");

                if (sOff > src->GetSize() || l > src->GetSize() - sOff)
                    return std::unexpected("Source copy out of bounds");

                if (l == 0)
                    return 0;

                std::memmove(dst->GetData() + dOff, src->GetData() + sOff, l);
                return static_cast<i64>(l);
            })
        .Fn("fill",
            [](SP<Buffer> b, u8 byte) -> std::expected<i64, Str>
            {
                if (b->GetSize() == 0)
                    return 0;
                std::memset(b->GetData(), byte, b->GetSize());
                return static_cast<i64>(b->GetSize());
            })
        .R_TYPED(i8, i8)
        .R_TYPED(i16, i16)
        .R_TYPED(i32, i32)
        .R_TYPED(i64, i64)
        .R_TYPED(u8, u8)
        .R_TYPED(u16, u16)
        .R_TYPED(u32, u32)
        .R_TYPED(u64, u64)
        .R_TYPED(f32, f32)
        .R_TYPED(f64, f64)
        .W_TYPED(i8, i8)
        .W_TYPED(i16, i16)
        .W_TYPED(i32, i32)
        .W_TYPED(i64, i64)
        .W_TYPED(u8, u8)
        .W_TYPED(u16, u16)
        .W_TYPED(u32, u32)
        .W_TYPED(u64, u64)
        .W_TYPED(f32, f32)
        .W_TYPED(f64, f64)
        .Fn("read_cstr",
            [](SP<Buffer> buf, i64 offset) -> std::expected<Str, Str>
            {
                auto off = static_cast<usize>(offset);
                if (offset < 0 || off > buf->GetSize())
                    return std::unexpected("Offset out of bounds");

                const usize remaining = buf->GetSize() - off;
                if (remaining == 0)
                    return std::unexpected("No null terminator found");

                const u8* data = buf->GetData() + off;
                const u8* end = buf->GetData() + buf->GetSize();
                const u8* null =
                    static_cast<const u8*>(std::memchr(data, '\0', end - data));
                if (!null)
                    return std::unexpected("No null terminator found");
                return Str{ data, null };
            })
        .Fn("write_cstr",
            [](SP<Buffer> buf, i64 offset, Str str) -> std::expected<i64, Str>
            {
                auto off = static_cast<usize>(offset);
                if (offset < 0 || off > buf->GetSize())
                    return std::unexpected("Offset out of bounds");

                auto avail = buf->GetSize() - off;
                auto len = str.size();
                if (avail == 0 || len > avail - 1)
                    return std::unexpected("String too long for buffer");

                if (len > 0)
                    std::memcpy(buf->GetData() + off, str.data(), len);
                buf->GetData()[off + len] = '\0';
                return static_cast<i64>(len);
            });

#undef R_TYPED
#undef W_TYPED
}
} // namespace koda
