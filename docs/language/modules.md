# Modules

Koda supports splitting code across multiple `.koda` files and importing built-in standard library modules using `import`.

## Importing Modules

### Standard Library Modules

Import a standard library module by name:

```koda
import "math"
import "fs"
import "path"

print(math.sqrt(16))
```

### Local File Modules

Import another `.koda` file using a relative path (the `.koda` extension is optional). The module's default binding name is derived from its filename stem:

```koda
import "./modules/geometry.koda"
import "./modules/geometry" as geo

let a = geometry.Vec2(3, 4)
let b = geo.Vec2(1, 2)
print(geo.add(a, b))
```

Use `as <alias>` to bind an imported module under a custom name.

## Isolation & Caching

- **Isolated module scope:** Each imported file executes in its own module namespace, so top-level `let`/`const` declarations in one file never silently collide with globals in another.
- **Execute-once caching:** Imported files are resolved canonically and cached in the VM. Importing the same module from multiple files (or under multiple aliases) executes it only once and returns the same cached module object.

## Export Visibility (`_` Convention)

All top-level declarations in a module are exported **except** names starting with a leading underscore (`_`), which are private to that module:

```koda
// geometry.koda
const PI = 3.141592653589793

// Private helper — cannot be accessed as geometry._square
fn _square(n) {
    return n * n
}

fn circleArea(r) {
    return PI * _square(r)
}
```

Attempting to access a private `_symbol` from outside its module raises a runtime error.

## Circular Import Detection

The VM tracks currently-loading modules on a stack. If module `a.koda` imports `b.koda` which imports `a.koda`, Koda immediately detects the cycle and reports a clear runtime error instead of overflowing the stack.

## Sandboxing Imports

When embedding Koda in C++, hosts can disable disk file imports (`SandboxConfig::allowFileImports = false`) or disable specific modules (`engine.DisableModule("io")`). See [Sandboxing](../embedding/sandboxing.md).
