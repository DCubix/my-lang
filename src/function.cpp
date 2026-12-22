#include "koda/function.hpp"

#include <fmt/format.h>

#include "koda/native_context.hpp"

namespace koda
{
FunctionResult NativeFunction::Call(NativeContext& ctx) const
{
    if (m_arity)
    {
        if (ctx.GetArgCount() != *m_arity)
        {
            return std::unexpected(fmt::format(
                "Expected {} arguments, got {}", *m_arity, ctx.GetArgCount()
            ));
        }
    }
    return m_callback(ctx);
}

void Upvalue::Close(Value value)
{
    m_isClosed = true;
    m_closed = std::move(value);
}

usize Function::GetEntryIp(u8 argCount) const
{
    if (m_defaultOffsets.empty())
        return 0;
    return m_defaultOffsets[argCount - m_minArity];
}
} // namespace koda
