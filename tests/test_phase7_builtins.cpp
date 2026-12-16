#include "test_harness.hpp"

TEST_CASE("Phase 7: List builtins (push, pop, insert, remove, find, slice)")
{
    auto res = test::RunSource(
        "let xs = [1, 2]\n"
        "push(xs, 3)\n"
        "push(xs, 4, 5)\n"
        "let popped = pop(xs)\n"
        "print(xs, popped)\n"
        "insert(xs, 0, 0)\n"
        "insert(xs, 5, 99)\n"
        "remove(xs, 1)\n"
        "remove(xs, -1)\n"
        "print(xs)\n"
        "let words = [\"alpha\", \"beta\", \"gamma\"]\n"
        "print(find(words, \"beta\"), find(words, \"missing\"))\n"
        "print(slice(xs, 1, 3), slice(xs, -2, 4), slice(xs, 3, 1), slice([], 0, 0))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("[1, 2, 3, 4] 5\n"
            "[0, 2, 3, 4]\n"
            "1 nil\n"
            "[2, 3] [3, 4] [] []\n")
    );
}

TEST_CASE("Phase 7: List builtins (sort, reverse, flatten, unique, zip, as_map)")
{
    auto res = test::RunSource(
        "let nums = [3, 1, 4, 1, 5, 9, 2]\n"
        "sort(nums)\n"
        "print(nums)\n"
        "reverse(nums)\n"
        "print(nums)\n"
        "let nested = [1, [2, [3, 4]], 5]\n"
        "print(flatten(nested))\n"
        "let dupStrs = [\"b\", \"a\", \"b\", \"c\", \"a\"]\n"
        "unique(dupStrs)\n"
        "print(dupStrs)\n"
        "print(zip([1, 2], [\"x\", \"y\", \"z\"]))\n"
        "let m = as_map([[\"k1\", 10], [\"k2\", 20]])\n"
        "print(m[\"k1\"], m[\"k2\"], len(m))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("[1, 1, 2, 3, 4, 5, 9]\n"
            "[9, 5, 4, 3, 2, 1, 1]\n"
            "[1, 2, 3, 4, 5]\n"
            "[a, b, c]\n"
            "[[1, x], [2, y], [nil, z]]\n"
            "10 20 2\n")
    );
}

TEST_CASE("Phase 7: Map builtins (has, remove, keys, values, as_list)")
{
    auto res = test::RunSource(
        "let m = { \"a\": 1, \"b\": 2 }\n"
        "print(has(m, \"a\"), has(m, \"z\"))\n"
        "remove(m, \"a\")\n"
        "print(has(m, \"a\"), len(m))\n"
        "print(keys(m), values(m), as_list(m))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("true false\n"
            "false 1\n"
            "[b] [2] [[b, 2]]\n")
    );
}

TEST_CASE("Phase 7: String builtins (contains, find, split, join, trim, slice, replace, lower, upper)")
{
    auto res = test::RunSource(
        "let raw = \"  alpha,beta,gamma  \"\n"
        "let trimmed = trim(raw)\n"
        "let parts = split(trimmed, \",\")\n"
        "print(trimmed)\n"
        "print(trim(\"   \\t\\n  \") == \"\")\n"
        "print(parts)\n"
        "print(join(parts, \" | \"), join([1, true, nil], \"-\"), join([], \",\") == \"\")\n"
        "print(contains(\"hello world\", \"world\"), contains(\"hello\", \"xyz\"))\n"
        "print(find(\"hello world\", \"world\"), find(\"hello\", \"z\"))\n"
        "print(slice(\"abcdef\", 1, -1), slice(\"abcdef\", 4, 2) == \"\")\n"
        "print(replace(\"foo bar foo\", \"foo\", \"baz\"))\n"
        "print(replace(\"aba\", \"a\", \"aa\"))\n"
        "print(lower(\"HeLLo 123\"), upper(\"HeLLo 123\"))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("alpha,beta,gamma\n"
            "true\n"
            "[alpha, beta, gamma]\n"
            "alpha | beta | gamma 1-true-nil true\n"
            "true false\n"
            "6 nil\n"
            "bcde true\n"
            "baz bar baz\n"
            "aabaa\n"
            "hello 123 HELLO 123\n")
    );
}

TEST_CASE("Phase 7: Builtin runtime error cases")
{
    // push errors
    CHECK(test::RunSource("push()\n").result == InterpretResult::RuntimeError);
    CHECK(test::RunSource("let xs = []\npush(xs)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("push(123, 1)\n").result ==
          InterpretResult::RuntimeError);

    // pop errors
    CHECK(test::RunSource("pop([])\n").result == InterpretResult::RuntimeError);
    CHECK(test::RunSource("pop(123)\n").result ==
          InterpretResult::RuntimeError);

    // insert / remove bounds & type errors
    CHECK(test::RunSource("insert([1, 2], 5, 9)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("insert([1, 2], -5, 9)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("remove([1, 2], 5)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("remove([1, 2], -5)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("remove({}, \"missing\")\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("remove(123, 0)\n").result ==
          InterpretResult::RuntimeError);

    // slice / find / as_map / split / replace errors
    CHECK(test::RunSource("slice(123, 0, 1)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("slice([1, 2], 0.5, 1)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("find(123, 1)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("as_map([1, 2])\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("split(\"abc\", \"\")\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("replace(\"abc\", \"\", \"x\")\n").result ==
          InterpretResult::RuntimeError);
}

TEST_CASE("Phase 7: Higher-order builtins (map, where, reduce, any, all)")
{
    auto res = test::RunSource(
        "fn double(x) { return x * 2 }\n"
        "fn isEven(x) { return x % 2 == 0 }\n"
        "fn add(acc, x) { return acc + x }\n"
        "let nums = [1, 2, 3, 4, 5]\n"
        "print(map(nums, double))\n"
        "print(where(nums, isEven))\n"
        "print(reduce(nums, 0, add))\n"
        "print(any(nums, isEven), all(nums, isEven))\n"
        "fn isPos(x) { return x > 0 }\n"
        "print(all(nums, isPos), any([], isPos), all([], isPos))\n"
        "// Native functions and struct constructors as callbacks\n"
        "struct Box { v }\n"
        "print(map([1, \"a\", true], type))\n"
        "print(map([10, 20], Box))\n"
    );
    CHECK(res.result == InterpretResult::Ok);
    CHECK_EQ(
        res.output,
        Str("[2, 4, 6, 8, 10]\n"
            "[2, 4]\n"
            "15\n"
            "true false\n"
            "true false true\n"
            "[number, string, bool]\n"
            "[Box{ v: 10 }, Box{ v: 20 }]\n")
    );
}

TEST_CASE("Phase 7: Re-entrant calls (nested map, closures, short-circuit, errors)")
{
    // Nested re-entrant calls + closure capturing upvalues + short-circuiting
    {
        auto res = test::RunSource(
            "fn makeAdder(k) {\n"
            "    fn inner(x) { return x + k }\n"
            "    return inner\n"
            "}\n"
            "let add10 = makeAdder(10)\n"
            "fn mapAdd10(row) { return map(row, add10) }\n"
            "print(map([[1, 2], [3, 4]], mapAdd10))\n"
            "let anyCalls = 0\n"
            "fn stopAt2(x) { anyCalls += 1; return x == 2 }\n"
            "print(any([1, 2, 3, 4], stopAt2), anyCalls)\n"
            "let allCalls = 0\n"
            "fn failAt3(x) { allCalls += 1; return x < 3 }\n"
            "print(all([1, 2, 3, 4], failAt3), allCalls)\n"
        );
        CHECK(res.result == InterpretResult::Ok);
        CHECK_EQ(
            res.output,
            Str("[[11, 12], [13, 14]]\n"
                "true 2\n"
                "false 3\n")
        );
    }

    // Non-callable callback fails even on empty list
    CHECK(test::RunSource("map([], 42)\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("where([1], \"nope\")\n").result ==
          InterpretResult::RuntimeError);
    CHECK(test::RunSource("reduce([1], 0, nil)\n").result ==
          InterpretResult::RuntimeError);

    // Wrong callback arity -> runtime error
    CHECK(test::RunSource("fn add(a, b) { return a + b }\nmap([1, 2], add)\n")
              .result == InterpretResult::RuntimeError);

    // Runtime error inside script callback propagates cleanly without crashing
    CHECK(test::RunSource(
              "fn bad(x) { return x / \"oops\" }\n"
              "map([1, 2], bad)\n"
          )
              .result == InterpretResult::RuntimeError);
}
