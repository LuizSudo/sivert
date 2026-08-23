// Sivert Compiler - Public Types Header
// Core type definitions for the Sivert compiler API

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "token.hpp"

namespace sivert {

// ============================================================================
// FORWARD DECLARATIONS
// ============================================================================

class SourceLocation;
class Diagnostic;
class CompilerOptions;
class CompilationResult;

// ============================================================================
// BASIC TYPES
// ============================================================================

using byte = std::uint8_t;
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using f32 = float;
using f64 = double;

// ============================================================================
// SOURCE LOCATION
// ============================================================================

/// Represents a location in source code
class SourceLocation {
 public:
  std::string filename;
  size_t line;
  size_t column;
  size_t offset;

  SourceLocation() : filename(""), line(0), column(0), offset(0) {}

  SourceLocation(std::string fname, size_t ln, size_t col, size_t off = 0)
      : filename(std::move(fname)), line(ln), column(col), offset(off) {}

  bool is_valid() const { return line > 0 && column > 0; }

  std::string to_string() const;
};

/// Represents a range in source code
class SourceRange {
 public:
  SourceLocation start;
  SourceLocation end;

  SourceRange() = default;
  SourceRange(SourceLocation s, SourceLocation e)
      : start(std::move(s)), end(std::move(e)) {}

  bool is_valid() const { return start.is_valid() && end.is_valid(); }
  std::string to_string() const;
};

// ============================================================================
// DIAGNOSTICS
// ============================================================================

/// Diagnostic severity levels
enum class DiagnosticSeverity { Note, Warning, Error, Fatal };

/// Represents a compiler diagnostic message
class Diagnostic {
 public:
  DiagnosticSeverity severity;
  std::string message;
  SourceLocation location;
  std::vector<std::string> notes;
  std::optional<std::string> suggestion;

  Diagnostic(DiagnosticSeverity sev, std::string msg, SourceLocation loc)
      : severity(sev), message(std::move(msg)), location(std::move(loc)) {}

  bool is_error() const {
    return severity == DiagnosticSeverity::Error ||
           severity == DiagnosticSeverity::Fatal;
  }

  std::string to_string() const;
};

// ============================================================================
// COMPILATION OPTIONS
// ============================================================================

/// Optimization levels
enum class OptimizationLevel {
  None,       // -O0
  Less,       // -O1
  Default,    // -O2
  Aggressive  // -O3
};

/// Target architecture
enum class TargetArch { X86_64, ARM64, RISCV64, WASM32 };

/// Output format
enum class OutputFormat { Executable, Object, Assembly, LLVM_IR, LLVM_BC };

/// Compiler options
class CompilerOptions {
 public:
  // Input/Output
  std::string input_file;
  std::string output_file;
  OutputFormat output_format = OutputFormat::Executable;

  // Optimization
  OptimizationLevel optimization_level = OptimizationLevel::Default;
  bool enable_lto = false;

  // Target
  TargetArch target_arch = TargetArch::X86_64;
  std::string target_triple;

  // Features
  bool enable_debug_info = false;
  bool enable_sanitizers = false;
  bool enable_assertions = true;

  // Analysis
  bool enable_warnings = true;
  bool warnings_as_errors = false;
  bool enable_timing = false;

  // Paths
  std::vector<std::string> include_paths;
  std::vector<std::string> library_paths;
  std::vector<std::string> link_libraries;

  // Runtime
  bool link_runtime = true;
  bool static_linking = false;

  // Verbosity
  bool verbose = false;
  bool quiet = false;

  CompilerOptions() = default;
};

// ============================================================================
// TOKEN TYPES
// ============================================================================

#if 0
/// Token types for lexer
enum class TokenType {
  // End of file
  EndOfFile,

  // Literals
  IntegerLiteral,
  FloatLiteral,
  StringLiteral,
  CharLiteral,
  BooleanLiteral,

  // Identifiers and Keywords
  Identifier,

  // Keywords
  KW_Function,
  KW_Let,
  KW_Mut,
  KW_Const,
  KW_If,
  KW_Else,
  KW_While,
  KW_For,
  KW_In,
  KW_Match,
  KW_Return,
  KW_Break,
  KW_Continue,
  KW_Struct,
  KW_Enum,
  KW_Trait,
  KW_Impl,
  KW_Import,
  KW_Export,
  KW_Pub,
  KW_Priv,
  KW_Unsafe,
  KW_Async,
  KW_Await,
  KW_Where,
  KW_Self,
  KW_True,
  KW_False,

  // Operators
  Plus,
  Minus,
  Star,
  Slash,
  Percent,
  Equal,
  EqualEqual,
  BangEqual,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,
  AmpersandAmpersand,
  PipePipe,
  Bang,
  Ampersand,
  Pipe,
  Caret,
  Tilde,
  LeftShift,
  RightShift,

  // Delimiters
  LeftParen,
  RightParen,
  LeftBrace,
  RightBrace,
  LeftBracket,
  RightBracket,
  Comma,
  Dot,
  Semicolon,
  Colon,
  ColonColon,
  Arrow,
  FatArrow,
  Question,
  At,

  // Special
  Comment,
  Whitespace,
  Newline,
  Unknown
};

/// Token representation
struct Token {
  TokenType type;
  std::string lexeme;
  SourceLocation location;

  // Literal values
  std::variant<std::monostate, i64, f64, std::string, bool> value;

  Token(TokenType t, std::string lex, SourceLocation loc)
      : type(t), lexeme(std::move(lex)), location(std::move(loc)) {}
};

#endif

// ============================================================================
// AST NODE TYPES
// ============================================================================

/// AST Node kinds
enum class ASTNodeKind {
  // Literals
  IntegerLiteral,
  FloatLiteral,
  StringLiteral,
  BooleanLiteral,

  // Expressions
  Identifier,
  BinaryOp,
  UnaryOp,
  CallExpr,
  IndexExpr,
  MemberAccess,
  IfExpr,
  MatchExpr,
  BlockExpr,

  // Statements
  LetStmt,
  ExprStmt,
  ReturnStmt,
  WhileStmt,
  ForStmt,
  BreakStmt,
  ContinueStmt,

  // Declarations
  FunctionDecl,
  StructDecl,
  EnumDecl,
  TraitDecl,
  ImplBlock,
  ImportDecl,
  ExportDecl,

  // Types
  TypeRef,
  GenericType,
  ArrayType,
  TupleType,
  FunctionType,

  // Top-level
  Module,
  TranslationUnit
};

/// Base class for AST nodes (forward declaration)
class ASTNode;

// ============================================================================
// COMPILATION RESULT
// ============================================================================

/// Result of compilation
class CompilationResult {
 public:
  bool success;
  std::vector<Diagnostic> diagnostics;
  std::string output_path;
  double compilation_time_ms;

  // Statistics
  size_t lines_compiled;
  size_t warnings_count;
  size_t errors_count;

  CompilationResult()
      : success(false),
        compilation_time_ms(0.0),
        lines_compiled(0),
        warnings_count(0),
        errors_count(0) {}

  bool has_errors() const { return errors_count > 0; }
  bool has_warnings() const { return warnings_count > 0; }

  void add_diagnostic(Diagnostic diag) {
    if (diag.severity == DiagnosticSeverity::Warning) {
      warnings_count++;
    } else if (diag.is_error()) {
      errors_count++;
      success = false;
    }
    diagnostics.push_back(std::move(diag));
  }

  std::string summary() const;
};

// ============================================================================
// VERSION INFO
// ============================================================================

/// Sivert compiler version information
struct VersionInfo {
  int major;
  int minor;
  int patch;
  std::string git_hash;
  std::string build_date;

  std::string to_string() const;
};

// ============================================================================
// MEMORY MODEL TYPES
// ============================================================================

/// Ownership kind
enum class OwnershipKind { Owned, Borrowed, MutBorrowed, Shared };

/// Lifetime annotation
struct Lifetime {
  std::string name;
  bool is_static;

  Lifetime(std::string n = "'a", bool s = false)
      : name(std::move(n)), is_static(s) {}
};

// ============================================================================
// TYPE SYSTEM
// ============================================================================

/// Built-in types
enum class BuiltinType {
  Void,
  Bool,
  I8,
  I16,
  I32,
  I64,
  U8,
  U16,
  U32,
  U64,
  F32,
  F64,
  Char,
  String,
  Never  // ! type
};

/// Type kind
enum class TypeKind {
  Builtin,
  Struct,
  Enum,
  Trait,
  Array,
  Tuple,
  Function,
  Pointer,
  Reference,
  Generic
};

// ============================================================================
// ERROR HANDLING
// ============================================================================

/// Compiler exception base class
class CompilerException : public std::exception {
 protected:
  std::string message_;
  SourceLocation location_;

 public:
  CompilerException(std::string msg, SourceLocation loc = SourceLocation())
      : message_(std::move(msg)), location_(std::move(loc)) {}

  const char* what() const noexcept override { return message_.c_str(); }
  const std::string& message() const { return message_; }
  const SourceLocation& location() const { return location_; }
};

/// Lexer error
class LexerError : public CompilerException {
  using CompilerException::CompilerException;
};

/// Parser error
class ParserError : public CompilerException {
  using CompilerException::CompilerException;
};

/// Semantic error
class SemanticError : public CompilerException {
  using CompilerException::CompilerException;
};

/// Codegen error
class CodegenError : public CompilerException {
  using CompilerException::CompilerException;
};

// ============================================================================
// UTILITY TYPES
// ============================================================================

/// Template for result type (success or error)
template <typename T, typename E = std::string>
class Result {
  std::variant<T, E> data_;
  bool is_ok_;

 public:
  Result(T value) : data_(std::move(value)), is_ok_(true) {}
  Result(E error) : data_(std::move(error)), is_ok_(false) {}

  bool is_ok() const { return is_ok_; }
  bool is_err() const { return !is_ok_; }

  const T& value() const { return std::get<T>(data_); }
  const E& error() const { return std::get<E>(data_); }

  T value_or(T default_val) const {
    return is_ok_ ? std::get<T>(data_) : default_val;
  }
};

}  // namespace sivert
