# Koda — Project Roadmap

A dynamically typed coding language for embedding and quick scripts (`*.koda`), implemented in **C++23** using a **Bytecode VM** and **Reference Counting (RC)** for memory management.

> **How to use this roadmap:** Each phase is broken into small **microtasks** so you can learn, build, and test bit by bit. Every item includes a short **Why** explaining the concept or invariant behind it.

---

## Phase 0: Project Setup & Tooling (Done)
- [x] **C++23 + Xmake build setup** (`koda_core` static library + `koda` binary) — *Why:* Separating the language core into a static library lets the CLI, REPL, and future tests link the exact same engine.
- [x] **`fmt` and `argparse` integration** — *Why:* Gives clean diagnostic formatting and structured CLI flag parsing without boilerplate.
- [x] **IDE tooling (`clangd`, `.clang-format`, `.clang-tidy`)** — *Why:* Catches style and naming drift automatically while learning C++23 patterns.
- [x] **Basic CLI entry point** (`koda <file>` or interactive REPL) — *Why:* Provides an immediate feedback loop to test every new compiler/VM feature from day one.

## Phase 0.5: Language Design (Done)
- [x] **Blocks & statements:** C-style `{ }` blocks with optional `;` (newline-terminated) — *Why:* Familiar C-like structure without forcing semicolons at the end of every line.
- [x] **Declarations:** `let` (mutable), `const` (immutable binding), `fn` for functions — *Why:* Distinguishing `let` and `const` catches accidental reassignments at compile time.
- [x] **Numbers & truthiness:** Unified 64-bit `double` (`f64`); Python-style falsy values (`false`, `nil`, `0`, `""`, empty collections) — *Why:* One numeric type simplifies VM arithmetic while keeping truthiness ergonomic in conditions.
- [x] **Strings:** `'...'` and `"..."` with escapes and `{expr}` interpolation — *Why:* First-class interpolation avoids tedious manual string concatenation.
- [x] **Operators & Structs:** `&&`, `||`, `!`, `??`, bitwise ops; simple `struct` data types with named fields and plain C-style functions (no classes, methods, OOP, or exceptions) — *Why:* Covers low-level scripting ergonomics and simple structured data without OOP, method-dispatch, or exception-unwinding complexity.
- [x] **Control flow:** Unified `for` loop (no `while`): `for { }`, `for (cond)`, `for (let i in 0..n)`, `for (let x in collection)` — *Why:* One loop keyword keeps the grammar compact while still supporting every loop pattern cleanly.

```js
// Example syntax
const greeting = "Hello"

fn greet(name) {
    if (!name) {
        return "{greeting}, world!"
    }
    return "{greeting}, {name}!"
}

struct Counter {
    count
}

fn inc(c) {
    c.count += 1
    return c.count
}
```

## Phase 1: Lexer & Diagnostic CLI (Done)
- [x] **`SourceFile` and `SourceSpan`** (source text, line offsets, byte/column spans) — *Why:* Tracking exact source spans from the start lets every later phase report errors pointing straight at the offending characters.
- [x] **`DiagnosticEngine`** (caret rendering with line + column context) — *Why:* Clear error messages make compiler and runtime bugs vastly easier to diagnose.
- [x] **`Token` and `TokenType`** (literals, keywords, operators, `Newline`) — *Why:* Making `Newline` an explicit token lets the parser treat line breaks as optional statement terminators.
- [x] **Single-pass `Lexer`** (`//` & `/* */` comments, numbers, strings & escapes) — *Why:* Scanning characters lazily/linearly keeps tokenization fast and easy to reason about.
- [x] **`{expr}` string interpolation lexing** (interpolation state stack) — *Why:* Nested `{ ... }` inside `{...}` needs a stack so the lexer knows when a `}` closes a block versus resuming the surrounding string.
- **Runnable Milestone:** `xmake run koda` tokenizes input and renders caret diagnostics on lex errors.

## Phase 2: Bytecode VM & Expression Evaluator (Done)
- [x] **`Value` representation** (`std::variant` for `nil`, `bool`, `f64`) and `IsTruthy` — *Why:* A tagged variant makes dynamic type checks explicit and type-safe in C++.
- [x] **`Op` enum, `Chunk`, and bytecode disassembler** — *Why:* Inspecting disassembled instructions makes compiler output visible instead of a black box.
- [x] **Stack-based `VM` loop** (arithmetic, comparisons, `!`, unary `-`, `Print`) — *Why:* A stack machine needs no register allocator, keeping code generation simple and single-pass.
- [x] **Pratt expression compiler** (precedence table + short-circuit `&&` / `||`) — *Why:* Precedence-driven parsing handles infix/prefix operators cleanly and models short-circuiting with jumps.
- **Runnable Milestone:** Interactive calculator REPL (`xmake run koda`) with `--disasm` / `--trace` inspection.

## Phase 3: RC Strings, Interpolation & Global Variables (Done)
- [x] **RC heap `Object` base (`ObjectPtr` = `std::shared_ptr<Object>`) and `String`** — *Why:* Heap objects outlive individual stack frames, and reference counting frees them deterministically when the last reference drops.
- [x] **String concatenation (`+`) and `{expr}` compilation (`BuildString`)** — *Why:* Compiling interpolated segments onto the stack and joining them in one instruction avoids quadratic temporary allocations.
- [x] **Statement parsing** (`;` and `Newline` termination) — *Why:* Distinguishes expressions that produce values from statements that keep the stack height net-zero.
- [x] **Global `let` and `const` variables** with compile-time `const` checks — *Why:* Tracking `m_globals` mutability in the compiler catches `const` reassignment before the VM even runs.
- **Runnable Milestone:** Multi-line scripts with globals, strings, and interpolation.

---

## Phase 4: Scopes & Control Flow (Done)

### Completed
- [x] **Lexical `{ }` block scopes and local slots** (`Local`, `m_scopeDepth`, `GetLocal` / `SetLocal`) — *Why:* Locals live directly on the VM stack by slot index instead of a hash table, giving O(1) lookup and automatic shadowing.
- [x] **`if` / `else` branching and `??` (null-coalescing)** via jump backpatching — *Why:* Single-pass compilation doesn't know future branch offsets yet, so it emits placeholder offsets and patches them once the branch body finishes.
- [x] **Loop scaffolding & infinite loops** (`LoopContext`, `EmitPopLocalsAbove`, `Op::Loop`, `InfForLoop` for `for { }` / `for ()`) — *Why:* `break` and `continue` must pop any locals declared inside the loop body before jumping so the VM stack stays balanced across iterations.

### Microtask 4.1: Range `for` Loops (`for (let i in start..end)`)
- [x] **Lex `..` (`TokenType::DotDot`) and compile `Range()`:** Parse `start .. end` (always exclusive on `end`) onto the stack via `Compiler::Range()` inside `BeginScope()` — *Why:* A single exclusive `..` operator keeps syntax and VM comparisons simple while `Range()` can later be reused for range-to-list literals (`[0..5]`).
- [x] **Bind loop variable `i` and hidden `end` slot:** After `Range()` pushes `start` and `end`, declare `i` (`DeclareLocal`, marked `initialized = true`) at `start`'s slot and push an anonymous hidden local at `end`'s slot — *Why:* Evaluating `start..end` before declaring `i` prevents `i` from shadowing its own range bounds, and storing `end` in a hidden stack slot avoids re-evaluating it each iteration.
- [x] **Emit range condition check:** Push `i` (`GetLocal`), push `end` (`GetLocal`), emit `Op::Lt`, and emit `JumpIfFalse` to exit — *Why:* Checking `i < end` at the top of the loop ensures empty ranges (like `5..5`) execute zero times.
- [x] **Wire `LoopContext` for `continue` and `break`:** Push a `LoopContext` whose `continueTarget` points to the increment step (using the jump-over-increment pattern) and whose `scopeDepth` matches the loop's scope — *Why:* `continue` must still increment `i` via `Op::Loop`, while `EmitPopLocalsAbove` pops body locals without popping `i` or `end`.
- [x] **Compile body, emit increment, loop back, and clean up:** Compile the body, emit `i = i + 1` (`SetLocal` + `Op::Pop`), emit `Op::Loop`, patch exit/`break` jumps, pop `LoopContext`, and call `EndScope()` — *Why:* `SetLocal` leaves the new value on the stack, so popping it keeps stack depth identical across every iteration.

### Microtask 4.2: Condition-Only `for` Loops (`for (cond)`)
- [x] **Parse condition and emit loop:** Record `loopStart`, compile condition expression, emit `JumpIfFalse` to exit, push `LoopContext` (`continueTarget = loopStart`), compile body, emit `Op::Loop`, and patch exit/`break` jumps — *Why:* Gives full `while`-style looping without adding a separate `while` keyword.

### Microtask 4.3: `for` Header Error Handling (`for (let ...)` without `in`)
- [x] **Reject missing `in` cleanly:** After `let`/`const` + identifier in `ForStatement()`, if `in` is missing, report `"Expected 'in' after loop variable"` and `return` instead of falling through into `for (cond)` — *Why:* Prevents malformed headers like `for (let i = 0; ...)` or `for (let i 0..5)` from producing misleading condition-parsing errors.
- [x] **Guard panic-mode fallthrough & scope balance:** Bail out early if `Consume(Identifier)` fails, and ensure `EndScope()` still runs if `Range()` or `Consume(RParen)` fails inside `BeginScope()` — *Why:* Keeps `m_scopeDepth`, `m_locals`, and `m_loops` balanced during compiler error recovery.

### Microtask 4.4: Compound Assignments (Optional)
- [x] **Desugar `+=`, `-=`, `*=`, `/=` (and bitwise `&=`, `|=`, `^=`, `<<=`, `>>=`) on variables:** Inside `Variable()` when `canAssign` is true, emit `GetGlobal`/`GetLocal`, compile RHS, emit the matching arithmetic/bitwise op, and emit `SetGlobal`/`SetLocal` (respecting `const` checks) — *Why:* Tokens are already lexed, and desugaring in the compiler adds compound assignment with zero new VM opcodes.

### Microtask 4.5: `match` Expressions (Optional)
- [x] **Replace `switch`/`case`/`default` with `KwMatch`:** Swap `KwSwitch`/`KwCase`/`KwDefault` for `KwMatch` (`match`) in `token.hpp`/`lexer.cpp` and register `KwMatch` as a Pratt prefix rule — *Why:* Making `match` an expression lets it work both standalone (`match (x) { ... }`) and in bindings (`let y = match (x) { ... }`) using existing `ExprStatement()` pop/print handling.
- [x] **Reserve result slot and hidden subject slot:** Emit `Op::Nil` as an anonymous `resultSlot`, call `BeginScope()`, evaluate `match (expr)` into a hidden `subjectSlot`, and compile comma-separated `pattern => arm` branches (`Op::Eq` + `JumpIfFalse` chain, `_ => arm` wildcard fallback) — *Why:* Evaluating the subject once avoids repeating side effects across arms, and storing the arm value in `resultSlot` ensures `EndScope()` pops `subjectSlot` without popping the `match` result underneath.
- [x] **Handle block arms (`=> { ... }`) without clobbering `return`:** Decide arm block yield semantics (implicit last expression `{ let x = 2; x * x }` or `yield`), write the arm's value into `resultSlot`, pop block locals, jump to end, call `EndScope()`, and pop `resultSlot` from `m_locals` (leaving its value on the stack) — *Why:* Keeping `return` reserved for `fn` prevents ambiguity once functions arrive in Phase 5.

- **Runnable Milestone:** Imperative programs with nested scopes, all `for` loop forms, `break`/`continue`, and `if`/`else` (e.g., FizzBuzz, iterative Fibonacci, prime sieve).

---

## Phase 5: Functions, Native Bindings & Closures (Done)

### Microtask 5.1: `Function` Objects & Script Frame
- [x] **Add `Function` (`ObjectType::Function`) to `object.hpp`:** Hold `Chunk m_chunk`, `u8 m_arity`, and `Str m_name` — *Why:* Each function needs its own isolated bytecode and constant pool so compiling or invoking one never interferes with another.
- [x] **Wrap top-level code in an implicit `<script>` `Function`:** Make `Compiler` compile into a `Function`'s `Chunk` rather than a standalone `Chunk` — *Why:* Treating top-level script code as frame `0` unifies script execution and function calls under one mechanism.

### Microtask 5.2: `CallFrame` Stack & Function Invocation
- [x] **Add `CallFrame` to `VM`:** Store `ObjectPtr` (or raw `const Function*`), `usize ip`, and `usize stackBase` in a `Vec<CallFrame>` — *Why:* Each active call needs its own instruction pointer and stack window (`stackBase`) so local slot `0` in `foo()` never collides with slot `0` in the caller.
- [x] **Update `GetLocal` / `SetLocal` to index from `frame.stackBase`:** Offset stack access by the current frame's `stackBase` — *Why:* Makes local variable slots relative to the active call rather than global stack indices.
- [x] **Implement `Op::Call` (arity check + push `CallFrame`) and `Op::Return`:** Check argument count, push a new `CallFrame` with `stackBase = stack.size() - argCount - 1`, and on `Op::Return` pop the return value, shrink the stack to `stackBase`, pop the frame, and push the return value back — *Why:* Preserving the return value while discarding the callee's locals leaves the caller's stack cleanly balanced.
- [x] **Parse call expressions `callee(arg1, ...)`:** Add `Precedence::Call` for `TokenType::LParen` in the Pratt table, parse comma-separated arguments, and emit `Op::Call` with `argCount` — *Why:* Treating `(` as an infix operator lets calls chain naturally (e.g., `makeFn()(1, 2)`).

### Microtask 5.3: `fn` Declarations & `return` Statements
- [x] **Support nested `Compiler` state for function bodies:** Save/restore or link enclosing `Compiler` state when entering a function — *Why:* A function body needs fresh `m_locals`, `m_scopeDepth`, and `m_loops` while still knowing about globals and (later) enclosing locals.
- [x] **Compile `fn name(p1, p2) { ... }`:** Declare `name` as a variable (`const` or `let`), reserve local slot `0` for the callee, declare each parameter as a local slot `1..arity`, compile the body block, and emit implicit `Nil` + `Return` — *Why:* Because the caller pushes `[callee, arg1, arg2]` onto the stack, parameters automatically line up with slots `1..arity` with zero copying.
- [x] **Compile `return` statements:** Emit `Nil` if `return` has no expression, otherwise compile the expression, then emit `Op::Return` (rejecting top-level `return` if desired) — *Why:* Guarantees every `Op::Return` leaves exactly one return value on top of the stack.

### Microtask 5.4: Native C++ Functions
- [x] **Add `NativeFn` object (`ObjectType::Native`):** Wrap a C++ callable (`using NativeCallback = Value(*)(VM&, usize argCount, const Value* args)` or `std::function`) and arity/name — *Why:* Lets built-in helpers run native C++ code without creating a bytecode `Chunk` or `CallFrame`.
- [x] **Dispatch `NativeFn` in `Op::Call` and register core builtins:** Bind `print`, `clock`, `type`, and `len` in `VM` globals — *Why:* Handling `NativeFn` in `Op::Call` makes builtins usable everywhere first-class functions work (e.g., passing `print` as an argument).

### Microtask 5.5: Closures & Upvalues
- [x] **Understand the lifetime problem & add `Upvalue` + `Closure` objects:** Create `Upvalue` (storing `usize stackIndex` while open, `bool isClosed`, and `Value closed` once closed) and `Closure` (wrapping `Function` + `Vec<ObjectPtr>` of captured upvalues) — *Why:* When an outer function returns, its stack slots vanish; closing an upvalue moves the variable onto the heap so inner functions keep reading and mutating it safely.
- [x] **Resolve upvalues in `Compiler` (`ResolveUpvalue`):** Search enclosing `Compiler` locals first, then enclosing upvalues recursively, recording `(index, isLocal)` metadata — *Why:* Recursive resolution lets deeply nested functions capture variables from any outer scope without special-casing nesting depth.
- [x] **Emit `Op::Closure`, `Op::GetUpvalue`, `Op::SetUpvalue`, `Op::CloseUpvalue`:** Replace bare `Function` instantiation with `Op::Closure` + upvalue descriptors, and emit `Op::CloseUpvalue` instead of `Op::Pop` for captured locals at `EndScope()` — *Why:* Only locals actually captured by an inner closure need hoisting to the heap when a scope ends.
- [x] **Track and close open upvalues in `VM`:** Keep an ordered list of open `Upvalue` objects and close any at or above a target stack index on `Op::CloseUpvalue` and `Op::Return` — *Why:* Reusing the same open `Upvalue` for a given stack slot ensures two closures capturing the same variable share state rather than getting stale copies.

- **Runnable Milestone:** Recursive functions (Fibonacci), higher-order functions (`map`/`apply`), native `clock()` timing, and stateful closures (`makeCounter()`).

---

## Phase 6: Collections (Done)

### Microtask 6.1: Lists (`List`)
- [x] **Add `List` object (`Vec<Value>`) and `Op::BuildList`:** Parse `[e1, e2, ...]` literals by pushing elements onto the stack and packing `count` values into a `List` — *Why:* Shares the exact same stack-packing pattern as `Op::BuildString`.
- [x] **Implement subscripting (`list[i]`, `list[i] = val`, and `str[i]`):** Parse `[` at `Precedence::Call` and emit `Op::GetIndex` / `Op::SetIndex` with integer, negative-index, and bounds validation — *Why:* Keeping index ops separate from `.` property access keeps numeric indexing clean and unambiguous.

### Microtask 6.2: Maps (`Map`)
- [x] **Add `Value` hashing & equality:** Implement a hash function over `Value` (numbers, bools, nil, string contents, object identity) paired with `ValueEqual` — *Why:* A hash map keyed by `Value` needs `"abc"` and `"abc"` to hash identically by content, not by `ObjectPtr` pointer address.
- [x] **Add `Map` object and `Op::BuildMap`:** Parse `{"k": v, ...}` literals (distinguishing `{` map expressions from `{` statement blocks via Pratt prefix rule) — *Why:* `{` starts a block as a statement, but starts a map literal inside an expression.
- [x] **Wire `map[key]` / `map[key] = val` and `len(map)`:** Reuse `Op::GetIndex` / `Op::SetIndex` for `Map` and extend `len()` — *Why:* Uniform `[]` syntax works identically across lists and maps.

### Microtask 6.3: Collection Iteration (`for (let x in collection)`)
- [x] **Branch in `ForStatement()` after `in`:** Parse the expression after `in`; if followed by `..`, compile a range loop, otherwise compile a collection loop — *Why:* Keeps the `for (let x in ...)` syntax unified without ambiguity.
- [x] **Emit hidden collection + index slots and iterate:** Store the evaluated collection and a numeric index `0` in hidden locals, advance on each iteration, and bind `x` to `collection[idx]` (or keys for maps) — *Why:* Using hidden stack slots reuses existing indexing and local-variable machinery without allocating extra iterator objects.

- **Runnable Milestone:** Data-processing scripts using lists, maps, indexing, and `for (let x in collection)`.

---

## Phase 7: Structs, Field Access & Built-in Utilities (Done)

### Microtask 7.1: Struct Declarations & Instantiation
- [x] **Add `StructType` and `StructInstance` objects:** `StructType` holds a name and declared field names/layout; `StructInstance` holds a `StructType` pointer and field values — *Why:* Keeping structs as plain data records (no methods, inheritance, `this`, or `super`) keeps the object model simple, predictable, and C-like.
- [x] **Compile `struct Name { field1, field2 }` (`Op::Struct`) and instantiate via `Op::Call`:** Calling a `StructType` (e.g., `Point(1, 2)` or default-initializing fields to `nil`) allocates and returns a `StructInstance` — *Why:* Reuses function-call syntax for struct construction without adding a `new` keyword.

### Microtask 7.2: Field Access & Mutation
- [x] **Implement `Op::GetProperty` and `Op::SetProperty`:** Parse `.field` and `.field = val` (including compound assignments like `c.count += 1`) at `Precedence::Call` — *Why:* Enables reading and mutating named struct fields directly with clean runtime validation for unknown fields.
- [x] **Formatting, equality & `type()` support:** Format struct instances cleanly (e.g., `Point { x: 1, y: 2 }`) and report struct names cleanly in diagnostics — *Why:* Makes debugging and printing structured data ergonomic in scripts and the REPL.
- [x] **Compound assignments on list/map subscripts (`xs[i] += 1`, `m[k] += 1`):** Add `Op::Dup2` and extend `Compiler::Subscript` to handle `kCompundAssignmentOps` without evaluating the target or index twice — *Why:* Keeps compound assignment consistent across variables, struct fields, lists, and maps.

### Microtask 7.3: Built-in Collection & String Functions
- [x] **Add core `List` functions:** `push(list, x)`, `pop(list)`, and `slice(list, start, end)` (alongside existing `len(list)`) — *Why:* Plain C-style native functions let dynamic arrays act as stacks, queues, and buffers without method-dispatch machinery.
- [x] **Add core `Map` functions:** `has(map, k)`, `remove(map, k)`, and `keys(map)` (alongside existing `len(map)`) — *Why:* Exposes membership checks, deletion, and key inspection on hash maps using uniform function-call syntax.
- [x] **Add core `String` functions:** `contains(s, sub)`, `find(s, sub)`, `split(s, sep)`, `join(list, sep)`, `trim(s)`, and `slice(s, start, end)` (alongside existing `len(s)`) — *Why:* Covers everyday text parsing and formatting tasks while keeping the language's function-only design consistent.

### Microtask 7.4: Re-entrant VM Calls & Higher-Order Builtins
- [x] **Pass `VM&` to `NativeCallback` and add `VM::CallValue` with `Run(baseFrameCount)`:** Let C++ native functions invoke script closures, native functions, and struct constructors re-entrantly without duplicating `Op::Call` logic or double-reporting runtime errors — *Why:* Enables native higher-order functions (such as `map`, `filter`, `reduce`, and custom-comparator `sort`) to execute user-defined script callbacks cleanly.

- **Runnable Milestone:** Data-modeling and text/collection-processing scripts using structs, `.field` access, built-in list/map/string functions, and higher-order native callbacks.

---

## Phase 8: Error Reporting, Modules & Standard Library (Done)

### Microtask 8.1: Full Call-Stack Traces
- [x] **Print multi-frame stack traces in `VM::RuntimeError`:** Walk `m_frames` from top to bottom, printing each function name and `Chunk::GetSpan(ip)` source line — *Why:* Without exceptions (C-style error handling), clear multi-frame stack traces are essential to pinpoint which caller passed bad data into a helper.

### Microtask 8.2: Modules & `import`
- [x] **Path resolution & module cache in `VM`:** Resolve relative paths (and stdlib names) canonically and cache loaded module export maps — *Why:* Caching guarantees each module executes once even if imported by multiple files.
- [x] **Compile and execute `import` statements:** Run imported files in isolated module scopes/frames and bind exported symbols into the importer — *Why:* Prevents top-level names from one file from silently colliding with another file's globals.

### Microtask 8.3: Standard Library Modules
- [x] **`math` & `random` modules:** `sin`, `cos`, `sqrt`, `floor`, `ceil`, `round`, `abs`, `pow`, `PI`, `E`, plus `random` (`random`, `randint`, `uniform`, `shuffle`, `choice`) — *Why:* Exposes `<cmath>` and `<random>` cleanly via `ModuleBuilder` + `BindNative`.
- [x] **`io` module & `UserData`:** RC-managed `UserData` handles with `open`, `read_string`, `read_bytes`, `read_line`, `write_string`, `write_bytes`, `close`, `is_open` — *Why:* Lets scripts process text/binary files with automatic RAII handle cleanup.
- [x] **`sys` module:** `args`, `env`, `exit` — *Why:* Connects scripts to CLI arguments and environment variables.

- **Runnable Milestone:** Multi-file projects with full stack traces, file I/O, and standard library modules.

---

## Phase 9: CLI, Module & Edge-Case Hardening (Done)

### Microtask 9.1: CLI Ergonomics
- [x] **Add `-e` / `--eval` flag and shebang (`#!`) support:** Allow `koda -e "print(1 + 2)"` one-liners and skip a leading `#!...` line in `Lexer` — *Why:* Makes `.koda` files directly executable (`chmod +x script.koda`) and handy for shell one-liners.

### Microtask 9.2: Module & Value Edge Cases
- [x] **Detect circular imports and define module export visibility:** Report a clear runtime error (or handle partially initialized modules explicitly) on `a -> b -> a` cycles, and decide whether `_name` or an `export` keyword controls public symbols — *Why:* Prevents stack overflows and accidental namespace leaks in multi-file projects.
- [x] **Clarify string indexing (bytes vs. UTF-8) and `NaN`/`Infinity` semantics:** Document and test `len(s)`/`s[i]` on UTF-8 strings (adding `bytes(s)`/`chars(s)` if needed) and verify `NaN`/`Infinity` comparisons, `is_nan`/`is_inf`, and `Map` key behavior — *Why:* Catches subtle cross-platform and numeric edge cases before scripts rely on them.

- **Runnable Milestone:** Executable shebang scripts, `-e` one-liners, and clean diagnostics on circular imports and numeric/UTF-8 edge cases.

---

## Phase 10: Embedding API & Sandboxing (Done)

### Microtask 10.1: High-Level C++ `Engine` Facade
- [x] **Create a `koda::Engine` wrapper around `DiagnosticEngine`, `Lexer`, `Compiler`, and `VM`:** Provide clean host methods (`Eval(code)`, `RunFile(path)`, `SetGlobal(name, val)`, `GetGlobal(name)`, `Call(fnName, args...)`) — *Why:* C++ applications embedding Koda should need a few lines of setup instead of wiring compiler pipeline stages manually.

### Microtask 10.2: Redirectable I/O & Diagnostic Sinks
- [x] **Replace hardcoded `std::cout`/`std::cerr` with configurable callbacks/streams:** Let hosts capture `print()` output and `DiagnosticEngine` errors into logs, UI consoles, or buffers — *Why:* Embedded hosts (games, editors, servers) rarely want script output going straight to stdout.

### Microtask 10.3: Execution Guardrails & Sandboxing
- [x] **Add instruction budget, timeout, and memory/stack limits:** Optionally decrement a step counter in `VM::Run` and cap stack/collection growth, plus allow disabling sensitive stdlib modules (`io`, `fs`, `os`, `ffi`, `socket`, `http`) — *Why:* Prevents untrusted or buggy embedded scripts from freezing or exhausting the host process.

- **Runnable Milestone:** A small C++ host example embedding `koda::Engine` with custom native bindings, captured output, and a step-limit sandbox.

---

## Phase 11: Extended Standard Library — Complexity: Low–Medium (2.5/5)

### Microtask 11.1: `fs` & `path` Modules
- [x] **Expose filesystem & path utilities via C++23 `<filesystem>`:** Add `fs` (`exists`, `is_file`, `is_dir`, `list_dir`, `mkdir`, `remove`, `copy`, `rename`, `read_file`, `write_file`) and `path` (`join`, `dirname`, `basename`, `ext`, `abs`) — *Why:* Covers 90% of file-automation scripting tasks with zero third-party C++ dependencies.

### Microtask 11.2: `json` Module
- [x] **Implement `json.parse(str)` and `json.stringify(val, pretty?, indentSize?)`:** Parse JSON text into `Map`, `List`, `String`, `f64`, `bool`, and `nil`, and serialize Koda values (including `StructInstance`) back to JSON (with cycle detection) — *Why:* JSON is the universal interchange format for configs, APIs, and CLI tooling.

### Microtask 11.3: `os` / `process` & Interactive I/O
- [x] **Add `input(prompt)`, `io.stdin`, and `io.stderr`:** Support reading from standard input and writing to standard error — *Why:* Enables interactive CLI scripts and Unix-style stdin/stdout pipelines.
- [x] **Add portable `os` utilities:** Expose `cwd`, `chdir`, `sleep`, wall-clock `time`, and `platform` — *Why:* Gives scripts portable working-directory, timing, and platform inspection without OS-specific code.
- [ ] **Cross-platform subprocess execution (`run` / `spawn`):** Deferred until a clean cross-platform design (POSIX + Windows) is ready.

### Microtask 11.4: `socket` Module
- [x] **Platform shim, RAII `SocketHandle` (`UserData`), & lifecycle (`tcp`, `is_open`, `close`):** Isolate POSIX/Winsock2 differences (`ws2_32` on Windows, Meyers-singleton `WSAStartup`), closing OS descriptors deterministically on drop — *Why:* Keeps OS networking headers private to `src/socket.cpp` and prevents FD leaks and double-close bugs with zero third-party dependencies.
- [x] **TCP client & stream I/O (`connect`, `send`, `send_all`, `recv`):** Resolve IPv4/IPv6/hostnames via `getaddrinfo`, borrow `String`/`Buffer` payloads zero-copy, return `Buffer` chunks, and suppress `SIGPIPE` per-socket (`MSG_NOSIGNAL` / `SO_NOSIGPIPE`) — *Why:* Handles partial TCP reads/writes cleanly without boxing bytes or mutating host signal handlers.
- [x] **TCP server & address inspection (`listen`, `accept`, `local_addr`, `peer_addr`):** Support `AI_PASSIVE`, `SO_REUSEADDR`, ephemeral port `0`, and `getsockname`/`getpeername` formatting for IPv4 & IPv6 — *Why:* Enables self-contained loopback servers, local tooling, and peer inspection across platforms.
- [x] **Timeouts, half-close & socket options (`set_timeout`, `shutdown`, `set_nodelay`):** Configure `SO_RCVTIMEO`/`SO_SNDTIMEO` (with unified `"Socket operation timed out"` errors), half-close (`r`/`w`/`rw`), and `TCP_NODELAY` — *Why:* Prevents stalled peers from hanging scripts and supports clean half-closed request/response framing.
- [ ] **UDP sockets & readiness polling (Optional):** Add `udp`, `sendto`/`recvfrom`, and non-blocking/`poll` helpers — *Why:* Unlocks datagram protocols and single-threaded multiplexed servers without blocking on one peer.

### Microtask 11.5: `http` Client Module
- [x] **`libcurl` integration, RAII wrappers, `http.Response` struct, & `http.get`:** Wrap `curl_global_init`, `CURL*`, `curl_slist*`, and `curl_free` in RAII guards, export `http.Response { ok, status, body, headers }`, merge/lowercase final response headers across redirects, and restrict protocols to `http`/`https` — *Why:* Provides full HTTPS, redirects, and gzip/deflate decompression out of the box while blocking `file://`/`ftp://` schemes.
- [x] **General `http.request(url, options?)` & HTTP verb helpers (`post`, `put`, `patch`, `delete`, `head`, `options`):** Support custom headers (with CRLF injection rejection), `String`/`Buffer` and auto-JSON (`Map`/`List`/`Struct`) request bodies, `timeout`, `follow_redirects`, `max_redirects`, and `user_agent` — *Why:* One validated options engine covers everyday REST/API scripting with idiomatic Koda data types.
- [x] **URI/query encoding (`encode_uri`, `decode_uri`, `encode_query`, `query` option) & binary responses (`binary: true`):** Percent-encode query parameters (preserving `#fragment`) and optionally return `res.body` as a `Buffer` — *Why:* Makes query construction safe for special/UTF-8 characters and supports raw binary downloads without string corruption.
- [ ] **Reusable `http.client()` sessions (Optional):** Persistent `CURL*` connection pooling, `base_url`, default headers/timeout, and cookie jar — *Why:* Avoids repeated TLS handshakes when making many requests to the same API host.
- [ ] **HTTP server (`http.server` / routing) (Optional):** Lightweight HTTP/1.1 server built atop the `socket` module — *Why:* Lets scripts serve local APIs, webhooks, or dev tools without external server dependencies.

- **Runnable Milestone:** Everyday automation scripts using `fs`, `path`, `json`, `socket`, `http`, interactive `stdin`, and subprocesses.

---

## Phase 12: Language Ergonomics & Recoverable Errors (Done)

### Microtask 12.1: Anonymous Functions & Lambdas
- [x] **Support inline function expressions (`fn(x) { ... }` and/or `(x) => expr`):** Register `KwFn` (and arrow syntax if desired) as a Pratt prefix expression that compiles a nested `FunctionContext` and emits `Op::Closure` without binding a name — *Why:* Inline callbacks make higher-order builtins like `map`, `where`, `reduce`, and `sort` ergonomic without cluttering scopes with one-off helper names.

### Microtask 12.2: Conversions, Assertions & Recoverable C-Style Errors
- [x] **Add conversion & assertion builtins (`num`, `int`, `str`, `bool`, `assert`):** Convert between numbers, strings, and booleans explicitly and provide `assert(cond, msg)` for quick script checks — *Why:* Parsing numbers from CLI args or files and validating invariants are everyday scripting needs.
- [x] **Adopt a recoverable C-style error convention:** Return structured error results (`Result { ok, value, error }` via `ok()`/`err()` and `catch <expr>` error-barrier expressions) without adding exceptions — *Why:* Because Koda has no exceptions, scripts need a clean way to handle missing files or bad input without halting the VM.

### Microtask 12.3: Ternary Operator & Named Struct Literals
- [x] **Implement ternary expressions (`cond ? a : b`):** Wire existing `TokenType::Question` and `TokenType::Colon` into the Pratt parser using the same jump-backpatching pattern as `if`/`else` — *Why:* Compact conditional expressions keep value selection concise inside arguments, return statements, and bindings.
- [x] **Support named struct literals (`Point { x: 1, y: 2 }`):** Allow initializing struct fields by name with defaults (`nil`) for omitted fields — *Why:* Positional construction (`Point(1, 2)`) becomes error-prone once structs have more than a few fields.

### Microtask 12.4: Loops, Default Parameters & Destructuring
- [x] **Index/key-value iteration (`for (let i, x in list)` / `for (let k, v in map)`):** Allow a second loop variable in `ForStatement()` to receive the current index or map value alongside the key — *Why:* Avoids manual counter variables and redundant `map[k]` lookups inside loops.
- [x] **Default parameter values (`fn log(msg, level = "info")`):** Track minimum required arity on `Function` and fill omitted trailing arguments with compiled defaults — *Why:* Reduces wrapper functions and makes library APIs more ergonomic.

- **Runnable Milestone:** Expressive scripts using lambdas, default parameters, named structs, ternaries, pair iteration, and recoverable `catch` / `Result` error handling without exceptions.

---

## Phase 13: Cooperative Concurrency (Fibers) — Complexity: Medium–High (3.5/5)

### Microtask 13.1: `Fiber` Execution State
- [ ] **Extract `Fiber` (`ObjectType::Fiber`) with its own `Vec<Value>` stack, `Vec<CallFrame>`, and `Vec<SP<Upvalue>>`:** Move active execution state out of `VM` into a `Fiber` struct (keeping a pointer to the current active fiber) — *Why:* Decoupling the call stack from `VM` lets multiple execution contexts suspend and resume cleanly on a single thread with zero mutexes or data races.

### Microtask 13.2: `fiber` Stdlib Module (`create`, `resume`, `yield`, `status`)
- [ ] **Implement `fiber.create(fn)`, `fiber.resume(f, val?)`, `fiber.yield(val?)`, and `fiber.status(f)`:** Switch the active fiber on `resume`/`yield`, pass values in and out, and reject yielding across C++ native callbacks (e.g., inside `map`/`sort`) — *Why:* Gives scripts lightweight generators, iterators, and cooperative tasks without OS thread overhead or C-stack re-entrancy complexity.

- **Runnable Milestone:** Scripts using `fiber` generators, lazy sequences, and cooperative task schedulers (relying on Phase 11's `process.spawn` if multi-core work is needed).

---

## Phase 14: Foreign Function Interface (FFI)

### Microtask 14.1: Dynamic Library Loading
- [x] **Add `Library` / `NativeSymbol` objects backed by `dlopen` / `dlsym` / `dlclose`:** Load shared libraries (`.so` / `.dylib` / `.dll`) at runtime and look up C symbol addresses with RC-managed handle lifetimes — *Why:* Letting scripts load native shared libraries unlocks existing C libraries without recompiling the VM.

### Microtask 14.2: C Type Marshalling & Foreign Calls
- [x] **Define C type descriptors & value marshalling:** Map between `Value` (`f64`, `bool`, `nil`, `String`, raw `Pointer` handle) and C ABI types (`i32`, `i64`, `f64`, `cstr`, `ptr`, `void`) — *Why:* Dynamically typed VM values must be converted safely to and from the C ABI before jumping into native code.
- [x] **Invoke foreign C functions (via `libffi` or typed trampolines):** Bind loaded C symbols as callable foreign functions with signature validation — *Why:* Enables calling arbitrary C functions directly from scripts using standard call syntax.

### Microtask 14.3: C Structs & Buffers (Optional)
- [x] **Expose C-layout struct descriptors & by-value struct marshalling (`ffi.struct_type`, `ffi.sizeof`):** Support defining C ABI struct layouts via `libffi` (`FFI_TYPE_STRUCT`), nesting structs, and passing/returning structs by value between Koda and C — *Why:* Allows interoperating with C APIs like Raylib that pass and return structs by value.

### Microtask 14.4: C Binding Generator (Done)
- [x] **Generate Koda FFI wrapper modules from C headers (`.h`):** Parse C declarations via `libclang` (`tools/bindgen.py`) and emit `.koda` modules containing `ffi.open`, `ffi.lookup`, `ffi.bind`, `enum` constants, and numeric/string `#define` constants — *Why:* Eliminates tedious and error-prone manual signature declarations when binding larger C libraries.

### Microtask 14.5: Core `Buffer` Type (`ObjectType::Buffer`) (Done)
- [x] **Add first-class `Buffer` object (`SP<Vec<u8>> m_owner`, `u8* m_data`, `usize m_size`):** Support owned byte allocations, RC-safe sub-slices (sharing `m_owner`), and non-owning borrowed views (`m_owner == nullptr`) — *Why:* A single contiguous byte-slice primitive unifies binary I/O, sub-views, and zero-copy C interop without duplicating buffer types.
- [x] **Wire `Buffer` into VM operations & builtins:** Support `buf[i]` / `buf[i] = byte` (with bounds and `0..255` checks), `len(buf)`, `type(buf) == "buffer"`, equality/formatting, and truthiness (`size > 0`) — *Why:* Makes buffers feel native to Koda alongside `List` and `String`.

### Microtask 14.6: `buffer` Stdlib Module & Binary `io` Upgrade (Done)
- [x] **Add stdlib `buffer` module:** Expose `alloc`, `from_string`, `to_string`, `slice`, `copy`, `fill`, and typed readers/writers (`read_i8..u64`, `read_f32/f64`, `read_cstr`, and matching `write_*`) with bounds checking — *Why:* Gives scripts safe, structured binary packing/unpacking for both file formats and C structs.
- [x] **Upgrade `io.read_bytes` and `io.write_bytes` to use `Buffer`:** Return and accept `Buffer` directly instead of `List` of `f64` — *Why:* Eliminates per-byte `Value` boxing overhead (~24× less memory) and connects binary file I/O directly to `buffer` and `ffi`.

### Microtask 14.7: Simplify `ffi` Around `Buffer` (Zero-Copy Structs, Arrays & Views) (Done)
- [x] **Replace C++ Map/Struct marshalling with `Buffer`-backed C structs:** Simplify `ffi.cpp` to `ffi.struct_layout([types])`, `ffi.offsets(layout)`, `ffi.array_type(elem, count)`, and `ffi.sizeof(type)`, passing/returning `Buffer`s zero-copy for by-value structs and accepting `Buffer` directly for `"ptr"` params — *Why:* Cuts recursive marshalling complexity from `ffi.cpp`, supports out-params and fixed-size arrays inside structs (`Material`, `VrStereoConfig`, `AutomationEvent`, `ModelAnimation`), and lets one `Buffer` work for both by-value and pointer C calls.
- [x] **Add `ffi.view(ptr, byteLen)` and `ffi.addr(buf)`:** Wrap C-returned `FfiPointer`s in bounds-checked non-owning `Buffer` views and obtain raw pointers from `Buffer`s when populating pointer fields — *Why:* Enables reading/writing C-owned arrays (e.g. `LoadWaveSamples`, `LoadImageColors`) and nested pointers without copying.

### Microtask 14.8: Update `bindgen.py` for Buffer-Backed Structs & Arrays (Done)
- [x] **Emit `Buffer`-backed struct helpers & array types in `tools/bindgen.py`:** Generate `ffi.struct_layout`, `ffi.array_type`, load-time `ffi.offsets(...)` lookups, and ergonomic Koda constructors/getters/setters (using `buffer.slice` for nested structs/arrays), then regenerate `bindings/raylib/raylib.koda` — *Why:* Keeps call sites ergonomic and portable across OS/architectures while unlocking all previously skipped Raylib struct types.

### Microtask 14.9: Variadic Functions & C Callbacks (Done)
- [x] **Add variadic bindings (`ffi.bind_variadic` via `ffi_prep_cif_var`):** Support calling C variadic functions like `TraceLog` and `TextFormat` — *Why:* Covers C APIs that take variable argument lists without crashing on platform ABI mismatches.
- [x] **Add C callbacks (`ffi.callback` via `ffi_closure_alloc`):** Wrap Koda callables in RC-managed `ffi_closure` handles that invoke `VM::CallValue` and expose an `FfiPointer` — *Why:* Unlocks C callback APIs like `SetAudioStreamCallback` and `SetTraceLogCallback`.

### Microtask 14.10: Idiomatic Koda Structs in FFI Bindings
- [ ] **Support Koda `struct`s (`.field` access) in idiomatic FFI bindings:** Design ergonomic Koda `struct` interop for C-struct types (e.g., packing/unpacking Koda `struct`s to/from `Buffer`s at FFI wrapper boundaries, or field-backed struct wrappers) and update `koda-bindgen` and idiomatic bindings (like `bindings/raylib/raylib.koda`) so users can access fields naturally (`vec.x`, `color.r`, `rect.width`) instead of calling getter/setter functions — *Why:* Keeps low-level `Buffer` layouts zero-copy in `raw.koda` while giving high-level scripts idiomatic dot-access ergonomics.

- **Runnable Milestone:** Calling functions from system C libraries (e.g., `libm` / `libc`) or full Raylib bindings (including out-params, struct arrays, variadics, and callbacks) directly from `.koda` scripts.

---

## Phase 15: Testing, Polish & Optimization

### Microtask 15.1: Automated Test Suite (Ongoing)
- [x] **Set up automated test suite (`tests/` + `xmake test`):** Unit tests for `Lexer`, `Compiler`, `Chunk`, and `VM`, plus end-to-end `.koda` fixture scripts covering Phases 1–8 — *Why:* Automated tests catch subtle regressions immediately as the language grows, and are expanded after every verified microtask.
- [x] **Add real-world stress-test suite (`tests/stress/` + `bash tests/stress/run_all.sh`):** 5 real-world apps (`mini_lisp`, `kv_db`, `tcp_protocol_server`, `graph_pathfinder`, `csv_query_and_ffi`), 8 adversarial edge-case suites, and 29 isolated crash/UB/compiler/CLI repros — *Why:* Real multi-module apps and adversarial edge cases expose memory-safety, unwinding, and miscompilation bugs that happy-path unit tests miss.

### Microtask 15.2: CLI & REPL Polish
- [x] **Multi-line REPL input:** Track unclosed `{`, `(`, `[` across REPL lines before compiling — *Why:* Lets users write multi-line functions, loops, and structs directly in the REPL.
- [x] **Interactive REPL line editor, history, syntax highlighting & splash screen:** Add cross-platform raw-mode editing (Up/Down persistent history, Left/Right/Ctrl cursor editing), live syntax-highlighted input, colorized values/diagnostics, meta-commands (`:help`, `:history`, `:clear`, `:reset`, `:quit`), and an ASCII Koda splash banner — *Why:* Makes interactive experimentation fast, readable, and welcoming without external terminal dependencies.
- [ ] **Diagnostic & inspection polish:** Refine error spans, `--disasm`, and `--trace` output — *Why:* Keeps the compiler and VM great tools for learning and debugging.

### Microtask 15.3: CI/CD, Distribution & Installer
- [x] **GitHub Actions CI & Release pipeline (`.github/workflows/ci.yml`):** Build, test, and package both the `koda` CLI binary and self-contained `koda_core` embedding SDK (`koda-sdk-*`) across Linux, macOS, and Windows with tagged GitHub Releases and SHA-256 checksums — *Why:* Gives users and C++ embedders reproducible prebuilt artifacts on every release.
- [x] **Install & update script (`scripts/install.sh`):** Download prebuilt `koda` (and optional `--sdk`) from GitHub Releases with checksum verification, `--update`, `--check`, `--prefix`, `--version`, and `--uninstall` support — *Why:* Lets users install and stay up to date with one command without needing to build from source.
- [ ] **Update embedding SDK packaging (`scripts/package.sh` / `scripts/package.ps1` & CI) for `libcurl` and `ws2_32`:** Bundle or declare `libcurl` (and its static TLS/zlib/system link flags plus Windows `ws2_32`) in `koda_core.pc`, CMake config, and `koda-sdk-*` archives — *Why:* Keeps the standalone C++ embedding SDK self-contained and CI release builds green now that `koda_core` links `libcurl` and Winsock2.

### Microtask 15.4: VM Performance Explorations (Optional)
- [ ] **Benchmark & profile baseline scripts:** Measure execution time on recursive and loop-heavy benchmarks before changing anything — *Why:* Guessing bottlenecks leads to wasted complexity; profiling reveals where time actually goes.
- [ ] **Explore NaN-boxing `Value` or constant folding:** Shrink `Value` from `std::variant` to 64 bits and/or fold constant expressions at compile time — *Why:* Demonstrates classic interpreter optimization techniques and their C++ trade-offs.

### Microtask 15.5: Stress-Test Hardening — Critical Crashes, Memory Safety & Unwinding (Done)
- [x] **Fix `Closure` type confusion in `FormatValue` (`src/value.cpp`):** Handle `ObjectType::Closure` via `obj->As<Closure>().GetFunction()->GetName()` instead of falling through into `Function::GetName()` — *Why:* Formatting any function or running any script with `--trace` currently reads past the `Closure` allocation and crashes (`SIGABRT` `std::bad_alloc` / `SIGSEGV`).
- [x] **Add cycle detection in `FormatValue`, `flatten()`, and `json.stringify` map keys:** Track visited container pointers (or recursion depth) across `List`, `Map`, and `StructInstance` formatting, `flatten()`, and `json.stringify` key formatting — *Why:* Cyclic containers currently trigger unbounded recursion and `SIGSEGV` stack overflows.
- [x] **Guard against mutation during iteration (`Op::IterGetPair`, `map`, `where`, `reduce`, `any`, `all`):** Bounds-check `idx < size()` on each step instead of trusting a cached initial length — *Why:* Popping or removing elements inside a loop body or callback currently causes out-of-bounds vector reads into stale capacity.
- [x] **Fix open-upvalue & frame unwinding across `catch`, `CallValue`, `RuntimeError`, and `ffi.callback`:** Close open upvalues before resizing/clearing `m_stack` on uncaught `RuntimeError` and nested `catch` + `CallValue` errors, and pop dead callback frames cleanly when an `ffi.callback` errors inside `catch` — *Why:* Leaving open upvalues pointing into destroyed stack slots causes use-after-free, and failing to unwind callback frames swallows errors (`ok: true`) and corrupts VM state.
- [x] **Guard `Chunk::AddConstant` `u16` overflow and uncaught `std::bad_alloc` allocations:** Report a compile error (and consider constant deduplication) above 65,535 constants, and enforce safe allocation caps/error checks in `buffer.alloc`, `io.read_bytes`, `json.stringify`, and `ffi.array_type` — *Why:* Constant overflow currently aborts in release with `std::bad_variant_access` (and wraps `u16` silently), while huge allocations bypass `catch` via uncaught `std::bad_alloc`.
- [x] **Reject directories and catch filesystem errors in `Op::Import` and `Engine::RunFile`:** Check `is_directory` before reading module files and use `std::error_code` overloads for `std::filesystem` calls (`weakly_canonical`, `current_path`, `fs.list_dir`) — *Why:* Importing a `.koda` directory currently aborts the process with uncaught `std::__ios_failure`, bypassing `catch`, and bad paths/symlinks throw uncaught `filesystem_error`.

### Microtask 15.6: Stress-Test Hardening — Compiler, Scoping & Control Flow
- [ ] **Fix `Compiler::Variable` local metadata lookup (`src/compiler.cpp`):** Index `CurrentLocals()` by vector index instead of `local.slot` — *Why:* Expression temporaries and uninitialized locals make `slot` diverge from the vector index, causing OOB reads, false `const` errors on `let`, and complete `const` bypasses inside `match` block arms.
- [ ] **Fix `break` / `continue` inside `match` block arms and `catch`:** Track exact pushed stack depth (ignoring unpushed `let` slots and popping unnamed temporaries) and emit `Op::PopCatch` when jumping out of a `catch` expression — *Why:* `continue` inside a `match` arm currently pops the loop's `endSlot` (silently truncating loops), and `break` out of `catch match` leaves a stale `CatchFrame` on `m_catchStack`.
- [ ] **Replace empty-string sentinel in `Op::Call` so `assert(false, "")` is catchable:** Distinguish "already reported error" from an empty error message via an explicit status/variant instead of `result.error().empty()` — *Why:* `assert(false, "")` currently exits silently with code `1` and bypasses `catch`.
- [ ] **Enforce `const` for forward-referenced global constants and core builtins:** Prevent reassigning globals declared later as `const` and register core VM builtins (`print`, `len`, `Result`, etc.) as immutable `const` globals (or guard `Op::SetGlobal` against `VM::m_globals`) — *Why:* Functions defined before a global `const` can currently mutate it, and scripts/modules can overwrite `print` with `42`.
- [ ] **Fix `MatchBlockArm` statements, `CatchExpr` precedence, leading-dot lexing, and error-recovery stack depth:** Allow `return`, named `fn`, `struct`, `import`, and bare map literals inside `MatchBlockArm`; tighten `CatchExpr` precedence to avoid leaking `Precedence::Or`; stop `ScanNumber()` from consuming a second dot in `.5.2`; and keep `CurrentStackDepth()` balanced on invalid `{ const a }` / duplicate declarations — *Why:* Eliminates surprising syntax/precedence traps and prevents spurious `Internal compiler error: stack depth mismatch` cascades.

### Microtask 15.7: Stress-Test Hardening — Numbers, UTF-8, Buffer & FFI
- [ ] **Eliminate out-of-range float-to-`i64` UB in `IsInteger`/`AsInteger`, bitwise ops, `slice()`, and `ffi`:** Verify finiteness and `[INT64_MIN, INT64_MAX]` (or `u64`) bounds before every `static_cast<i64/u64/isize>` — *Why:* Huge finite doubles like `1e30` and `NaN` currently trigger C++ UB (e.g., `slice([1, 2, 3], 0, 1e30)` wraps to `INT64_MIN` and returns `[]`).
- [ ] **Fix `buffer.write_*` IEEE-754 and integer validation (`src/buffer.cpp`):** Allow `±inf` for `f32`/`f64`, reject `NaN` and out-of-range doubles (`2^63`/`2^64`) for integer writers, and align fractional rejection with `b[i] = val` — *Why:* `write_f64(b, 0, math.inf)` erroneously fails while `write_u32(b, 0, math.nan)` and `2^63`/`2^64` silently execute C++ UB.
- [ ] **Fix `ffi.addr` lifetime, `ffi.bind_variadic` float inference, and small-struct callback error `memset`:** Keep `Buffer` owner alive (or document/guard temporary buffers) for `ffi.addr`, pass `f64` instead of inferring `i32` for whole-number floats (`1.0`) in `ffi.bind_variadic`, and cap error `memset` to `retType.size` for `FFI_TYPE_STRUCT` — *Why:* `ffi.addr(tempBuf)` is a live use-after-free, `snprintf("%.1f", 1.0)` reads a stale floating-point register, and small-struct callback errors can overflow `ret`.
- [ ] **Fix `unique()`, `num()`, `chars()`, and `random.uniform` edge cases:** Deduplicate `NaN` in `unique()` using `ValueKeyEqual`; align `num()` parsing (`+5`, `-0x10`, `-0b10`, `inf`/`nan`); reject overlong encodings and UTF-16 surrogates in `chars()`; and reject `NaN`, `±inf`, and overflowing ranges in `random.uniform` — *Why:* Ensures predictable numeric/UTF-8 semantics and avoids `std::uniform_real_distribution` UB.

### Microtask 15.8: Stress-Test Hardening — Stdlib, Modules, Disassembler, Engine & CLI
- [ ] **Fix `io`, `fs.read_file`, and `json` edge cases:** Enforce read/write open mode and check stream error flags in `io`; stream-read files with `stat.st_size == 0` (e.g., `/proc/*`) in `fs.read_file`; handle subnormal underflow (`1e-400` → `0.0`), accept explicit `nil` for optional args, and preserve struct field declaration order in `json` — *Why:* Silent write failures on read-only files, empty reads on procfs, and `json.parse("1e-400")` failures break real-world automation scripts.
- [ ] **Fix `Op::Import` resolution, `DisableModule` canonicalization, and diagnostic routing:** Only skip appending `.koda` when the extension is already `.koda` (fixing `import "foo.v2"`), check `DisableModule` against canonical paths, and route/suppress module compile diagnostics through the active sink instead of printing straight to `stderr` inside `catch` — *Why:* Prevents sandbox bypasses, supports dotted module names, and keeps `catch` and embedded diagnostic sinks clean.
- [ ] **Fix `socket` boundary checks and `http` option validation:** Change `>=` to `>` for `socket.listen` `INT_MAX` backlog and `socket.recv` 64 MB limit (and `shrink_to_fit()` returned buffers); treat `body: nil` consistently, reject conflicting `method` overrides in verb helpers, reject colons in header keys, and preserve 301/302/303 redirect method semantics instead of forcing `CURLOPT_CUSTOMREQUEST` — *Why:* Fixes off-by-one rejections, prevents 64 MB buffer retention per small `recv`, and prevents broken HTTP redirects and option bugs.
- [ ] **Fix `Op::Loop` disassembly, CLI script arguments, `Engine::RunFile` state, and `unwrap()` origin leak:** Print `offset + 3 - jump` for `Op::Loop` in `chunk.cpp`, forward extra positional arguments after `<file>` to `sys.args()` in `main.cpp`, reset `Engine::m_compiler` globals when `VM::Interpret` replaces `m_mainModule`, and clear `m_pendingOrigin` when `CallValue` returns outside `RuntimeError` — *Why:* Keeps `--disasm`, CLI scripts, multi-file C++ hosts, and error stack traces accurate.

- **Runnable Milestone:** Comprehensive automated test suite (`xmake test` + `tests/stress/`), hardened compiler/VM/stdlib, and polished CLI/REPL experience.

---

## Future Work
- **Destructuring Bindings:** `let [a, b] = pair` and `let { x, y } = pt` desugared in `VarDeclaration` into index/property loads — *Why:* Concise unpacking of lists, structs, and `Result` values.
- **Async / Event Loop:** Promises/Futures (`async` / `await`) built atop Phase 13's fibers and an I/O event loop — *Why:* Enables non-blocking I/O without manually orchestrating fibers or OS threads.
- **Multi-threaded Workers & Channels:** Isolated `koda::Engine` instances on OS threads communicating via message-passing channels (`thread` / `channel` / `parallel.map`) — *Why:* Unlocks multi-core CPU parallelism without sharing mutable RC objects across threads.
- **RC Cycle Handling:** Weak references (`weak`) or a cycle collector for cyclic closures/objects — *Why:* Pure reference counting cannot free reference cycles (e.g., `a.next = b; b.next = a`) on its own.
- **Deterministic Cleanup:** `defer` statement for scope-exit resource cleanup — *Why:* Guarantees cleanup runs on every exit path (`return`, `break`) right at the point of acquisition.
- **Tooling:** Language server (LSP) or bytecode serializer (`.bc` compiled files) — *Why:* Adds editor diagnostics/autocomplete and skips recompiling unchanged scripts.
