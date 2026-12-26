# Standard Library

Koda ships with twelve built-in standard library modules implemented in C++23. Import any of them with `import "<name>"`.

---

## `math`

```koda
import "math"
```

### Constants

| Constant | Value |
| :--- | :--- |
| `math.pi` | $\pi \approx 3.141592653589793$ |
| `math.e` | $e \approx 2.718281828459045$ |
| `math.nan` | IEEE-754 quiet `NaN` |
| `math.inf` | IEEE-754 positive infinity |

### Functions

| Category | Functions |
| :--- | :--- |
| **Trigonometric** | `sin(x)`, `cos(x)`, `tan(x)`, `asin(x)`, `acos(x)`, `atan(x)`, `atan2(y, x)` |
| **Hyperbolic** | `sinh(x)`, `cosh(x)`, `tanh(x)`, `asinh(x)`, `acosh(x)`, `atanh(x)` |
| **Powers & Roots** | `sqrt(x)`, `cbrt(x)`, `pow(x, y)`, `hypot(x, y)` |
| **Exponential & Log** | `exp(x)`, `expm1(x)`, `log(x)`, `log10(x)`, `log2(x)`, `log1p(x)` |
| **Rounding & Remainder** | `abs(x)`, `ceil(x)`, `floor(x)`, `round(x)`, `trunc(x)`, `fmod(x, y)`, `remainder(x, y)` |
| **Classification** | `is_nan(x)`, `is_inf(x)`, `is_finite(x)` |
| **Comparison & Interpolation** | `min(x, ...)`, `max(x, ...)`, `clamp(v, lo, hi)`, `lerp(a, b, t)` |

- `math.min(x, ...)` / `math.max(x, ...)`: Returns the smallest / largest of one or more numeric arguments. Raises a runtime error if called with no arguments.
- `math.clamp(v, lo, hi)`: Constrains `v` to the inclusive range $[lo, hi]$. Raises a runtime error if `lo > hi`.
- `math.lerp(a, b, t)`: Linearly interpolates between `a` and `b` using $a + (b - a) \cdot t$. Raises a runtime error if `t` is outside $[0.0, 1.0]$.

---

## `random`

```koda
import "random"
```

| Function | Description |
| :--- | :--- |
| `random.random()` | Returns a random float in $[0.0, 1.0)$. |
| `random.randint(a, b)` | Returns a random integer in $[a, b]$ (inclusive). Errors if `a > b`. |
| `random.uniform(a, b)` | Returns a random float in $[a, b)$. Errors if `a > b`. |
| `random.shuffle(list)` | Shuffles `list` in place. Returns `nil`. |
| `random.choice(list)` | Returns a random element from `list`. Errors if `list` is empty. |

---

## `sys`

```koda
import "sys"
```

| Function | Description |
| :--- | :--- |
| `sys.args()` | Returns a list of CLI argument strings passed to the VM. |
| `sys.env(name)` | Returns the value of environment variable `name`, or `nil` if unset. |
| `sys.exit(code)` | Terminates the process immediately with integer exit status `code`. |

---

## `io`

```koda
import "io"
```

The `io` module manages file and standard stream handles as RC-managed `UserData` (`"File"`).

### Standard Stream Constants

| Constant | Description |
| :--- | :--- |
| `io.stdin` | Standard input stream (readable, cannot be closed). |
| `io.stdout` | Standard output stream (writable, cannot be closed). |
| `io.stderr` | Standard error stream (writable, cannot be closed). |

### Functions

| Function | Description |
| :--- | :--- |
| `io.open(path, mode)` | Opens a file and returns a `File` handle. Supported modes: `"r"`, `"w"`, `"a"`, `"r+"`, `"w+"`, `"a+"`, and binary variants `"rb"`, `"wb"`, `"ab"`, `"r+b"`, `"w+b"`, `"a+b"`. |
| `io.read_string(file)` | Reads all remaining contents of `file` as a string. |
| `io.read_line(file)` | Reads a single line from `file` (stripping the newline), or returns `nil` at EOF. |
| `io.read_bytes(file, size)` | Reads exactly `size` bytes and returns them as a `buffer`. |
| `io.write_string(file, data)` | Writes string `data` to `file`. |
| `io.write_bytes(file, buf)` | Writes the raw bytes of `buf` (`buffer`) to `file`. |
| `io.close(file)` | Closes an opened file handle. |
| `io.is_open(file)` | Returns `true` if `file` is still open. |

```koda
import "io"

let f = io.open("/tmp/hello.txt", "w")
io.write_string(f, "Hello from Koda!\n")
io.close(f)

let r = io.open("/tmp/hello.txt", "r")
print(io.read_line(r))
io.close(r)
```

---

## `fs`

```koda
import "fs"
```

High-level filesystem helpers backed by C++23 `<filesystem>`:

| Function | Description |
| :--- | :--- |
| `fs.exists(path)` | Returns `true` if `path` exists. |
| `fs.is_file(path)` | Returns `true` if `path` is a regular file. |
| `fs.is_dir(path)` | Returns `true` if `path` is a directory. |
| `fs.list_dir(path)` | Returns a sorted list of entry filenames inside directory `path`. |
| `fs.mkdir(path)` | Recursively creates directories (`create_directories`). Returns `true` if newly created. |
| `fs.remove(path)` | Removes a single file or empty directory. Returns `true` if removed. |
| `fs.remove_all(path)` | Recursively removes a file or directory tree. Returns the number of entries removed. |
| `fs.copy(from, to)` | Copies a file or directory recursively (overwriting existing files). |
| `fs.rename(from, to)` | Moves or renames a file or directory. |
| `fs.current_dir()` | Returns the current working directory path string. |
| `fs.read_file(path)` | Reads an entire file into a string in one call. |
| `fs.write_file(path, data)` | Writes string `data` to a file (creating or truncating it). |

---

## `path`

```koda
import "path"
```

Cross-platform path manipulation backed by `std::filesystem::path`:

### Constants

| Constant | Description |
| :--- | :--- |
| `path.sep` | Platform preferred path separator (`"/"` on POSIX, `"\\"` on Windows). |

### Functions

| Function | Description |
| :--- | :--- |
| `path.join(parts...)` | Joins two or more path segments using the platform separator. |
| `path.dirname(p)` | Returns the parent directory path. |
| `path.basename(p)` | Returns the filename component (including extension). |
| `path.stem(p)` | Returns the filename without its final extension. |
| `path.ext(p)` | Returns the file extension (including the leading dot, e.g. `".koda"`). |
| `path.normalize(p)` | Lexically normalizes `.` and `..` segments. |
| `path.abs(p)` | Resolves `p` to an absolute path. |

---

## `os`

```koda
import "os"
```

Portable operating-system utilities backed by C++23 `<filesystem>`, `<chrono>`, and `<thread>`:

### Constants

| Constant | Description |
| :--- | :--- |
| `os.platform` | Current platform string (`"linux"`, `"macos"`, `"windows"`, `"android"`, `"ios"`, or `"unknown"`). |

### Functions

| Function | Description |
| :--- | :--- |
| `os.cwd()` | Returns the current working directory path string. |
| `os.chdir(dir)` | Changes the current working directory to `dir`. |
| `os.sleep(sec)` | Sleeps the current thread for `sec` seconds (must be a positive finite number). |
| `os.time()` | Returns wall-clock Unix epoch time in seconds (`f64`, from `std::chrono::system_clock`). |

---

## `buffer`

```koda
import "buffer"
```

Contiguous, bounds-checked byte buffers for binary file I/O, structured binary packing/unpacking, zero-copy sub-slices, and FFI interop. Buffers support indexing (`buf[i]`, `buf[i] = byte`, negative indices, compound assignments), `len(buf)`, `type(buf) == "buffer"`, and `for` iteration.

### Functions

| Function | Description |
| :--- | :--- |
| `buffer.alloc(size)` | Allocates a zero-initialized `buffer` of `size` bytes. |
| `buffer.from_string(s)` | Creates a `buffer` containing the raw bytes of string `s`. |
| `buffer.to_string(buf)` | Copies all bytes of `buf` into a string. |
| `buffer.slice(buf, offset, len)` | Returns a zero-copy sub-view of `buf` covering `[offset, offset + len)` that shares ownership of the backing memory. |
| `buffer.copy(dst, dstOff, src, srcOff, len)` | Copies `len` bytes from `src[srcOff..]` into `dst[dstOff..]` using overlap-safe `memmove`. Returns `len`. |
| `buffer.fill(buf, byte)` | Fills every byte in `buf` with `byte` (`0..255`). Returns `len(buf)`. |
| `buffer.read_i8(buf, offset)` / `read_u8` / `read_i16` / `read_u16` / `read_i32` / `read_u32` / `read_i64` / `read_u64` / `read_f32` / `read_f64` | Reads a native-endian typed value at byte `offset` with bounds checking. |
| `buffer.write_i8(buf, offset, val)` / `write_u8` / `write_i16` / `write_u16` / `write_i32` / `write_u32` / `write_i64` / `write_u64` / `write_f32` / `write_f64` | Writes a native-endian typed value at byte `offset` with bounds and range checking. |
| `buffer.read_cstr(buf, offset)` | Reads a NUL-terminated C string starting at `offset` (bounded by `len(buf)`). |
| `buffer.write_cstr(buf, offset, s)` | Writes `s` plus a trailing NUL byte at `offset` (verifying `len(s) + 1` fits). Returns `len(s)`. |

---

## `json`

RFC 8259 JSON parsing and serialization.

```koda
import "json"

let res = catch json.parse('\{"name": "koda", "values": [1, -2.5, true, null]\}')
if (res.ok) {
    let data = res.value
    print(data["name"])
    print(json.stringify(data["values"]))
    print(json.stringify(data["values"], true, 2))
} else {
    print("parse error:", res.error)
}
```

> **Note:** Because Koda supports `{expr}` interpolation in both single- and double-quoted strings, escape literal JSON braces inside Koda string literals as `\{` and `\}`.

### Functions

| Function | Description |
| :--- | :--- |
| `json.parse(text)` | Parses a JSON string into Koda values (`nil`, `bool`, `number`, `string`, `list`, `map`). Unescapes `\uXXXX` and UTF-16 surrogate pairs to UTF-8. Errors on invalid RFC 8259 syntax or excessive nesting depth (> 512). |
| `json.stringify(value, pretty?, indent?)` | Serializes a Koda value to a JSON string. `pretty` defaults to `false`; `indent` defaults to `4` (must be non-negative). Struct instances serialize as objects using their field names, non-finite numbers (`math.nan`, `math.inf`) serialize as `null`, and unsupported object types (functions, buffers, userdata) serialize as `null`. Errors on cyclic structures or excessive nesting depth. |

---

## `ffi`

Dynamic library loading and Foreign Function Interface utilities (powered by `libffi`).

```koda
import "ffi"

let libm = ffi.open("libm.so.6")
let pow_fn = ffi.bind(ffi.lookup(libm, "pow"), "f64", ["f64", "f64"])
print(pow_fn(2.0, 10.0)) // 1024

pow_fn = nil
ffi.close(libm)
```

### Functions

| Function | Description |
| :--- | :--- |
| `ffi.open(path)` | Loads a shared library (`.so` / `.dylib` / `.dll`) and returns an `FfiLibrary` handle. |
| `ffi.lookup(lib, name)` | Resolves an exported symbol by name from `lib` and returns an `FfiSymbol` handle that keeps the library alive. |
| `ffi.bind(sym, retType, argTypes)` | Binds an `FfiSymbol` to a callable Koda function with return type `retType` and parameter type list `argTypes` (each a type string or `FfiStruct` layout). The returned function keeps the underlying library loaded for its lifetime. |
| `ffi.bind_variadic(sym, retType, fixedArgTypes)` | Binds a variadic C function (via `ffi_prep_cif_var`) with required `fixedArgTypes`; trailing arguments are automatically marshalled following C default promotions (`bool`/`i32`/`i64`/`f64`/`cstr`/`ptr`). |
| `ffi.callback(retType, argTypes, fn)` | Allocates an RAII `FfiCallback` trampoline (`ffi_closure`) wrapping a Koda callable `fn` so it can be passed wherever `"ptr"` is expected. Keep the handle alive while C holds the pointer; callbacks must run on the VM's thread. |
| `ffi.struct_layout(types)` | Defines a C ABI struct layout (`FfiStruct`) from an ordered list of field types (primitives, nested `struct_layout`s, or `array_type`s). By-value struct arguments accept a `buffer` zero-copy, and struct returns produce a `buffer`. |
| `ffi.array_type(elemType, count)` | Defines a fixed-size C array layout (`T[count]`) usable inside `ffi.struct_layout` and `ffi.sizeof`. |
| `ffi.offsets(layout)` | Returns a list of exact platform ABI byte offsets for each field/element in `layout`. |
| `ffi.sizeof(type)` | Returns the C ABI byte size of a primitive type string (except `"void"`) or `FfiStruct` / `array_type` layout. |
| `ffi.view(ptr, byteLen)` | Wraps a C-owned `FfiPointer` as a bounds-checked, non-owning `buffer` view of `byteLen` bytes. |
| `ffi.addr(buf)` | Returns the raw `FfiPointer` to the start of `buf` (or `nil` if empty/null). |
| `ffi.read_ptr(buf, offset)` | Reads a pointer-sized field at `offset` inside `buf`, returning an `FfiPointer` or `nil`. |
| `ffi.write_ptr(buf, offset, val)` | Writes a pointer (`buffer`, `FfiPointer`, or `nil`) at `offset` inside `buf`. |
| `ffi.cstr(ptr)` | Reads a NUL-terminated C string from an `FfiPointer` (or returns `nil` for `nil`). |
| `ffi.close(lib)` | Explicitly closes `lib`. Fails with a recoverable error if any symbols or bound functions derived from `lib` are still alive. |

### Supported C Types

| Type Name | C ABI Type | Koda Conversion |
| :--- | :--- | :--- |
| `"void"` | `void` | Return type only; returns `nil`. |
| `"bool"` | `uint8_t` / `bool` | `bool` ↔ `0`/`1`. |
| `"i8"`, `"i16"`, `"i32"`, `"i64"` | Signed integers | Integer `f64` ↔ C signed integer. |
| `"u8"`, `"u16"`, `"u32"`, `"u64"` | Unsigned integers | Integer `f64` ↔ C unsigned integer. |
| `"f32"`, `"f64"` | `float`, `double` | Number `f64` ↔ C floating-point. |
| `"cstr"`, `"string"`, `"char*"` | `const char*` | `string` or `nil` ↔ NUL-terminated C string or `NULL`. |
| `"ptr"` | `void*` | `buffer`, `FfiPointer`, `FfiCallback`, or `nil` ↔ raw pointer or `NULL`. |

### C Binding Generator (`tools/bindgen.py`)

Instead of writing `ffi.lookup` / `ffi.bind` calls by hand, you can generate a Koda wrapper module directly from a C header using `tools/bindgen.py` (powered by `libclang` via `uv`):

```bash
uv run tools/bindgen.py path/to/library.h --lib foo -o foo.koda
```

Useful flags:
- `--lib <name-or-path>`: library base name (e.g. `raylib` → auto-emits cross-platform `os.platform` dispatch for `libraylib.so` / `libraylib.dylib` / `raylib.dll`) or explicit path (required).
- `--lib-linux`, `--lib-macos`, `--lib-windows`: optional per-OS library name/path overrides.
- `-o`, `--output <file>`: output `.koda` file (defaults to stdout).
- `-I <dir>` / `-D <MACRO>`: extra include directories or preprocessor defines for Clang (repeatable).
- `--prefix <prefix>`: only emit symbols whose C name starts with `<prefix>`.
- `--strip-prefix`: strip `--prefix` from emitted Koda constant and function names.

The generator resolves `typedef` chains, extracts `enum` values and simple numeric/string `#define` constants, emits `ffi.struct_layout` / `ffi.array_type` definitions with `Buffer`-backed constructors and field getters/setters (including nested structs and fixed-size arrays), binds fixed-arity C functions, and lists any skipped declarations (such as variadic functions) as comments at the bottom of the generated module.

For building clean, idiomatic Koda wrappers on top of `tools/bindgen.py` (including module encapsulation, grouped constant namespaces, `Result` error handling, `with_*` lifecycle guards, and the `koda-bindgen` agent skill), see the [FFI Binding Guide](ffi-bindings.md).

---

## `socket`

Cross-platform BSD / Winsock2 TCP socket primitives backed by RC-managed `Socket` userdata handles. Sockets are closed automatically when their last reference is dropped.

```koda
import "socket"
import "buffer"

// TCP client
let conn = socket.connect("127.0.0.1", 8080)
socket.send_all(conn, "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n")

for {
    let chunk = socket.recv(conn)
    if (len(chunk) == 0) {
        break
    }
    print(buffer.to_string(chunk))
}

socket.close(conn)
```

```koda
// TCP server
let srv = socket.listen("127.0.0.1", 0)
let addr = socket.local_addr(srv)
print("Listening on", addr["host"], addr["port"])

let client = socket.accept(srv)
let peer = socket.peer_addr(client)
print("Connected from", peer["host"], peer["port"])

socket.send_all(client, "hello\n")
socket.close(client)
socket.close(srv)
```

### Functions

| Function | Description |
| :--- | :--- |
| `socket.tcp()` | Creates a new IPv4 TCP (`AF_INET`, `SOCK_STREAM`) socket and returns a `Socket` handle. |
| `socket.connect(host, port)` | Resolves `host` (IPv4, IPv6, or hostname via `getaddrinfo`) and connects over TCP (`port` in `1..65535`), returning a `Socket` handle. |
| `socket.listen(host, port?, backlog?)` | Binds and listens for TCP connections on `host` (empty string `""` binds wildcard via `AI_PASSIVE`), `port` in `0..65535` (default `0` for an OS-assigned ephemeral port), and `backlog >= 1` (default `128`), returning a `Socket` handle. |
| `socket.accept(sock)` | Blocks until an incoming client connects to a listening `Socket` and returns the connected client `Socket` handle. |
| `socket.send(sock, data)` | Sends bytes from a `string` or `buffer` in a single syscall and returns the number of bytes written (may be less than `len(data)`). |
| `socket.send_all(sock, data)` | Loops until all bytes from a `string` or `buffer` are written and returns total bytes sent. |
| `socket.recv(sock, maxBytes?)` | Reads up to `maxBytes` bytes (default `4096`, max `< 64 MiB`) into a new `buffer`; returns an empty `buffer` (`len == 0`) on clean peer EOF. |
| `socket.local_addr(sock)` | Returns a `map` (`{"host": string, "port": number}`) with the socket's bound local IP and port. |
| `socket.peer_addr(sock)` | Returns a `map` (`{"host": string, "port": number}`) with the remote peer's IP and port (errors on unconnected/listening sockets). |
| `socket.set_timeout(sock, seconds)` | Sets read and write timeouts (`SO_RCVTIMEO` / `SO_SNDTIMEO`) in seconds; pass `nil` or `0` to clear back to blocking. Timed-out operations fail with `"Socket operation timed out"`. |
| `socket.shutdown(sock, mode?)` | Shuts down one or both halves of a connection without closing the handle. `mode` (case-insensitive, default `"rw"`) accepts `"r"`/`"read"`, `"w"`/`"write"`, or `"rw"`/`"both"`. |
| `socket.set_nodelay(sock, enabled)` | Enables or disables `TCP_NODELAY` (disabling Nagle's algorithm when `true`). |
| `socket.is_open(sock)` | Returns `true` if `sock` is still open, or `false` after it has been closed. |
| `socket.close(sock)` | Closes `sock`. Safe and idempotent if called more than once. |

---

## `http`

`libcurl`-backed HTTP/HTTPS client supporting all common HTTP verbs, custom headers, automatic JSON request bodies, timeouts, redirect control, gzip/deflate decompression, and HTTP/HTTPS-only protocol restriction (schemes such as `file://` and `ftp://` are blocked).

```koda
import "http"
import "json"

let res = http.get("https://example.com")
print(res.ok, res.status, res.headers["content-type"], len(res.body))

let created = http.post("https://httpbin.org/post", {
    "headers": {"X-Client": "koda"},
    "body": {"name": "pen", "count": 3},
    "timeout": 5,
})
let payload = json.parse(created.body)
print(created.status, payload["json"]["name"])
```

### `http.Response` Struct

| Field | Type | Description |
| :--- | :--- | :--- |
| `ok` | `bool` | `true` when `status` is in `200..299`. |
| `status` | `number` | HTTP response status code (e.g., `200`, `404`). |
| `body` | `string` / `buffer` | Response body bytes (up to 64 MiB): `string` by default, or `buffer` when `binary: true` is passed. |
| `headers` | `map` | Response headers for the final response (after redirects) with lowercased keys; duplicate headers are joined with `", "`. |

### Request Options (`options` map)

Unknown or non-string option keys are rejected. Header keys must be strings, and CR/LF characters are rejected in header keys, header values, and `user_agent` to prevent header injection.

| Key | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `method` | `string` | `"GET"` | HTTP method (case-insensitive): `"GET"`, `"POST"`, `"PUT"`, `"PATCH"`, `"DELETE"`, `"HEAD"`, or `"OPTIONS"`. Overridden by verb helpers like `http.post`. |
| `headers` | `map` | `{}` | Request headers (`string` keys, values formatted via `FormatValue`). |
| `body` | `string` / `buffer` / `map` / `list` / `struct` | none | Request payload. `map`, `list`, and `struct` values are automatically JSON-serialized with `Content-Type: application/json` (unless a `Content-Type` header is already set). `buffer` bodies are binary-safe (embedded `\0` allowed). Rejected on `HEAD` requests. |
| `timeout` | `number` / `nil` | `nil` | Total request timeout in seconds (must be finite and `>= 0`). `0` or `nil` disables the timeout; positive values are clamped to `>= 1 ms` and capped at 24 hours. |
| `follow_redirects` | `bool` | `true` | Whether to follow `3xx` redirects automatically. |
| `max_redirects` | `integer` | `10` | Maximum number of redirects to follow (`>= 0`). |
| `user_agent` | `string` | `"koda/<ver>"` | `User-Agent` header value. |
| `query` | `map` | none | Percent-encoded query parameters (`string` keys) appended to `url` before any `#fragment` (using `?` or `&`). Empty maps are ignored. |
| `binary` | `bool` | `false` | When `true`, returns `res.body` as a raw `buffer` instead of a `string` (preserving arbitrary binary bytes including `\0`). |

### Functions

| Function | Description |
| :--- | :--- |
| `http.request(url, options?)` | Performs an HTTP/HTTPS request using `options` (default method `"GET"`) and returns an `http.Response` struct. |
| `http.get(url, options?)` | Shorthand for `http.request` with `method = "GET"`. |
| `http.post(url, options?)` | Shorthand for `http.request` with `method = "POST"` (sends `Content-Length: 0` when no `body` is given). |
| `http.put(url, options?)` | Shorthand for `http.request` with `method = "PUT"` (sends `Content-Length: 0` when no `body` is given). |
| `http.patch(url, options?)` | Shorthand for `http.request` with `method = "PATCH"` (sends `Content-Length: 0` when no `body` is given). |
| `http.delete(url, options?)` | Shorthand for `http.request` with `method = "DELETE"`. |
| `http.head(url, options?)` | Shorthand for `http.request` with `method = "HEAD"` (returns empty `body`; rejects requests with a `body`). |
| `http.options(url, options?)` | Shorthand for `http.request` with `method = "OPTIONS"`. |
| `http.encode_uri(str)` | Percent-encodes a URI component via `curl_easy_escape`. |
| `http.decode_uri(str)` | Decodes a percent-encoded URI component via `curl_easy_unescape` (preserving decoded `\0` bytes). |
| `http.encode_query(map)` | Percent-encodes a `map` of `string` keys into a `k1=v1&k2=v2` query string. |
