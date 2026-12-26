#pragma once

#include "aliasing.hpp"
#include "object.hpp"

#include <cmath>
#include <variant>
#include <unordered_map>

namespace koda
{
using Value = std::variant<std::monostate, bool, f64, ObjectPtr>;

struct ValueHash
{
    usize operator()(const Value& v) const;
};

struct ValueKeyEqual
{
    bool operator()(const Value& a, const Value& b) const;
};

inline bool AsBool(const Value& v) { return std::get<bool>(v); }
inline f64 AsNumber(const Value& v) { return std::get<f64>(v); }
inline const ObjectPtr& AsObject(const Value& v)
{
    return std::get<ObjectPtr>(v);
}

template <typename T>
    requires std::derived_from<T, Object>
inline SP<T> AsSP(const Value& v)
{
    return std::static_pointer_cast<T>(AsObject(v));
}

inline i64 AsInteger(const Value& v) { return static_cast<i64>(AsNumber(v)); }

inline bool IsNil(const Value& v)
{
    return std::holds_alternative<std::monostate>(v);
}
bool IsTruthy(const Value& v);
inline bool IsBool(const Value& v) { return std::holds_alternative<bool>(v); }
inline bool IsNumber(const Value& v) { return std::holds_alternative<f64>(v); }
inline bool IsInteger(const Value& v)
{
    return IsNumber(v) && std::trunc(std::get<f64>(v)) == std::get<f64>(v) &&
           std::isfinite(std::get<f64>(v));
}
inline bool IsObject(const Value& v)
{
    return std::holds_alternative<ObjectPtr>(v);
}
inline bool IsObjectType(const Value& v, ObjectType type)
{
    return IsObject(v) && AsObject(v)->GetType() == type;
}
inline bool IsString(const Value& v)
{
    return IsObjectType(v, ObjectType::String);
}
inline bool IsFunction(const Value& v)
{
    return IsObjectType(v, ObjectType::Function);
}
inline bool IsNative(const Value& v)
{
    return IsObjectType(v, ObjectType::Native);
}
inline bool IsClosure(const Value& v)
{
    return IsObjectType(v, ObjectType::Closure);
}
inline bool IsUpvalue(const Value& v)
{
    return IsObjectType(v, ObjectType::Upvalue);
}
inline bool IsList(const Value& v) { return IsObjectType(v, ObjectType::List); }
inline bool IsMap(const Value& v) { return IsObjectType(v, ObjectType::Map); }
inline bool IsStructType(const Value& v)
{
    return IsObjectType(v, ObjectType::StructType);
}
inline bool IsStructInstance(const Value& v)
{
    return IsObjectType(v, ObjectType::StructInstance);
}
inline bool IsModule(const Value& v)
{
    return IsObjectType(v, ObjectType::Module);
}
inline bool IsUserData(const Value& v)
{
    return IsObjectType(v, ObjectType::UserData);
}
inline bool IsBuffer(const Value& v)
{
    return IsObjectType(v, ObjectType::Buffer);
}

const Str& AsString(const Value& v);
const Vec<Value>& AsList(const Value& v);
const std::unordered_map<Value, Value, ValueHash, ValueKeyEqual>& AsMap(
    const Value& v
);

class Buffer;
const Buffer& AsBuffer(const Value& v);

bool ValueEqual(const Value& a, const Value& b);
StrView ValueTypeName(const Value& v);
bool ValueComparator(const Value& a, const Value& b);
Str FormatValue(const Value& v);
} // namespace koda
