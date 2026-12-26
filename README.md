<p align="center">
  <img src="docs/assets/logo.svg" alt="Koda Logo" width="84" height="84" />
</p>

# Koda

> Named after the Portuguese dev slang **"coda"** (*"code it!"*) — built so you can just open a file or embed an engine and **code it**.

**Koda** (`*.koda`) is a lightweight, dynamically typed scripting and embedding language written in **C++23**. It compiles source code in a single pass to bytecode and executes it on a stack-based Virtual Machine with deterministic Reference Counting (RC) for heap objects.

## Highlights

- **Clean, compact syntax:** C-style `{ }` blocks with optional semicolons, `let` / `const`, `fn`, `{expr}` string interpolation, and expression-oriented `match`.
- **Unified `for` loop:** One loop construct for infinite loops (`for { }`), conditions (`for (cond)`), exclusive ranges (`for (let i in 0..n)`), and collections (`for (let x in items)`).
- **Data-only structs:** Plain `struct` records + C-style functions (no classes, inheritance, methods, or exceptions).
- **Batteries-included stdlib:** `math`, `random`, `sys`, `io`, `fs`, and `path` modules plus higher-order builtins (`map`, `where`, `reduce`, `any`, `all`).
- **Built for C++23 embedding:** Simple `koda::Engine` facade with native bindings, redirectable I/O and diagnostic sinks, and configurable sandboxing.

## Quick Taste

```js
import "math"

struct Vec2 {
    x,
    y,
}

fn length(v) {
    return math.hypot(v.x, v.y)
}

for (let p in [Vec2(3, 4), Vec2(5, 12)]) {
    print("{p} -> {length(p)}")
}
```

## Install & Update

Install the latest prebuilt release on Linux/macOS (add `--sdk` for the `koda_core` embedding library):

```bash
curl -fsSL https://raw.githubusercontent.com/DCubix/koda-lang/main/scripts/install.sh | bash
```

Check for or apply updates later:

```bash
./scripts/install.sh --check
./scripts/install.sh --update
```

## Build & Run

Requires a C++23 compiler and [Xmake](https://xmake.io/):

```bash
# Build koda_core and koda CLI/REPL
xmake build

# Run the automated test suite
xmake test

# Run a script or one-liner
xmake run -w . koda examples/01_expressions_and_operators.koda
xmake run koda -e 'print("Just code it!")'

# Launch the interactive REPL (ASCII splash, colors, Up/Down history, multi-line)
xmake run koda
```

## Documentation

Full language guide, standard library reference, and C++ embedding docs live in [`docs/`](docs/index.md). Preview locally with [Material for MkDocs](https://squidfunk.github.io/mkdocs-material/):

```bash
uvx --with mkdocs-material --with ./editors/pygments mkdocs serve -a 127.0.0.1:8001
```
