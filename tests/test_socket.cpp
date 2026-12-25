#include "test_harness.hpp"

#include "koda/engine.hpp"

namespace
{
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

TEST_CASE("socket: tcp creation, type, is_open, and idempotent close")
{
    auto run = RunCode(R"(
        import "socket"
        let s = socket.tcp()
        print(type(s))
        print(socket.is_open(s))
        print(socket.close(s))
        print(socket.is_open(s))
        print(socket.close(s))
        print(socket.is_open(s))
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "Socket\ntrue\nnil\nfalse\nnil\nfalse\n" });
}

TEST_CASE("socket: RAII cleanup across many scopes")
{
    auto run = RunCode(R"(
        import "socket"
        for (let i in 0..64) {
            let s = socket.tcp()
            assert(socket.is_open(s))
        }
        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: argument validation and wrong userdata type")
{
    auto run = RunCode(R"(
        import "socket"
        import "io"

        let r1 = catch socket.tcp(1)
        assert(!r1.ok)

        let r2 = catch socket.is_open(123)
        assert(!r2.ok)

        let r3 = catch socket.close("nope")
        assert(!r3.ok)

        let r4 = catch socket.is_open(io.stdin)
        assert(!r4.ok)

        let r5 = catch socket.close(io.stdin)
        assert(!r5.ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: sandbox DisableModule blocks import")
{
    Engine engine{};
    Str diagnostics{};
    engine.SetDiagnosticSink([&](StrView s) { diagnostics.append(s); });
    engine.DisableModule("socket");

    auto result = engine.Eval(R"(import "socket")");
    CHECK(result == InterpretResult::RuntimeError);
    CHECK(diagnostics.find("disabled") != Str::npos);
}
