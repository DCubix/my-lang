#include "lang/collection.hpp"

List::List(Vec<Value> elements)
    : Object(ObjectType::List), m_elements{ std::move(elements) }
{
}
