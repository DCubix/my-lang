# Koda VS Code Extension

Local VS Code extension providing syntax highlighting, code snippets, hover docs, and basic completion for `.koda` files (zero build step required).

## Features
- **Syntax Highlighting** (`syntaxes/koda.tmLanguage.json`):
  - Shebang (`#!`), `//`, and `/* ... */` comments
  - Single- and double-quoted strings with escape sequences and `{expr}` interpolation (including nested `{ }`)
  - Decimal, float (including leading-dot `.5`), scientific, `0x`, `0b`, and `0o` numbers
  - Keywords (including `catch` and `self`), `fn` / `struct` / `let` / `const` declarations, named struct literals, built-in functions (`Result`, `ok`, `err`, conversions, etc.), stdlib module names, `.field` access, and operators (`..`, `??`, `?`, `=>`, compound assignments, bitwise)
- **Language Configuration** (`language-configuration.json`):
  - Auto-closing brackets/quotes, comment toggling, and block indentation rules
- **Snippets** (`snippets/koda.json`):
  - `fn`, `fna`, `struct`, `for`, `forc`, `forr`, `forin`, `if`, `ife`, `match`, `catch`, `let`, `const`, `imp`, `impa`, `pr`
- **Semantic Highlighting, Completion & Hover** (`extension.js`):
  - Scope-aware semantic tokens for imported module names (including custom file imports and `as` aliases), structs, functions, parameters, properties, `const` vs `let` identifiers, and built-ins
  - Keywords and all 43 built-in functions/types with parameter snippets and hover documentation
  - Document-local `fn`, `struct`, `let`, `const`, import, and parameter completions
  - Struct `.field` and module member completions (inferred from `let x = StructName(...)` and `import` statements, with fallback to all declared struct fields in the file)

## Local Installation (Symlink)

Link this folder into your editor's extensions directory, then run **Developer: Reload Window** (`Ctrl+Shift+P`):

```bash
# VS Code
ln -s /home/diego/Projects/lang/editors/vscode ~/.vscode/extensions/koda-vscode

# Antigravity (if using Antigravity IDE)
ln -s /home/diego/Projects/lang/editors/vscode ~/.antigravity/extensions/koda-vscode
```

Because `extension.js` is plain JavaScript with no external dependencies, any edits to `editors/vscode/` take effect as soon as you reload the window.
