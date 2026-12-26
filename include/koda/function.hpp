#pragma once

#include "object.hpp"
#include "chunk.hpp"
#include "value.hpp"
#include "module.hpp"

#include <functional>
#include <expected>

namespace koda
{
class Function : public Object
{
public:
    explicit Function(
        Str name, u8 arity = 0, u8 minArity = 0, Vec<usize> defaultOffsets = {}
    )
        : Object(ObjectType::Function), m_arity(arity), m_minArity(minArity),
          m_name(std::move(name)), m_defaultOffsets(std::move(defaultOffsets))
    {
    }

    Chunk& GetChunk() { return m_chunk; }
    const Chunk& GetChunk() const { return m_chunk; }

    u8 GetArity() const { return m_arity; }
    u8 GetMinArity() const { return m_minArity; }
    const Str& GetName() const { return m_name; }
    u16 GetUpvalueCount() const { return m_upvalueCount; }

    void SetArity(u8 arity) { m_arity = arity; }
    void SetMinArity(u8 minArity) { m_minArity = minArity; }
    void SetName(const Str& name) { m_name = name; }
    void SetUpvalueCount(u16 count) { m_upvalueCount = count; }
    void SetDefaultOffsets(Vec<usize> defaultOffsets)
    {
        m_defaultOffsets = std::move(defaultOffsets);
    }

    usize GetEntryIp(u8 argCount) const;

    SP<const SourceFile> GetSource() const { return m_source; }
    void SetSource(SP<const SourceFile> source)
    {
        m_source = std::move(source);
    }

private:
    Chunk m_chunk{};
    u8 m_arity{ 0 };
    u8 m_minArity{ 0 };
    Str m_name{}; // empty = top-level script
    u16 m_upvalueCount{ 0 };
    Vec<usize> m_defaultOffsets{};
    SP<const SourceFile> m_source{ nullptr };
};

class NativeContext;
using FunctionResult = std::expected<Value, Str>;
using NativeCallback = std::function<FunctionResult(NativeContext&)>;

class NativeFunction : public Object
{
public:
    explicit NativeFunction(
        Str name, NativeCallback callback, Opt<u8> arity = {}
    )
        : Object(ObjectType::Native), m_name(std::move(name)), m_arity(arity),
          m_callback(std::move(callback))
    {
    }

    const Str& GetName() const { return m_name; }
    const NativeCallback& GetCallback() const { return m_callback; }
    Opt<u8>& GetArity() { return m_arity; }
    const Opt<u8>& GetArity() const { return m_arity; }

    void SetName(const Str& name) { m_name = name; }
    void SetArity(Opt<u8> arity) { m_arity = arity; }

    FunctionResult Call(NativeContext& ctx) const;

private:
    Str m_name{};
    Opt<u8> m_arity;
    NativeCallback m_callback;
};

class Upvalue : public Object
{
public:
    explicit Upvalue(usize stackIndex)
        : Object(ObjectType::Upvalue), m_stackIndex(stackIndex)
    {
    }

    usize GetStackIndex() const { return m_stackIndex; }
    bool IsClosed() const { return m_isClosed; }
    Value GetClosed() const { return m_closed; }

    void SetStackIndex(usize index) { m_stackIndex = index; }
    void SetIsClosed(bool isClosed) { m_isClosed = isClosed; }
    void SetClosed(Value closed) { m_closed = closed; }

    void Close(Value value);

private:
    usize m_stackIndex{ 0 };
    bool m_isClosed{ false };
    Value m_closed{};
};

class Closure : public Object
{
public:
    explicit Closure(SP<Function> function, SP<Module> module = nullptr)
        : Object(ObjectType::Closure), m_function(std::move(function)),
          m_module(std::move(module))
    {
    }

    SP<Function> GetFunction() const { return m_function; }
    SP<Module> GetModule() const { return m_module; }
    Vec<std::shared_ptr<Upvalue>>& GetUpvalues() { return m_upvalues; }
    const Vec<std::shared_ptr<Upvalue>>& GetUpvalues() const
    {
        return m_upvalues;
    }

    void SetFunction(std::shared_ptr<Function> function)
    {
        m_function = std::move(function);
    }
    void SetUpvalues(Vec<std::shared_ptr<Upvalue>> upvalues)
    {
        m_upvalues = std::move(upvalues);
    }

private:
    std::shared_ptr<Function> m_function{ nullptr };
    Vec<std::shared_ptr<Upvalue>> m_upvalues;
    SP<Module> m_module;
};
} // namespace koda
