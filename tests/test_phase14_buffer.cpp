#include "test_harness.hpp"

#include "koda/buffer.hpp"
#include "koda/engine.hpp"

#include <limits>

namespace
{
struct EngineRun
{
    InterpretResult result{ InterpretResult::Ok };
    Str output{};
    Str diagnostics{};
};

EngineRun RunWithBuffers(
    StrView code, const Vec<std::pair<Str, Value>>& globals
)
{
    Engine engine{};
    EngineRun out{};
    engine.SetOutputSink([&](StrView s) { out.output.append(s); });
    engine.SetDiagnosticSink([&](StrView s) { out.diagnostics.append(s); });
    for (const auto& [name, val] : globals)
        engine.SetGlobal(name, val);
    out.result = engine.Eval(code);
    return out;
}
} // namespace

TEST_CASE("phase14: buffer factories, views, and null guard")
{
    auto zeroed = Buffer::Alloc(4);
    CHECK(zeroed->IsOwned());
    CHECK_EQ(zeroed->GetSize(), usize{ 4 });
    for (usize i = 0; i < 4; ++i)
        CHECK_EQ(static_cast<int>(zeroed->GetData()[i]), 0);

    auto empty = Buffer::Alloc(0);
    CHECK(empty->IsOwned());
    CHECK_EQ(empty->GetSize(), usize{ 0 });

    auto fromBytes = Buffer::FromBytes({ 10, 20, 30 });
    CHECK(fromBytes->IsOwned());
    CHECK_EQ(fromBytes->GetSize(), usize{ 3 });
    CHECK_EQ(static_cast<int>(fromBytes->GetData()[0]), 10);
    CHECK_EQ(static_cast<int>(fromBytes->GetData()[1]), 20);
    CHECK_EQ(static_cast<int>(fromBytes->GetData()[2]), 30);

    Arr<u8, 3> raw{ 1, 2, 3 };
    auto view = Buffer::View(raw.data(), raw.size());
    CHECK(!view->IsOwned());
    CHECK_EQ(view->GetSize(), usize{ 3 });
    view->GetData()[1] = 99;
    CHECK_EQ(static_cast<int>(raw[1]), 99);

    // Null pointer view must clamp size to 0 rather than expose dangling size
    auto nullView = Buffer::View(nullptr, 16);
    CHECK(!nullView->IsOwned());
    CHECK_EQ(nullView->GetSize(), usize{ 0 });
    CHECK(nullView->GetData() == nullptr);
}

TEST_CASE("phase14: buffer slicing, shared ownership, and bounds checks")
{
    SP<Buffer> slice{};
    {
        auto parent = Buffer::FromBytes({ 10, 20, 30, 40, 50 });
        auto res = parent->Slice(1, 3);
        CHECK(res.has_value());
        slice = *res;
        CHECK(slice->IsOwned());
        CHECK_EQ(slice->GetSize(), usize{ 3 });

        // Mutation through slice reflects in parent
        slice->GetData()[1] = 77;
        CHECK_EQ(static_cast<int>(parent->GetData()[2]), 77);

        // Nested slice
        auto nested = slice->Slice(1, 2);
        CHECK(nested.has_value());
        CHECK_EQ(static_cast<int>((*nested)->GetData()[0]), 77);
        CHECK_EQ(static_cast<int>((*nested)->GetData()[1]), 40);

        // Empty slice at exact end is valid
        auto endEmpty = parent->Slice(5, 0);
        CHECK(endEmpty.has_value());
        CHECK_EQ((*endEmpty)->GetSize(), usize{ 0 });

        // Out-of-bounds and overflow-prone slices fail
        CHECK(!parent->Slice(6, 0).has_value());
        CHECK(!parent->Slice(3, 3).has_value());
        CHECK(!parent->Slice(std::numeric_limits<usize>::max(), 1).has_value());
        CHECK(!parent->Slice(1, std::numeric_limits<usize>::max()).has_value());
    }
    // Parent SP dropped; slice must still keep backing memory alive
    CHECK_EQ(static_cast<int>(slice->GetData()[0]), 20);
    CHECK_EQ(static_cast<int>(slice->GetData()[1]), 77);
    CHECK_EQ(static_cast<int>(slice->GetData()[2]), 40);
}

TEST_CASE("phase14: buffer value semantics, indexing, and compound assignment")
{
    auto b1 = Buffer::FromBytes({ 5, 10, 15, 20 });
    auto b2 = Buffer::FromBytes({ 5, 10, 15, 20 });
    auto empty = Buffer::Alloc(0);

    auto out = RunWithBuffers(
        "print(type(b1))\n"
        "print(len(b1))\n"
        "print(b1)\n"
        "print(bool(b1), bool(empty))\n"
        "print(b1 == b1, b1 == b2)\n"
        "print(b1[0], b1[-1])\n"
        "let assigned = (b1[1] = 42)\n"
        "b1[0] += 10\n"
        "b1[-1] *= 2\n"
        "print(assigned, b1[0], b1[1], b1[3])\n",
        {
            { "b1", Value{ b1 } },
            { "b2", Value{ b2 } },
            { "empty", Value{ empty } },
        }
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "buffer\n"
            "4\n"
            "<buffer 4 bytes>\n"
            "true false\n"
            "true false\n"
            "5 20\n"
            "42 15 42 40\n"
        )
    );
}

TEST_CASE("phase14: buffer iteration (single and pair)")
{
    auto buf = Buffer::FromBytes({ 11, 22, 33 });

    auto out = RunWithBuffers(
        "let sum = 0\n"
        "for (let b in buf) {\n"
        "    sum += b\n"
        "}\n"
        "print(sum)\n"
        "for (let i, b in buf) {\n"
        "    print(\"{i}:{b}\")\n"
        "}\n",
        { { "buf", Value{ buf } } }
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "66\n"
            "0:11\n"
            "1:22\n"
            "2:33\n"
        )
    );
}

TEST_CASE("phase14: buffer indexing and byte range runtime errors")
{
    auto buf = Buffer::Alloc(3);

    auto out = RunWithBuffers(
        "print((catch buf[3]).ok)\n"
        "print((catch buf[-4]).ok)\n"
        "print((catch buf[1.5]).ok)\n"
        "print((catch buf[\"a\"]).ok)\n"
        "print((catch (buf[0] = -1)).ok)\n"
        "print((catch (buf[0] = 256)).ok)\n"
        "print((catch (buf[0] = 1.5)).ok)\n"
        "print((catch (buf[0] = \"x\")).ok)\n"
        "print(buf[0])\n",
        { { "buf", Value{ buf } } }
    );

    CHECK(out.result == InterpretResult::Ok);
    CHECK_EQ(
        out.output,
        Str(
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "false\n"
            "0\n"
        )
    );
}
