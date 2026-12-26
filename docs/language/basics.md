# Basics & Operators

## Comments & Statements

Koda supports C-style line comments (`//`) and block comments (`/* ... */`). Semicolons are optional — newlines terminate statements automatically, though `;` can still be used to place multiple statements on one line.

```koda
// Single-line comment

/*
 * Multi-line block comment
 */

let a = 10
let b = 20; print(a + b)
```

Newlines are automatically ignored inside `(...)` and `[...]`, so function calls, parameter lists, grouped expressions, lists, and subscripts can span multiple lines without extra syntax. Inside `{ ... }` blocks — including lambdas passed inside a multiline call — newlines remain active as statement terminators:

```koda
fn sum(
    a,
    b,
) {
    return a + b
}

const result = sum(
    10,
    fn() {
        let x = 20
        return x + 12
    }()
)
```

## Variables (`let` and `const`)

- `let` declares a mutable binding.
- `const` declares an immutable binding; reassigning a `const` variable is rejected at **compile time**.

```koda
let count = 0
count = count + 1

const greeting = "Hello"
// greeting = "Hi" // Compile error: cannot reassign const variable
```

Variables declared inside `{ }` blocks are lexically scoped locals and may shadow outer bindings.

## Value Types

Koda is dynamically typed with the following runtime value types:

| Type | `type(v)` | Description |
| :--- | :--- | :--- |
| Nil | `"nil"` | Absence of a value (`nil`). |
| Boolean | `"bool"` | `true` or `false`. |
| Number | `"number"` | Unified 64-bit IEEE-754 floating-point (`f64`). |
| String | `"string"` | RC-managed UTF-8 byte string. |
| List | `"list"` | RC-managed dynamic array (`[1, 2, 3]`). |
| Map | `"map"` | RC-managed hash map (`{"a": 1}`). |
| Function / Native | `"function"` | Script closures and native C++ functions. |
| Struct Type | `"struct"` | Struct constructor/blueprint. |
| Struct Instance | `"<Name>"` | Instance of a declared `struct`, reporting its struct name. |
| UserData | `"<Tag>"` | Opaque RC-managed C++ handle (e.g., `"File"` from `io.open`). |

### Truthiness

Koda uses Python-style truthiness in conditions (`if`, `for`, `!`, `&&`, `||`):

- **Falsy:** `false`, `nil`, `0`, `""`, empty list `[]`, empty map `{}`.
- **Truthy:** Everything else (non-zero numbers, non-empty strings/collections, functions, structs, etc.).

## Strings & Interpolation

Strings can be wrapped in either double quotes (`"..."`) or single quotes (`'...'`). Standard escape sequences (`\n`, `\t`, `\r`, `\\`, `\"`, `\'`, `\{`, `\}`) are supported.

Embed any expression directly inside a string using `{expr}`:

```koda
const name = "Koda"
const version = 1
print("Welcome to {name} v{version} (2 + 2 = {2 + 2})")
```

## Operators

### Arithmetic

| Operator | Meaning | Notes |
| :---: | :--- | :--- |
| `+` | Addition / String concatenation | Concatenates when operands are strings. |
| `-` | Subtraction / Unary negation | |
| `*` | Multiplication | |
| `/` | Division | IEEE-754 `f64` division. |
| `%` | Modulo / Remainder | |

### Comparison & Equality

| Operator | Meaning |
| :---: | :--- |
| `==`, `!=` | Value equality / inequality (strings compare by content) |
| `<`, `<=`, `>`, `>=` | Ordering comparison |

### Logical & Null-Coalescing

- `&&` and `||` **short-circuit** — the right-hand side is only evaluated when needed.
- `!` performs logical negation using Koda truthiness rules.
- `??` (null-coalescing) evaluates to the left-hand side unless it is **`nil`**, in which case it evaluates and returns the right-hand side.

```koda
let unset = nil
print(unset ?? "fallback") // "fallback"
print(0 ?? 99)             // 0 (0 is falsy, but not nil!)
print(false ?? true)       // false
```

### Bitwise Operators

Bitwise operators convert numeric operands to 64-bit integers, perform the operation, and return a number:

| Operator | Meaning |
| :---: | :--- |
| `&` | Bitwise AND |
| `|` | Bitwise OR |
| `^` | Bitwise XOR |
| `~` | Bitwise NOT (unary) |
| `<<` | Left shift |
| `>>` | Right shift |

### Compound Assignments

Compound assignment works on variables, struct fields (`obj.field += 1`), and list/map subscripts (`xs[i] += 1`, `m[k] += 1`):

`+=`, `-=`, `*=`, `/=`, `&=`, `|=`, `^=`, `<<=`, `>>=`
