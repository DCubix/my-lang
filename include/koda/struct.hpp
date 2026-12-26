#pragma once

#include "object.hpp"
#include "value.hpp"
#include "diagnostic.hpp"

#include <unordered_map>
#include <expected>

namespace koda
{
class StructType : public Object
{
public:
    explicit StructType(Str name, Vec<Str> fieldNames);

    StrView GetName() const { return m_name; }
    usize GetFieldCount() const { return m_fieldIndex.size(); }

    const Vec<Str>& GetFieldNames() const { return m_fieldNames; }
    Vec<Str>& GetFieldNames() { return m_fieldNames; }

    const std::unordered_map<Str, usize>& GetFieldIndex() const
    {
        return m_fieldIndex;
    }
    std::unordered_map<Str, usize>& GetFieldIndex() { return m_fieldIndex; }

    Opt<usize> FindField(StrView name) const;

private:
    Str m_name;
    Vec<Str> m_fieldNames{};
    std::unordered_map<Str, usize> m_fieldIndex{};
};

class StructInstance : public Object
{
public:
    explicit StructInstance(SP<StructType> type);

    SP<StructType> GetStructType() const { return m_type; }

    const Vec<Value>& GetFields() const { return m_fields; }
    Vec<Value>& GetFields() { return m_fields; }

    std::expected<Value, Str> Get(StrView fieldName) const;
    std::expected<void, Str> Set(StrView fieldName, Value value);

    SP<const ErrorOrigin> GetErrorOrigin() const { return m_errorOrigin; }
    void SetErrorOrigin(SP<const ErrorOrigin> origin)
    {
        m_errorOrigin = origin;
    }

private:
    SP<StructType> m_type;
    Vec<Value> m_fields{};
    SP<const ErrorOrigin> m_errorOrigin{ nullptr };
};
} // namespace koda
