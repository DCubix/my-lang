# Koda Binding Conventions & Idiom Reference

This reference details the exact Koda idioms to use when wrapping a C library's
auto-generated `raw.koda` into an idiomatic Koda module.

---

## 1. Module Visibility & Encapsulation

Koda exports every top-level declaration **except** names starting with `_`.

```koda
import "ffi"
import "buffer"
import "./raw" as _raw   // Private: callers cannot access mod._raw
```

- Always prefix internal helpers (`_check_ok`), private namespace structs
  (`_Colors`, `_Keys`), and callback storage slots (`_trace_log_cb`) with `_`.
- Power users who truly need raw C symbols can always `import "./raw"` directly.

---

## 2. Naming Conventions

Match Koda's built-in standard library (`math`, `fs`, `path`, `io`, `os`,
`buffer`, `ffi`):

| Kind | Convention | Examples |
| :--- | :--- | :--- |
| Public functions | `snake_case` | `init_window`, `draw_circle`, `load_image` |
| Buffer struct constructors | `snake_case` | `vec2(x = 0, y = 0)`, `color(r, g, b, a = 255)` |
| Buffer field getters/setters | `<type>_<field>`, `<type>_set_<field>` | `vec2_x(v)`, `vec2_set_x(v, x)` |
| Koda `struct` types (public) | `PascalCase` | `Size`, `CollisionInfo` |
| Private namespace structs | `_PascalCase` | `_Colors`, `_Keys`, `_Mouse` |
| Grouped constant namespaces | `snake_case` `const` instance | `colors.raywhite`, `keys.space`, `flags.vsync_hint` |
| Standalone module constants | `snake_case` or `UPPER_SNAKE` (for C macros/versions) | `version`, `pi` |
| Scoped lifecycle helpers | `with_<resource>` | `with_drawing(fn() { ... })`, `with_window(...)` |

---

## 3. Grouped Constant Namespaces (Private Struct Pattern)

Instead of exporting hundreds of flat `KEY_*` or `FLAG_*` globals, declare a
private `_` struct and export a `const` instance:

```koda
struct _MouseButtons {
    left
    right
    middle
    side
    extra
    forward
    back
}

const mouse = _MouseButtons {
    left: _raw.MOUSE_BUTTON_LEFT,
    right: _raw.MOUSE_BUTTON_RIGHT,
    middle: _raw.MOUSE_BUTTON_MIDDLE,
    side: _raw.MOUSE_BUTTON_SIDE,
    extra: _raw.MOUSE_BUTTON_EXTRA,
    forward: _raw.MOUSE_BUTTON_FORWARD,
    back: _raw.MOUSE_BUTTON_BACK,
}
```

**Why this is idiomatic in Koda:**
- Clean dot-notation: `rl.mouse.left` instead of `rl.MOUSE_BUTTON_LEFT`.
- Typo safety: `rl.mouse.lefft` raises an immediate runtime error (unknown field),
  whereas a map lookup would silently return `nil`.
- Private `_MouseButtons` does not clutter the module's public exports.

---

## 4. Zero-Copy `Buffer` Structs vs. Koda `struct`s

- **Keep C ABI structs as `Buffer`s** when they are passed by value to C or
  stored in hot loops (`Color`, `Vector2`, `Rectangle`, `Texture`, `Image`).
  This preserves zero-copy FFI calls.
- **Wrap constructors with Koda default parameters** so callers never have to
  pass boilerplate `0`s or `255`s:

```koda
fn vec2(x = 0, y = 0) => _raw.Vector2(x, y)
fn vec2_x(v) => _raw.Vector2_x(v)
fn vec2_y(v) => _raw.Vector2_y(v)
fn vec2_set(v, x, y) {
    _raw.Vector2_set_x(v, x)
    _raw.Vector2_set_y(v, y)
    return v
}

fn color(r, g, b, a = 255) => _raw.Color(r, g, b, a)
```

- **Use Koda `struct`s** when returning multi-field results from wrapped C calls
  (especially when replacing C out-parameters) where the caller won't pass the
  result straight back into C by value:

```koda
struct Dimensions {
    width
    height
}

fn screen_size() => Dimensions(_raw.GetScreenWidth(), _raw.GetScreenHeight())
```

---

## 5. Recoverable Error Handling (`Result` via `ok` / `err`)

Koda has **no exceptions**. Use the built-in `Result` struct (`ok(value)` /
`err(message)`) for fallible C operations:

```koda
fn load_image(path) {
    const img = _raw.LoadImage(path)
    if (!_raw.IsImageValid(img)) {
        return err("failed to load image: '{path}'")
    }
    return ok(img)
}

fn export_image(img, path) {
    if (!_raw.ExportImage(img, path)) {
        return err("failed to export image: '{path}'")
    }
    return ok(true)
}
```

Callers handle errors cleanly without crashing the VM:

```koda
const res = rl.load_image("sprite.png")
if (!res.ok) {
    print("Error:", res.error)
} else {
    let img = res.value
    // ...
    rl.unload_image(img)
}
```

---

## 6. Scoped Lifecycle Helpers (`with_*` + `catch`)

Because Koda does not yet have `defer`, wrap paired `Begin*`/`End*` and
`Init*`/`Close*` APIs in closure helpers that use `catch` to guarantee cleanup
even when the callback fails:

```koda
fn with_drawing(body) {
    _raw.BeginDrawing()
    const res = catch body()
    _raw.EndDrawing()
    assert(res.ok, res.error)
    return res.value
}

fn with_window(width, height, title, body, fps = 60) {
    _raw.InitWindow(width, height, title)
    if (fps != nil && fps > 0) {
        _raw.SetTargetFPS(fps)
    }
    const res = catch body()
    _raw.CloseWindow()
    assert(res.ok, res.error)
    return res.value
}
```

Always keep the individual `begin_drawing()` / `end_drawing()` functions
exported too for callers who need manual control.

---

## 7. Pointers, C Strings, Out-Params & Callbacks

### Borrowed `char*` returns (non-const `char*` mapped to `"ptr"` by `bindgen.py`)

```koda
fn text_to_upper(s) => ffi.cstr(_raw.TextToUpper(s))
```

### C-owned `char*` returns (must be freed after copying)

```koda
fn load_file_text(path) {
    const ptr = _raw.LoadFileText(path)
    if (ptr == nil) {
        return err("failed to read file: '{path}'")
    }
    const text = ffi.cstr(ptr)
    _raw.UnloadFileText(ptr)
    return ok(text)
}
```

### Out-parameters (`int *count`)

Hide pointer plumbing inside the wrapper using a local `buffer.alloc`:

```koda
fn load_file_bytes(path) {
    const count_buf = buffer.alloc(4)
    const ptr = _raw.LoadFileData(path, count_buf)
    if (ptr == nil) {
        return err("failed to read binary file: '{path}'")
    }
    const size = buffer.read_i32(count_buf, 0)
    const out = buffer.alloc(size)
    if (size > 0) {
        buffer.copy(out, 0, ffi.view(ptr, size), 0, size)
    }
    _raw.UnloadFileData(ptr)
    return ok(out)
}
```

### C Callbacks (`ffi.callback`)

Pin the `FfiCallback` handle in a module-level private variable so RC does not
deallocate the trampoline while C holds its function pointer:

```koda
let _trace_log_cb = nil

fn set_trace_log_callback(callback) {
    if (callback == nil) {
        _trace_log_cb = nil
        _raw.SetTraceLogCallback(nil)
        return
    }
    // Pin in module scope before passing to C
    _trace_log_cb = ffi.callback("void", ["i32", "cstr", "ptr"], fn(level, text, _args) {
        callback(level, text)
    })
    _raw.SetTraceLogCallback(_trace_log_cb)
}
```

> **Thread safety note:** Koda's VM is single-threaded. Only bind C callbacks
> that C invokes on the same thread as the Koda VM.

---

## 8. Koda Syntax Gotchas for Generated Code

- **Single-line function calls:** Koda uses explicit `Newline` tokens as
  statement terminators and does not skip newlines inside `foo(\n ... \n)`
  argument lists. Always keep function call arguments on a single line (use
  local `const` variables before the call if an expression is long).
- **Named struct literals support multi-line fields:** `Name {\n field: val,\n}`
  *does* allow newlines and trailing commas.

