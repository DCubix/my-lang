# Project Roadmap

A dynamically typed scripting language implemented in **C++23** using a **Bytecode VM** and **Reference Counting (RC)** for memory management.

> **How to use this roadmap:** Each phase is broken into small **microtasks** so you can learn, build, and test bit by bit. Every item includes a short **Why** explaining the concept or invariant behind it.

---

## Phase 0: Project Setup & Tooling (Done)
- [x] **C++23 + Xmake build setup** (`lang_core` static library + `lang` binary) — *Why:* Separating the language core into a static library lets the CLI, REPL, and future tests link the exact same engine.
- [x] **`fmt` and `argparse` integration** — *Why:* Gives clean diagnostic formatting and structured CLI flag parsing without boilerplate.
- [x] **IDE tooling (`clangd`, `.clang-format`, `.clang-tidy`)** — *Why:* Catches style and naming drift automatically while learning C++23 patterns.
- [x] **Basic CLI entry point** (`lang <file>` or interactive REPL) — *Why:* Provides an immediate feedback loop to test every new compiler/VM feature from day one.

## Phase 0.5: Language Design (Done)
- [x] **Blocks & statements:** C-style `{ }` blocks with optional `;` (newline-terminated) — *Why:* Familiar C-like structure without forcing semicolons at the end of every line.
- [x] **Declarations:** `let` (mutable), `const` (immutable binding), `fn` for functions — *Why:* Distinguishing `let` and `const` catches accidental reassignments at compile time.
- [x] **Numbers & truthiness:** Unified 64-bit `double` (`f64`); Python-style falsy values (`false`, `nil`, `0`, `""`, empty collections) — *Why:* One numeric type simplifies VM arithmetic while keeping truthiness ergonomic in conditions.
- [x] **Strings:** `'...'` and `"..."` with escapes and `{expr}` interpolation — *Why:* First-class interpolation avoids tedious manual string concatenation.
- [x] **Operators & OOP:** `&&`, `||`, `!`, `??`, bitwise ops; `class` with `init`, `this`, `super` — *Why:* Covers both low-level scripting ergonomics and structured object modeling.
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

class Counter {
    init(start) {
        this.count = start ?? 0
    }

    inc() {
        this.count += 1
        return this.count
    }
}
```

## Phase 1: Lexer & Diagnostic CLI (Done)
- [x] **`SourceFile` and `SourceSpan`** (source text, line offsets, byte/column spans) — *Why:* Tracking exact source spans from the start lets every later phase report errors pointing straight at the offending characters.
- [x] **`DiagnosticEngine`** (caret rendering with line + column context) — *Why:* Clear error messages make compiler and runtime bugs vastly easier to diagnose.
- [x] **`Token` and `TokenType`** (literals, keywords, operators, `Newline`) — *Why:* Making `Newline` an explicit token lets the parser treat line breaks as optional statement terminators.
- [x] **Single-pass `Lexer`** (`//` & `/* */` comments, numbers, strings & escapes) — *Why:* Scanning characters lazily/linearly keeps tokenization fast and easy to reason about.
- [x] **`{expr}` string interpolation lexing** (interpolation state stack) — *Why:* Nested `{ ... }` inside `{...}` needs a stack so the lexer knows when a `}` closes a block versus resuming the surrounding string.
- **Runnable Milestone:** `xmake run lang` tokenizes input and renders caret diagnostics on lex errors.

## Phase 2: Bytecode VM & Expression Evaluator (Done)
- [x] **`Value` representation** (`std::variant` for `nil`, `bool`, `f64`) and `IsTruthy` — *Why:* A tagged variant makes dynamic type checks explicit and type-safe in C++.
- [x] **`Op` enum, `Chunk`, and bytecode disassembler** — *Why:* Inspecting disassembled instructions makes compiler output visible instead of a black box.
- [x] **Stack-based `VM` loop** (arithmetic, comparisons, `!`, unary `-`, `Print`) — *Why:* A stack machine needs no register allocator, keeping code generation simple and single-pass.
- [x] **Pratt expression compiler** (precedence table + short-circuit `&&` / `||`) — *Why:* Precedence-driven parsing handles infix/prefix operators cleanly and models short-circuiting with jumps.
- **Runnable Milestone:** Interactive calculator REPL (`xmake run lang`) with `--disasm` / `--trace` inspection.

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

## Phase 6: Collections & String Utilities

### Microtask 6.1: Lists (`List` / `ObjList`)
- [ ] **Add `List` object (`Vec<Value>`) and `Op::BuildList`:** Parse `[e1, e2, ...]` literals by pushing elements onto the stack and packing `count` values into a `List` — *Why:* Shares the exact same stack-packing pattern as `Op::BuildString`.
- [ ] **Implement subscripting (`list[i]` and `list[i] = val`):** Parse `[` at `Precedence::Call` and emit `Op::GetIndex` / `Op::SetIndex` with integer & bounds validation — *Why:* Keeping index ops separate from `.` property access keeps numeric indexing clean and unambiguous.
- [ ] **Add core list methods:** `.push(x)`, `.pop()`, `.len()`, and slicing — *Why:* Enables dynamic arrays to act as stacks, queues, and buffers in scripts.

### Microtask 6.2: Maps (`Map` / `ObjMap`)
- [ ] **Add `Value` hashing & equality:** Implement a hash function over `Value` (numbers, bools, nil, string contents, object identity) paired with `ValueEqual` — *Why:* A hash map keyed by `Value` needs `"abc"` and `"abc"` to hash identically by content, not by `ObjectPtr` pointer address.
- [ ] **Add `Map` object and `Op::BuildMap`:** Parse `{"k": v, ...}` literals (distinguishing `{` map expressions from `{` statement blocks via Pratt prefix rule) — *Why:* `{` starts a block as a statement, but starts a map literal inside an expression.
- [ ] **Wire `map[key]` / `map[key] = val` and map methods:** Reuse `Op::GetIndex` / `Op::SetIndex` for `Map` and add `.has(k)`, `.remove(k)`, `.keys()`, `.len()` — *Why:* Uniform `[]` syntax works identically across lists and maps.

### Microtask 6.3: String Methods & Method Calls
- [ ] **Support built-in method dispatch on `String`, `List`, and `Map`:** Handle `.method(args)` calls cleanly (either via `Op::Invoke` or bound native helpers) — *Why:* Prepares the property/method call syntax before full user-defined classes arrive in Phase 7.
- [ ] **Add core string utilities:** `.len()`, `.contains()`, `.find()`, `.split()`, `.join()`, `.trim()`, and substring/indexing — *Why:* Covers everyday text parsing and formatting tasks.

### Microtask 6.4: Collection Iteration (`for (let x in collection)`)
- [ ] **Branch in `ForStatement()` after `in`:** Parse the expression after `in`; if followed by `..`, compile a range loop, otherwise compile a collection loop — *Why:* Keeps the `for (let x in ...)` syntax unified without ambiguity.
- [ ] **Emit hidden collection + index slots and iterate:** Store the evaluated collection and a numeric index `0` in hidden locals, advance on each iteration, and bind `x` to `collection[idx]` (or keys for maps) — *Why:* Using hidden stack slots reuses existing indexing and local-variable machinery without allocating extra iterator objects.

- **Runnable Milestone:** Data-processing scripts using lists, maps, string utilities, and `for (let x in collection)`.

---

## Phase 7: Classes & OOP

### Microtask 7.1: Classes, Instances & Dynamic Fields
- [ ] **Add `Class` and `Instance` objects:** `Class` holds a name and method table; `Instance` holds a `Class` pointer and field hash map (`Str -> Value`) — *Why:* Separating blueprint (`Class`) from per-object state (`Instance`) avoids duplicating methods on every instance.
- [ ] **Compile `class Name { ... }` (`Op::Class`) and instantiate via `Op::Call`:** Calling a `Class` allocates and returns an `Instance` — *Why:* Reuses function-call syntax (`Counter(0)`) for object construction.
- [ ] **Implement `Op::GetProperty` and `Op::SetProperty`:** Parse `.field` and `.field = val` at `Precedence::Call` — *Why:* Allows dynamic fields like `this.count = 0` to be created and mutated on instances at runtime.

### Microtask 7.2: Methods, `this`, and `init` Constructors
- [ ] **Add `BoundMethod` object and `Op::Method`:** Compile method bodies inside `class`, attach them to `Class` via `Op::Method`, and return a `BoundMethod(receiver, closure)` when `GetProperty` finds a method — *Why:* Storing `obj.inc` in a variable must remember which `obj` (`this`) it came from when called later.
- [ ] **Bind `this` in slot `0`:** In method compilers, name local slot `0` `"this"` (instead of `""`), and push the receiver into slot `0` when invoking `BoundMethod` — *Why:* Putting `this` in slot `0` makes `this` work automatically with closures and upvalues without special lookup rules.
- [ ] **Handle `init` constructors:** When calling a `Class`, automatically invoke `init` if defined (passing arguments), and make `init` always return `this` — *Why:* Ensures `Counter(start)` evaluates to the new instance even without an explicit `return this`.

### Microtask 7.3: Inheritance & `super`
- [ ] **Parse superclass (`class Sub : Base`) and emit `Op::Inherit`:** Validate that the superclass is a `Class` at runtime and copy/link its methods into the subclass — *Why:* Copying or linking base methods lets subclasses override selectively while inheriting everything else.
- [ ] **Capture `super` as an upvalue in subclass compilers:** Wrap subclass method compilation in an artificial scope holding `"super"` — *Why:* Using an upvalue guarantees `super.foo()` resolves against the class where the method was written, even across 3+ levels of inheritance.
- [ ] **Implement `super.method(...)` (`Op::GetSuper`):** Look up the method on the `super` class while binding `this` from slot `0` — *Why:* `super` changes *which class* supplies the method, while `this` stays the current receiver instance.

- **Runnable Milestone:** Full OOP scripts (including the `Counter` example in Phase 0.5 and class inheritance).

---

## Phase 8: Error Handling & Modules

### Microtask 8.1: Full Call-Stack Traces
- [ ] **Print multi-frame stack traces in `VM::RuntimeError`:** Walk `m_frames` from top to bottom, printing each function name and `Chunk::GetSpan(ip)` source line — *Why:* Knowing the full call chain pinpoints which caller passed bad data into a helper.

### Microtask 8.2: Exceptions (`try` / `catch` / `throw`)
- [ ] **Store `ExceptionHandler` metadata on `Function`/`Chunk`:** Record `tryStart`, `tryEnd`, `catchTarget`, and relative stack depth per `try`/`catch` block — *Why:* A side table adds zero runtime cost when no exception is thrown.
- [ ] **Implement `Op::Throw` and frame unwinding:** Walk frames top-down for a matching handler covering `ip`, close open upvalues above the handler's stack depth, pop unwound frames/locals, push the thrown value for `catch (err)`, and jump to `catchTarget` — *Why:* Unwinding without closing upvalues or restoring stack height would corrupt closures and stack slots after recovery.

### Microtask 8.3: Modules & `import`
- [ ] **Path resolution & module cache in `VM`:** Resolve relative paths (and stdlib names) canonically and cache loaded module export maps — *Why:* Caching guarantees each module executes once even if imported by multiple files.
- [ ] **Compile and execute `import` statements:** Run imported files in isolated module scopes/frames and bind exported symbols into the importer — *Why:* Prevents top-level names from one file from silently colliding with another file's globals.

### Microtask 8.4: Standard Library Modules
- [ ] **`math` module:** `sin`, `cos`, `sqrt`, `floor`, `ceil`, `round`, `abs`, `random`, `pi` — *Why:* Exposes `<cmath>` and `<random>` cleanly via native functions.
- [ ] **`io` module:** `readFile`, `writeFile`, `readLine` — *Why:* Lets scripts process files and interactive input.
- [ ] **`sys` module:** `args`, `env`, `exit`, `clock` — *Why:* Connects scripts to CLI arguments and environment variables.

- **Runnable Milestone:** Multi-file projects with error recovery, file I/O, and standard library modules.

---

## Phase 9: Testing, Polish & Optimization

### Microtask 9.1: Automated Test Suite
- [ ] **Add unit tests (e.g., Catch2 via Xmake):** Write targeted tests for `Lexer`, `Compiler` error recovery, `Chunk` patching, and `VM` stack/RC invariants — *Why:* Automated tests catch subtle regressions immediately as the language grows.
- [ ] **Add end-to-end `.lang` fixture runner:** Execute sample `.lang` scripts and assert expected stdout and diagnostic output (`xmake test`) — *Why:* Verifies the entire compiler + VM pipeline end-to-end.

### Microtask 9.2: CLI & REPL Polish
- [ ] **Multi-line REPL input:** Track unclosed `{`, `(`, `[` across REPL lines before compiling — *Why:* Lets users write multi-line functions, loops, and classes directly in the REPL.
- [ ] **Diagnostic & inspection polish:** Refine error spans, `--disasm`, and `--trace` output — *Why:* Keeps the compiler and VM great tools for learning and debugging.

### Microtask 9.3: VM Performance Explorations (Optional)
- [ ] **Benchmark & profile baseline scripts:** Measure execution time on recursive and loop-heavy benchmarks before changing anything — *Why:* Guessing bottlenecks leads to wasted complexity; profiling reveals where time actually goes.
- [ ] **Explore NaN-boxing `Value` or constant folding:** Shrink `Value` from `std::variant` to 64 bits and/or fold constant expressions at compile time — *Why:* Demonstrates classic interpreter optimization techniques and their C++ trade-offs.

- **Runnable Milestone:** Automated test suite (`xmake test`) and polished CLI/REPL experience.

---

## Future Work
- **Async / Concurrency:** Promises/Futures (`async` / `await`) and an event loop — *Why:* Enables non-blocking I/O without exposing raw OS threads to scripts.
- **RC Cycle Handling:** Weak references (`weak`) or a cycle collector for cyclic closures/objects — *Why:* Pure reference counting cannot free reference cycles (e.g., `a.next = b; b.next = a`) on its own.
- **Deterministic Cleanup:** `defer` statement for scope-exit resource cleanup — *Why:* Guarantees cleanup runs on every exit path (`return`, `break`, `throw`) right at the point of acquisition.
- **Tooling:** Language server (LSP) or bytecode serializer (`.bc` compiled files) — *Why:* Adds editor diagnostics/autocomplete and skips recompiling unchanged scripts.
