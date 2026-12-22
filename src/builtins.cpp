#include "koda/builtins.hpp"

#include "koda/native_context.hpp"
#include "koda/value.hpp"
#include "koda/collection.hpp"
#include "koda/buffer.hpp"

#include <utility>
#include <chrono>
#include <charconv>
#include <algorithm>
#include <cctype>
#include <iostream>

namespace koda
{
FunctionResult builtin::Print(NativeContext& ctx)
{
    usize count = ctx.GetArgCount();

    Str out{};
    for (usize i = 0; i < count; i++)
    {
        out.append(FormatValue(ctx.GetArg(i)));
        if (i + 1 < count)
            out.append(" ");
    }
    out.append("\n");
    ctx.WriteOutput(out);
    return std::monostate{};
}

FunctionResult builtin::Input(NativeContext& ctx)
{
    if (ctx.GetArgCount() > 1)
    {
        return std::unexpected(Str{ "input() expects at most one argument" });
    }
    if (ctx.GetArgCount() == 1)
    {
        const Value& prompt = ctx.GetArg(0);
        ctx.WriteOutput(FormatValue(prompt));
    }
    std::cout << std::flush;
    Str line;
    if (!std::getline(std::cin, line))
        return std::monostate{};
    return MakeObject<String>(std::move(line));
}

FunctionResult builtin::Clock([[maybe_unused]] NativeContext& ctx)
{
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<f64>(now).count();
}

FunctionResult builtin::Len(NativeContext& ctx)
{
    const Value& v = ctx.GetArg(0);
    if (IsString(v))
        return static_cast<f64>(AsString(v).size());
    if (IsList(v))
        return static_cast<f64>(AsList(v).size());
    if (IsMap(v))
        return static_cast<f64>(AsMap(v).size());
    if (IsBuffer(v))
        return static_cast<f64>(AsBuffer(v).GetSize());
    return std::unexpected(Str{
        "len() expects a string, list, map, or buffer",
    });
}

FunctionResult builtin::Type(NativeContext& ctx)
{
    return MakeObject<String>(Str{ ValueTypeName(ctx.GetArg(0)) });
}

FunctionResult builtin::ListPush(NativeContext& ctx)
{
    if (ctx.GetArgCount() < 2)
    {
        return std::unexpected(Str{
            "push() expects a list and at least one value argument" });
    }

    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto& elements = (*list)->GetElements();
    for (usize i = 1; i < ctx.GetArgCount(); i++)
        elements.push_back(ctx.GetArg(i));

    return std::monostate{};
}

FunctionResult builtin::ListPop(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto& elements = (*list)->GetElements();
    if (elements.empty())
        return std::unexpected(Str{ "pop() called on an empty list" });

    auto value = std::move(elements.back());
    elements.pop_back();
    return value;
}

static usize ClampSliceIndex(i64 index, usize size)
{
    isize len = static_cast<isize>(size);
    isize idx = static_cast<isize>(index);
    if (idx < 0)
        idx += len;
    if (idx < 0)
        idx = 0;
    if (idx > len)
        idx = len;
    return static_cast<usize>(idx);
}

FunctionResult builtin::Slice(NativeContext& ctx)
{
    const Value& target = ctx.GetArg(0);
    if (!IsList(target) && !IsString(target))
    {
        return std::unexpected(Str{
            "slice() expects a list or a string first argument" });
    }

    auto start = ctx.CheckInteger(1);
    if (!start)
        return std::unexpected(start.error());

    auto end = ctx.CheckInteger(2);
    if (!end)
        return std::unexpected(end.error());

    if (IsList(target))
    {
        const auto& elements = AsList(target);
        usize s = ClampSliceIndex(*start, elements.size());
        usize e = ClampSliceIndex(*end, elements.size());

        if (s >= e)
            return MakeObject<List>(Vec<Value>{});

        return MakeObject<List>(
            Vec<Value>(elements.begin() + s, elements.begin() + e)
        );
    }

    const auto& str = AsString(target);
    usize s = ClampSliceIndex(*start, str.size());
    usize e = ClampSliceIndex(*end, str.size());

    if (s >= e)
        return MakeObject<String>(Str{});

    return MakeObject<String>(str.substr(s, e - s));
}

FunctionResult builtin::ListSort(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto& elements = (*list)->GetElements();
    std::sort(elements.begin(), elements.end(), ValueComparator);
    return std::monostate{};
}

FunctionResult builtin::ListReverse(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto& elements = (*list)->GetElements();
    std::reverse(elements.begin(), elements.end());
    return std::monostate{};
}

static void HmFlatten(const Vec<Value>& elements, Vec<Value>& out)
{
    for (const auto& v : elements)
    {
        if (IsList(v))
            HmFlatten(AsList(v), out);
        else
            out.push_back(v);
    }
}

FunctionResult builtin::ListFlatten(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    Vec<Value> out;
    HmFlatten((*list)->GetElements(), out);
    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::ListMap(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto fn = ctx.CheckCallable(1);
    if (!fn)
        return std::unexpected(fn.error());

    Vec<Value> out;
    const usize count = (*list)->GetElements().size();
    out.reserve(count);

    for (usize i = 0; i < count; i++)
    {
        Value elem = (*list)->GetElements()[i];
        Arr<Value, 1> callArgs{ std::move(elem) };
        auto res = ctx.Call(*fn, callArgs);
        if (!res)
            return std::unexpected(res.error());
        out.push_back(std::move(*res));
    }

    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::ListWhere(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto fn = ctx.CheckCallable(1);
    if (!fn)
        return std::unexpected(fn.error());

    Vec<Value> out;
    const usize count = (*list)->GetElements().size();

    for (usize i = 0; i < count; i++)
    {
        Value elem = (*list)->GetElements()[i];
        Arr<Value, 1> callArgs{ elem };
        auto res = ctx.Call(*fn, callArgs);
        if (!res)
            return std::unexpected(res.error());
        if (IsTruthy(*res))
            out.push_back(std::move(elem));
    }

    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::ListReduce(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    Value acc = ctx.GetArg(1);

    auto fn = ctx.CheckCallable(2);
    if (!fn)
        return std::unexpected(fn.error());

    const usize count = (*list)->GetElements().size();
    for (usize i = 0; i < count; i++)
    {
        Value elem = (*list)->GetElements()[i];
        Arr<Value, 2> callArgs{ std::move(acc), std::move(elem) };
        auto res = ctx.Call(*fn, callArgs);
        if (!res)
            return std::unexpected(res.error());
        acc = std::move(*res);
    }

    return acc;
}

FunctionResult builtin::ListAny(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto fn = ctx.CheckCallable(1);
    if (!fn)
        return std::unexpected(fn.error());

    const usize count = (*list)->GetElements().size();
    for (usize i = 0; i < count; i++)
    {
        Value elem = (*list)->GetElements()[i];
        Arr<Value, 1> callArgs{ std::move(elem) };
        auto res = ctx.Call(*fn, callArgs);
        if (!res)
            return std::unexpected(res.error());
        if (IsTruthy(*res))
            return true;
    }

    return false;
}

FunctionResult builtin::ListAll(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto fn = ctx.CheckCallable(1);
    if (!fn)
        return std::unexpected(fn.error());

    const usize count = (*list)->GetElements().size();
    for (usize i = 0; i < count; i++)
    {
        Value elem = (*list)->GetElements()[i];
        Arr<Value, 1> callArgs{ std::move(elem) };
        auto res = ctx.Call(*fn, callArgs);
        if (!res)
            return std::unexpected(res.error());
        if (!IsTruthy(*res))
            return false;
    }

    return true;
}

FunctionResult builtin::ListInsert(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto index = ctx.CheckInteger(1);
    if (!index)
        return std::unexpected(index.error());

    const Value& value = ctx.GetArg(2);
    auto& elements = (*list)->GetElements();
    isize len = static_cast<isize>(elements.size());
    isize idx = static_cast<isize>(*index);
    if (idx < 0)
        idx += len;
    if (idx < 0 || idx > len)
        return std::unexpected(Str{ "insert() index out of bounds" });

    elements.insert(elements.begin() + static_cast<usize>(idx), value);
    return std::monostate{};
}

FunctionResult builtin::ListRemove(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto index = ctx.CheckInteger(1);
    if (!index)
        return std::unexpected(index.error());

    auto& elements = (*list)->GetElements();
    isize len = static_cast<isize>(elements.size());
    isize idx = static_cast<isize>(*index);
    if (idx < 0)
        idx += len;
    if (idx < 0 || idx >= len)
        return std::unexpected(Str{ "remove() index out of bounds" });

    elements.erase(elements.begin() + static_cast<usize>(idx));
    return std::monostate{};
}

FunctionResult builtin::ListFind(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    const Value& value = ctx.GetArg(1);
    const auto& elements = (*list)->GetElements();
    auto it = std::find_if(
        elements.begin(), elements.end(),
        [&value](const Value& elem) { return ValueEqual(elem, value); }
    );
    if (it == elements.end())
        return std::monostate{};

    return static_cast<f64>(std::distance(elements.begin(), it));
}

FunctionResult builtin::ListAsMap(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto map = std::make_shared<Map>(MapTable{});
    for (const auto& v : (*list)->GetElements())
    {
        if (!IsList(v) || AsList(v).size() != 2)
            return std::unexpected(Str{ "as_map() expects a list of pairs" });

        const auto& pair = AsList(v);
        map->GetEntries().insert_or_assign(pair[0], pair[1]);
    }

    return map;
}

FunctionResult builtin::ListUnique(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto& elements = (*list)->GetElements();
    std::sort(elements.begin(), elements.end(), ValueComparator);
    elements.erase(
        std::unique(elements.begin(), elements.end(), ValueEqual),
        elements.end()
    );
    return std::monostate{};
}

FunctionResult builtin::ListZip(NativeContext& ctx)
{
    auto listA = ctx.CheckList(0);
    if (!listA)
        return std::unexpected(listA.error());

    auto listB = ctx.CheckList(1);
    if (!listB)
        return std::unexpected(listB.error());

    const auto& A = (*listA)->GetElements();
    const auto& B = (*listB)->GetElements();

    const usize size = std::max(A.size(), B.size());
    Vec<Value> out;
    out.reserve(size);
    for (usize i = 0; i < size; ++i)
    {
        Value first = (i < A.size()) ? A[i] : Value{ std::monostate{} };
        Value second = (i < B.size()) ? B[i] : Value{ std::monostate{} };
        out.push_back(MakeObject<List>(Vec<Value>{ std::move(first),
                                                   std::move(second) }));
    }

    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::MapAsList(NativeContext& ctx)
{
    auto map = ctx.CheckMap(0);
    if (!map)
        return std::unexpected(map.error());

    const auto& entries = (*map)->GetEntries();
    Vec<Value> out;
    out.reserve(entries.size());
    for (const auto& [k, v] : entries)
        out.push_back(MakeObject<List>(Vec<Value>{ k, v }));

    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::MapHas(NativeContext& ctx)
{
    auto map = ctx.CheckMap(0);
    if (!map)
        return std::unexpected(map.error());

    return (*map)->GetEntries().contains(ctx.GetArg(1));
}

FunctionResult builtin::MapRemove(NativeContext& ctx)
{
    auto map = ctx.CheckMap(0);
    if (!map)
        return std::unexpected(map.error());

    const Value& key = ctx.GetArg(1);
    auto& entries = (*map)->GetEntries();
    if (!entries.contains(key))
    {
        return std::unexpected(Str{
            "remove() expects a key that exists in the map" });
    }

    entries.erase(key);
    return std::monostate{};
}

FunctionResult builtin::MapKeys(NativeContext& ctx)
{
    auto map = ctx.CheckMap(0);
    if (!map)
        return std::unexpected(map.error());

    const auto& entries = (*map)->GetEntries();
    Vec<Value> out;
    out.reserve(entries.size());
    for (const auto& [k, _] : entries)
        out.push_back(k);

    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::MapValues(NativeContext& ctx)
{
    auto map = ctx.CheckMap(0);
    if (!map)
        return std::unexpected(map.error());

    const auto& entries = (*map)->GetEntries();
    Vec<Value> out;
    out.reserve(entries.size());
    for (const auto& [_, v] : entries)
        out.push_back(v);

    return MakeObject<List>(std::move(out));
}

FunctionResult builtin::StrContains(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    auto sub = ctx.CheckString(1);
    if (!sub)
        return std::unexpected(sub.error());

    return str->contains(*sub);
}

FunctionResult builtin::StrFind(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    auto sub = ctx.CheckString(1);
    if (!sub)
        return std::unexpected(sub.error());

    auto pos = str->find(*sub);
    if (pos == Str::npos)
        return std::monostate{};

    return static_cast<f64>(pos);
}

FunctionResult builtin::StrSplit(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    auto delim = ctx.CheckString(1);
    if (!delim)
        return std::unexpected(delim.error());

    if (delim->empty())
        return std::unexpected(Str{ "split() delimiter cannot be empty" });

    Vec<Value> elements;
    usize start = 0;
    usize pos = str->find(*delim, start);
    while (pos != Str::npos)
    {
        elements.push_back(MakeObject<String>(str->substr(start, pos - start)));
        start = pos + delim->size();
        pos = str->find(*delim, start);
    }
    elements.push_back(MakeObject<String>(str->substr(start)));

    return MakeObject<List>(std::move(elements));
}

FunctionResult builtin::StrJoin(NativeContext& ctx)
{
    auto list = ctx.CheckList(0);
    if (!list)
        return std::unexpected(list.error());

    auto sep = ctx.CheckString(1);
    if (!sep)
        return std::unexpected(sep.error());

    const auto& elements = (*list)->GetElements();
    Str result{};
    for (usize i = 0; i < elements.size(); i++)
    {
        if (i > 0)
            result += *sep;
        result += FormatValue(elements[i]);
    }

    return MakeObject<String>(std::move(result));
}

FunctionResult builtin::StrTrim(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    auto first = str->find_first_not_of(" \t\n\r\f\v");
    if (first == Str::npos)
        return MakeObject<String>(Str{});

    auto last = str->find_last_not_of(" \t\n\r\f\v");
    return MakeObject<String>(str->substr(first, (last - first) + 1));
}

FunctionResult builtin::StrReplace(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    auto from = ctx.CheckString(1);
    if (!from)
        return std::unexpected(from.error());

    auto to = ctx.CheckString(2);
    if (!to)
        return std::unexpected(to.error());

    if (from->empty())
    {
        return std::unexpected(Str{
            "replace() target substring cannot be empty" });
    }

    Str result = std::move(*str);
    usize pos = 0;
    while ((pos = result.find(*from, pos)) != Str::npos)
    {
        result.replace(pos, from->size(), *to);
        pos += to->size();
    }

    return MakeObject<String>(std::move(result));
}

FunctionResult builtin::StrLower(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    Str result = std::move(*str);
    std::transform(
        result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); }
    );
    return MakeObject<String>(std::move(result));
}

FunctionResult builtin::StrUpper(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    Str result = std::move(*str);
    std::transform(
        result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); }
    );
    return MakeObject<String>(std::move(result));
}

FunctionResult builtin::StrBytes(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    Vec<Value> result;
    result.reserve(str->size());
    for (auto c : *str)
        result.push_back(static_cast<f64>(static_cast<u8>(c)));

    return MakeObject<List>(std::move(result));
}

FunctionResult builtin::StrChars(NativeContext& ctx)
{
    auto str = ctx.CheckString(0);
    if (!str)
        return std::unexpected(str.error());

    Vec<Value> result;
    result.reserve(str->size());
    usize i{ 0 };
    while (i < str->size())
    {
        u8 b = static_cast<u8>((*str)[i]);
        usize charLen = 1;
        if ((b & 0xE0) == 0xC0)
            charLen = 2;
        else if ((b & 0xF0) == 0xE0)
            charLen = 3;
        else if ((b & 0xF8) == 0xF0)
            charLen = 4;

        if (i + charLen > str->size())
            charLen = 1;
        else
        {
            for (usize k = 1; k < charLen; k++)
            {
                u8 nb = static_cast<u8>((*str)[i + k]);
                if ((nb & 0xC0) != 0x80)
                {
                    charLen = 1;
                    break;
                }
            }
        }

        result.push_back(MakeObject<String>(str->substr(i, charLen)));
        i += charLen;
    }

    return MakeObject<List>(std::move(result));
}

FunctionResult builtin::Find(NativeContext& ctx)
{
    const Value& target = ctx.GetArg(0);
    if (IsList(target))
        return ListFind(ctx);
    if (IsString(target))
        return StrFind(ctx);
    return std::unexpected(Str{ "find() expects a list or string" });
}

FunctionResult builtin::Remove(NativeContext& ctx)
{
    const Value& target = ctx.GetArg(0);
    if (IsList(target))
        return ListRemove(ctx);
    if (IsMap(target))
        return MapRemove(ctx);
    return std::unexpected(Str{ "remove() expects a list or map" });
}

Opt<f64> utils::StringToNumber(StrView sv)
{
    // trim all spaces from around
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())))
        sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())))
        sv.remove_suffix(1);

    // based numbers
    if (sv.size() > 2 && sv[0] == '0')
    {
        int base = 0;
        switch (sv[1])
        {
            case 'x':
            case 'X':
                base = 16;
                break;
            case 'o':
            case 'O':
                base = 8;
                break;
            case 'b':
            case 'B':
                base = 2;
                break;
            default:
                break;
        }

        if (base != 0)
        {
            auto dg = sv.substr(2);
            u64 intVal{ 0 };
            auto [ptr, ec] =
                std::from_chars(dg.data(), dg.data() + dg.size(), intVal, base);
            if (ec != std::errc{} || ptr != dg.data() + dg.size())
            {
                return std::nullopt;
            }

            return static_cast<f64>(intVal);
        }
    }

    f64 value{ 0.0 };
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);

    if (ec != std::errc{} || ptr != sv.data() + sv.size())
        return std::nullopt;
    return value;
}
} // namespace koda
