#include "test_harness.hpp"

TEST_CASE("phase12: named struct literals basics, ordering, defaults, and multiline")
{
    auto out = test::RunSource(
        "struct Config {\n"
        "    host,\n"
        "    port,\n"
        "    debug,\n"
        "}\n"
        "const c1 = Config { port: 8080, host: \"localhost\" }\n"
        "print(c1.host, c1.port, c1.debug == nil)\n"
        "const c2 = Config {\n"
        "    host: \"0.0.0.0\",\n"
        "    port: 3000,\n"
        "    debug: true,\n"
        "}\n"
        "print(c2.host, c2.port, c2.debug)\n"
        "const empty = Config {}\n"
        "print(empty.host == nil, empty.port == nil, empty.debug == nil)\n"
        "const newlineSep = Config {\n"
        "    host: \"api\"\n"
        "    port: 443\n"
        "}\n"
        "print(newlineSep.host, newlineSep.port)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "localhost 8080 true\n"
            "0.0.0.0 3000 true\n"
            "true true true\n"
            "api 443\n"
        )
    );
}

TEST_CASE("phase12: nested struct literals, expressions, and stack balance")
{
    auto out = test::RunSource(
        "struct Vec2 { x, y }\n"
        "struct Rect { origin, size }\n"
        "fn makeRect(w, h) {\n"
        "    const r = Rect {\n"
        "        size: Vec2 { y: h, x: w },\n"
        "        origin: Vec2 { x: 1 + 2, y: 3 * 4 },\n"
        "    }\n"
        "    let check = 99\n"
        "    return r.origin.x + r.origin.y + r.size.x + r.size.y + check\n"
        "}\n"
        "print(makeRect(10, 20))\n"
        "const res = Result { ok: true, value: 42 }\n"
        "print(res.ok, res.value, res.error == nil)\n"
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "144\n"
            "true 42 true\n"
        )
    );
}

TEST_CASE("phase12: named struct literals errors")
{
    auto dupField = test::RunSource(
        "struct P { x, y }\n"
        "const p = P { x: 1, x: 2 }\n"
    );
    CHECK(dupField.result == InterpretResult::CompileError);

    auto unknownField = test::RunSource(
        "struct P { x, y }\n"
        "const r = catch P { nope: 1 }\n"
        "print(r.ok, r.error)\n"
    );
    CHECK(unknownField.result == InterpretResult::Ok);
    CHECK_EQ(unknownField.output, Str("false Struct 'P' has no field 'nope'\n"));

    auto notAStruct = test::RunSource(
        "const x = 123\n"
        "const r = catch x { a: 1 }\n"
        "print(r.ok, r.error)\n"
    );
    CHECK(notAStruct.result == InterpretResult::Ok);
    CHECK_EQ(notAStruct.output, Str("false Expected struct type before '{'\n"));
}
