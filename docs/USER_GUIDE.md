# Sivert User Guide

A comprehensive guide to programming in Sivert, from basic concepts to advanced features.

## Table of Contents

1. [Getting Started](#getting-started)
2. [Language Basics](#language-basics)
3. [Memory Management](#memory-management)
4. [Type System](#type-system)
5. [Concurrency](#concurrency)
6. [Standard Library](#standard-library)
7. [Development Tools](#development-tools)
8. [Best Practices](#best-practices)
9. [Performance Guide](#performance-guide)
10. [Troubleshooting](#troubleshooting)

## Getting Started

### Installation

> Official binary packages (Windows `winget`, macOS `brew`, Linux `apt`/`dnf`)
> are not published yet. To use the compiler today, build it from source as
> described below.

#### From Source

Requirements:

- CMake 3.24+
- A C++23 compiler (GCC 13+, Clang 16+, or MSVC 2022)
- LLVM 21 libraries (`llvm-config`)

```bash
git clone https://github.com/sivert-lang/sivert.git
cd sivert
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSIVERT_BUILD_TOOLS=ON -DSIVERT_BUILD_TESTS=ON
cmake --build build --config Release -j$(nproc)
```

This produces the compiler `sivert` and the companion tools `sivfmt`, `sivpm`,
and `sivdb` under `build/`. The language server is experimental and excluded
from the default build because it still needs migration to the current AST API.
Example executables are also excluded from the default build; opt in with
`-DSIVERT_BUILD_EXAMPLES=ON` when working on code generation. The current
formatter validates syntax and removes trailing whitespace, but does not yet
apply the AST-based style transformations described in older documentation.
Ownership, lifetime, and borrow checking are static analyses whose diagnostics
are still evolving and do not cover every control-flow or unsafe-memory case.
The `unsafe` block syntax is accepted, but its checks are limited; do not treat
them as a complete safety guarantee. Validate raw-pointer and `transmute`
invariants in the code that uses them.
Optionally install the built tools system-wide with:

```bash
cmake --install build
```

### Your First Program

Create a file named `hello.sv`:

```sivert
function main() -> int {
    println("Hello, Sivert! 🚀")
    return 0
}
```

Compile and run:

```bash
sivert hello.sv -o hello
./hello
```

### Project Setup

```bash
# Create new project
sivpm init my-project
cd my-project

# Project structure
my-project/
├── sivpm.json         # Package configuration
└── src/
    └── main.sv        # Main source file
```

## Language Basics

### Variables and Types

```sivert
// Immutable variables (default)
let name = "Sivert"
let age = 42
let pi = 3.14159

// Mutable variables
let mut counter = 0
counter = counter + 1

// Explicit types
let x: int = 10
let y: f64 = 3.14
let flag: bool = true

// Type inference
let items = vec![1, 2, 3, 4, 5]  // Vec<int>
let message = "Hello"            // &str
```

### Functions

```sivert
// Basic function
function greet(name: &str) -> String {
    return "Hello, " + name + "!"
}

// Function with multiple parameters
function add(a: int, b: int) -> int {
    return a + b
}

// Function with default parameters
function power(base: f64, exponent: f64 = 2.0) -> f64 {
    return base.pow(exponent)
}

// Generic function
function max<T>(a: T, b: T) -> T where T: Ord {
    if a > b { a } else { b }
}

// Higher-order function
function apply<T, U>(value: T, func: function(T) -> U) -> U {
    return func(value)
}

// Usage
let result = apply(5, |x| x * 2)  // result = 10
```

#### Extern Functions (FFI)

`extern function` declares a function implemented outside Sivert (typically a
C or C library), resolved at link time. Extern declarations have a signature
but **no body**, and the generated code emits a declaration whose symbol name
matches the source exactly — so it links against plain C symbols.

```sivert
// Declares sqlite3_open from libsqlite3; symbol must be provided at link time.
extern function sqlite3_open(filename: string, db: &long) -> int

function open_db(path: string) -> bool {
    var handle: long
    let rc = sqlite3_open(path, &handle)
    return rc == 0
}
```

Notes:
- Types map to C machine types: `int` → `i32`, `long` → `i64`, `string` →
  `i8*`, `&T` → pointer to `T`, `void` → `void`.
- An extern function cannot have a body; a body after the signature is a
  compile-time error.
- Passing `-l <lib>` (and `-L <dir>` for the search path) on the command line
  links the library. The FFI layer is a thin declaration bridge: pointer
  arguments (`&long`) are passed through unchanged, so the C side owns the
  ABI contract.

### Control Flow

```sivert
// If expressions
let number = 42
let description = if number > 0 {
    "positive"
} else if number < 0 {
    "negative"
} else {
    "zero"
}

// While loops
let mut i = 0
while i < 10 {
    println(i.to_string())
    i = i + 1
}

// For loops
for i in 0..10 {
    println(i.to_string())
}

for item in vec![1, 2, 3, 4, 5] {
    println(item.to_string())
}

// Match expressions
enum Color {
    Red,
    Green,
    Blue,
    RGB(u8, u8, u8)
}

function describe_color(color: Color) -> String {
    match color {
        Color::Red => "It's red!",
        Color::Green => "It's green!",
        Color::Blue => "It's blue!",
        Color::RGB(r, g, b) => "RGB(" + r.to_string() + ", " + g.to_string() + ", " + b.to_string() + ")"
    }
}
```

### Structs and Methods

```sivert
// Define a struct
struct Point {
    x: f64,
    y: f64
}

// Implement methods
impl Point {
    // Associated function (constructor)
    function new(x: f64, y: f64) -> Point {
        return Point { x, y }
    }
    
    // Instance method
    function distance(&self, other: &Point) -> f64 {
        let dx = self.x - other.x
        let dy = self.y - other.y
        return (dx * dx + dy * dy).sqrt()
    }
    
    // Mutable method
    function move_by(&mut self, dx: f64, dy: f64) {
        self.x += dx
        self.y += dy
    }
}

// Usage
let mut p1 = Point::new(0.0, 0.0)
let p2 = Point::new(3.0, 4.0)
let distance = p1.distance(&p2)
p1.move_by(1.0, 1.0)
```

### Enums and Pattern Matching

```sivert
// Simple enum
enum Direction {
    North,
    South,
    East,
    West
}

// Enum with data
enum Message {
    Quit,
    Move { x: int, y: int },
    Write(String),
    ChangeColor(int, int, int)
}

function process_message(msg: Message) {
    match msg {
        Message::Quit => {
            println("Quitting...")
        },
        Message::Move { x, y } => {
            println("Moving to (" + x.to_string() + ", " + y.to_string() + ")")
        },
        Message::Write(text) => {
            println("Writing: " + text)
        },
        Message::ChangeColor(r, g, b) => {
            println("Changing color to RGB(" + r.to_string() + ", " + g.to_string() + ", " + b.to_string() + ")")
        }
    }
}
```

## Memory Management

Sivert enforces memory safety with an ownership model: every value has a
single owner, values are either moved or borrowed (never both at once), and
the compiler rejects programs that violate these rules *before code
generation*. Generated executables for 1.0 do **not** include a garbage
collector or reference-counting runtime — safe programs are validated
statically in the analysis pipeline (ownership analysis, lifetime analysis,
borrow checking).

### Ownership Rules

1. Each value has a single owner.
2. When the owner goes out of scope, the value is released.
3. Values can be moved or borrowed, but not both simultaneously.

```sivert
// Ownership transfer (move)
function take_ownership(s: string) {
    println(s)
    // s is released here
}

let s1 = "hello"
take_ownership(s1)
// s1 is no longer valid here

// Borrowing (immutable reference)
function borrow_string(s: &string) {
    println(s)
    // the borrow ends here; the original value remains owned by the caller
}

let s2 = "world"
borrow_string(&s2)
// s2 is still valid here
```

To make this concrete, here is the `ownership.sv` example shipped with the
distribution (see `examples/`). It creates a value, borrows it immutably,
then mutably borrows it, and finally moves it into another function:

```sivert
struct Buffer {
    size: int,
    mark: int
}

function create_buffer(size: int) -> Buffer {
    return Buffer { size: size, mark: 0 }
}

function read_buffer(buffer: &Buffer) {
    println("Reading buffer:")
    println(buffer.size.to_string())
}

function mark_buffer(buffer: &mut Buffer, value: int) {
    buffer.mark = value
}

function process_buffer(buffer: Buffer) {
    println("Processing buffer:")
    println(buffer.size.to_string())
}

function main() -> int {
    let mut buf = create_buffer(100)

    read_buffer(&buf)        // immutable borrow
    mark_buffer(&mut buf, 42) // mutable borrow
    println(buf.mark.to_string())

    process_buffer(buf)      // move: buf is no longer usable here

    let mut total = 0
    for i in 0..10 {
        total = total + i
    }
    println(total.to_string())

    return 0
}
```

### What 1.0 does not provide

The following runtime mechanisms are **not** part of the generated code in
1.0 and should not be expected in `use std::...` imports:

- No garbage collector or reference counting in generated executables.
- No `Rc<T>` / `Arc<T>` / `RefCell<T>` smart-pointer runtime.
- No explicit lifetime annotations (`<'a>`, `&'a T`); lifetimes are inferred
  by the analysis pipeline and cannot be named in source today.

## Type System

### Generics

```sivert
// Generic struct
struct Container<T> {
    value: T
}

impl<T> Container<T> {
    function new(value: T) -> Container<T> {
        Container { value }
    }
    
    function get(&self) -> &T {
        &self.value
    }
}

// Generic enum
enum Result<T, E> {
    Ok(T),
    Err(E)
}

// Generic function with constraints
function compare_and_display<T>(a: &T, b: &T) where T: PartialOrd + Display {
    if a > b {
        println(a.to_string() + " is greater than " + b.to_string())
    } else {
        println(b.to_string() + " is greater than or equal to " + a.to_string())
    }
}
```

### Traits

```sivert
// Define a trait
trait Drawable {
    function draw(&self)
    function area(&self) -> f64
    
    // Default implementation
    function describe(&self) -> String {
        "A drawable shape with area " + self.area().to_string()
    }
}

// Implement trait for a type
struct Circle {
    radius: f64
}

impl Drawable for Circle {
    function draw(&self) {
        println("Drawing a circle with radius " + self.radius.to_string())
    }
    
    function area(&self) -> f64 {
        3.14159 * self.radius * self.radius
    }
}

// Trait objects
function draw_shape(shape: &dyn Drawable) {
    shape.draw()
    println(shape.describe())
}

let circle = Circle { radius: 5.0 }
draw_shape(&circle)
```

### Associated Types

```sivert
trait Iterator {
    type Item
    
    function next(&mut self) -> Option<Self::Item>
    
    function collect<B>(&mut self) -> B where B: FromIterator<Self::Item> {
        FromIterator::from_iter(self)
    }
}

struct Counter {
    current: usize,
    max: usize
}

impl Iterator for Counter {
    type Item = usize
    
    function next(&mut self) -> Option<Self::Item> {
        if self.current < self.max {
            let current = self.current
            self.current += 1
            Some(current)
        } else {
            None
        }
    }
}
```

## Concurrency

### Async/Await

```sivert
use std::time::Duration

// Async function
async function fetch_data(url: &str) -> Result<String, Error> {
    let response = http::get(url).await?
    let text = response.text().await?
    Ok(text)
}

// Async main
async function main() -> Result<(), Error> {
    let data = fetch_data("https://api.example.com/data").await?
    println("Received: " + data)
    Ok(())
}

// Concurrent execution
async function fetch_multiple() -> Result<Vec<String>, Error> {
    let urls = vec![
        "https://api.example.com/data1",
        "https://api.example.com/data2",
        "https://api.example.com/data3"
    ]
    
    let futures = urls.iter().map(|url| fetch_data(url))
    let results = futures::join_all(futures).await
    
    let mut data = Vec::new()
    for result in results {
        data.push(result?)
    }
    
    Ok(data)
}
```

### Channels

```sivert
use std::sync::mpsc

function main() {
    let (tx, rx) = mpsc::channel()
    
    // Spawn a thread
    std::thread::spawn(move || {
        let vals = vec!["hi", "from", "the", "thread"]
        
        for val in vals {
            tx.send(val).unwrap()
            std::thread::sleep(Duration::from_secs(1))
        }
    })
    
    // Receive messages
    for received in rx {
        println("Got: " + received)
    }
}
```

### Shared State

```sivert
use std::sync::{Arc, Mutex}
use std::thread

function main() {
    let counter = Arc::new(Mutex::new(0))
    let mut handles = vec![]
    
    for _ in 0..10 {
        let counter = Arc::clone(&counter)
        let handle = thread::spawn(move || {
            let mut num = counter.lock().unwrap()
            *num += 1
        })
        handles.push(handle)
    }
    
    for handle in handles {
        handle.join().unwrap()
    }
    
    println("Result: " + counter.lock().unwrap().to_string())
}
```

## Standard Library

### Collections

```sivert
use std::collections::{Vec, HashMap, HashSet}

// Vector
let mut vec = Vec::new()
vec.push(1)
vec.push(2)
vec.push(3)

// Or use macro
let vec = vec![1, 2, 3, 4, 5]

// HashMap
let mut scores = HashMap::new()
scores.insert("Blue", 10)
scores.insert("Yellow", 50)

// HashSet
let mut set = HashSet::new()
set.insert("apple")
set.insert("banana")
set.insert("orange")
```

### Error Handling

```sivert
use std::fs::File
use std::io::Read

// Result type for error handling
function read_file(path: &str) -> Result<String, std::io::Error> {
    let mut file = File::open(path)?
    let mut contents = String::new()
    file.read_to_string(&mut contents)?
    Ok(contents)
}

// Using the function
match read_file("config.txt") {
    Ok(contents) => println("File contents: " + contents),
    Err(error) => println("Error reading file: " + error.to_string())
}

// Or with unwrap_or_else
let contents = read_file("config.txt").unwrap_or_else(|error| {
    println("Error: " + error.to_string())
    String::new()
})
```

### String Processing

```sivert
let s = String::from("Hello, world!")

// String methods
let length = s.len()
let uppercase = s.to_uppercase()
let lowercase = s.to_lowercase()
let trimmed = s.trim()

// String slicing
let hello = &s[0..5]
let world = &s[7..12]

// String formatting
let name = "Alice"
let age = 30
let message = format!("Hello, {}! You are {} years old.", name, age)

// String parsing
let number: int = "42".parse().unwrap()
let float: f64 = "3.14".parse().unwrap()
```

## Development Tools

### Package Manager (sivpm)

```bash
# Create new project
sivpm init my-project

# Install dependencies
sivpm install
sivpm install collections ^1.0.0

# Build and test
sivpm build
sivpm test

# Publish
sivpm publish
```

### Code Formatter (sivfmt)

```bash
# Format files
sivfmt src/

# Check formatting
sivfmt --check src/

# Use specific style
sivfmt --style google src/
```

### Debugger (sivdb)

```bash
# Start debugging
sivdb my_program

# Interactive commands
(sivdb) break main.sv:42
(sivdb) run
(sivdb) print variable
(sivdb) backtrace
(sivdb) continue
```

### Language Server

Configure your editor to use the Sivert Language Server for:
- Auto-completion
- Error checking
- Go-to-definition
- Refactoring
- Code formatting

## Best Practices

### Code Organization

```sivert
// Use modules to organize code
mod network {
    pub struct Connection {
        // ...
    }
    
    impl Connection {
        pub function new() -> Connection {
            // ...
        }
    }
}

mod database {
    pub struct Database {
        // ...
    }
}

// Re-export commonly used items
pub use network::Connection
pub use database::Database
```

### Error Handling

```sivert
// Use Result for recoverable errors
function divide(a: f64, b: f64) -> Result<f64, String> {
    if b == 0.0 {
        Err("Division by zero".to_string())
    } else {
        Ok(a / b)
    }
}

// Use Option for nullable values
function find_user(id: int) -> Option<User> {
    // Search for user...
    if found {
        Some(user)
    } else {
        None
    }
}

// Chain operations with ? operator
function process_data() -> Result<String, Error> {
    let data = read_file("input.txt")?
    let processed = transform_data(data)?
    let result = format_output(processed)?
    Ok(result)
}
```

### Performance Tips

```sivert
// Use string slices instead of owned strings when possible
function process_text(text: &str) -> &str {
    // Process text...
    text
}

// Use iterators for efficient data processing
let sum: int = vec![1, 2, 3, 4, 5]
    .iter()
    .filter(|&&x| x > 2)
    .map(|&x| x * 2)
    .sum()

// Avoid unnecessary allocations
let mut result = String::with_capacity(1000)
for item in items {
    result.push_str(&item.to_string())
}
```

## Performance Guide

### Optimization Levels

```bash
# Debug build (fast compilation, slow execution)
sivert main.sv -O0 -o debug_program

# Release build (slow compilation, fast execution)
sivert main.sv -O3 -o release_program

# Size optimization
sivert main.sv -Os -o small_program
```

### Profiling

```bash
# Build with profiling information
sivert main.sv -O2 --profile -o program

# Run with profiler
perf record ./program
perf report

# Memory profiling
valgrind --tool=memcheck ./program
```

### Memory Usage

```sivert
// Use appropriate data structures
let mut map = HashMap::with_capacity(1000)  // Pre-allocate

// Avoid unnecessary clones
function process_items(items: &[Item]) {  // Borrow instead of taking ownership
    for item in items {
        // Process item...
    }
}

// Use Box for large stack allocations
let large_array = Box::new([0; 1000000])
```

## Troubleshooting

### Common Compilation Errors

#### Ownership Issues

```sivert
// Error: use of moved value
let s1 = String::from("hello")
let s2 = s1  // s1 is moved here
println(s1)  // Error: s1 is no longer valid

// Solution: Clone or borrow
let s1 = String::from("hello")
let s2 = s1.clone()  // Clone the value
println(s1)  // OK

// Or
let s1 = String::from("hello")
let s2 = &s1  // Borrow instead of move
println(s1)   // OK
```

#### Lifetime Issues

```sivert
// Error: borrowed value does not live long enough
function get_string() -> &str {
    let s = String::from("hello")
    &s  // Error: s is dropped at end of function
}

// Solution: Return owned value
function get_string() -> String {
    String::from("hello")  // Return owned string
}
```

#### Type Mismatch

```sivert
// Error: expected `int`, found `f64`
let x: int = 3.14  // Error

// Solution: Use correct type or convert
let x: f64 = 3.14  // OK
let x: int = 3.14 as int  // Convert (truncates)
```

### Debugging Tips

1. **Use the debugger**: `sivdb` provides powerful debugging capabilities
2. **Add print statements**: Use `println!` for quick debugging
3. **Check compiler output**: Use `-v` flag for verbose compilation
4. **Use the language server**: Get real-time error checking in your editor

### Performance Issues

1. **Profile your code**: Use profiling tools to identify bottlenecks
2. **Check memory usage**: Use memory profilers to find leaks
3. **Optimize hot paths**: Focus optimization efforts on frequently called code
4. **Use appropriate data structures**: Choose the right collection for your use case

---

This user guide covers the essential aspects of programming in Sivert. For more advanced topics and detailed API documentation, refer to the [API Reference](API_REFERENCE.md) and [Language Reference](LANGUAGE_REFERENCE.md).
