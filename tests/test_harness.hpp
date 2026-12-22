#pragma once

#include <cstdio>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

#include <fmt/core.h>

#include "koda/aliasing.hpp"
#include "koda/compiler.hpp"
#include "koda/diagnostic.hpp"
#include "koda/lexer.hpp"
#include "koda/source.hpp"
#include "koda/vm.hpp"

using namespace koda;

namespace test
{

struct TestCase
{
    Str name;
    std::function<void()> fn;
};

inline Vec<TestCase>& Registry()
{
    static Vec<TestCase> cases{};
    return cases;
}

struct TestRegistrar
{
    TestRegistrar(Str name, std::function<void()> fn)
    {
        Registry().push_back({ std::move(name), std::move(fn) });
    }
};

struct AssertionFailure : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

struct RunOutcome
{
    InterpretResult result{ InterpretResult::Ok };
    Str output{};
    Vec<Diagnostic> diagnostics{};
    bool lexError{ false };
    bool compileError{ false };

    bool HasDiagnosticContaining(StrView needle) const
    {
        for (const auto& d : diagnostics)
        {
            if (d.message.find(needle) != Str::npos)
                return true;
        }
        return false;
    }
};

inline RunOutcome RunSource(StrView code, bool isRepl = false)
{
    RunOutcome out{};
    SourceFile source("<test>", Str(code));
    DiagnosticEngine diagnostics{};

    Lexer lexer(source, diagnostics);
    auto tokens = lexer.Tokenize();
    if (diagnostics.HasErrors())
    {
        out.lexError = true;
        out.result = InterpretResult::CompileError;
        out.diagnostics = diagnostics.Diagnostics();
        return out;
    }

    Compiler compiler(diagnostics);
    auto script = compiler.Compile(tokens, isRepl);
    if (!script || diagnostics.HasErrors())
    {
        out.compileError = true;
        out.result = InterpretResult::CompileError;
        out.diagnostics = diagnostics.Diagnostics();
        return out;
    }

    int pipeFd[2];
    if (pipe(pipeFd) != 0)
    {
        throw std::runtime_error("pipe() failed in test harness");
    }

    std::fflush(stdout);
    int savedStdout = dup(STDOUT_FILENO);
    dup2(pipeFd[1], STDOUT_FILENO);
    close(pipeFd[1]);

    VM vm(diagnostics);
    out.result = vm.Interpret(script);

    std::fflush(stdout);
    dup2(savedStdout, STDOUT_FILENO);
    close(savedStdout);

    char buf[4096];
    ssize_t n = 0;
    while ((n = read(pipeFd[0], buf, sizeof(buf))) > 0)
    {
        out.output.append(buf, static_cast<usize>(n));
    }
    close(pipeFd[0]);

    out.diagnostics = diagnostics.Diagnostics();
    return out;
}

template <typename T>
Str ToDebugStr(const T& val)
{
    if constexpr (std::is_same_v<T, Str> || std::is_same_v<T, StrView>)
    {
        return fmt::format("\"{}\"", val);
    }
    else if constexpr (std::is_same_v<T, const char*>)
    {
        return fmt::format("\"{}\"", val);
    }
    else if constexpr (std::is_same_v<T, bool>)
    {
        return val ? "true" : "false";
    }
    else
    {
        std::ostringstream oss;
        oss << val;
        return oss.str();
    }
}

} // namespace test

#define TEST_CONCAT_IMPL(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT_IMPL(a, b)

#define TEST_CASE(name)                                                        \
    static void TEST_CONCAT(TestFn_, __LINE__)();                              \
    static ::test::TestRegistrar TEST_CONCAT(TestReg_, __LINE__)(              \
        name, &TEST_CONCAT(TestFn_, __LINE__)                                  \
    );                                                                         \
    static void TEST_CONCAT(TestFn_, __LINE__)()

#define CHECK(cond)                                                            \
    do                                                                         \
    {                                                                          \
        if (!(cond))                                                           \
        {                                                                      \
            throw ::test::AssertionFailure(                                    \
                fmt::format("{}:{}: CHECK failed: {}", __FILE__, __LINE__, #cond) \
            );                                                                 \
        }                                                                      \
    } while (false)

#define CHECK_EQ(actual, expected)                                             \
    do                                                                         \
    {                                                                          \
        const auto& _a = (actual);                                             \
        const auto& _e = (expected);                                           \
        if (!(_a == _e))                                                       \
        {                                                                      \
            throw ::test::AssertionFailure(                                    \
                fmt::format(                                                   \
                    "{}:{}: CHECK_EQ failed: {} == {}\n  actual:   {}\n"       \
                    "  expected: {}",                                          \
                    __FILE__, __LINE__, #actual, #expected,                    \
                    ::test::ToDebugStr(_a), ::test::ToDebugStr(_e)             \
                )                                                              \
            );                                                                 \
        }                                                                      \
    } while (false)
