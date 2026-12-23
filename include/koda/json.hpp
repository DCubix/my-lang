#pragma once

#include "aliasing.hpp"
#include "vm.hpp"

#include <cassert>
#include <expected>
#include <variant>
#include <unordered_map>

namespace koda::json
{
class JSON
{
public:
    using ArrayType = Vec<JSON>;
    using ObjectType = std::unordered_map<Str, JSON>;

    using Self =
        std::variant<std::monostate, bool, f64, Str, ArrayType, ObjectType>;

    enum class Kind
    {
        Null = 0,
        Bool,
        Number,
        String,
        Array,
        Object,
    };

    JSON() noexcept = default;

    Kind GetKind() const noexcept { return static_cast<Kind>(m_self.index()); }

    template <Kind K>
    bool Is() const noexcept
    {
        return GetKind() == K;
    }

    template <Kind K>
    auto& Get() noexcept
    {
        if constexpr (K == Kind::Null)
            return std::get<std::monostate>(m_self);
        if constexpr (K == Kind::Bool)
            return std::get<bool>(m_self);
        if constexpr (K == Kind::Number)
            return std::get<f64>(m_self);
        if constexpr (K == Kind::String)
            return std::get<Str>(m_self);
        if constexpr (K == Kind::Array)
            return std::get<Vec<JSON>>(m_self);
        if constexpr (K == Kind::Object)
            return std::get<std::unordered_map<Str, JSON>>(m_self);
    }

    template <Kind K>
    const auto& Get() const noexcept
    {
        if constexpr (K == Kind::Null)
            return std::get<std::monostate>(m_self);
        if constexpr (K == Kind::Bool)
            return std::get<bool>(m_self);
        if constexpr (K == Kind::Number)
            return std::get<f64>(m_self);
        if constexpr (K == Kind::String)
            return std::get<Str>(m_self);
        if constexpr (K == Kind::Array)
            return std::get<Vec<JSON>>(m_self);
        if constexpr (K == Kind::Object)
            return std::get<std::unordered_map<Str, JSON>>(m_self);
    }

    JSON& operator[](Str key);
    const JSON& operator[](Str key) const;

    JSON& operator[](usize idx) noexcept;
    const JSON& operator[](usize idx) const;

    usize GetSize() const noexcept;

    bool operator==(const JSON& other) const noexcept;
    bool operator!=(const JSON& other) const noexcept;

    ArrayType& AsArray() noexcept
    {
        assert(Is<Kind::Array>());
        return Get<Kind::Array>();
    }

    const ArrayType& AsArray() const noexcept
    {
        assert(Is<Kind::Array>());
        return Get<Kind::Array>();
    }

    ObjectType& AsObject() noexcept
    {
        assert(Is<Kind::Object>());
        return Get<Kind::Object>();
    }

    const ObjectType& AsObject() const noexcept
    {
        assert(Is<Kind::Object>());
        return Get<Kind::Object>();
    }

    static std::expected<JSON, Str> Parse(StrView text);
    static std::expected<JSON, Str> FromValue(const Value& value);

    Str Stringify(bool pretty = false, usize indentSize = 4) const;

    // convenience ctors
    static JSON Null() noexcept { return JSON(std::monostate{}); }
    static JSON Bool(bool b) noexcept { return JSON(b); }
    static JSON Number(f64 n) noexcept { return JSON(n); }
    static JSON String(Str s) noexcept { return JSON(std::move(s)); }
    static JSON Array(ArrayType a) noexcept { return JSON(std::move(a)); }
    static JSON Object(ObjectType o) noexcept { return JSON(std::move(o)); }

    Value ToValue() const;

private:
    explicit JSON(Self self) noexcept : m_self(std::move(self)) {}
    Self m_self;
};

void RegisterModule(VM& vm);

} // namespace koda::json
