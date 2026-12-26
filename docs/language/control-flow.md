# Control Flow

## Lexical Block Scopes

Curly braces `{ ... }` introduce a new lexical scope. Local variables declared inside a block live on the VM stack and are popped when the block exits.

```koda
let x = "outer"
{
    let x = "inner"
    print(x) // "inner"
}
print(x) // "outer"
```

## `if` / `else`

```koda
let score = 85

if (score >= 90) {
    print("A")
} else if (score >= 80) {
    print("B")
} else {
    print("C or lower")
}
```

## Ternary Operator (`cond ? a : b`)

The ternary operator is a short-circuiting conditional expression and is right-associative for chaining:

```koda
fn classify(n) => n < 0 ? "neg" : n == 0 ? "zero" : "pos"

const r = catch int("42")
const val = r.ok ? r.value : 0
```

## Recoverable Errors (`catch` & `Result`)

Because Koda has no exceptions, `catch <expr>` evaluates an expression under an error barrier and returns a `Result` struct (`{ ok, value, error }`). User functions can also construct results with `ok(value)` and `err(message)`.

Use `unwrap(res)` to extract `res.value` or re-raise `res.error`. When `res` came from `catch`, `unwrap(res)` preserves the original source location and call-stack trace instead of pointing at the `unwrap` call site:

```koda
import "fs"

const res = catch fs.read_file("config.txt")
const text = res.ok ? res.value : "default"
```

## `match` Expressions

`match` is an **expression** that evaluates its subject once and compares it against comma-separated `pattern => arm` branches. Use `_` as a wildcard fallback.

An arm can be a single expression or a `{ ... }` block whose last expression yields the arm's value (keeping `return` reserved for functions):

```koda
fn classify(n) {
    return match (n) {
        0 => "zero",
        1 => "one",
        2 => {
            let label = "two"
            "{label} (even prime)"
        },
        _ => "other ({n})",
    }
}

print(classify(2)) // "two (even prime)"
```

If no arm matches and there is no `_` arm, `match` evaluates to `nil`.

## Unified `for` Loops

Koda has **no `while` keyword** — a single `for` construct handles every looping pattern:

### 1. Infinite Loop (`for { ... }`)

```koda
let k = 0
for {
    k += 1
    if (k > 5) {
        break
    }
    if (k % 2 == 0) {
        continue
    }
    print(k) // 1, 3, 5
}
```

### 2. Condition Loop (`for (cond) { ... }`)

Acts like a `while` loop:

```koda
let countdown = 3
for (countdown > 0) {
    print(countdown)
    countdown -= 1
}
```

### 3. Exclusive Range Loop (`for (let i in start..end)`)

The `..` range operator is always **exclusive** on the upper bound (`i < end`). The range bounds are evaluated once before entering the loop.

```koda
for (let i in 0..5) {
    print(i) // 0, 1, 2, 3, 4
}
```

### 4. Collection Loop (`for (let x in collection)`)

Iterates over elements of a `List`, keys of a `Map`, or single-byte slices of a `String`:

```koda
for (let item in ["alpha", "beta", "gamma"]) {
    print(item)
}

const ages = {"alice": 30, "bob": 25}
for (let key in ages) {
    print("{key} -> {ages[key]}")
}
```

You can also bind **two** loop variables to receive `(index, element)` for lists/strings or `(key, value)` for maps:

```koda
for (let i, item in ["alpha", "beta", "gamma"]) {
    print("{i}: {item}")
}

for (let key, age in ages) {
    print("{key} is {age}")
}
```

## `break` and `continue`

- `break` exits the innermost enclosing `for` loop and cleans up any locals declared in the loop body.
- `continue` skips the rest of the current iteration and jumps to the loop's continuation point (incrementing the loop counter/index in range and collection loops).
