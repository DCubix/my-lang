# Functions & Closures

## Declaring Functions

Define functions with the `fn` keyword. Functions without an explicit `return` statement implicitly return `nil`.

```koda
fn add(a, b) {
    return a + b
}

fn greet(name) {
    if (!name) {
        return "Hello, world!"
    }
    return "Hello, {name}!"
}

print(add(3, 4))      // 7
print(greet("Koda"))  // Hello, Koda!
```

Calling a function with the wrong number of arguments raises a runtime error with a full call-stack trace.

## Default Parameter Values

Trailing parameters can specify default expressions with `= expr`. Defaults are evaluated fresh on each call, can reference earlier parameters, and are only used when the argument is omitted (explicitly passing `nil` keeps `nil`):

```koda
fn log(msg, level = "info") => "[{level}] {msg}"
print(log("started"))           // [info] started
print(log("failed", "error"))   // [error] failed
print(log("raw", nil))          // [nil] raw

fn rect(w, h = w) => w * h
print(rect(5), rect(5, 3))      // 25 15
```

## Recursion

Functions can call themselves recursively up to the VM's call-frame limit (`256` frames):

```koda
fn fib(n) {
    if (n <= 1) {
        return n
    }
    return fib(n - 1) + fib(n - 2)
}

print(fib(10)) // 55
```

## First-Class Functions

Functions (both Koda `fn` declarations and native C++ builtins) are first-class values. You can store them in variables, pass them as arguments, and return them from other functions:

```koda
fn applyTwice(f, x) {
    return f(f(x))
}

fn inc(n) {
    return n + 1
}

print(applyTwice(inc, 10)) // 12
```

Higher-order builtins like `map`, `where`, `reduce`, `any`, and `all` accept Koda functions, native functions, and even struct constructors:

```koda
print(map([1, 2, 3, 4], fn(x) => x * x)) // [1, 4, 9, 16]
```

## Anonymous Functions & Arrow Bodies

Both named and anonymous functions support block bodies (`{ ... }`) and concise single-expression arrow bodies (`=> expr`):

```koda
// Named single-expression arrow function
fn square(x) => x * x

// Anonymous arrow and block lambdas
const double = fn(x) => x * 2
const greet = fn(name) {
    return "Hello, {name}!"
}

// Inline callbacks & curried closures
const makeAdder = fn(n) => fn(x) => x + n
const evens = where([1, 2, 3, 4, 5, 6], fn(x) => x % 2 == 0)

// Immediately Invoked Function Expression (IIFE)
fn(msg) { print(msg) }("runs immediately")
```

## Closures & Upvalues

Inner functions capture variables from enclosing lexical scopes **by reference** via upvalues. When an enclosing scope exits, captured variables are automatically hoisted to the heap so the closure can continue reading and mutating them safely.

```koda
fn makeCounter(start) {
    let count = start
    fn next() {
        count += 1
        return count
    }
    return next
}

let c1 = makeCounter(0)
let c2 = makeCounter(100)

print(c1()) // 1
print(c1()) // 2
print(c2()) // 101
```

If two closures capture the same local variable, they share the same underlying upvalue and observe each other's mutations.
