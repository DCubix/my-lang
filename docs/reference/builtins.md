# Built-in Functions

Built-in functions are registered in the global namespace and are available in every Koda script and REPL session without an `import`.

## Core Functions

| Function | Description |
| :--- | :--- |
| `print(args...)` | Formats all arguments separated by spaces and writes a trailing newline to the VM output sink (`stdout` by default). Returns `nil`. |
| `input(prompt?)` | Optionally prints `prompt` (without a newline), flushes `stdout`, and reads a line from `stdin`. Returns the line string, or `nil` on EOF. |
| `clock()` | Returns monotonic elapsed time in seconds (`f64`) from `std::chrono::steady_clock`. |
| `len(value)` | Returns the length of a `string` (byte count), `list` (element count), `map` (entry count), or `buffer` (byte count). |
| `type(value)` | Returns the runtime type name as a string (`"nil"`, `"bool"`, `"number"`, `"string"`, `"list"`, `"map"`, `"buffer"`, `"function"`, `"struct"`, a struct's name, or a `UserData` tag). |
| `str(value)` | Formats any value into a string (same representation as `print`). |
| `bool(value)` | Converts any value to `true` or `false` using Koda's truthiness rules. |
| `num(value)` | Converts a number, bool (`1`/`0`), or trimmed string (decimal, `0x`, `0o`, `0b`) to a number, or returns `nil` if unparseable. |
| `int(value)` | Converts `value` to a finite number and truncates toward zero. Errors if not a finite number. |
| `assert(cond, msg?)` | Returns `nil` if `cond` is truthy; otherwise raises a runtime error with `msg` (or a default failure message). |
| `Result(ok, value, error)` | Built-in struct type representing a recoverable outcome (`ok: bool`, `value`, `error: string \| nil`). Also returned by `catch <expr>`. |
| `ok(value)` | Convenience constructor returning `Result(true, value, nil)`. |
| `err(message)` | Convenience constructor returning `Result(false, nil, message)`. |
| `unwrap(result)` | Returns `result.value` if `result.ok` is truthy; otherwise raises a runtime error with `result.error`, preserving the original error location and stack trace if `result` came from `catch`. |

## Overloaded Functions

These helpers accept multiple target types:

| Function | Targets | Description |
| :--- | :--- | :--- |
| `slice(target, start, end)` | `list`, `string` | Returns a new list or substring from `[start, end)`. Supports negative indices and clamps out-of-range bounds. |
| `find(target, item)` | `list`, `string` | Returns the 0-based index of the first matching element or substring, or `nil` if not found. |
| `remove(target, keyOrIndex)` | `list`, `map` | Removes an element by index (supports negative indices) from a list, or deletes an existing key from a map. Returns `nil`. |

## List Functions

| Function | Description |
| :--- | :--- |
| `push(list, values...)` | Appends one or more values to `list` in place. Returns `nil`. |
| `pop(list)` | Removes and returns the last element of `list`. Errors if the list is empty. |
| `insert(list, index, value)` | Inserts `value` at `index` (supports negative indices up to `len(list)`). Returns `nil`. |
| `sort(list)` | Sorts `list` in place. Returns `nil`. |
| `reverse(list)` | Reverses `list` in place. Returns `nil`. |
| `unique(list)` | Sorts and deduplicates `list` in place. Returns `nil`. |
| `flatten(list)` | Recursively flattens nested lists and returns a new flat list. |
| `zip(listA, listB)` | Pairs elements from `listA` and `listB` into `[a, b]` pairs up to the longer list's length (padding with `nil`). |
| `as_map(pairs)` | Converts a list of `[key, value]` pairs into a new `map`. |

### Higher-Order List Functions

Higher-order functions invoke any Koda callable (script `fn`, closure, native builtin, or struct constructor) re-entrantly:

| Function | Description |
| :--- | :--- |
| `map(list, fn)` | Returns a new list containing `fn(elem)` for each element. |
| `where(list, pred)` | Returns a new list of elements for which `pred(elem)` is truthy. |
| `reduce(list, init, fn)` | Folds `list` left-to-right starting from `init` via `acc = fn(acc, elem)` and returns the final accumulator. |
| `any(list, pred)` | Returns `true` if `pred(elem)` is truthy for at least one element (short-circuits). |
| `all(list, pred)` | Returns `true` if `pred(elem)` is truthy for every element (short-circuits). |

```koda
fn square(x) { return x * x }
fn isEven(x) { return x % 2 == 0 }
fn sum(acc, x) { return acc + x }

let nums = [1, 2, 3, 4, 5, 6]
let total = reduce(map(where(nums, isEven), square), 0, sum)
print(total) // 56
```

## Map Functions

| Function | Description |
| :--- | :--- |
| `has(map, key)` | Returns `true` if `key` exists in `map`, `false` otherwise. |
| `keys(map)` | Returns a list of all keys in `map`. |
| `values(map)` | Returns a list of all values in `map`. |
| `as_list(map)` | Converts `map` into a list of `[key, value]` pairs. |

## String Functions

| Function | Description |
| :--- | :--- |
| `contains(s, sub)` | Returns `true` if `s` contains `sub`. |
| `split(s, sep)` | Splits `s` by non-empty separator `sep` and returns a list of substrings. |
| `join(list, sep)` | Formats each element of `list` and joins them with `sep`. |
| `trim(s)` | Strips leading and trailing ASCII whitespace (`" \t\n\r\f\v"`). |
| `replace(s, from, to)` | Replaces all occurrences of non-empty `from` in `s` with `to`. |
| `lower(s)` | Returns an ASCII-lowercased copy of `s`. |
| `upper(s)` | Returns an ASCII-uppercased copy of `s`. |
| `bytes(s)` | Returns a list of numeric byte values (`0..255`) for `s`. |
| `chars(s)` | Returns a list of UTF-8 code-point substrings for `s`. |
