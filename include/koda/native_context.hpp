#pragma once

#include "vm.hpp"
#include "collection.hpp"
#include "buffer.hpp"
#include "userdata.hpp"

namespace koda
{
class NativeContext
{
public:
    explicit NativeContext(VM& vm, usize argBase, usize argCount, StrView name);

    const Value& GetArg(usize idx) const;

    std::expected<f64, Str> CheckNumber(usize idx) const;
    std::expected<i64, Str> CheckInteger(usize idx) const;
    std::expected<Str, Str> CheckString(usize idx) const;
    std::expected<SP<List>, Str> CheckList(usize idx) const;
    std::expected<SP<Map>, Str> CheckMap(usize idx) const;
    std::expected<bool, Str> CheckBool(usize idx) const;
    std::expected<ObjectPtr, Str> CheckObject(usize idx) const;
    std::expected<Value, Str> CheckCallable(usize idx) const;
    std::expected<SP<Buffer>, Str> CheckBuffer(usize idx) const;
    std::expected<SP<UserData>, Str> CheckUserdata(usize idx) const;
    std::expected<u8, Str> CheckArgCount(usize expected) const;

    usize GetArgCount() const { return m_argCount; }
    usize GetArgBase() const { return m_argBase; }
    StrView GetName() const { return m_name; }
    VM& GetVM() { return m_vm; }

    FunctionResult Call(const Value& callee, std::span<const Value> args);

    void WriteOutput(StrView text) const { m_vm.WriteOutput(text); }

private:
    VM& m_vm;
    usize m_argBase, m_argCount;
    StrView m_name;
};
} // namespace koda
