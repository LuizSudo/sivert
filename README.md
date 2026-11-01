# Sivert Programming Language

<div align="center">

**A modern systems programming language that combines performance, safety, and expressiveness**

[![Build Status](https://github.com/sivert-lang/sivert/workflows/CI/badge.svg)](https://github.com/sivert-lang/sivert/actions)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Version](https://img.shields.io/badge/version-0.1.0-blue.svg)](https://github.com/sivert-lang/sivert/releases)
</div>

## Project Status

**Version**: 0.1.0
**Status**: Active development  
**Note**: The compiler core is usable, but the ecosystem (stdlib, tools, tests) is still evolving. APIs and language syntax may change.

### Implemented Components

- **Lexer** — UTF-8 tokenization, string interpolation, regex literals
- **Parser** — Recursive descent parser with support for pattern matching and generics
- **AST** — Complete AST node hierarchy with visitor support
- **Type System** — Type inference/checking, primitives, generics, optional/union types
- **Memory Analysis** — Ownership analysis, lifetime tracking, borrow checking
- **Semantic Analysis** — Symbol table, type checking, structured error reporting
- **LLVM Codegen** — IR generation, optimization, object emission
- **Runtime** — Memory pool and GC library primitives (memory safety is enforced at compile time by the analysis pipeline; generated executables do not rely on a runtime GC or reference counting)
- **CLI** — Multiple output formats and compilation modes

### In Development

- Standard library (`stdlib/`)
- Broader language and runtime coverage
- Developer tools (formatter, debugger, package manager)
- Async/await runtime
- JIT improvements
- Standard library and toolchain polish

The compiler is under active development. Some syntax and analyses are
implemented but still have edge cases; see the [user guide](docs/USER_GUIDE.md)
for supported workflows and known limitations, and the [API reference](docs/API_REFERENCE.md)
for public interfaces.

## Requirements

- **C++23** compatible compiler (GCC 13+, Clang 16+, or MSVC 2022+)
- **CMake** 3.20+
- **LLVM** 21+ (development headers and `llvm-config` required; LLVM 23 is
  also supported by the current source tree)
- **Windows 10/11** (Linux/macOS supported, but may be less tested)

## Quick Start

### Windows (Visual Studio presets)

1. Install LLVM 21+ so that `lld-link.exe` is on your `PATH` (the official
   LLVM binaries ship both the CMake package and `lld-link`), and ensure
   `LLVM_DIR` points to LLVM's CMake package folder.
2. Configure and build using CMake presets:

```powershell
git clone https://github.com/sivert-lang/sivert.git
cd sivert

# Configure
cmake --preset windows-x64-release

# Build
cmake --build --preset windows-x64-release

# Run
.\build-windows-x64-release\Release\sivert.exe --version
```

> **Linking**: `sivert` links generated `.exe` files through `lld-link`
> (found on `PATH`, or set `SIVERT_LLD_TOOL=C:\llvm\bin\lld-link.exe` to point
> at it explicitly). The MSVC toolchain and Windows SDK are discovered
> automatically (via `vswhere`/environment variables), so no Developer
> Command Prompt is needed.

### macOS (Xcode Command Line Tools)

1. Install **Xcode Command Line Tools** (`xcode-select --install`) and LLVM 21:

```bash
brew install llvm@21     # keg-only; see paths below
export LLVM_DIR="$(brew --prefix llvm@21)/lib/cmake/llvm"
export PATH="$(brew --prefix llvm@21)/bin:$PATH"   # provides clang/c++ + lld
```

2. Configure, build and run with the presets:

```bash
cmake --preset macos-arm64-release   # Apple Silicon
cmake --build --preset macos-arm64-release
./build-macos-arm64-release/sivert --version
```

> Linking on macOS uses the `c++`/`clang` driver by default (resolves the SDK
> and code-signs automatically). If LLD is available it may be used via the
> embedded Mach-O path, which auto-detects the SDK with `xcrun` and ad-hoc
> signs arm64 output.

### Linux (Ninja)

```bash
cmake --preset linux-x64-release
cmake --build --preset linux-x64-release
./build-linux-x64-release/sivert --version
```

### LLVM setup (Windows)

- Download official LLVM builds:

```
https://github.com/llvm/llvm-project/releases
```

- Add LLVM to your `PATH` (example):

```
C:\llvm\bin
```

- Set `LLVM_DIR` (example):

```
set LLVM_DIR=C:\llvm\lib\cmake\llvm
```

## Build Options

```bash
# Configure from the repository root (Linux/macOS)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSIVERT_BUILD_TOOLS=ON -DSIVERT_BUILD_TESTS=ON
cmake --build build --parallel 2

# Enable tests
cmake -S . -B build -DSIVERT_BUILD_TESTS=ON
ctest --test-dir build --output-on-failure

# Build with sanitizers (development)
cmake -DSIVERT_ENABLE_ASAN=ON -DSIVERT_ENABLE_UBSAN=ON ..

# Enable Link-Time Optimization
cmake -DSIVERT_ENABLE_LTO=ON ..
```

The experimental language server and standalone example executables are
excluded from the default build. Enable examples with
`-DSIVERT_BUILD_EXAMPLES=ON`. The formatter currently checks syntax and strips
trailing whitespace; AST-driven formatting is not implemented yet. See
[`docs/USER_GUIDE.md`](docs/USER_GUIDE.md) for language workflows, memory
analysis behavior, and current limitations.

## Basic Usage

```bash
# Compile a Sivert source file
sivert program.sv -o program

# With optimizations
sivert program.sv -O2 -o program

# Only run analysis (no code generation)
sivert program.sv --check-only
```

## Sivert Language Example

```sivert
// Hello World
function main() -> int {
    println("Hello, Sivert!")
    return 0
}

// Automatic ownership
function process_data() {
    let data = create_array(1000)  // 'data' owns the array
    transform(data)                 // ownership is transferred
    // 'data' is automatically released
}

// Pattern matching
function classify(value: int) -> string {
    match value {
        0 => "zero",
        1..10 => "small",
        11..100 => "medium",
        _ => "large"
    }
}

// Generics with constraints
function find_max<T>(items: T[]) -> T? where T: Comparable {
    if items.is_empty() {
        return None
    }
    
    let mut max = items[0]
    for item in items {
        if item > max {
            max = item
        }
    }
    return Some(max)
}
```

## Repository Layout

```
sivert/
├── src/
│   ├── lexer/          # Lexical analysis
│   ├── parser/         # Parsing + AST
│   ├── semantic/       # Semantic analysis + type system
│   ├── memory/         # Ownership, lifetime, borrow checking
│   ├── codegen/        # LLVM code generation + JIT
│   ├── runtime/        # Runtime system + GC
│   ├── utils/          # Logging, file utils, diagnostics
│   └── cli/            # Command-line interface
├── include/            # Public headers
├── stdlib/             # Standard library (.sv files)
├── tests/              # Unit + integration tests
├── tools/              # sivfmt, sivdb, sivpm (LSP is experimental)
└── docs/               # Documentation
```

## Key Features

### Memory Safety (without mandatory GC)

- Rust-style ownership analysis
- Automatic lifetime tracking
- Compile-time borrow checking
- Zero-cost abstractions

### Advanced Type System

- Type inference
- Generics with constraints
- Union and optional types
- Type qualifiers (`const`, `mut`)

### Performance

- AOT compilation via LLVM
- Optional JIT for hot paths
- Profile-guided optimization (planned)
- Link-time optimization (LTO)

### Modern, hybrid syntax

Inspired by:

- TypeScript
- C++
- Python
- Ruby
- Rust

## License

Sivert is licensed under the [MIT License](LICENSE).
