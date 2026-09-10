# Sivert API Reference

Complete API documentation for the Sivert programming language compiler and tools.

## Table of Contents

- [Compiler API](#compiler-api)
- [Language Server API](#language-server-api)
- [Package Manager API](#package-manager-api)
- [Formatter API](#formatter-api)
- [Debugger API](#debugger-api)
- [Standard Library API](#standard-library-api)

## Compiler API

### Command Line Interface

```bash
sivert [OPTIONS] <input-file>
```

#### Options

| Option | Description | Default |
|--------|-------------|---------|
| `-o, --output <file>` | Output file path | `a.out` |
| `-O <level>` | Optimization level (0-3) | `0` |
| `--emit-llvm-ir` | Emit LLVM IR instead of binary | `false` |
| `--emit-asm` | Emit assembly code | `false` |
| `--check-only` | Only check syntax/semantics | `false` |
| `-v, --verbose` | Verbose output | `false` |
| `--show-timings` | Show compilation timings | `false` |
| `--show-statistics` | Show compilation statistics | `false` |
| `--target <triple>` | Target triple | Host target |
| `--sysroot <path>` | System root path | Auto-detected |

#### Examples

```bash
# Basic compilation
sivert main.sv -o program

# Optimized release build
sivert main.sv -O3 -o program

# Debug build with verbose output
sivert main.sv -O0 -v --show-timings -o program_debug

# Cross-compilation
sivert main.sv --target x86_64-pc-windows-gnu -o program.exe

# Emit LLVM IR for inspection
sivert main.sv --emit-llvm-ir -o program.ll

# Syntax/semantic check only
sivert main.sv --check-only
```

### Programmatic API

```cpp
#include <sivert/compiler.hpp>

namespace sivert {

class Compiler {
public:
    // Configuration
    struct Options {
        std::string output_path = "a.out";
        OptimizationLevel optimization = OptimizationLevel::O0;
        OutputFormat format = OutputFormat::EXECUTABLE;
        std::string target_triple;
        bool verbose = false;
        bool show_timings = false;
        bool show_statistics = false;
    };
    
    // Main compilation interface
    static CompilationResult compile_file(const std::string& input_path, 
                                         const Options& options = {});
    
    static CompilationResult compile_string(const std::string& source_code,
                                           const Options& options = {});
    
    // Individual compilation phases
    static LexResult tokenize(const std::string& source);
    static ParseResult parse(const std::vector<Token>& tokens);
    static SemanticResult analyze(const AST& ast);
    static CodegenResult generate_code(const SemanticResult& semantic);
};

// Result types
struct CompilationResult {
    bool success;
    std::vector<Diagnostic> diagnostics;
    CompilationStatistics statistics;
    std::string output_path;
};

struct CompilationStatistics {
    std::chrono::milliseconds lexing_time;
    std::chrono::milliseconds parsing_time;
    std::chrono::milliseconds semantic_time;
    std::chrono::milliseconds codegen_time;
    std::chrono::milliseconds optimization_time;
    std::chrono::milliseconds total_time;
    
    size_t tokens_count;
    size_t ast_nodes_count;
    size_t symbols_count;
    size_t types_count;
    size_t llvm_instructions_count;
    
    size_t peak_memory_usage;
    size_t output_size;
};

} // namespace sivert
```

## Language Server API

### LSP Protocol Support

The Sivert Language Server (`sivlsp`) communicates over JSON-RPC using the
Language Server Protocol request/response model. The capabilities it currently
advertises are listed below.

#### Supported Capabilities

```json
{
  "textDocumentSync": {
    "openClose": true,
    "change": 2,
    "save": { "includeText": true }
  },
  "completionProvider": {
    "resolveProvider": true,
    "triggerCharacters": [".", "::", "->"]
  },
  "hoverProvider": true,
  "signatureHelpProvider": {
    "triggerCharacters": ["(", ","]
  },
  "definitionProvider": true,
  "typeDefinitionProvider": true,
  "implementationProvider": true,
  "referencesProvider": true,
  "documentHighlightProvider": true,
  "documentSymbolProvider": true,
  "workspaceSymbolProvider": true,
  "codeActionProvider": {
    "codeActionKinds": [
      "quickfix",
      "refactor.extract",
      "refactor.inline",
      "refactor.rewrite"
    ]
  },
  "codeLensProvider": { "resolveProvider": true },
  "documentFormattingProvider": true,
  "documentRangeFormattingProvider": true,
  "documentOnTypeFormattingProvider": {
    "firstTriggerCharacter": "}",
    "moreTriggerCharacter": [";", "\n"]
  },
  "renameProvider": { "prepareProvider": true },
  "foldingRangeProvider": true,
  "selectionRangeProvider": true,
  "callHierarchyProvider": true,
  "semanticTokensProvider": {
    "legend": {
      "tokenTypes": ["namespace", "type", "class", "enum", "interface", "struct", "typeParameter", "parameter", "variable", "property", "enumMember", "event", "function", "method", "macro", "keyword", "modifier", "comment", "string", "number", "regexp", "operator"],
      "tokenModifiers": ["declaration", "definition", "readonly", "static", "deprecated", "abstract", "async", "modification", "documentation", "defaultLibrary"]
    },
    "range": true,
    "full": { "delta": true }
  }
}
```

#### Custom Extensions

```typescript
// Sivert-specific LSP extensions
namespace sivert {
  // Memory safety analysis
  interface MemorySafetyInfo {
    ownership: 'owned' | 'borrowed' | 'shared';
    lifetime: string;
    borrowCount: number;
  }
  
  // Performance hints
  interface PerformanceHint {
    type: 'allocation' | 'copy' | 'move' | 'inline';
    severity: 'info' | 'warning';
    message: string;
    suggestion?: string;
  }
  
  // Refactoring operations
  interface RefactoringOperation {
    kind: 'extract.function' | 'extract.variable' | 'inline.function' | 'rename.symbol';
    title: string;
    edit: WorkspaceEdit;
  }
}
```

## Package Manager API

### Command Line Interface

```bash
sivpm <command> [options] [args...]
```

#### Commands

| Command | Description | Options |
|---------|-------------|---------|
| `init [name] [template]` | Initialize new project | `--template`, `--name` |
| `install [package]` | Install dependencies | `--dev`, `--optional`, `--exact` |
| `remove <package>` | Remove package | `--dev` |
| `update [package]` | Update packages | `--all` |
| `list` | List installed packages | `--tree`, `--outdated` |
| `search <query>` | Search packages | `--limit` |
| `info <package>` | Show package info | `--versions` |
| `build` | Build project | `--release`, `--target` |
| `test` | Run tests | `--release`, `--filter` |
| `publish` | Publish package | `--dry-run` |
| `login` | Login to registry | |
| `logout` | Logout from registry | |

#### Configuration

```toml
# sivpm.toml
[package]
name = "my-project"
version = "1.0.0"
description = "A Sivert project"
authors = ["Your Name <email@example.com>"]
license = "MIT"
homepage = "https://github.com/user/my-project"
repository = "https://github.com/user/my-project"
documentation = "https://docs.rs/my-project"
keywords = ["sivert", "example"]
categories = ["development-tools"]

[dependencies]
collections = "^1.0.0"
json = { version = "0.5.0", features = ["serde"] }
http = { version = "0.3.0", optional = true }

[dev-dependencies]
testing = "^0.3.0"
benchmarks = "^0.2.0"

[build-dependencies]
build-tools = "^0.1.0"

[features]
default = ["std"]
std = []
http-client = ["http"]
async = ["tokio"]

[profile.dev]
opt-level = 0
debug = true
debug-assertions = true
overflow-checks = true

[profile.release]
opt-level = 3
debug = false
debug-assertions = false
overflow-checks = false
lto = true
codegen-units = 1

[target.'cfg(windows)'.dependencies]
winapi = "0.3"

[target.'cfg(unix)'.dependencies]
libc = "0.2"
```

### Programmatic API

```cpp
#include <sivert/package_manager.hpp>

namespace sivert::package {

class PackageManager {
public:
    // Project management
    bool init_project(const std::string& name, 
                     const std::string& template_name = "default");
    bool is_sivert_project() const;
    
    // Dependency management
    bool install_package(const std::string& name, 
                        const std::string& version_constraint = "");
    bool remove_package(const std::string& name);
    bool update_package(const std::string& name);
    bool update_all_packages();
    
    // Package information
    std::vector<InstalledPackage> list_installed_packages() const;
    std::vector<AvailablePackage> search_packages(const std::string& query);
    std::optional<PackageInfo> get_package_info(const std::string& name);
    
    // Build integration
    bool build_project(const BuildOptions& options = {});
    bool test_project(const TestOptions& options = {});
    bool clean_project();
    
    // Publishing
    bool publish_package(const PublishOptions& options = {});
    bool pack_package(const std::string& output_path = "");
};

} // namespace sivert::package
```

## Formatter API

### Command Line Interface

```bash
sivfmt [OPTIONS] <files...>
```

#### Options

| Option | Description | Default |
|--------|-------------|---------|
| `-i, --in-place` | Format files in place | `false` |
| `--check` | Check if files are formatted | `false` |
| `--diff` | Show formatting differences | `false` |
| `--style <style>` | Formatting style | `default` |
| `--config <file>` | Configuration file | `.sivfmt.toml` |
| `-v, --verbose` | Verbose output | `false` |
| `--stats` | Show formatting statistics | `false` |

#### Styles

- `default` - Sivert default style
- `google` - Google C++ style adapted
- `mozilla` - Mozilla style adapted
- `webkit` - WebKit style adapted
- `microsoft` - Microsoft style adapted

### Programmatic API

```cpp
#include <sivert/formatter.hpp>

namespace sivert::formatter {

class CodeFormatter {
public:
    explicit CodeFormatter(const FormattingOptions& options = {});
    
    // Main formatting methods
    FormattedOutput format_code(const std::string& source_code);
    FormattedOutput format_file(const std::string& file_path);
    FormattedOutput format_range(const std::string& source_code, 
                                int start_line, int end_line);
    
    // Configuration
    void set_options(const FormattingOptions& options);
    const FormattingOptions& get_options() const;
    
    // Validation
    bool validate_syntax(const std::string& source_code);
    std::vector<StyleViolation> check_style_violations(const std::string& source_code);
};

struct FormattingOptions {
    // Indentation
    int indent_size = 4;
    bool use_tabs = false;
    
    // Line length
    int max_line_length = 100;
    bool wrap_long_lines = true;
    
    // Spacing
    bool space_before_paren = false;
    bool space_after_comma = true;
    bool space_around_operators = true;
    
    // Braces
    BraceStyle brace_style = BraceStyle::SAME_LINE;
    
    // Alignment
    bool align_parameters = true;
    bool align_arguments = true;
};

} // namespace sivert::formatter
```

## Debugger API

### Command Line Interface

```bash
sivdb [OPTIONS] <program> [args...]
```

#### Interactive Commands

| Command | Alias | Description |
|---------|-------|-------------|
| `run` | `r` | Start/restart program |
| `continue` | `c` | Continue execution |
| `step` | `s` | Step into |
| `next` | `n` | Step over |
| `finish` | `f` | Step out |
| `break <location>` | `b` | Set breakpoint |
| `watch <expr>` | `w` | Add watch expression |
| `print <expr>` | `p` | Print expression |
| `backtrace` | `bt` | Show call stack |
| `info locals` | | Show local variables |
| `list` | `l` | Show source code |
| `quit` | `q` | Exit debugger |

### Programmatic API

```cpp
#include <sivert/debugger.hpp>

namespace sivert::debugger {

class IDebugger {
public:
    // Session management
    virtual bool start_session(const std::string& program_path, 
                              const std::vector<std::string>& args = {}) = 0;
    virtual bool attach_to_process(int pid) = 0;
    virtual bool stop_session() = 0;
    
    // Execution control
    virtual bool continue_execution() = 0;
    virtual bool pause_execution() = 0;
    virtual bool step(StepType type) = 0;
    
    // Breakpoints
    virtual int set_breakpoint(const SourceLocation& location, 
                              const std::string& condition = "") = 0;
    virtual bool remove_breakpoint(int breakpoint_id) = 0;
    
    // Inspection
    virtual std::vector<StackFrame> get_call_stack() = 0;
    virtual std::vector<Variable> get_local_variables(int frame_id = 0) = 0;
    virtual std::optional<Variable> evaluate_expression(const std::string& expression) = 0;
    
    // Events
    virtual void set_event_handler(std::function<void(const DebugEvent&)> handler) = 0;
};

} // namespace sivert::debugger
```

## Standard Library API

### Core Module

```sivert
// Core types and traits
mod core {
    // Primitive types
    type i8, i16, i32, i64, isize
    type u8, u16, u32, u64, usize
    type f32, f64
    type bool, char, str, String
    type unit = ()
    type never = !
    
    // Option type
    enum Option<T> {
        Some(T),
        None
    }
    
    // Result type
    enum Result<T, E> {
        Ok(T),
        Err(E)
    }
    
    // Core traits
    trait PartialEq<Rhs = Self> {
        function eq(&self, other: &Rhs) -> bool
        function ne(&self, other: &Rhs) -> bool { !self.eq(other) }
    }
    
    trait Eq: PartialEq<Self> {}
    
    trait PartialOrd<Rhs = Self>: PartialEq<Rhs> {
        function partial_cmp(&self, other: &Rhs) -> Option<Ordering>
    }
    
    trait Ord: Eq + PartialOrd<Self> {
        function cmp(&self, other: &Self) -> Ordering
    }
    
    trait Clone {
        function clone(&self) -> Self
    }
    
    trait Copy: Clone {}
    
    trait Display {
        function fmt(&self, f: &mut Formatter) -> Result<(), Error>
    }
    
    trait Debug {
        function fmt(&self, f: &mut Formatter) -> Result<(), Error>
    }
    
    trait Default {
        function default() -> Self
    }
    
    trait Drop {
        function drop(&mut self)
    }
}
```

### Collections Module

```sivert
mod collections {
    // Dynamic array
    struct Vec<T> {
        // Implementation details
    }
    
    impl<T> Vec<T> {
        function new() -> Vec<T>
        function with_capacity(capacity: usize) -> Vec<T>
        function push(&mut self, item: T)
        function pop(&mut self) -> Option<T>
        function get(&self, index: usize) -> Option<&T>
        function len(&self) -> usize
        function is_empty(&self) -> bool
        function clear(&mut self)
        function iter(&self) -> VecIter<T>
        function iter_mut(&mut self) -> VecIterMut<T>
    }
    
    // Hash map
    struct HashMap<K, V> where K: Hash + Eq {
        // Implementation details
    }
    
    impl<K, V> HashMap<K, V> where K: Hash + Eq {
        function new() -> HashMap<K, V>
        function with_capacity(capacity: usize) -> HashMap<K, V>
        function insert(&mut self, key: K, value: V) -> Option<V>
        function get(&self, key: &K) -> Option<&V>
        function remove(&mut self, key: &K) -> Option<V>
        function len(&self) -> usize
        function is_empty(&self) -> bool
        function clear(&mut self)
        function keys(&self) -> Keys<K, V>
        function values(&self) -> Values<K, V>
        function iter(&self) -> Iter<K, V>
    }
}
```

### IO Module

```sivert
mod io {
    // File operations
    struct File {
        // Implementation details
    }
    
    impl File {
        function open(path: &str) -> Result<File, Error>
        function create(path: &str) -> Result<File, Error>
        function read_to_string(&mut self) -> Result<String, Error>
        function write_all(&mut self, buf: &[u8]) -> Result<(), Error>
        function flush(&mut self) -> Result<(), Error>
    }
    
    // Standard streams
    function stdin() -> Stdin
    function stdout() -> Stdout
    function stderr() -> Stderr
    
    // Convenience functions
    function print(s: &str)
    function println(s: &str)
    function eprint(s: &str)
    function eprintln(s: &str)
    function read_line() -> Result<String, Error>
}
```

---

This API reference provides comprehensive documentation for all major components of the Sivert ecosystem. For more detailed examples and tutorials, see the [User Guide](USER_GUIDE.md) and [Language Reference](LANGUAGE_REFERENCE.md).
