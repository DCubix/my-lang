# Koda VS Code Extension

Local VS Code extension providing syntax highlighting, code snippets, hover docs, and basic completion for `.koda` files (zero build step required).

## Features
- **Syntax Highlighting** (`syntaxes/koda.tmLanguage.json`):
  - `//` and `/* ... */` comments
  - Single- and double-quoted strings with escape sequences and `{expr}` interpolation (including nested `{ }`)
  - Decimal, float, scientific, `0x`, `0b`, and `0o` numbers
  - Keywords, `fn` / `struct` declarations, built-in functions, `.field` access, and operators (`..`, `??`, `=>`, compound assignments, bitwise)
- **Language Configuration** (`language-configuration.json`):
  - Auto-closing brackets/quotes, comment toggling, and block indentation rules
- **Snippets** (`snippets/koda.json`):
  - `fn`, `struct`, `for`, `forc`, `forr`, `forin`, `if`, `ife`, `match`, `let`, `const`, `pr`
- **Completion & Hover** (`extension.js`):
  - Keywords and all 32 built-in functions with parameter snippets and hover documentation
  - Document-local `fn`, `struct`, `let`, `const`, and parameter completions
  - Struct `.field` completions (inferred from `let x = StructName(...)`, with fallback to all declared struct fields in the file)

## Local Installation (Symlink)

Link this folder into your editor's extensions directory, then run **Developer: Reload Window** (`Ctrl+Shift+P`):

```bash
# VS Code
ln -s /home/diego/Projects/lang/editors/vscode ~/.vscode/extensions/koda-vscode

# Antigravity (if using Antigravity IDE)
ln -s /home/diego/Projects/lang/editors/vscode ~/.antigravity/extensions/koda-vscode
```

Because `extension.js` is plain JavaScript with no external dependencies, any edits to `editors/vscode/` take effect as soon as you reload the window.
