# Getting Started

## Installing Prebuilt Binaries (Linux & macOS)

Install the latest GitHub release into `~/.local/bin/koda` with [`scripts/install.sh`](https://github.com/DCubix/koda-lang/blob/main/scripts/install.sh):

```bash
curl -fsSL https://raw.githubusercontent.com/DCubix/koda-lang/main/scripts/install.sh | bash
```

Pass `--sdk` to also install the `koda_core` static embedding library, headers, `pkg-config` file, and CMake config:

```bash
./scripts/install.sh --sdk
```

### Checking for Updates & Updating

```bash
# Check whether a newer GitHub release is available (does not modify files)
./scripts/install.sh --check

# Update in place (automatically updates the SDK too if previously installed)
./scripts/install.sh --update

# Install a specific release or custom prefix
./scripts/install.sh --version v0.1.0 --prefix /usr/local

# Uninstall
./scripts/install.sh --uninstall
```

On Windows, download `koda-windows-x86_64.zip` (or `koda-sdk-windows-x86_64.zip` for embedding) from the [GitHub Releases](https://github.com/DCubix/koda-lang/releases) page.

## Building from Source

Koda is built with **C++23** and [Xmake](https://xmake.io/), which automatically fetches its dependencies (`fmt`, `argparse`, and `libffi`).

### Prerequisites

- A C++23-capable compiler (GCC 13+, Clang 17+, or MSVC 19.38+)
- [Xmake](https://xmake.io/)

### Building & Testing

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

The interactive REPL includes:

- **ASCII Koda splash screen** with version and quick shortcut hints (disable with `--no-banner`).
- **Persistent command history** saved to `~/.koda_history` (`Up`/`Down` arrows).
- **Line editing & syntax highlighting:** `Left`/`Right`, `Ctrl+Left`/`Ctrl+Right`, `Home`/`End`, `Ctrl+A`/`Ctrl+E`, `Ctrl+K`/`Ctrl+U`/`Ctrl+W`, `Ctrl+L`, `Ctrl+C`, and `Ctrl+D`.
- **Colorized output & diagnostics** (disable with `--no-color` or `NO_COLOR=1`).
- **Multi-line input:** automatically continues with `  ... ` while `{`, `(`, or `[` remain unclosed.
- **Meta-commands:** `:help`, `:history`, `:clear`, `:reset`, and `:quit` / `:exit` (or `exit`).

```text
koda> fn add(a, b) {
  ...     return a + b
  ... }
koda> add(20, 22)
42
koda> exit
```

## CLI Reference

| Flag | Short | Description |
| :--- | :---: | :--- |
| `--eval <code>` | `-e` | Evaluate an inline Koda code snippet and exit. |
| `--disasm` | `-d` | Disassemble and print compiled bytecode before execution. |
| `--trace` | `-t` | Trace every VM instruction and stack state during execution. |
| `--no-banner` | — | Suppress the REPL ASCII splash screen. |
| `--no-color` | — | Disable ANSI colors in the REPL. |
| `--version` | `-v` | Print the Koda version and exit. |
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
