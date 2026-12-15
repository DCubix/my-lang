#include "lang/builtins.hpp"

#include "lang/value.hpp"
#include "lang/collection.hpp"

#include <iostream>
#include <utility>
#include <chrono>
#include <algorithm>
#include <cctype>

NativeResult builtin::Print(NativeArgs args)
{
    for (usize i = 0; i < args.size(); i++)
    {
        auto v = args[i];
        std::cout << FormatValue(v);
        if (i < args.size() - 1)
            std::cout << " ";
    }
    std::cout << std::endl;
    return std::monostate{};
}

NativeResult builtin::Clock([[maybe_unused]] NativeArgs args)
{
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<f64>(now).count();
}

NativeResult builtin::Len(NativeArgs args)
{
    const Value& v = args[0];
    if (IsString(v))
        return static_cast<f64>(AsString(v).size());
    if (IsList(v))
        return static_cast<f64>(AsList(v).size());
    if (IsMap(v))
        return static_cast<f64>(AsMap(v).size());
    return std::unexpected(Str{
        "len() expects a string, list, or map",
    });
}

NativeResult builtin::Type(NativeArgs args)
{
    return MakeObject<String>(Str{ ValueTypeName(args[0]) });
}

NativeResult builtin::ListPush(NativeArgs args)
{
    if (args.size() < 2)
    {
        return std::unexpected(Str{
            "push() expects a list and at least one value argument" });
    }

    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "push() expects a list first argument" });
    }

    auto rest = args.subspan(1);
    auto& elements = AsObject(list)->As<List>().GetElements();
    for (const auto& v : rest)
        elements.push_back(v);

    return std::monostate{};
}

NativeResult builtin::ListPop(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "pop() expects a list first argument" });
    }

    auto& elements = AsObject(list)->As<List>().GetElements();

    if (elements.empty())
    {
        return std::unexpected(Str{ "pop() called on an empty list" });
    }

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

NativeResult builtin::Slice(NativeArgs args)
{
    auto target = args[0];
    if (!IsList(target) && !IsString(target))
    {
        return std::unexpected(Str{
            "slice() expects a list or a string first argument" });
    }

    auto start = args[1];
    auto end = args[2];

    if (!IsInteger(start) || !IsInteger(end))
    {
        return std::unexpected(Str{ "slice() range indices must be integers" });
    }

    if (IsList(target))
    {
        const auto& elements = AsList(target);
        usize s = ClampSliceIndex(AsInteger(start), elements.size());
        usize e = ClampSliceIndex(AsInteger(end), elements.size());

        if (s >= e)
            return MakeObject<List>(Vec<Value>{});

        return MakeObject<List>(
            Vec<Value>(elements.begin() + s, elements.begin() + e)
        );
    }

    const auto& str = AsString(target);
    usize s = ClampSliceIndex(AsInteger(start), str.size());
    usize e = ClampSliceIndex(AsInteger(end), str.size());

    if (s >= e)
        return MakeObject<String>(Str{});

    return MakeObject<String>(str.substr(s, e - s));
}

NativeResult builtin::ListSort(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "sort() expects a list first argument" });
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    std::sort(elements.begin(), elements.end(), ValueComparator);

    return std::monostate{};
}

NativeResult builtin::ListReverse(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "reverse() expects a list first argument" }
        );
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    std::reverse(elements.begin(), elements.end());

    return std::monostate{};
}

void HmFlatten(Vec<Value>& elements, Vec<Value>& out)
{
    for (auto& v : elements)
    {
        if (IsList(v))
            HmFlatten(AsObject(v)->As<List>().GetElements(), out);
        else
            out.push_back(v);
    }
}

NativeResult builtin::ListFlatten(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "flatten() expects a list first argument" }
        );
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    Vec<Value> out;
    HmFlatten(elements, out);

    return std::make_shared<List>(std::move(out));
}

NativeResult builtin::ListInsert(NativeArgs args)
{
    auto list = args[0];
    auto index = args[1];
    auto value = args[2];

    if (!IsList(list) || !IsInteger(index))
    {
        return std::unexpected(Str{
            "insert() expects a list, an integer index and a value" });
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    isize len = static_cast<isize>(elements.size());
    isize idx = static_cast<isize>(AsInteger(index));
    if (idx < 0)
        idx += len;
    if (idx < 0 || idx > len)
    {
        return std::unexpected(Str{ "insert() index out of bounds" });
    }
    elements.insert(elements.begin() + static_cast<usize>(idx), value);

    return std::monostate{};
}

NativeResult builtin::ListRemove(NativeArgs args)
{
    auto list = args[0];
    auto index = args[1];

    if (!IsList(list) || !IsInteger(index))
    {
        return std::unexpected(Str{
            "remove() expects a list and an integer index" });
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    isize len = static_cast<isize>(elements.size());
    isize idx = static_cast<isize>(AsInteger(index));
    if (idx < 0)
        idx += len;
    if (idx < 0 || idx >= len)
    {
        return std::unexpected(Str{ "remove() index out of bounds" });
    }
    elements.erase(elements.begin() + static_cast<usize>(idx));

    return std::monostate{};
}

NativeResult builtin::ListFind(NativeArgs args)
{
    auto list = args[0];
    auto value = args[1];

    const auto& elements = AsList(list);
    auto it = std::find_if(
        elements.begin(), elements.end(),
        [&value](const Value& elem) { return ValueEqual(elem, value); }
    );
    if (it == elements.end())
        return std::monostate{};

    return static_cast<f64>(std::distance(elements.begin(), it));
}

NativeResult builtin::ListAsMap(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "as_map() expects a list first argument" });
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    auto map = std::make_shared<Map>(MapTable{});
    for (auto& v : elements)
    {
        if (!IsList(v) || AsList(v).size() != 2)
        {
            return std::unexpected(Str{ "as_map() expects a list of pairs" });
        }

        auto& pair = AsList(v);
        map->As<Map>().GetEntries().insert_or_assign(pair[0], pair[1]);
    }

    return map;
}

NativeResult builtin::ListUnique(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "unique() expects a list first argument" });
    }

    auto& elements = AsObject(list)->As<List>().GetElements();
    std::sort(elements.begin(), elements.end(), ValueComparator);
    elements.erase(
        std::unique(elements.begin(), elements.end(), ValueEqual),
        elements.end()
    );

    return std::monostate{};
}

NativeResult builtin::ListZip(NativeArgs args)
{
    auto listA = args[0];
    auto listB = args[1];

    if (!IsList(listA) || !IsList(listB))
    {
        return std::unexpected(Str{ "zip() expects two lists as arguments" });
    }

    const auto& A = AsObject(listA)->As<List>().GetElements();
    const auto& B = AsObject(listB)->As<List>().GetElements();

    const auto size = std::max(A.size(), B.size());
    auto result = std::make_shared<List>(Vec<Value>{});
    auto& elements = result->As<List>().GetElements();
    for (usize i = 0; i < size; ++i)
    {
        auto first = (i < A.size()) ? A[i] : std::monostate{};
        auto second = (i < B.size()) ? B[i] : std::monostate{};
        elements.push_back(std::make_shared<List>(Vec<Value>{ first, second }));
    }

    return result;
}

NativeResult builtin::MapAsList(NativeArgs args)
{
    auto map = args[0];
    if (!IsMap(map))
    {
        return std::unexpected(Str{ "as_list() expects a map first argument" });
    }

    const auto& entries = AsObject(map)->As<Map>().GetEntries();
    auto result = std::make_shared<List>(Vec<Value>{});
    auto& elements = result->As<List>().GetElements();
    for (const auto& [k, v] : entries)
        elements.push_back(std::make_shared<List>(Vec<Value>{ k, v }));

    return result;
}

NativeResult builtin::MapHas(NativeArgs args)
{
    auto map = args[0];
    if (!IsMap(map))
    {
        return std::unexpected(Str{ "has() expects a map first argument" });
    }

    auto key = args[1];
    return AsObject(map)->As<Map>().GetEntries().contains(key);
}

NativeResult builtin::MapRemove(NativeArgs args)
{
    auto map = args[0];
    auto key = args[1];
    if (!IsMap(map))
    {
        return std::unexpected(Str{ "remove() expects a map first argument" });
    }

    auto& entries = AsObject(map)->As<Map>().GetEntries();
    if (!entries.contains(key))
    {
        return std::unexpected(Str{
            "remove() expects a key that exists in the map" });
    }

    entries.erase(key);
    return std::monostate{};
}

NativeResult builtin::MapKeys(NativeArgs args)
{
    auto map = args[0];
    if (!IsMap(map))
    {
        return std::unexpected(Str{ "keys() expects a map first argument" });
    }

    const auto& entries = AsObject(map)->As<Map>().GetEntries();
    auto result = std::make_shared<List>(Vec<Value>{});
    auto& elements = result->As<List>().GetElements();
    for (const auto& [k, _] : entries)
        elements.push_back(k);

    return result;
}

NativeResult builtin::MapValues(NativeArgs args)
{
    auto map = args[0];
    if (!IsMap(map))
    {
        return std::unexpected(Str{ "values() expects a map first argument" });
    }

    const auto& entries = AsObject(map)->As<Map>().GetEntries();
    auto result = std::make_shared<List>(Vec<Value>{});
    auto& elements = result->As<List>().GetElements();
    for (const auto& [_, v] : entries)
        elements.push_back(v);

    return result;
}

NativeResult builtin::StrContains(NativeArgs args)
{
    auto str = args[0];
    if (!IsString(str))
    {
        return std::unexpected(Str{
            "contains() expects a string first argument" });
    }
    auto sub = args[1];
    if (!IsString(sub))
    {
        return std::unexpected(Str{
            "contains() expects a string second argument" });
    }
    return AsString(str).contains(AsString(sub));
}

NativeResult builtin::StrFind(NativeArgs args)
{
    auto str = args[0];
    auto sub = args[1];
    if (!IsString(sub))
    {
        return std::unexpected(Str{ "find() expects a string second argument" }
        );
    }

    auto strVal = AsString(str);
    auto subVal = AsString(sub);
    auto it = strVal.find(subVal);
    if (it == strVal.npos)
    {
        return std::monostate{};
    }

    return static_cast<f64>(it);
}

NativeResult builtin::StrSplit(NativeArgs args)
{
    auto str = args[0];
    if (!IsString(str))
    {
        return std::unexpected(Str{ "split() expects a string first argument" }
        );
    }

    auto delim = args[1];
    if (!IsString(delim))
    {
        return std::unexpected(Str{ "split() expects a string second argument" }
        );
    }

    auto strVal = AsString(str);
    auto delimVal = AsString(delim);
    if (delimVal.empty())
    {
        return std::unexpected(Str{ "split() delimiter cannot be empty" });
    }

    auto result = std::make_shared<List>(Vec<Value>{});
    auto& elements = result->As<List>().GetElements();

    auto it = strVal.find(delimVal);
    while (it != strVal.npos)
    {
        elements.push_back(MakeObject<String>(strVal.substr(0, it)));
        strVal = strVal.substr(it + delimVal.size());
        it = strVal.find(delimVal);
    }
    elements.push_back(MakeObject<String>(strVal));

    return result;
}

NativeResult builtin::StrJoin(NativeArgs args)
{
    auto list = args[0];
    if (!IsList(list))
    {
        return std::unexpected(Str{ "join() expects a list first argument" });
    }

    auto sep = args[1];
    if (!IsString(sep))
    {
        return std::unexpected(Str{ "join() expects a string second argument" }
        );
    }

    auto strList = AsList(list);
    auto sepVal = AsString(sep);

    Str result{};

    for (auto& v : strList)
    {
        result += FormatValue(v);
        result += sepVal;
    }
    if (!strList.empty())
    {
        result.resize(result.size() - sepVal.size());
    }

    return MakeObject<String>(result);
}

NativeResult builtin::StrTrim(NativeArgs args)
{
    auto str = args[0];
    if (!IsString(str))
    {
        return std::unexpected(Str{ "trim() expects a string first argument" });
    }

    auto valStr = AsString(str);

    auto first = valStr.find_first_not_of(" \t\n\r\f\v");
    if (first == Str::npos)
    {
        return MakeObject<String>("");
    }

    auto last = valStr.find_last_not_of(" \t\n\r\f\v");
    auto trimmed = valStr.substr(first, (last - first) + 1);

    return MakeObject<String>(trimmed);
}

NativeResult builtin::StrReplace(NativeArgs args)
{
    auto str = args[0];
    auto from = args[1];
    auto to = args[2];

    if (!IsString(str) || !IsString(from) || !IsString(to))
    {
        return std::unexpected(Str{
            "replace() expects three strings as arguments" });
    }

    auto valStr = AsString(str);
    auto fromVal = AsString(from);
    auto toVal = AsString(to);
    if (fromVal.empty())
    {
        return std::unexpected(Str{
            "replace() target substring cannot be empty" });
    }

    auto result = valStr;
    usize pos = 0;
    while ((pos = result.find(fromVal, pos)) != result.npos)
    {
        result.replace(pos, fromVal.size(), toVal);
        pos += toVal.size();
    }

    return MakeObject<String>(result);
}

NativeResult builtin::StrLower(NativeArgs args)
{
    auto str = args[0];
    if (!IsString(str))
    {
        return std::unexpected(Str{ "lower() expects a string first argument" }
        );
    }

    auto valStr = AsString(str);
    auto result = valStr;
    std::transform(
        result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); }
    );

    return MakeObject<String>(result);
}

NativeResult builtin::StrUpper(NativeArgs args)
{
    auto str = args[0];
    if (!IsString(str))
    {
        return std::unexpected(Str{ "upper() expects a string first argument" }
        );
    }

    auto valStr = AsString(str);
    auto result = valStr;
    std::transform(
        result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); }
    );

    return MakeObject<String>(result);
}

NativeResult builtin::Find(NativeArgs args)
{
    if (IsList(args[0]))
        return ListFind(args);
    else if (IsString(args[0]))
        return StrFind(args);
    else
        return std::unexpected(Str{ "find() expects a list or string" });
}

NativeResult builtin::Remove(NativeArgs args)
{
    if (IsList(args[0]))
        return ListRemove(args);
    else if (IsMap(args[0]))
        return MapRemove(args);
    else
        return std::unexpected(Str{ "remove() expects a list or map" });
}
