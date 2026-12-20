#include "koda/struct.hpp"

namespace koda
{
StructType::StructType(Str name, Vec<Str> fieldNames)
    : Object(ObjectType::StructType), m_name(std::move(name)),
      m_fieldNames(std::move(fieldNames))
{
    for (usize i = 0; i < m_fieldNames.size(); i++)
    {
        m_fieldIndex[m_fieldNames[i]] = i;
    }
}

Opt<usize> StructType::FindField(StrView name) const
{
    auto it = m_fieldIndex.find(Str{ name });
    if (it == m_fieldIndex.end())
    {
        return {};
    }
    return it->second;
}

StructInstance::StructInstance(std::shared_ptr<StructType> type)
    : Object(ObjectType::StructInstance), m_type(std::move(type))
{
    m_fields.resize(m_type->GetFieldCount());
}
} // namespace koda
