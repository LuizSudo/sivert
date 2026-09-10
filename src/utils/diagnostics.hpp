#pragma once
#include <optional>
#include <string>
#include <vector>
#include "../lexer/token.hpp"

namespace sivert::utils {

enum class DiagnosticSeverity { NOTE, WARNING, ERROR, FATAL };

struct Diagnostic {
  DiagnosticSeverity severity;
  std::string message;
  std::string code;
  Position position;
  std::vector<Position> related_positions;
  std::optional<std::string> suggestion;
  std::optional<std::string> source_line;

  Diagnostic(DiagnosticSeverity sev, std::string msg, Position pos)
      : severity(sev), message(std::move(msg)), position(pos) {}

  std::string format(bool use_colors = true) const;
  std::string format_with_source(const std::string& source_code,
                                 bool use_colors = true) const;

  // Rust-style rendering with a `--> file:line:col` header, the offending
  // source line and a caret pointing at the column. Used by the CLI so every
  // diagnostic (lexer/parser/semantic/memory) carries source context.
  std::string format_with_context(const std::string& source_code,
                                  const std::string& filename,
                                  bool use_colors = true) const;
};

class Diagnostics {
 public:
  // Report diagnostics
  static void report_note(const std::string& message,
                          const Position& pos = Position{});
  static void report_warning(const std::string& message,
                             const Position& pos = Position{});
  static void report_error(const std::string& message,
                           const Position& pos = Position{});
  static void report_fatal(const std::string& message,
                           const Position& pos = Position{});

  // Report with code
  static void report_with_code(DiagnosticSeverity severity,
                               const std::string& code,
                               const std::string& message, const Position& pos);

  // Report with suggestion
  static void report_with_suggestion(DiagnosticSeverity severity,
                                     const std::string& message,
                                     const Position& pos,
                                     const std::string& suggestion);

  // Get diagnostics
  static const std::vector<Diagnostic>& get_diagnostics();
  static size_t get_error_count();
  static size_t get_warning_count();
  static bool has_errors();
  static bool has_warnings();

  // Clear diagnostics
  static void clear();

  // Format all diagnostics
  static std::string format_all(bool use_colors = true);
  static std::string format_all_with_source(const std::string& source_code,
                                            bool use_colors = true);

  // Configuration
  static void set_max_errors(size_t max);
  static void set_warnings_as_errors(bool enable);
  static bool are_warnings_as_errors();

 private:
  friend class DiagnosticBuilder;

  Diagnostics() = default;
  static Diagnostics& instance();

  std::vector<Diagnostic> diagnostics_;
  size_t error_count_{0};
  size_t warning_count_{0};
  size_t max_errors_{100};
  bool warnings_as_errors_{false};

  void add_diagnostic(Diagnostic diag);
};

// Helper class for building diagnostics
class DiagnosticBuilder {
 public:
  DiagnosticBuilder(DiagnosticSeverity severity, std::string message,
                    Position pos)
      : diag_(severity, std::move(message), pos) {}

  DiagnosticBuilder& with_code(std::string code) {
    diag_.code = std::move(code);
    return *this;
  }

  DiagnosticBuilder& with_suggestion(std::string suggestion) {
    diag_.suggestion = std::move(suggestion);
    return *this;
  }

  DiagnosticBuilder& with_related_position(Position pos) {
    diag_.related_positions.push_back(pos);
    return *this;
  }

  DiagnosticBuilder& with_source_line(std::string line) {
    diag_.source_line = std::move(line);
    return *this;
  }

  void emit();

 private:
  Diagnostic diag_;
};

}  // namespace sivert::utils
