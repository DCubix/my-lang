# Structs

Koda uses **data-only structs** paired with plain C-style functions. There are no classes, methods, inheritance, `this`, or `super` — keeping the object model simple and predictable.

## Declaring a Struct

Declare a struct with `struct Name { ... }`. Fields can be separated by newlines or commas:

```koda
struct Point {
    x
    y
}

struct Rect {
    topLeft,
    size,
}
```

## Instantiating Structs

Call the struct name like a function — no `new` keyword is needed:

- **Positional construction:** Pass one argument per declared field.
- **Default construction:** Call with zero arguments to initialize every field to `nil`.
- **Named struct literals:** Use `Name { field: value, ... }` to initialize fields in any order, defaulting omitted fields to `nil`.

```koda
let p1 = Point(3, 4)

let origin = Point()
origin.x = 0
origin.y = 0

let named = Point {
    y: 20,
    x: 10,
}

let partial = Point { x: 5 } // Point { x: 5, y: nil }
```

Passing a partial number of positional arguments (neither `0` nor the exact field count) raises a runtime error. Named literals reject duplicate fields at compile time and unknown fields at runtime.

## Accessing & Mutating Fields

Use dot notation (`.field`) to read, assign, or compound-assign fields:

```koda
struct Counter {
    count
}

fn inc(c, amount) {
    c.count += amount
    return c.count
}

let counter = Counter(0)
print(inc(counter, 1)) // 1
print(inc(counter, 5)) // 6
print(counter)         // Counter { count: 6 }
```

Reading or writing an undeclared field name produces a runtime error.

## Nesting, Formatting & `type()`

Structs can hold other structs, lists, maps, or functions, and format cleanly when printed:

```koda
let rect = Rect(Point(1, 2), Point(100, 50))
rect.size.x += 20

print(rect)        // Rect { topLeft: Point { x: 1, y: 2 }, size: Point { x: 120, y: 50 } }
print(type(rect))  // "Rect"
print(type(Rect))  // "struct"
```

Struct instances are reference-counted heap objects, so passing a struct to a function passes a reference to the same instance.
