#include "koda/native_context.hpp"

#include <fmt/format.h>
#include <cassert>

namespace koda
{
NativeContext::NativeContext(
    VM& vm, usize argBase, usize argCount, StrView name
)
    : m_vm(vm), m_argBase(argBase), m_argCount(argCount), m_name(name)
{
}

const Value& NativeContext::GetArg(usize idx) const
{
    assert(idx < m_argCount && m_argBase + idx < m_vm.GetStack().size());
    return m_vm.GetStack()[m_argBase + idx];
}

std::expected<f64, Str> NativeContext::CheckNumber(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsNumber(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a number, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return AsNumber(val);
}

std::expected<i64, Str> NativeContext::CheckInteger(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsInteger(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects an integer, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return AsInteger(val);
}

std::expected<Str, Str> NativeContext::CheckString(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsString(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a string, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return AsString(val);
}

std::expected<SP<List>, Str> NativeContext::CheckList(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsList(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a list, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return std::static_pointer_cast<List>(AsObject(val));
}

std::expected<bool, Str> NativeContext::CheckBool(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsBool(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a boolean, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return AsBool(val);
}

std::expected<SP<Map>, Str> NativeContext::CheckMap(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsMap(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a map, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return std::static_pointer_cast<Map>(AsObject(val));
}

std::expected<ObjectPtr, Str> NativeContext::CheckObject(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsObject(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects an object, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return AsObject(val);
}

std::expected<u8, Str> NativeContext::CheckArgCount(usize expected) const
{
    if (m_argCount != expected)
    {
        return std::unexpected(fmt::format(
            "{}(): expected {} arguments, got {}", m_name, expected, m_argCount
        ));
    }
    return expected;
}

FunctionResult NativeContext::Call(
    const Value& callee, std::span<const Value> args
)
{
    return m_vm.CallValue(callee, args);
}

std::expected<Value, Str> NativeContext::CheckCallable(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsClosure(val) && !IsNative(val) && !IsStructType(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a callable, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return val;
}

std::expected<SP<Buffer>, Str> NativeContext::CheckBuffer(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsBuffer(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a buffer, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return std::static_pointer_cast<Buffer>(AsObject(val));
}

std::expected<SP<UserData>, Str> NativeContext::CheckUserdata(usize idx) const
{
    const auto& val = GetArg(idx);
    if (!IsUserData(val))
    {
        return std::unexpected(fmt::format(
            "{}(): argument {} expects a userdata, got {}", m_name, idx + 1,
            ValueTypeName(val)
        ));
    }
    return std::static_pointer_cast<UserData>(AsObject(val));
}
} // namespace koda
