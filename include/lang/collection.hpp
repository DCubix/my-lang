#pragma once

#include "object.hpp"
#include "value.hpp"

class List : public Object
{
public:
    explicit List(Vec<Value> elements);

    const Vec<Value>& GetElements() const { return m_elements; }
    Vec<Value>& GetElements() { return m_elements; }

private:
    Vec<Value> m_elements{};
};
