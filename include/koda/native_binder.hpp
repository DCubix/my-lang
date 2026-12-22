#pragma once

#include "aliasing.hpp"
#include "native_context.hpp"
#include "value.hpp"
#include "userdata.hpp"
#include "collection.hpp"
#include "buffer.hpp"

#include <type_traits>

namespace koda
{
namespace native
{

template <typename>
struct IsVec : std::false_type
{
};

template <typename Elem>
struct IsVec<Vec<Elem>> : std::true_type
{
};

template <typename T>
inline constexpr bool kIsVec = IsVec<T>::value;

template <typename T>
std::expected<T, Str> FromRawValue(const Value& v)
{
    if constexpr (std::is_same_v<T, f64>)
    {
        if (!IsNumber(v))
            return std::unexpected(
                fmt::format("Expected number, got '{}'", ValueTypeName(v))
            );
        return AsNumber(v);
    }
    else if constexpr (std::is_same_v<T, i64> || std::is_same_v<T, isize>)
    {
        if (!IsInteger(v))
            return std::unexpected(
                fmt::format("Expected integer, got '{}'", ValueTypeName(v))
            );
        return static_cast<T>(AsNumber(v));
    }
    else if constexpr (std::is_same_v<T, u64> || std::is_same_v<T, usize>)
    {
        if (!IsInteger(v))
            return std::unexpected(
                fmt::format("Expected integer, got '{}'", ValueTypeName(v))
            );
        auto n = static_cast<i64>(AsNumber(v));
        if (n < 0)
            return std::unexpected(
                fmt::format("Expected non-negative integer, got {}", n)
            );
        return static_cast<T>(n);
    }
    else if constexpr (std::is_same_v<T, u8>)
    {
        if (!IsInteger(v))
            return std::unexpected(fmt::format(
                "Expected byte (0..255), got '{}'", ValueTypeName(v)
            ));
        auto n = static_cast<i64>(AsNumber(v));
        if (n < 0 || n > 255)
            return std::unexpected(
                fmt::format("Byte value {} out of range 0..255", n)
            );
        return static_cast<u8>(n);
    }
    else if constexpr (std::is_same_v<T, Str>)
    {
        if (!IsString(v))
            return std::unexpected(
                fmt::format("Expected string, got '{}'", ValueTypeName(v))
            );
        return AsString(v);
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        if (!IsBool(v))
            return std::unexpected(
                fmt::format("Expected bool, got '{}'", ValueTypeName(v))
            );
        return AsBool(v);
    }
    else if constexpr (std::is_same_v<T, SP<List>>)
    {
        if (!IsList(v))
            return std::unexpected(
                fmt::format("Expected list, got '{}'", ValueTypeName(v))
            );
        return std::static_pointer_cast<List>(AsObject(v));
    }
    else if constexpr (std::is_same_v<T, SP<Map>>)
    {
        if (!IsMap(v))
            return std::unexpected(
                fmt::format("Expected map, got '{}'", ValueTypeName(v))
            );
        return std::static_pointer_cast<Map>(AsObject(v));
    }
    else if constexpr (std::is_pointer_v<T>)
    {
        using Pointee = std::remove_pointer_t<T>;
        if (!IsUserData(v))
            return std::unexpected(
                fmt::format("Expected userdata, got '{}'", ValueTypeName(v))
            );
        auto* ptr = AsObject(v)->As<UserData>().As<Pointee>();
        if (!ptr)
            return std::unexpected(
                fmt::format("Wrong userdata type '{}'", ValueTypeName(v))
            );
        return ptr;
    }
    else if constexpr (std::is_same_v<T, Value>)
    {
        return v;
    }
    else if constexpr (kIsVec<T>)
    {
        using Elem = typename T::value_type;
        if (!IsList(v))
            return std::unexpected(
                fmt::format("Expected list, got '{}'", ValueTypeName(v))
            );
        const auto& elems = AsList(v);
        T out;
        out.reserve(elems.size());
        for (const auto& elem : elems)
        {
            auto conv = FromRawValue<Elem>(elem);
            if (!conv)
                return std::unexpected(std::move(conv.error()));
            out.push_back(std::move(*conv));
        }
        return out;
    }
    else if constexpr (std::is_same_v<T, SP<Buffer>>)
    {
        if (!IsBuffer(v))
            return std::unexpected(
                fmt::format("Expected buffer, got '{}'", ValueTypeName(v))
            );
        return std::static_pointer_cast<Buffer>(AsObject(v));
    }
    else
    {
        static_assert(false, "Unsupported native parameter type");
    }
}

template <typename T>
std::expected<T, Str> FromValue(const NativeContext& ctx, usize idx)
{
    // check each type of T and return a ctx.Check...
    if constexpr (std::is_same_v<T, f64>)
    {
        return ctx.CheckNumber(idx);
    }
    else if constexpr (std::is_same_v<T, i64> || std::is_same_v<T, isize>)
    {
        auto v = ctx.CheckInteger(idx);
        if (!v)
            return std::unexpected(std::move(v.error()));
        return static_cast<T>(*v);
    }
    else if constexpr (std::is_same_v<T, u64> || std::is_same_v<T, usize>)
    {
        auto v = ctx.CheckInteger(idx);
        if (!v)
            return std::unexpected(std::move(v.error()));
        if (*v < 0)
            return std::unexpected(
                fmt::format("Expected non-negative integer, got {}", *v)
            );
        return static_cast<T>(*v);
    }
    else if constexpr (std::is_same_v<T, u8>)
    {
        auto v = ctx.CheckInteger(idx);
        if (!v)
            return std::unexpected(std::move(v.error()));
        if (*v < 0 || *v > 255)
            return std::unexpected(
                fmt::format("Byte value {} out of range 0..255", *v)
            );
        return static_cast<u8>(*v);
    }
    else if constexpr (std::is_same_v<T, Str>)
    {
        return ctx.CheckString(idx);
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        return ctx.CheckBool(idx);
    }
    else if constexpr (std::is_same_v<T, SP<List>>)
    {
        return ctx.CheckList(idx);
    }
    else if constexpr (std::is_same_v<T, SP<Map>>)
    {
        return ctx.CheckMap(idx);
    }
    else if constexpr (std::is_pointer_v<T>)
    {
        using Pointee = std::remove_pointer_t<T>;
        const Value& v = ctx.GetArg(idx);
        if (!IsUserData(v))
            return std::unexpected(
                fmt::format("Expected userdata at argument {}", idx)
            );
        auto* ptr = AsObject(v)->As<UserData>().As<Pointee>();
        if (!ptr)
            return std::unexpected(
                fmt::format("Wrong userdata type at argument {}", idx)
            );
        return ptr;
    }
    else if constexpr (std::is_same_v<T, Value>)
    {
        return ctx.GetArg(idx);
    }
    else if constexpr (kIsVec<T>)
    {
        using Elem = typename T::value_type;
        auto v = ctx.CheckList(idx);
        if (!v)
            return std::unexpected(std::move(v.error()));

        const auto& elems = (*v)->GetElements();
        T out;
        out.reserve(elems.size());
        for (const auto& elem : elems)
        {
            auto conv = FromRawValue<Elem>(elem);
            if (!conv)
                return std::unexpected(std::move(conv.error()));
            out.push_back(std::move(*conv));
        }
        return out;
    }
    else if constexpr (std::is_same_v<T, SP<Buffer>>)
    {
        return ctx.CheckBuffer(idx);
    }
    else
    {
        static_assert(false, "Unsupported native parameter type");
    }
}

template <typename T>
FunctionResult ToValue(T&& val)
{
    using D = std::remove_cvref_t<T>;
    // convert each type of T to a Value
    if constexpr (std::is_same_v<D, FunctionResult>)
    {
        return val;
    }
    else if constexpr (std::is_same_v<D, Str>)
    {
        return MakeObject<String>(val);
    }
    else if constexpr (std::is_same_v<D, StrView>)
    {
        return MakeObject<String>(Str{ val });
    }
    else if constexpr (std::is_same_v<D, bool>)
    {
        return Value{ val };
    }
    else if constexpr (std::integral<D>)
    {
        return Value{ static_cast<f64>(val) };
    }
    else if constexpr (std::is_same_v<D, f64>)
    {
        return Value{ val };
    }
    else if constexpr (std::is_same_v<D, Value>)
    {
        return val;
    }
    else if constexpr (std::convertible_to<D, ObjectPtr>)
    {
        return Value{ ObjectPtr{ std::forward<T>(val) } };
    }
    else if constexpr (kIsVec<D>)
    {
        Vec<Value> out;
        out.reserve(val.size());
        for (const auto& elem : val)
        {
            auto conv = ToValue(elem);
            if (!conv)
                return std::unexpected(std::move(conv.error()));
            out.push_back(std::move(*conv));
        }
        return MakeObject<List>(std::move(out));
    }
    else
    {
        static_assert(false, "Unsupported native return type");
    }
}

template <typename V>
FunctionResult ToValue(std::expected<V, Str> val)
{
    if (!val)
        return std::unexpected(std::move(val.error()));
    return ToValue(std::move(*val));
}

inline FunctionResult ToValue(std::expected<void, Str> val)
{
    if (!val)
        return std::unexpected(std::move(val.error()));
    return std::monostate{};
}

// F = functor/lambda
template <typename F>
struct FunctionTraits
    : FunctionTraits<decltype(&std::remove_cvref_t<F>::operator())>
{
};

template <typename C, typename R, typename... Args>
struct FunctionTraits<R (C::*)(Args...) const> : FunctionTraits<R (*)(Args...)>
{
};

template <typename C, typename R, typename... Args>
struct FunctionTraits<R (C::*)(Args...)> : FunctionTraits<R (*)(Args...)>
{
};

// plain function pointer
template <typename R, typename... Args>
struct FunctionTraits<R (*)(Args...)>
{
    using ResultType = R;
    using ArgsTuple = std::tuple<std::remove_cvref_t<Args>...>;
    static constexpr u8 kArity = sizeof...(Args);
};

template <typename F>
std::pair<u8, NativeCallback> BindNative(F fn)
{
    using Traits = FunctionTraits<F>;
    using ArgsTuple = typename Traits::ArgsTuple;
    using Ret = typename Traits::ResultType;

    NativeCallback cb = [fn = std::move(fn)]([[maybe_unused]] NativeContext& ctx
                        ) -> FunctionResult
    {
        return [&]<usize... Is>(std::index_sequence<Is...>) -> FunctionResult
        {
            // 1. parse all args
            auto parsed = std::tuple{
                FromValue<std::tuple_element_t<Is, ArgsTuple>>(ctx, Is)...
            };

            // 2. short-circuit on the first failed arg check
            Str err;
            bool ok =
                ((std::get<Is>(parsed).has_value() ||
                  (err = std::get<Is>(parsed).error(), false)) &&
                 ...);
            if (!ok)
                return std::unexpected(std::move(err));

            // 3. call fn with the unpacked values and convert the return type
            if constexpr (std::is_void_v<Ret>)
            {
                fn(std::move(*std::get<Is>(parsed))...);
                return std::monostate{};
            }
            else
            {
                return ToValue(fn(std::move(*std::get<Is>(parsed))...));
            }
        }(std::make_index_sequence<Traits::kArity>{});
    };

    return { Traits::kArity, cb };
}
}; // namespace native

class ModuleBuilder
{
public:
    explicit ModuleBuilder(std::unordered_map<Str, Value>& target)
        : m_target(target)
    {
    }

    template <typename F>
    ModuleBuilder& Fn(Str name, F&& fn)
    {
        auto [arity, cb] = native::BindNative(std::forward<F>(fn));
        m_target[name] = MakeObject<NativeFunction>(name, std::move(cb), arity);
        return *this;
    }

    template <typename F>
    ModuleBuilder& FnVar(Str name, F&& fn)
    {
        auto [_, cb] = native::BindNative(std::forward<F>(fn));
        m_target[name] = MakeObject<NativeFunction>(name, std::move(cb));
        return *this;
    }

    ModuleBuilder& RawFn(Str name, Opt<u8> arity, NativeCallback cb);

    ModuleBuilder& Const(Str name, Value val)
    {
        m_target[std::move(name)] = std::move(val);
        return *this;
    }

private:
    std::unordered_map<Str, Value>& m_target;
};
} // namespace koda
