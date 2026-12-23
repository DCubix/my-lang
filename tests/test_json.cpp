#include "test_harness.hpp"

#include "koda/collection.hpp"
#include "koda/engine.hpp"
#include "koda/json.hpp"

#include <cmath>
#include <limits>

namespace
{
using koda::json::JSON;

struct EngineRun
{
    InterpretResult result{ InterpretResult::Ok };
    Str output{};
    Str diagnostics{};
};

EngineRun RunCode(StrView code)
{
    Engine engine{};
    EngineRun out{};
    engine.SetOutputSink([&](StrView s) { out.output.append(s); });
    engine.SetDiagnosticSink([&](StrView s) { out.diagnostics.append(s); });
    out.result = engine.Eval(code);
    return out;
}
} // namespace

TEST_CASE("json: parse primitives, numbers, strings, and unicode escapes")
{
    auto nullRes = JSON::Parse("  null \t\r\n");
    CHECK(nullRes.has_value());
    CHECK(nullRes->Is<JSON::Kind::Null>());

    auto trueRes = JSON::Parse("true");
    CHECK(trueRes.has_value());
    CHECK(trueRes->Is<JSON::Kind::Bool>());
    CHECK_EQ(trueRes->Get<JSON::Kind::Bool>(), true);

    auto falseRes = JSON::Parse("false");
    CHECK(falseRes.has_value());
    CHECK_EQ(falseRes->Get<JSON::Kind::Bool>(), false);

    auto negInt = JSON::Parse("-42");
    CHECK(negInt.has_value());
    CHECK_EQ(negInt->Get<JSON::Kind::Number>(), -42.0);

    auto zero = JSON::Parse("-0");
    CHECK(zero.has_value());
    CHECK_EQ(zero->Get<JSON::Kind::Number>(), 0.0);

    auto sci = JSON::Parse("-1.25e+2");
    CHECK(sci.has_value());
    CHECK_EQ(sci->Get<JSON::Kind::Number>(), -125.0);

    auto esc = JSON::Parse(R"("a\nb\tc\r\b\f\"\\\/")");
    CHECK(esc.has_value());
    CHECK_EQ(esc->Get<JSON::Kind::String>(), Str{ "a\nb\tc\r\b\f\"\\/" });

    auto bmp = JSON::Parse(R"("\u0041\u00e9")");
    CHECK(bmp.has_value());
    CHECK_EQ(bmp->Get<JSON::Kind::String>(), Str{ "A\xC3\xA9" });

    // UTF-16 surrogate pair for U+1F600 (😀)
    auto emoji = JSON::Parse(R"("\uD83D\uDE00")");
    CHECK(emoji.has_value());
    CHECK_EQ(emoji->Get<JSON::Kind::String>(), Str{ "\xF0\x9F\x98\x80" });

    // Raw UTF-8 round-trip (must not be corrupted by signed-char cast)
    auto utf8 = JSON::Parse("\"caf\xC3\xA9\"");
    CHECK(utf8.has_value());
    CHECK_EQ(utf8->Get<JSON::Kind::String>(), Str{ "caf\xC3\xA9" });
    CHECK_EQ(utf8->Stringify(), Str{ "\"caf\xC3\xA9\"" });
}

TEST_CASE("json: containers, accessors, equality, and stringify")
{
    auto res = JSON::Parse(R"({
        "name": "koda",
        "nums": [1, -2.5, 3],
        "nested": { "ok": true, "empty": {} },
        "empty_arr": []
    })");
    CHECK(res.has_value());

    JSON doc = *res;
    CHECK(doc.Is<JSON::Kind::Object>());
    CHECK_EQ(doc.GetSize(), usize{ 4 });
    CHECK_EQ(doc["name"].Get<JSON::Kind::String>(), Str{ "koda" });
    CHECK_EQ(doc["nums"].GetSize(), usize{ 3 });
    CHECK_EQ(doc["nums"][usize{ 1 }].Get<JSON::Kind::Number>(), -2.5);
    CHECK(doc["empty_arr"].AsArray().empty());
    CHECK(doc["nested"]["empty"].AsObject().empty());

    // Default constructor produces Null (enables map operator[] insertion)
    JSON def{};
    CHECK(def.Is<JSON::Kind::Null>());
    doc["added"] = JSON::Number(7);
    CHECK_EQ(doc["added"].Get<JSON::Kind::Number>(), 7.0);

    // Equality
    auto a = JSON::Parse(R"([1, {"k": "v"}])");
    auto b = JSON::Parse(R"([1,{"k":"v"}])");
    auto c = JSON::Parse(R"([2, {"k": "v"}])");
    CHECK(a && b && c);
    CHECK(*a == *b);
    CHECK(*a != *c);

    // Compact and pretty stringify
    CHECK_EQ(JSON::Parse("[]")->Stringify(true, 2), Str{ "[]" });
    CHECK_EQ(JSON::Parse("{}")->Stringify(true, 2), Str{ "{}" });
    CHECK_EQ(JSON::Parse("[1, 2]")->Stringify(), Str{ "[1,2]" });
    CHECK_EQ(JSON::Parse("[1, 2]")->Stringify(true, 2), Str{ "[\n  1,\n  2\n]" });
    CHECK_EQ(
        JSON::Parse(R"({"a": 1})")->Stringify(true, 2), Str{ "{\n  \"a\": 1\n}" }
    );
    CHECK_EQ(JSON::Number(42.0).Stringify(), Str{ "42" });
    CHECK_EQ(JSON::Number(-0.0).Stringify(), Str{ "0" });
    CHECK_EQ(
        JSON::Number(std::numeric_limits<f64>::quiet_NaN()).Stringify(),
        Str{ "null" }
    );
    CHECK_EQ(
        JSON::Number(std::numeric_limits<f64>::infinity()).Stringify(),
        Str{ "null" }
    );

    // Control byte escaping
    CHECK_EQ(JSON::String(Str{ "\x01", 1 }).Stringify(), Str{ R"("\u0001")" });
}

TEST_CASE("json: FromValue/ToValue round-trip, DAG sharing, and cycles")
{
    auto shared = MakeObject<List>(Vec<Value>{ 1.0, 2.0 });
    auto root = MakeObject<List>(Vec<Value>{ shared, shared });
    auto dagJson = JSON::FromValue(root);
    CHECK(dagJson.has_value());
    CHECK_EQ(dagJson->Stringify(), Str{ "[[1,2],[1,2]]" });

    // Round-trip through ToValue
    Value back = dagJson->ToValue();
    CHECK(IsList(back));
    CHECK_EQ(AsList(back).size(), usize{ 2 });

    // Cyclic list must fail cleanly instead of overflowing stack
    auto cyclicList = MakeObject<List>(Vec<Value>{});
    cyclicList->As<List>().GetElements().push_back(cyclicList);
    auto cycListRes = JSON::FromValue(cyclicList);
    CHECK(!cycListRes.has_value());

    // Cyclic map must fail cleanly
    auto cyclicMap = MakeObject<Map>(MapTable{});
    cyclicMap->As<Map>().GetEntries().insert_or_assign(
        MakeObject<String>("self"), cyclicMap
    );
    auto cycMapRes = JSON::FromValue(cyclicMap);
    CHECK(!cycMapRes.has_value());
}

TEST_CASE("json: parse rejects invalid RFC 8259 inputs")
{
    const StrView badInputs[] = {
        "",
        "   ",
        "123 456",        // trailing token
        "true false",     // trailing token
        "[1 2]",          // missing comma
        "[1,]",           // trailing comma
        R"({"a":1 "b":2})", // missing comma
        R"({"a":1,})",    // trailing comma
        R"({"a":})",      // missing value
        R"({a:1})",       // unquoted key
        "01",             // leading zero
        "0x10",           // hex prefix
        "0b10",           // binary prefix
        "0o10",           // octal prefix
        "-",              // bare minus
        "1.",             // trailing dot
        "1e",             // incomplete exponent
        "1e+",            // incomplete exponent
        R"("\q")",        // invalid escape
        "\"\n\"",         // unescaped control character
        R"("\u123")",     // short unicode escape
        R"("\u123g")",    // non-hex unicode escape
        R"("\uD800")",    // unpaired high surrogate
        R"("\uD800a")",   // high surrogate without low surrogate
        R"("\uDC00")",    // unpaired low surrogate
        R"("unterminated)",
        R"("trailing\)",
        "[1, 2",
        R"({"a": 1)",
        "tru",
        "undefined",
    };

    for (StrView input : badInputs)
    {
        auto res = JSON::Parse(input);
        CHECK(!res.has_value());
    }

    // Excessive nesting depth
    Str deepOpen(600, '[');
    Str deepClose(600, ']');
    auto deepRes = JSON::Parse(deepOpen + deepClose);
    CHECK(!deepRes.has_value());
}

TEST_CASE("json: module parse, stringify, structs, and error handling")
{
    auto run = RunCode(R"(
import "json"
import "math"

let src = '\{"name": "café\\nline2", "n": -42.5, "ok": true, "empty": null, "arr": [1, 2, 3]\}'
let res = catch json.parse(src)
let data = res.value
print(data["name"])
print(data["n"])
print(data["ok"])
print(data["empty"])
print(len(data["arr"]))
print(json.stringify(data["arr"]))
print(json.stringify(data["arr"], true, 2))
print(json.stringify(math.nan))
print(json.stringify(math.inf))

struct Point { x, y }
let p = Point { x: 10, y: -3.5 }
let encoded = json.stringify(p)
let decoded = catch json.parse(encoded)
print(decoded.value["x"], decoded.value["y"])

let bad = catch json.parse("[1,]")
print(bad.ok ? "unexpected" : "caught")

let negIndent = catch json.stringify([1], true, -2)
print(negIndent.ok ? "unexpected" : "neg_indent")

let badArg = catch json.stringify([1], "yes")
print(badArg.ok ? "unexpected" : "bad_arg")
)");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(
        run.output,
        Str{ "café\nline2\n"
             "-42.5\n"
             "true\n"
             "nil\n"
             "3\n"
             "[1,2,3]\n"
             "[\n  1,\n  2,\n  3\n]\n"
             "null\n"
             "null\n"
             "10 -3.5\n"
             "caught\n"
             "neg_indent\n"
             "bad_arg\n" }
    );
}
