# Koda

!!! quote "Why *Koda*?"
    The name comes from the Portuguese developer anglicism **"coda"** — *"code it!"*. Koda is designed around that same spirit: minimal boilerplate, clear semantics, and an easy-to-embed C++23 engine so you can sit down and **just code it**.

**Koda** (`*.koda`) is a lightweight, dynamically typed scripting and embedding language written in **C++23**. It compiles source code in a single pass to bytecode and executes it on a stack-based Virtual Machine with deterministic Reference Counting (RC) for heap objects.

## Design Philosophy

- **Compact, familiar syntax** — C-style `{ }` blocks with optional semicolons (newline-terminated statements), `let` / `const` bindings, `fn` declarations, and `{expr}` string interpolation.
- **Unified control flow** — One `for` loop covers infinite loops (`for { }`), condition loops (`for (cond)`), exclusive ranges (`for (let i in 0..n)`), and collection iteration (`for (let x in items)`), paired with expression-oriented `match`.
- **Data-oriented structs, no OOP** — Simple `struct` records with named fields and plain C-style functions. No classes, inheritance, methods, `this`, or exceptions.
- **Built for embedding** — A clean C++23 `koda::Engine` facade with zero-boilerplate native bindings, redirectable I/O and diagnostic sinks, and configurable sandboxing guardrails.

## A Quick Taste

```koda
import "math"

struct Vec2 {
    x,
    y,
}

fn length(v) {
    return math.hypot(v.x, v.y)
}

const points = [Vec2(3, 4), Vec2(5, 12), Vec2(8, 15)]

for (let p in points) {
    print("{p} -> length = {length(p)}")
}
```

## Explore the Docs

| Section | What You'll Find |
| :--- | :--- |
| [Getting Started](getting-started.md) | Build Koda with Xmake, run scripts, use the REPL, and inspect bytecode. |
| [Language Guide](language/basics.md) | Syntax, types, operators, control flow, closures, collections, structs, and modules. |
| [Built-in Functions](reference/builtins.md) | Core, list, map, string, and higher-order global functions. |
| [Standard Library](reference/stdlib.md) | `math`, `random`, `sys`, `io`, `fs`, and `path` modules. |
| [C++ Embedding API](embedding/cpp-api.md) | Embed `koda::Engine` in C++23, bind native functions, and sandbox untrusted scripts. |
| [Architecture](architecture.md) | Compiler pipeline, bytecode VM, RC memory model, and development roadmap. |
