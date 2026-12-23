#include "koda/json.hpp"

#include "koda/collection.hpp"
#include "koda/native_binder.hpp"
#include "koda/native_context.hpp"
#include "koda/object.hpp"
#include "koda/struct.hpp"
#include "koda/utils.hpp"
#include "koda/value.hpp"

#include "fmt/format.h"

#include <cmath>
#include <unordered_set>
#include <utility>

namespace koda::json
{
namespace
{
constexpr usize kMaxNestingDepth = 512;

struct ActiveGuard
{
    std::unordered_set<const koda::Object*>& active;
    const koda::Object* ptr;

    ActiveGuard(
        std::unordered_set<const koda::Object*>& set, const koda::Object* p
    )
        : active(set), ptr(p)
    {
        active.insert(ptr);
    }

    ~ActiveGuard() { active.erase(ptr); }
};

struct Parser
{
    StrView text;
    usize pos = 0;

    bool IsEof() const noexcept { return pos >= text.size(); }
    char Peek() const noexcept { return IsEof() ? '\0' : text[pos]; }

    void SkipWs() noexcept
    {
        while (!IsEof() && utils::IsWhitespace(text[pos]))
            ++pos;
    }

    bool Match(char expected) noexcept
    {
        if (IsEof() || text[pos] != expected)
            return false;
        ++pos;
        return true;
    }

    std::expected<JSON, Str> ParseValue(usize depth)
    {
        if (depth >= kMaxNestingDepth)
            return std::unexpected("Maximum nesting depth exceeded");

        SkipWs();
        if (IsEof())
            return std::unexpected("Unexpected EOF");

        switch (Peek())
        {
            case '{':
                return ParseObject(depth + 1);
            case '[':
                return ParseArray(depth + 1);
            case '"':
            {
                auto s = ParseString();
                if (!s)
                    return std::unexpected(s.error());
                return JSON::String(std::move(*s));
            }
            case 't':
                return ParseKeyword("true", JSON::Bool(true));
            case 'f':
                return ParseKeyword("false", JSON::Bool(false));
            case 'n':
                return ParseKeyword("null", JSON::Null());
            default:
                if (Peek() == '-' || utils::IsDecimal(Peek()))
                    return ParseNumber();
                return std::unexpected(
                    fmt::format("Unexpected '{}'", Peek())
                );
        }
    }

    std::expected<JSON, Str> ParseKeyword(StrView kw, JSON value)
    {
        if (text.substr(pos, kw.size()) != kw)
            return std::unexpected(fmt::format("Expected '{}'", kw));
        pos += kw.size();
        return value;
    }

    std::expected<Str, Str> ParseString()
    {
        if (!Match('"'))
            return std::unexpected("Expected '\"'");

        Str out;
        while (!IsEof())
        {
            const char c = text[pos++];
            if (c == '"')
                return out;

            if (static_cast<unsigned char>(c) < 0x20)
                return std::unexpected("Unescaped control character in string");

            if (c != '\\')
            {
                out.push_back(c);
                continue;
            }

            if (IsEof())
                return std::unexpected("Unterminated string literal");

            const char esc = text[pos++];
            switch (esc)
            {
                case '"':
                case '\\':
                case '/':
                    out.push_back(esc);
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u':
                {
                    if (pos + 4 > text.size())
                        return std::unexpected("Invalid unicode escape");
                    auto high = utils::ParseHex(text.substr(pos, 4));
                    if (!high)
                        return std::unexpected("Invalid unicode escape");
                    pos += 4;
                    u32 cp = *high;

                    if (cp >= 0xD800 && cp <= 0xDBFF)
                    {
                        if (!Match('\\') || !Match('u'))
                        {
                            return std::unexpected(
                                "Invalid unicode escape: unpaired high surrogate"
                            );
                        }
                        if (pos + 4 > text.size())
                        {
                            return std::unexpected(
                                "Invalid unicode escape: invalid low surrogate"
                            );
                        }
                        auto low = utils::ParseHex(text.substr(pos, 4));
                        if (!low || *low < 0xDC00 || *low > 0xDFFF)
                        {
                            return std::unexpected(
                                "Invalid unicode escape: invalid low surrogate"
                            );
                        }
                        pos += 4;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (*low - 0xDC00);
                    }
                    else if (cp >= 0xDC00 && cp <= 0xDFFF)
                    {
                        return std::unexpected(
                            "Invalid unicode escape: unpaired low surrogate"
                        );
                    }
                    if (!utils::AppendUtf8(out, cp))
                        return std::unexpected("Invalid unicode escape");
                    break;
                }
                default:
                    return std::unexpected(
                        fmt::format("Invalid escape sequence: \\{}", esc)
                    );
            }
        }

        return std::unexpected("Unterminated string literal");
    }

    std::expected<JSON, Str> ParseNumber()
    {
        const usize start = pos;
        if (Match('-') && !utils::IsDecimal(Peek()))
            return std::unexpected("Invalid number literal");

        if (Match('0'))
        {
            if (utils::IsDecimal(Peek()))
                return std::unexpected("Invalid number literal: leading zero");
        }
        else
        {
            while (utils::IsDecimal(Peek()))
                ++pos;
        }

        if (Match('.'))
        {
            if (!utils::IsDecimal(Peek()))
                return std::unexpected("Expected digit after '.'");
            while (utils::IsDecimal(Peek()))
                ++pos;
        }

        if (Match('e') || Match('E'))
        {
            if (!Match('+'))
                Match('-');
            if (!utils::IsDecimal(Peek()))
                return std::unexpected("Invalid scientific number literal");
            while (utils::IsDecimal(Peek()))
                ++pos;
        }

        const StrView raw = text.substr(start, pos - start);
        auto n = utils::StringToNumber(raw);
        if (!n)
            return std::unexpected(fmt::format("Invalid number: {}", raw));
        return JSON::Number(*n);
    }

    std::expected<JSON, Str> ParseArray(usize depth)
    {
        ++pos; // consume '['
        SkipWs();

        JSON::ArrayType values;
        if (!Match(']'))
        {
            do
            {
                auto value = ParseValue(depth);
                if (!value)
                    return std::unexpected(value.error());
                values.push_back(std::move(*value));
                SkipWs();
            } while (Match(','));

            if (!Match(']'))
                return std::unexpected("Expected ']'");
        }

        return JSON::Array(std::move(values));
    }

    std::expected<JSON, Str> ParseObject(usize depth)
    {
        ++pos; // consume '{'
        SkipWs();

        JSON::ObjectType object;
        if (!Match('}'))
        {
            do
            {
                SkipWs();
                auto key = ParseString();
                if (!key)
                    return std::unexpected(key.error());

                SkipWs();
                if (!Match(':'))
                    return std::unexpected("Expected ':'");

                auto value = ParseValue(depth);
                if (!value)
                    return std::unexpected(value.error());

                object.insert_or_assign(std::move(*key), std::move(*value));
                SkipWs();
            } while (Match(','));

            if (!Match('}'))
                return std::unexpected("Expected '}'");
        }

        return JSON::Object(std::move(object));
    }
};

std::expected<JSON, Str> FromValueHelper(
    const Value& value, std::unordered_set<const koda::Object*>& active,
    usize depth
)
{
    if (depth >= kMaxNestingDepth)
        return std::unexpected("Maximum nesting depth exceeded");

    return std::visit(
        utils::Overloaded{
            [](std::monostate) -> std::expected<JSON, Str>
            { return JSON::Null(); },
            [](f64 n) -> std::expected<JSON, Str> { return JSON::Number(n); },
            [](bool b) -> std::expected<JSON, Str> { return JSON::Bool(b); },
            [&](const ObjectPtr& obj) -> std::expected<JSON, Str>
            {
                if (!obj)
                    return JSON::Null();
                if (obj->IsString())
                    return JSON::String(obj->As<koda::String>().GetValue());

                if (!obj->IsList() && !obj->IsMap() && !obj->IsStructInstance())
                    return JSON::Null();

                if (active.contains(obj.get()))
                {
                    return std::unexpected(
                        "Cannot serialize cyclic value to JSON"
                    );
                }
                ActiveGuard guard{ active, obj.get() };

                switch (obj->GetType())
                {
                    case koda::ObjectType::List:
                    {
                        const auto& elems = obj->As<List>().GetElements();
                        JSON::ArrayType values;
                        values.reserve(elems.size());
                        for (const auto& e : elems)
                        {
                            auto conv = FromValueHelper(e, active, depth + 1);
                            if (!conv)
                                return std::unexpected(conv.error());
                            values.push_back(std::move(*conv));
                        }
                        return JSON::Array(std::move(values));
                    }
                    case koda::ObjectType::Map:
                    {
                        const auto& entries = obj->As<Map>().GetEntries();
                        JSON::ObjectType object;
                        object.reserve(entries.size());
                        for (const auto& [k, v] : entries)
                        {
                            auto conv = FromValueHelper(v, active, depth + 1);
                            if (!conv)
                                return std::unexpected(conv.error());
                            object.insert_or_assign(
                                FormatValue(k), std::move(*conv)
                            );
                        }
                        return JSON::Object(std::move(object));
                    }
                    case koda::ObjectType::StructInstance:
                    {
                        const auto& inst = obj->As<StructInstance>();
                        const auto& type = inst.GetStructType();
                        const auto& fields = inst.GetFields();
                        const auto& names = type->GetFieldNames();

                        JSON::ObjectType object;
                        object.reserve(fields.size());
                        for (usize i = 0; i < type->GetFieldCount(); ++i)
                        {
                            auto conv =
                                FromValueHelper(fields[i], active, depth + 1);
                            if (!conv)
                                return std::unexpected(conv.error());
                            object.insert_or_assign(names[i], std::move(*conv));
                        }
                        return JSON::Object(std::move(object));
                    }
                    default:
                        std::unreachable();
                }
            },
        },
        value
    );
}

void WriteString(StrView s, Str& out)
{
    out.push_back('"');
    for (char c : s)
    {
        const auto uc = static_cast<unsigned char>(c);
        switch (uc)
        {
            case '\\':
                out.append("\\\\");
                break;
            case '"':
                out.append("\\\"");
                break;
            case '\b':
                out.append("\\b");
                break;
            case '\f':
                out.append("\\f");
                break;
            case '\n':
                out.append("\\n");
                break;
            case '\r':
                out.append("\\r");
                break;
            case '\t':
                out.append("\\t");
                break;
            default:
                if (uc < 0x20)
                    out.append(fmt::format("\\u{:04x}", uc));
                else
                    out.push_back(c);
                break;
        }
    }
    out.push_back('"');
}

void WriteJson(
    const JSON& j, Str& out, bool pretty, usize indentSize, usize currIndent
)
{
    switch (j.GetKind())
    {
        case JSON::Kind::Null:
            out.append("null");
            break;
        case JSON::Kind::Bool:
            out.append(j.Get<JSON::Kind::Bool>() ? "true" : "false");
            break;
        case JSON::Kind::Number:
        {
            const f64 n = j.Get<JSON::Kind::Number>();
            out.append(
                std::isfinite(n) ? fmt::format("{}", n == 0.0 ? 0.0 : n)
                                 : "null"
            );
            break;
        }
        case JSON::Kind::String:
            WriteString(j.Get<JSON::Kind::String>(), out);
            break;
        case JSON::Kind::Array:
        {
            const auto& arr = j.Get<JSON::Kind::Array>();
            if (arr.empty())
            {
                out.append("[]");
                break;
            }
            const usize childIndent = currIndent + indentSize;
            out.push_back('[');
            for (usize i = 0; i < arr.size(); ++i)
            {
                if (i > 0)
                    out.push_back(',');
                if (pretty)
                {
                    out.push_back('\n');
                    out.append(childIndent, ' ');
                }
                WriteJson(arr[i], out, pretty, indentSize, childIndent);
            }
            if (pretty)
            {
                out.push_back('\n');
                out.append(currIndent, ' ');
            }
            out.push_back(']');
            break;
        }
        case JSON::Kind::Object:
        {
            const auto& obj = j.Get<JSON::Kind::Object>();
            if (obj.empty())
            {
                out.append("{}");
                break;
            }
            const usize childIndent = currIndent + indentSize;
            out.push_back('{');
            bool first = true;
            for (const auto& [k, v] : obj)
            {
                if (!first)
                    out.push_back(',');
                first = false;
                if (pretty)
                {
                    out.push_back('\n');
                    out.append(childIndent, ' ');
                }
                WriteString(k, out);
                out.append(pretty ? ": " : ":");
                WriteJson(v, out, pretty, indentSize, childIndent);
            }
            if (pretty)
            {
                out.push_back('\n');
                out.append(currIndent, ' ');
            }
            out.push_back('}');
            break;
        }
    }
}
} // namespace

JSON& JSON::operator[](Str key)
{
    assert(Is<Kind::Object>());
    return Get<Kind::Object>()[key];
}

const JSON& JSON::operator[](Str key) const
{
    assert(Is<Kind::Object>());
    return Get<Kind::Object>().at(key);
}

JSON& JSON::operator[](usize idx) noexcept
{
    assert(Is<Kind::Array>());
    return Get<Kind::Array>()[idx];
}

const JSON& JSON::operator[](usize idx) const
{
    assert(Is<Kind::Array>());
    return Get<Kind::Array>().at(idx);
}

usize JSON::GetSize() const noexcept
{
    if (Is<Kind::Array>())
        return Get<Kind::Array>().size();
    if (Is<Kind::Object>())
        return Get<Kind::Object>().size();
    return 0;
}

bool JSON::operator==(const JSON& other) const noexcept
{
    return m_self == other.m_self;
}

bool JSON::operator!=(const JSON& other) const noexcept
{
    return !(*this == other);
}

std::expected<JSON, Str> JSON::Parse(StrView text)
{
    Parser parser{ text };
    auto value = parser.ParseValue(0);
    if (!value)
        return std::unexpected(value.error());
    parser.SkipWs();
    if (!parser.IsEof())
        return std::unexpected("Unexpected token after JSON value");
    return value;
}

std::expected<JSON, Str> JSON::FromValue(const Value& value)
{
    std::unordered_set<const koda::Object*> active;
    return FromValueHelper(value, active, 0);
}

Str JSON::Stringify(bool pretty, usize indentSize) const
{
    Str out;
    WriteJson(*this, out, pretty, indentSize, 0);
    return out;
}

Value JSON::ToValue() const
{
    switch (GetKind())
    {
        case Kind::String:
            return MakeObject<koda::String>(Get<Kind::String>());
        case Kind::Number:
            return Get<Kind::Number>();
        case Kind::Bool:
            return Get<Kind::Bool>();
        case Kind::Null:
            return Get<Kind::Null>();
        case Kind::Array:
        {
            Vec<Value> values;
            values.reserve(GetSize());
            for (const auto& e : AsArray())
                values.push_back(e.ToValue());
            return MakeObject<koda::List>(std::move(values));
        }
        case Kind::Object:
        {
            koda::MapTable values;
            values.reserve(GetSize());
            for (const auto& [k, v] : AsObject())
                values.insert_or_assign(
                    MakeObject<koda::String>(k), v.ToValue()
                );
            return MakeObject<koda::Map>(std::move(values));
        }
    }
    std::unreachable();
}

void RegisterModule(VM& vm)
{
    vm.RegisterModule("json")
        .Fn("parse",
            [](Str text) -> std::expected<Value, Str>
            {
                auto parsed = JSON::Parse(text);
                if (!parsed)
                    return std::unexpected(parsed.error());
                return parsed->ToValue();
            })
        .RawFn(
            "stringify", std::nullopt,
            [](NativeContext& ctx) -> FunctionResult
            {
                if (ctx.GetArgCount() > 3 || ctx.GetArgCount() < 1)
                {
                    return std::unexpected(
                        "stringify() expects 1 mandatory argument and up to 2 "
                        "optional ones"
                    );
                }
                const auto& value = ctx.GetArg(0);

                bool pretty = false;
                if (ctx.GetArgCount() >= 2)
                {
                    auto val = ctx.CheckBool(1);
                    if (!val)
                        return std::unexpected(val.error());
                    pretty = *val;
                }

                usize indentSize = 4;
                if (ctx.GetArgCount() >= 3)
                {
                    auto val = ctx.CheckInteger(2);
                    if (!val)
                        return std::unexpected(val.error());
                    if (*val < 0)
                    {
                        return std::unexpected(
                            "stringify() indent size must be non-negative"
                        );
                    }
                    indentSize = static_cast<usize>(*val);
                }

                auto json = JSON::FromValue(value);
                if (!json)
                    return std::unexpected(json.error());
                return MakeObject<koda::String>(
                    json->Stringify(pretty, indentSize)
                );
            }
        );
}
} // namespace koda::json
