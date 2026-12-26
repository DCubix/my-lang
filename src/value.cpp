#include "koda/value.hpp"
#include <fmt/format.h>

#include <cassert>

#include "koda/function.hpp"
#include "koda/collection.hpp"
#include "koda/struct.hpp"
#include "koda/module.hpp"
#include "koda/userdata.hpp"
#include "koda/buffer.hpp"
#include "koda/utils.hpp"

#include "koda/aliasing.hpp"

namespace koda
{
bool IsTruthy(const Value& v)
{
    return std::visit(
        utils::Overloaded{
            [](std::monostate) { return false; },
            [](bool b) { return b; },
            [](f64 n) { return n != 0.0 || std::isnan(n); },
            [](const ObjectPtr& obj)
            {
                if (obj->IsString())
                    return !obj->As<String>().GetValue().empty();
                if (obj->IsList())
                    return !obj->As<List>().GetElements().empty();
                if (obj->IsMap())
                    return !obj->As<Map>().GetEntries().empty();
                if (obj->IsBuffer())
                    return obj->As<Buffer>().GetSize() > 0;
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
        utils::Overloaded{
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
    return std::visit<StrView>(
        utils::Overloaded{
            [](std::monostate) { return "nil"; },
            [](bool) { return "bool"; },
            [](f64) { return "number"; },
            [](const ObjectPtr& obj) -> StrView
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
                    case ObjectType::Map:
                        return "map";
                    case ObjectType::StructType:
                    {
                        const auto& type = obj->As<StructType>();
                        return type.GetName();
                    }
                    case ObjectType::StructInstance:
                    {
                        const auto& inst = obj->As<StructInstance>();
                        return inst.GetStructType()->GetName();
                    }
                    case ObjectType::Module:
                        return "module";
                    case ObjectType::UserData:
                        return obj->As<UserData>().GetTypeName();
                    case ObjectType::Buffer:
                        return "buffer";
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
        utils::Overloaded{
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
                    {
                        const auto& fn = obj->As<Closure>().GetFunction();
                        if (!fn)
                            return Str{ "<script>" };

                        const auto& name = fn->GetName();
                        return name.empty() ? "<script>"
                                            : fmt::format("<fn: {}>", name);
                    }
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
                    case ObjectType::Map:
                    {
                        const auto& entries = obj->As<Map>().GetEntries();
                        Str ret{};
                        ret += "{";
                        for (const auto& [k, v] : entries)
                        {
                            ret += FormatValue(k);
                            ret += ": ";
                            ret += FormatValue(v);
                            ret += ", ";
                        }
                        if (!entries.empty())
                            ret.resize(ret.size() - 2);
                        ret += "}";
                        return ret;
                    }
                    case ObjectType::StructType:
                    {
                        const auto& type = obj->As<StructType>();
                        return fmt::format(
                            "<struct {}>", Str{ type.GetName() }
                        );
                    }
                    case ObjectType::StructInstance:
                    {
                        const auto& inst = obj->As<StructInstance>();

                        if (inst.GetStructType()->GetFieldCount() == 0)
                        {
                            return fmt::format(
                                "{} {{}}", inst.GetStructType()->GetName()
                            );
                        }

                        Str ret{ inst.GetStructType()->GetName() };
                        ret += "{ ";
                        for (usize i = 0;
                             i < inst.GetStructType()->GetFieldCount(); i++)
                        {
                            const auto& name =
                                inst.GetStructType()->GetFieldNames()[i];
                            ret += name;
                            ret += ": ";
                            ret += FormatValue(inst.GetFields()[i]);
                            ret += ", ";
                        }
                        if (!inst.GetStructType()->GetFieldNames().empty())
                            ret.resize(ret.size() - 2);
                        ret += " }";
                        return ret;
                    }
                    case ObjectType::Module:
                        return fmt::format(
                            "<module {}>", obj->As<Module>().GetName()
                        );
                    case ObjectType::UserData:
                    {
                        const auto& ud = obj->As<UserData>();
                        return fmt::format(
                            "<{} {}>", ud.GetTypeName(),
                            fmt::ptr(ud.GetRawPtr().get())
                        );
                    }
                    case ObjectType::Buffer:
                    {
                        const auto& b = obj->As<Buffer>();
                        return fmt::format("<buffer {} bytes>", b.GetSize());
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

bool ValueKeyEqual::operator()(const Value& a, const Value& b) const
{
    if (IsNumber(a) && IsNumber(b) && std::isnan(AsNumber(a)) &&
        std::isnan(AsNumber(b)))
        return true;
    return ValueEqual(a, b);
}

usize ValueHash::operator()(const Value& v) const
{
    auto h = std::visit<usize>(
        utils::Overloaded{
            [](std::monostate) { return 0x9e3779b97f4a7c15; },
            [](bool b) { return std::hash<bool>{}(b); },
            [](f64 n) -> usize
            {
                if (std::isnan(n))
                    return 0x7ff8000000000000ULL;
                n = (n == 0.0 ? 0.0 : n);
                return std::hash<f64>{}(n);
            },
            [](const ObjectPtr& obj)
            {
                if (obj->IsString())
                    return std::hash<Str>{}(obj->As<String>().GetValue());
                return std::hash<const Object*>{}(obj.get());
            },
        },
        v
    );
    return h ^ (v.index() * 0x9e3779b97f4a7c15ULL);
}

const std::unordered_map<Value, Value, ValueHash, ValueKeyEqual>& AsMap(
    const Value& v
)
{
    assert(IsMap(v));
    return static_cast<const Map&>(*AsObject(v)).GetEntries();
}

const Buffer& AsBuffer(const Value& v)
{
    assert(IsBuffer(v));
    return static_cast<const Buffer&>(*AsObject(v));
}

bool ValueComparator(const Value& a, const Value& b)
{
    if (a.index() != b.index())
        return a.index() < b.index();

    return std::visit<bool>(
        [&b](const auto& lhs) -> bool
        {
            using T = std::decay_t<decltype(lhs)>;
            const auto& rhs = std::get<T>(b);

            if constexpr (std::is_same_v<T, std::monostate>)
            {
                return false;
            }
            else if constexpr (std::is_same_v<T, bool>)
            {
                return lhs < rhs;
            }
            else if constexpr (std::is_same_v<T, f64>)
            {
                if (std::isnan(lhs) || std::isnan(rhs))
                    return std::isnan(lhs) < std::isnan(rhs);
                return lhs < rhs;
            }
            else
            {
                if (lhs->GetType() != rhs->GetType())
                    return lhs->GetType() < rhs->GetType();
                if (lhs->IsString())
                    return lhs->template As<String>().GetValue() <
                           rhs->template As<String>().GetValue();
                return lhs < rhs;
            }
        },
        a
    );
}
} // namespace koda
