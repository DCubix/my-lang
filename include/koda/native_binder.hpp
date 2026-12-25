#pragma once

#include "aliasing.hpp"
#include "native_context.hpp"
#include "value.hpp"
#include "userdata.hpp"
#include "collection.hpp"
#include "buffer.hpp"

#include <type_traits>
#include <algorithm>

namespace koda
{
template <typename T>
struct Rest
{
    using value_type = T;
    Vec<T> values{};

    auto begin() { return values.begin(); }
    auto end() { return values.end(); }
    auto begin() const { return values.begin(); }
    auto end() const { return values.end(); }
    usize size() const { return values.size(); }
    bool empty() const { return values.empty(); }
    T& operator[](usize i) { return values[i]; }
    const T& operator[](usize i) const { return values[i]; }
};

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

template <typename>
struct IsOpt : std::false_type
{
};

template <typename Elem>
struct IsOpt<Opt<Elem>> : std::true_type
{
};

template <typename T>
inline constexpr bool kIsOpt = IsOpt<T>::value;

template <typename>
struct IsRest : std::false_type
{
};

template <typename Elem>
struct IsRest<Rest<Elem>> : std::true_type
{
};

template <typename T>
inline constexpr bool kIsRest = IsRest<T>::value;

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
    else if constexpr (kIsOpt<T>)
    {
        using Inner = typename T::value_type;
        static_assert(!kIsOpt<Inner>, "Nested Opt<Opt<T>> is not supported");
        static_assert(!kIsRest<Inner>, "Opt<Rest<T>> is not supported");

        if (IsNil(v))
            return T{ std::nullopt };

        auto inner = FromRawValue<Inner>(v);
        if (!inner)
            return std::unexpected(std::move(inner.error()));
        return T{ std::move(*inner) };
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
    else if constexpr (kIsOpt<T>)
    {
        using Inner = typename T::value_type;
        static_assert(!kIsOpt<Inner>, "Nested Opt<Opt<T>> is not supported");
        static_assert(!kIsRest<Inner>, "Opt<Rest<T>> is not supported");

        if (idx >= ctx.GetArgCount())
            return T{ std::nullopt };

        const Value& v = ctx.GetArg(idx);
        if (IsNil(v))
            return T{ std::nullopt };

        auto inner = FromValue<Inner>(ctx, idx);
        if (!inner)
            return std::unexpected(std::move(inner.error()));
        return T{ std::move(*inner) };
    }
    else if constexpr (kIsRest<T>)
    {
        using Elem = typename T::value_type;
        static_assert(!kIsRest<Elem>, "Nested Rest<Rest<T>> is not supported");

        T out{};
        const usize count = ctx.GetArgCount();
        if (idx < count)
        {
            out.values.reserve(count - idx);
            for (usize i = idx; i < count; ++i)
            {
                auto conv = FromValue<Elem>(ctx, i);
                if (!conv)
                    return std::unexpected(std::move(conv.error()));
                out.values.push_back(std::move(*conv));
            }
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
    else if constexpr (kIsOpt<D>)
    {
        if (!val)
            return Value{ std::monostate{} };
        return ToValue(*std::forward<T>(val));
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

template <typename F, typename ArgsTuple, usize... Is>
consteval bool CanInvokeImpl(std::index_sequence<Is...>)
{
    return std::is_invocable_v<
        const F&, std::tuple_element_t<Is, ArgsTuple>...>;
}

template <typename F, typename ArgsTuple, usize N>
inline constexpr bool kCanInvokeWith =
    CanInvokeImpl<F, ArgsTuple>(std::make_index_sequence<N>{});

template <typename F, typename ArgsTuple, usize... Ns>
consteval u8 MinCppArityImpl(std::index_sequence<Ns...>)
{
    // For kMaxArity = 2, Ns... is 0, 1, 2 -> { false, true, true }
    constexpr Arr<bool, sizeof...(Ns)> invocable = {
        kCanInvokeWith<F, ArgsTuple, Ns>...
    };
    for (u8 n = 0; n < invocable.size(); ++n)
    {
        if (invocable[n])
            return n;
    }
    return static_cast<u8>(sizeof...(Ns) - 1);
}

template <typename F, typename ArgsTuple>
consteval u8 MinCppArity()
{
    constexpr usize kCount =
        std::tuple_size_v<ArgsTuple> + 1; // 0..kMaxArity incl.
    return MinCppArityImpl<F, ArgsTuple>(std::make_index_sequence<kCount>{});
}

template <typename ArgsTuple, usize... Is>
consteval bool HasValidRestPlacementImpl(std::index_sequence<Is...>)
{
    if constexpr (sizeof...(Is) == 0)
        return true;
    else
    {
        constexpr usize kSize = sizeof...(Is);
        return (
            ((Is + 1 == kSize) ||
             !kIsRest<std::tuple_element_t<Is, ArgsTuple>>) &&
            ...
        );
    }
}

template <typename ArgsTuple>
consteval bool HasValidRestPlacement()
{
    return HasValidRestPlacementImpl<ArgsTuple>(
        std::make_index_sequence<std::tuple_size_v<ArgsTuple>>{}
    );
}

template <typename ArgsTuple>
consteval bool HasTrailingRest()
{
    constexpr usize kSize = std::tuple_size_v<ArgsTuple>;
    if constexpr (kSize == 0)
        return false;
    else
        return kIsRest<std::tuple_element_t<kSize - 1, ArgsTuple>>;
}

template <typename ArgsTuple, usize... Is>
consteval u8 MinKodaArityImpl(std::index_sequence<Is...>)
{
    if constexpr (sizeof...(Is) == 0)
        return 0;
    else
    {
        constexpr Arr<bool, sizeof...(Is)> isOmittable = {
            (kIsOpt<std::tuple_element_t<Is, ArgsTuple>> ||
             kIsRest<std::tuple_element_t<Is, ArgsTuple>>)...
        };
        u8 minArity = static_cast<u8>(sizeof...(Is));
        while (minArity > 0 && isOmittable[minArity - 1])
            --minArity;
        return minArity;
    }
}

template <typename ArgsTuple, u8 kMinCppArity>
consteval u8 MinKodaArity()
{
    return MinKodaArityImpl<ArgsTuple>(std::make_index_sequence<kMinCppArity>{}
    );
}

template <usize N, typename F, typename Traits>
FunctionResult InvokeWith(const F& fn, [[maybe_unused]] NativeContext& ctx)
{
    using ArgsTuple = typename Traits::ArgsTuple;
    using Ret = typename Traits::ResultType;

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
    }(std::make_index_sequence<N>{});
}

template <typename F>
std::pair<Opt<u8>, NativeCallback> BindNative(F fn)
{
    using Traits = FunctionTraits<F>;
    using ArgsTuple = typename Traits::ArgsTuple;

    static constexpr u8 kMaxArity = Traits::kArity;
    static constexpr bool kHasRest = HasTrailingRest<ArgsTuple>();
    static_assert(
        HasValidRestPlacement<ArgsTuple>(),
        "Rest<T> may only appear as the last parameter"
    );
    static constexpr u8 kMinCppArity = MinCppArity<F, ArgsTuple>();
    static constexpr u8 kMinArity = MinKodaArity<ArgsTuple, kMinCppArity>();

    NativeCallback cb = [fn = std::move(fn)]([[maybe_unused]] NativeContext& ctx
                        ) -> FunctionResult
    {
        usize argCount = ctx.GetArgCount();
        if constexpr (kHasRest)
        {
            if (argCount < kMinArity)
                return std::unexpected(fmt::format(
                    "'{}' expects at least {} arguments but got {}",
                    ctx.GetName(), kMinArity, argCount
                ));
        }
        else if constexpr (kMinArity != kMaxArity)
        {
            if (argCount < kMinArity || argCount > kMaxArity)
                return std::unexpected(fmt::format(
                    "'{}' expects {}..{} arguments but got {}", ctx.GetName(),
                    kMinArity, kMaxArity, argCount
                ));
        }

        usize target = std::clamp<usize>(argCount, kMinCppArity, kMaxArity);
        FunctionResult result = std::monostate{};
        [&]<usize... Is>(std::index_sequence<Is...>)
        {
            // Fold expression: tries Ns = 0, 1, ..., kMaxArity and stops on
            // first true
            ((
                 [&]() -> bool
                 {
                     if constexpr (Is >= kMinCppArity &&
                                   kCanInvokeWith<F, ArgsTuple, Is>)
                     {
                         if (target == Is)
                         {
                             result = InvokeWith<Is, F, Traits>(fn, ctx);
                             return true;
                         }
                     }
                     return false;
                 }()
             ) ||
             ...);
        }(std::make_index_sequence<kMaxArity + 1>{});

        return result;
    };

    Opt<u8> arity = (!kHasRest && kMinArity == kMaxArity)
                        ? std::make_optional(kMinArity)
                        : std::nullopt;
    return { arity, std::move(cb) };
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
