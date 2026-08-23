// Sivert Compiler - Public API Header
// C++ API for embedding the Sivert compiler

#pragma once

#include <functional>
#include <memory>
#include "types.hpp"

namespace sivert {

// ============================================================================
// FORWARD DECLARATIONS
// ============================================================================

class Lexer;
class Parser;
class SemanticAnalyzer;
class OwnershipAnalyzer;
class LLVMCodeGenerator;

// ============================================================================
// COMPILER CLASS
// ============================================================================

/// Main compiler interface
class Compiler {
 public:
  Compiler();
  ~Compiler();

  // Disable copy, allow move
  Compiler(const Compiler&) = delete;
  Compiler& operator=(const Compiler&) = delete;
  Compiler(Compiler&&) noexcept;
  Compiler& operator=(Compiler&&) noexcept;

  /// Set compiler options
  void set_options(const CompilerOptions& options);

  /// Get current options
  const CompilerOptions& get_options() const;

  /// Compile a file
  CompilationResult compile_file(const std::string& filename);

  /// Compile source code from string
  CompilationResult compile_string(const std::string& source,
                                   const std::string& filename = "<string>");

  /// Get version information
  static VersionInfo get_version();

  /// Register diagnostic callback
  using DiagnosticCallback = std::function<void(const Diagnostic&)>;
  void set_diagnostic_callback(DiagnosticCallback callback);

  /// Get compilation statistics
  struct Statistics {
    size_t total_files_compiled;
    size_t total_lines_compiled;
    size_t total_warnings;
    size_t total_errors;
    double total_time_ms;
  };
  Statistics get_statistics() const;

  /// Clear all internal state
  void reset();

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

// ============================================================================
// LEXER API
// ============================================================================

/// Lexer interface for tokenization
class LexerAPI {
 public:
  /// Tokenize source code
  static std::vector<Token> tokenize(const std::string& source,
                                     const std::string& filename = "<input>");

  /// Check if identifier is a keyword
  static bool is_keyword(const std::string& identifier);

  /// Get token type name
  static std::string token_type_name(TokenType type);
};

// ============================================================================
// PARSER API
// ============================================================================

/// Abstract syntax tree node
class ASTNode {
 public:
  virtual ~ASTNode() = default;

  virtual ASTNodeKind kind() const = 0;
  virtual SourceRange location() const = 0;
  virtual std::string to_string() const = 0;
};

/// Parser interface
class ParserAPI {
 public:
  /// Parse tokens into AST
  static std::unique_ptr<ASTNode> parse(const std::vector<Token>& tokens);

  /// Parse source code directly
  static std::unique_ptr<ASTNode> parse_source(
      const std::string& source, const std::string& filename = "<input>");

  /// Pretty-print AST
  static std::string dump_ast(const ASTNode& node, int indent = 0);
};

// ============================================================================
// SEMANTIC ANALYZER API
// ============================================================================

/// Semantic analysis result
struct SemanticResult {
  bool success;
  std::vector<Diagnostic> diagnostics;
  std::unique_ptr<ASTNode> annotated_ast;
};

/// Semantic analyzer interface
class SemanticAPI {
 public:
  /// Run semantic analysis on AST
  static SemanticResult analyze(std::unique_ptr<ASTNode> ast);

  /// Type check expression
  static Result<std::string, std::string> infer_type(const ASTNode& node);
};

// ============================================================================
// MEMORY ANALYZER API
// ============================================================================

/// Memory analysis result
struct MemoryAnalysisResult {
  bool success;
  std::vector<Diagnostic> diagnostics;

  // Statistics
  size_t total_allocations;
  size_t total_deallocations;
  size_t potential_leaks;
  size_t borrow_violations;
};

/// Memory/Ownership analyzer interface
class MemoryAPI {
 public:
  /// Analyze ownership and borrowing
  static MemoryAnalysisResult analyze_ownership(const ASTNode& ast);

  /// Check for memory leaks
  static std::vector<Diagnostic> check_leaks(const ASTNode& ast);

  /// Verify borrow checker rules
  static std::vector<Diagnostic> verify_borrows(const ASTNode& ast);
};

// ============================================================================
// CODE GENERATOR API
// ============================================================================

/// Code generation target
enum class CodeGenTarget {
  NativeObject,
  NativeAssembly,
  LLVM_IR,
  LLVM_Bitcode
};

/// Code generation result
struct CodeGenResult {
  bool success;
  std::vector<Diagnostic> diagnostics;
  std::string output_file;
  std::vector<byte> output_data;
};

/// Code generator interface
class CodeGenAPI {
 public:
  /// Generate code from AST
  static CodeGenResult generate(const ASTNode& ast, CodeGenTarget target,
                                const CompilerOptions& options);

  /// Optimize generated code
  static void optimize(const std::string& ir_file, OptimizationLevel level);

  /// Link object files
  static bool link(const std::vector<std::string>& object_files,
                   const std::string& output_file,
                   const CompilerOptions& options);
};

// ============================================================================
// UTILITY API
// ============================================================================

/// File utilities
class FileAPI {
 public:
  /// Read entire file
  static Result<std::string, std::string> read_file(const std::string& path);

  /// Write file
  static bool write_file(const std::string& path, const std::string& content);

  /// Check if file exists
  static bool file_exists(const std::string& path);

  /// Get file extension
  static std::string get_extension(const std::string& path);

  /// Resolve path
  static std::string resolve_path(const std::string& path);
};

/// Diagnostic utilities
class DiagnosticAPI {
 public:
  /// Format diagnostic for display
  static std::string format_diagnostic(const Diagnostic& diag,
                                       const std::string& source);

  /// Create diagnostic
  static Diagnostic make_diagnostic(DiagnosticSeverity severity,
                                    const std::string& message,
                                    const SourceLocation& location);

  /// Add note to diagnostic
  static void add_note(Diagnostic& diag, const std::string& note);

  /// Add suggestion to diagnostic
  static void add_suggestion(Diagnostic& diag, const std::string& suggestion);
};

/// Logger utilities
class LoggerAPI {
 public:
  enum class Level { Debug, Info, Warning, Error };

  /// Set log level
  static void set_level(Level level);

  /// Log message
  static void log(Level level, const std::string& message);

  /// Convenience methods
  static void debug(const std::string& msg) { log(Level::Debug, msg); }
  static void info(const std::string& msg) { log(Level::Info, msg); }
  static void warning(const std::string& msg) { log(Level::Warning, msg); }
  static void error(const std::string& msg) { log(Level::Error, msg); }
};

// ============================================================================
// STANDARD LIBRARY API
// ============================================================================

/// Standard library utilities
class StdLibAPI {
 public:
  /// Get stdlib path
  static std::string get_stdlib_path();

  /// List all stdlib modules
  static std::vector<std::string> list_modules();

  /// Check if module exists
  static bool module_exists(const std::string& module_name);

  /// Get module path
  static std::string get_module_path(const std::string& module_name);
};

// ============================================================================
// PLUGIN API (for future extensibility)
// ============================================================================

/// Compiler plugin interface
class Plugin {
 public:
  virtual ~Plugin() = default;

  virtual std::string name() const = 0;
  virtual std::string version() const = 0;

  /// Called after parsing
  virtual void on_parse(ASTNode& ast) {}

  /// Called after semantic analysis
  virtual void on_semantic(ASTNode& ast) {}

  /// Called before code generation
  virtual void on_codegen(ASTNode& ast) {}
};

/// Plugin manager
class PluginManager {
 public:
  /// Load plugin from shared library
  static bool load_plugin(const std::string& path);

  /// Register plugin
  static void register_plugin(std::unique_ptr<Plugin> plugin);

  /// Get all loaded plugins
  static std::vector<Plugin*> get_plugins();
};

// ============================================================================
// MACROS FOR API EXPORT
// ============================================================================

#ifdef _WIN32
#ifdef SIVERT_BUILD_SHARED
#define SIVERT_API __declspec(dllexport)
#else
#define SIVERT_API __declspec(dllimport)
#endif
#else
#define SIVERT_API __attribute__((visibility("default")))
#endif

// ============================================================================
// C API (for FFI with other languages)
// ============================================================================

extern "C" {

/// C API opaque handles
typedef struct SivertCompiler SivertCompiler;
typedef struct SivertCompilationResult SivertCompilationResult;

/// Create compiler instance
SIVERT_API SivertCompiler* sivert_compiler_create();

/// Destroy compiler instance
SIVERT_API void sivert_compiler_destroy(SivertCompiler* compiler);

/// Compile file
SIVERT_API SivertCompilationResult* sivert_compile_file(
    SivertCompiler* compiler, const char* filename);

/// Compile string
SIVERT_API SivertCompilationResult* sivert_compile_string(
    SivertCompiler* compiler, const char* source, const char* filename);

/// Check if compilation was successful
SIVERT_API int sivert_result_is_success(const SivertCompilationResult* result);

/// Get error count
SIVERT_API size_t
sivert_result_error_count(const SivertCompilationResult* result);

/// Get error message
SIVERT_API const char* sivert_result_error_message(
    const SivertCompilationResult* result, size_t index);

/// Free compilation result
SIVERT_API void sivert_result_destroy(SivertCompilationResult* result);

/// Get version string
SIVERT_API const char* sivert_version();

}  // extern "C"

}  // namespace sivert
