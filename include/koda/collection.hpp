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

using MapTable = std::unordered_map<Value, Value, ValueHash, ValueKeyEqual>;

class Map : public Object
{
public:
    explicit Map(MapTable entries);

    const MapTable& GetEntries() const { return m_entries; }
    MapTable& GetEntries() { return m_entries; }

private:
    MapTable m_entries{};
};
} // namespace koda
