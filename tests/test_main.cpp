#include "test_harness.hpp"

#include <fmt/core.h>

int main()
{
    usize passed = 0;
    usize failed = 0;

    for (const auto& tc : test::Registry())
    {
        try
        {
            tc.fn();
            ++passed;
        }
        catch (const std::exception& e)
        {
            ++failed;
            fmt::println(stderr, "[FAIL] {}\n  {}", tc.name, e.what());
        }
    }

    fmt::println(
        "Tests: {} passed, {} failed, {} total", passed, failed,
        passed + failed
    );
    return failed == 0 ? 0 : 1;
}
