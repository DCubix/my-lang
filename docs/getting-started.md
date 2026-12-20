# Getting Started

Koda is built with **C++23** and [Xmake](https://xmake.io/), which automatically fetches its only two dependencies (`fmt` and `argparse`).

## Prerequisites

- A C++23-capable compiler (GCC 13+, Clang 17+, or MSVC 19.38+)
- [Xmake](https://xmake.io/)

## Building & Testing

```bash
# Build koda_core (static library) and koda (CLI/REPL)
xmake build

# Build and run the automated test suite
xmake test
```

## Running Scripts

Pass a `.koda` file to the `koda` binary:

```bash
xmake run -w . koda examples/01_expressions_and_operators.koda
```

### One-Liners (`-e` / `--eval`)

Evaluate a snippet directly from the command line without creating a file:

```bash
xmake run koda -e 'print("2 + 2 =", 2 + 2)'
```

!!! note
    `-e` / `--eval` cannot be combined with a script file path.

### Executable Scripts (Shebangs)

The Koda lexer skips a leading `#!...` line, so `.koda` files can be made directly executable on Unix systems:

```koda
#!/usr/bin/env koda
print("Hello from an executable Koda script!")
```

```bash
chmod +x script.koda
./script.koda
```

### Interactive REPL

Run `koda` with no file or `-e` flag to launch the interactive REPL:

```bash
xmake run koda
```

```text
koda> let x = 21
koda> x * 2
42
koda> exit
```

Type `exit` or send EOF (`Ctrl+D`) to quit.

## CLI Reference

| Flag | Short | Description |
| :--- | :---: | :--- |
| `--eval <code>` | `-e` | Evaluate an inline Koda code snippet and exit. |
| `--disasm` | `-d` | Disassemble and print compiled bytecode before execution. |
| `--trace` | `-t` | Trace every VM instruction and stack state during execution. |
| `<file>` | — | Path to a `.koda` script file to execute. |

Example: inspect the bytecode and execution trace of a quick expression:

```bash
xmake run koda -d -t -e 'let a = 2 + 3 * 4; print(a)'
```

## Previewing These Docs Locally

These docs are built with [MkDocs](https://www.mkdocs.org/) and [Material for MkDocs](https://squidfunk.github.io/mkdocs-material/). Using `uv`:

```bash
uvx --with mkdocs-material --with ./editors/pygments mkdocs serve -a 127.0.0.1:8001
```

Or with `pip`:

```bash
pip install mkdocs-material -e ./editors/pygments
mkdocs serve -a 127.0.0.1:8001
```
