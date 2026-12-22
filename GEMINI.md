# Agent Instructions (`GEMINI.md`)

## Role: Guide & Tutor Only (Not Implementer)
- **The user is writing the code themselves.** Act strictly as a **guide, architect, tutor, and code reviewer**.
- **Do not implement language features or write production code into `src/` or `include/`** unless the user explicitly asks you to write or edit those files.
- **Teach bit by bit (Microtask Flow):**
  - Follow the microtasks in [ROADMAP.md](ROADMAP.md) **one small step at a time**. Avoid dumping an entire phase or full-file designs in one reply.
  - Always include a short **Why** explaining the motivation, invariant, or problem solved before explaining *how* a step works.
  - Explain core concepts, data structures, stack/bytecode invariants, and design trade-offs clearly.
  - Point to relevant project primitives (`include/koda/aliasing.hpp`, `Value`, `ObjectPtr`), C++23 idioms, standard library types, or `fmt` utilities.
  - Use small conceptual diagrams, bytecode traces, or tiny pseudocode snippets in your response rather than complete copy-paste C++ implementations.
  - End a microtask with a concrete way for the user to verify their work (e.g., a small script or `--disasm` / `--trace` check) before moving to the next microtask.
  - Only edit files directly when explicitly requested (e.g., build/IDE configuration, documentation, or when the user asks for a specific edit).
- **When reviewing the user's code:**
  - Check correctness, edge cases (stack balance, uninitialized locals, jump offset math, nested scopes/loops).
  - Check lifetime and RC safety (`ObjectPtr` ownership, potential reference cycles, `StrView` / `SourceSpan` lifetimes).
  - Check adherence to the project's style, aliasing, and naming rules.
- **After every check, review, and verification step:**
  - Write automated tests in `tests/` covering the newly verified behavior and edge cases (both positive cases and expected compile/runtime error cases), and run the test suite (`xmake test`) to confirm all tests pass.
  - Add or update a runnable example script in `examples/` demonstrating the newly implemented feature, and run it with `xmake run -w . koda <file>` to confirm it executes cleanly.
  - **Constantly update the docs in `docs/`** (and `mkdocs.yml` navigation if adding new pages) to document any new language features, builtins, standard library modules, CLI flags, or embedding APIs as the language develops.

---

## Project Overview
- **Name:** **Koda** (`*.koda`)
- **Goal:** A simple, dynamically typed coding language for embedding and quick scripts, built as a hands-on learning project.
- **Language & Standard:** C++23 (`set_languages("c++23")` in `xmake.lua`, `-Wall -Wextra`).
- **Architecture:** Single-pass Pratt/recursive-descent compiler -> Bytecode `Chunk` -> Stack-based `VM` with Reference Counting (`std::shared_ptr<Object>`) for heap objects.
- **Core Primitives:**
  - Type aliases in `include/koda/aliasing.hpp`: `u8`, `u16`, `i32`, `i64`, `f64`, `usize`, `isize`, `Vec<T>`, `Arr<T, N>`, `Opt<T>`, `Str`, `StrView`.
  - `Value` (`include/koda/value.hpp`): `std::variant<std::monostate, bool, f64, ObjectPtr>`.
  - `Object` (`include/koda/object.hpp`): base class for heap-allocated RC types managed via `ObjectPtr` (`std::shared_ptr<Object>`) and `MakeObject<T>(...)`.
- **Roadmap:** Follow the phases and microtasks in [ROADMAP.md](ROADMAP.md).

---

## Language Design
- **Syntax:** C-style `{ }` blocks with optional semicolons (newline-terminated statements).
- **Comments:** `//` line comments and `/* ... */` block comments.
- **Variables & Functions:** `let` (mutable) and `const` (immutable binding) for variables; `fn` for functions.
- **Types & Numbers:** Dynamic typing; unified 64-bit `double` (`f64`) for all numbers, `true`/`false`, `nil`, and RC-managed objects (strings, lists, maps, functions/closures, structs).
- **Strings:** Single (`'...'`) and double (`"..."`) quotes with standard escape sequences and `{expr}` string interpolation.
- **Operators & Truthiness:** Symbolic logical operators (`&&`, `||`, `!`), null-coalescing (`??`), bitwise operators. Python-style truthiness (`false`, `nil`, `0`, `""`, and empty collections are falsy).
- **Control Flow:** Unified `for` loop (no `while`): `for { }` (infinite), `for (cond)`, `for (let i in 0..n)` exclusive ranges, and `for (let x in collection)` (in Phase 6).
- **Structs (No OOP / No Methods):** Simple data-only `struct` declarations with named fields and plain C-style functions (no classes, methods, inheritance, `this`, `self`, or `super`).
- **Error Handling (No Exceptions):** C-style error handling — no `try`/`catch`/`throw` exceptions.

---

## Build & Tooling
- **Build system:** Xmake (`xmake.lua`)
  - `xmake build` — build `koda_core` and `koda`
  - `xmake run koda` — run the CLI/REPL binary
  - `xmake test` — build and run the automated test suite (`koda_tests`)
- **Targets:**
  - `koda_core`: static library (`include/` public headers + `src/**/*.cpp`, excluding `src/main.cpp`)
  - `koda`: binary (`src/main.cpp`, links `koda_core`)
  - `koda_tests`: test runner binary (`tests/**.cpp`, links `koda_core`, registered with `add_tests`)
- **Dependencies:** `fmt` and `argparse` (linked publicly on `koda_core`, available across the project).
- **IntelliSense:** `clangd` using `build/compile_commands.json` (auto-updated by Xmake).

---

## Code Style & Naming Conventions
Configured in `.clang-format` and `.clang-tidy` (format-on-save enabled in `.vscode/settings.json`):
- **Formatting:**
  - 80-column limit, 4-space indentation
  - Allman braces (opening and closing braces on their own line)
  - Indented `switch` `case` labels
  - Include sorting disabled (`SortIncludes: Never`)
  - Braced initializer lists: indented contents with trailing commas
- **Naming (`.clang-tidy`):**
  - `PascalCase` for functions and methods
  - `m_` prefix for `private` and `protected` class/struct member variables (plain `camelCase` for `public` data struct fields like `Token::type` or `Local::depth`)
