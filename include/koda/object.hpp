#pragma once

#include "aliasing.hpp"
#include <memory>
#include <concepts>

namespace koda
{
template <typename T>
using SP = std::shared_ptr<T>;

enum class ObjectType : u8
{
    String,
    Function,
    Native,
    Upvalue,
    Closure,
    List,
    Map,
    StructType,
    StructInstance,
    Module,
    UserData,
    Buffer,
};

class Object
{
public:
    explicit Object(ObjectType type) : m_type(type) {}
    virtual ~Object() = default;

    ObjectType GetType() const { return m_type; }

    template <typename T>
        requires std::derived_from<T, Object>
    const T& As() const
    {
        return static_cast<const T&>(*this);
    }

    template <typename T>
        requires std::derived_from<T, Object>
    T& As()
    {
        return static_cast<T&>(*this);
    }

    bool IsString() const { return m_type == ObjectType::String; }
    bool IsFunction() const { return m_type == ObjectType::Function; }
    bool IsNative() const { return m_type == ObjectType::Native; }
    bool IsClosure() const { return m_type == ObjectType::Closure; }
    bool IsUpvalue() const { return m_type == ObjectType::Upvalue; }
    bool IsList() const { return m_type == ObjectType::List; }
    bool IsMap() const { return m_type == ObjectType::Map; }
    bool IsStructType() const { return m_type == ObjectType::StructType; }
    bool IsStructInstance() const
    {
        return m_type == ObjectType::StructInstance;
    }
    bool IsModule() const { return m_type == ObjectType::Module; }
    bool IsUserData() const { return m_type == ObjectType::UserData; }
    bool IsBuffer() const { return m_type == ObjectType::Buffer; }

private:
    ObjectType m_type;
};

class String : public Object
{
public:
    explicit String(Str value)
        : Object(ObjectType::String), m_value(std::move(value))
    {
    }

    const Str& GetValue() const noexcept { return m_value; }

private:
    Str m_value;
};

using ObjectPtr = std::shared_ptr<Object>;

template <typename T, typename... Args>
    requires std::derived_from<T, Object>
inline ObjectPtr MakeObject(Args&&... args)
{
    return std::make_shared<T>(std::forward<Args>(args)...);
}
} // namespace koda
