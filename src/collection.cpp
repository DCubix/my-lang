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
} // namespace koda
