#pragma once

#include "object.hpp"
#include "value.hpp"

#include <unordered_map>

namespace koda
{
class List : public Object
{
public:
    explicit List(Vec<Value> elements);

    const Vec<Value>& GetElements() const { return m_elements; }
    Vec<Value>& GetElements() { return m_elements; }

private:
    Vec<Value> m_elements{};
};

template <typename V>
using KodaMap = std::unordered_map<Value, V, ValueHash, ValueKeyEqual>;
using MapTable = KodaMap<Value>;

class Map : public Object
{
public:
    explicit Map(MapTable entries);

    const MapTable& GetEntries() const { return m_entries; }
    MapTable& GetEntries() { return m_entries; }

    Opt<Value> Get(const Value& key) const;
    Opt<Value> Get(StrView key) const;

    void Set(const Value& key, const Value& value);

    bool ContainsKey(const Value& key) const;
    bool ContainsKey(StrView key) const;

    Value GetOr(const Value& key, Value def) const;
    Value GetOr(StrView key, Value def) const;

private:
    MapTable m_entries{};
};
} // namespace koda
