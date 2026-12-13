#include "lang/function.hpp"

#include <fmt/format.h>

std::expected<Value, Str> NativeFunction::Call(std::span<const Value> args
) const
{
    if (m_arity)
    {
        if (args.size() != *m_arity)
        {
            return std::unexpected(fmt::format(
                "Expected {} arguments, got {}", *m_arity, args.size()
            ));
        }
    }
    return m_callback(args);
}

void Upvalue::Close(Value value)
{
    m_isClosed = true;
    m_closed = std::move(value);
}
