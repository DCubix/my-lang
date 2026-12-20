# Collections

Koda provides two built-in heap-allocated collection types: **Lists** and **Maps**. Both are reference-counted (`ObjectPtr`), mutable, and dynamically typed.

## Lists

Create a list with `[...]`:

```koda
let nums = [10, 20, 30, 40]
let mixed = [1, "two", true, nil, [5, 6]]
```

### Indexing & Mutation

Lists support 0-based indexing and **negative indexing** from the end (`-1` is the last element). Compound assignments work directly on list elements:

```koda
let xs = [10, 20, 30]
print(xs[0])   // 10
print(xs[-1])  // 30

xs[1] = 25
xs[0] += 5
print(xs)      // [15, 25, 30]
```

Out-of-bounds or non-integer indices raise a runtime error.

### Common Operations

See [Built-in Functions](../reference/builtins.md#list-functions) for the full list of helpers (`push`, `pop`, `insert`, `remove`, `slice`, `sort`, `reverse`, `flatten`, `unique`, `zip`, `map`, `where`, `reduce`, `any`, `all`).

## Maps

Create a hash map with `{ key: value, ... }`:

```koda
let scores = {
    "alice": 95,
    "bob": 82,
    "carol": 91,
}
```

### Keys & Access

Any Koda `Value` can be used as a map key (strings, numbers, booleans, `nil`, objects). Strings hash and compare by **content**, not pointer identity.

```koda
print(scores["alice"])  // 95
scores["dave"] = 88
scores["alice"] += 5
print(len(scores))      // 4
```

Looking up a missing key returns `nil`. Use `has(map, key)` to distinguish a missing key from a key mapped to `nil`.

See [Built-in Functions](../reference/builtins.md#map-functions) for `has`, `remove`, `keys`, `values`, `as_list`, and `as_map`.

## Iterating Collections

Use `for (let x in collection)` to iterate over list items or map keys:

```koda
for (let n in [1, 2, 3]) {
    print(n)
}

for (let k in scores) {
    print("{k}: {scores[k]}")
}
```

## Edge Cases: UTF-8 Strings & IEEE-754 `NaN` Keys

### UTF-8 Strings

Koda strings are UTF-8 byte sequences:

- `len(s)` and `s[i]` operate on **bytes** (O(1) indexing).
- Use `bytes(s)` to get a list of byte values (`0..255`).
- Use `chars(s)` to split a UTF-8 string into a list of Unicode code-point strings.

```koda
const greeting = "café € 🚀"
print(len(greeting))         // byte length (14)
print(len(chars(greeting)))  // code-point count (8)
print(chars(greeting))       // ["c", "a", "f", "é", " ", "€", " ", "🚀"]
```

### `NaN` and `Infinity`

Numbers follow IEEE-754 `f64` rules:

- `math.nan == math.nan` is `false` — use `math.is_nan(x)`, `math.is_inf(x)`, and `math.is_finite(x)`.
- Inside a **Map**, all `NaN` values are canonicalized to a single key slot so `m[math.nan]` and `m[math.sqrt(-1)]` refer to the same entry instead of leaking duplicate keys.
