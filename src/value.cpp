#include "lang/value.hpp"
#include <fmt/format.h>

#include <cassert>

#include "lang/function.hpp"
#include "lang/collection.hpp"

namespace
{
template <class... Ts>
struct Overloaded : Ts...
{
    using Ts::operator()...;
};
} // namespace

bool IsTruthy(const Value& v)
{
    return std::visit(
        Overloaded{
            [](std::monostate) { return false; },
            [](bool b) { return b; },
            [](double n) { return n != 0.0; },
            [](const ObjectPtr& obj)
            {
                if (obj->IsString())
                    return !obj->As<String>().GetValue().empty();
                if (obj->IsList())
                    return !obj->As<List>().GetElements().empty();
                return true;
            },
        },
        v
    );
}

bool ValueEqual(const Value& a, const Value& b)
{
    if (a.index() != b.index())
        return false;

    return std::visit(
        Overloaded{
            [](std::monostate) { return true; },
            [&b](bool lhs) { return lhs == std::get<bool>(b); },
            [&b](f64 lhs) { return lhs == std::get<f64>(b); },
            [&b](const ObjectPtr& lhs)
            {
                const auto& rhs = std::get<ObjectPtr>(b);
                if (lhs->GetType() != rhs->GetType())
                    return false;

                if (lhs->GetType() == ObjectType::String)
                {
                    return lhs->As<String>().GetValue() ==
                           rhs->As<String>().GetValue();
                }

                // Fallback pointer comparison
                return lhs.get() == rhs.get();
            },
        },
        a
    );
}

StrView ValueTypeName(const Value& v)
{
    return std::visit(
        Overloaded{
            [](std::monostate) { return "nil"; },
            [](bool) { return "bool"; },
            [](f64) { return "number"; },
            [](const ObjectPtr& obj)
            {
                switch (obj->GetType())
                {
                    case ObjectType::String:
                        return "string";
                    case ObjectType::Closure:
                    case ObjectType::Function:
                        return "function";
                    case ObjectType::Native:
                        return "native";
                    case ObjectType::List:
                        return "list";
                    default:
                        return "object";
                }
            },
        },
        v
    );
}

Str FormatValue(const Value& v)
{
    return std::visit<Str>(
        Overloaded{
            [](std::monostate) { return "nil"; },
            [](bool b) { return b ? "true" : "false"; },
            [](f64 n) { return fmt::format("{}", n == 0.0 ? 0.0 : n); },
            [](const ObjectPtr& obj)
            {
                switch (obj->GetType())
                {
                    case ObjectType::String:
                        return obj->As<String>().GetValue();
                    case ObjectType::Closure:
                    case ObjectType::Function:
                    {
                        const auto& name = obj->As<Function>().GetName();
                        return name.empty() ? "<script>"
                                            : fmt::format("<fn: {}>", name);
                    }
                    case ObjectType::Native:
                    {
                        const auto& name = obj->As<NativeFunction>().GetName();
                        return name.empty()
                                   ? "<native>"
                                   : fmt::format("<native fn: {}>", name);
                    }
                    case ObjectType::List:
                    {
                        const auto& elements = obj->As<List>().GetElements();
                        Str ret{};
                        ret += "[";
                        for (const auto& e : elements)
                        {
                            ret += FormatValue(e);
                            ret += ", ";
                        }
                        if (!elements.empty())
                            ret.resize(ret.size() - 2);
                        ret += "]";
                        return ret;
                    }
                    default:
                        return fmt::format("object@{}", fmt::ptr(obj.get()));
                }
            },
        },
        v
    );
}

const Str& AsString(const Value& v)
{
    assert(IsString(v));
    return static_cast<const String&>(*AsObject(v)).GetValue();
}

const Vec<Value>& AsList(const Value& v)
{
    assert(IsList(v));
    return static_cast<const List&>(*AsObject(v)).GetElements();
}
