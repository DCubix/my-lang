# Sandboxing

When running untrusted or user-supplied scripts inside a C++ host application, `koda::Engine` provides execution guardrails to prevent infinite loops, excessive memory/stack usage, and unauthorized I/O.

## `SandboxConfig`

Configure limits via `engine.SetSandboxConfig(...)`:

```cpp
engine.SetSandboxConfig({
    .maxInstructions = 10'000,   // Stop after 10,000 VM bytecode ops
    .maxTimeMs = 100,            // Wall-clock timeout in milliseconds
    .maxStackSize = 256,         // Cap on VM value stack depth
    .allowFileImports = false,   // Block importing .koda files from disk
});
```

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `maxInstructions` | `Opt<u64>` | `std::nullopt` | Maximum bytecode instructions executed per `Eval` / `RunFile` call. |
| `maxTimeMs` | `Opt<u64>` | `std::nullopt` | Wall-clock execution timeout in milliseconds. |
| `maxStackSize` | `Opt<usize>` | `std::nullopt` | Maximum number of values allowed on the VM value stack. |
| `allowFileImports` | `bool` | `true` | Controls whether `import "./path.koda"` is allowed to read files from disk. |

When any limit is exceeded, the VM halts cleanly with `InterpretResult::RuntimeError` and emits a diagnostic explaining which guardrail triggered.

## Disabling Sensitive Modules

Selectively block built-in standard library modules (such as `io`, `fs`, `sys`, `socket`, or `http`) so sandboxed scripts cannot access the filesystem, network, environment variables, or `sys.exit()`:

```cpp
engine.DisableModule("io");
engine.DisableModule("fs");
engine.DisableModule("sys");
engine.DisableModule("socket");
engine.DisableModule("http");
```

If a script attempts `import "io"` after it has been disabled, the VM aborts with a runtime error:

```text
error: Module 'io' is disabled
```

Safe pure-computation modules like `math` and `random` remain available unless explicitly disabled.
