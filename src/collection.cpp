#include "koda/collection.hpp"

namespace koda
{
List::List(Vec<Value> elements)
    : Object(ObjectType::List), m_elements{ std::move(elements) }
{
}

Map::Map(MapTable entries)
    : Object(ObjectType::Map), m_entries(std::move(entries))
{
}

Opt<Value> Map::Get(const Value& key) const
{
    auto it = m_entries.find(key);
    if (it == m_entries.end())
    {
        return std::nullopt;
    }
    return it->second;
}

Opt<Value> Map::Get(StrView key) const
{
    return Get(MakeObject<String>(Str{ key }));
}

void Map::Set(const Value& key, const Value& value) { m_entries[key] = value; }

bool Map::ContainsKey(const Value& key) const
{
    return m_entries.find(key) != m_entries.end();
}

bool Map::ContainsKey(StrView key) const
{
    return m_entries.find(MakeObject<String>(Str{ key })) != m_entries.end();
}

Value Map::GetOr(const Value& key, Value def) const
{
    auto it = m_entries.find(key);
    if (it == m_entries.end())
    {
        return def;
    }
    return it->second;
}

Value Map::GetOr(StrView key, Value def) const
{
    return GetOr(MakeObject<String>(Str{ key }), def);
}
} // namespace koda
