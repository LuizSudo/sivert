#pragma once
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "../lexer/token.hpp"

namespace sivert::semantic {

enum class ErrorSeverity { ERROR, WARNING, NOTE };

class SemanticError : public std::runtime_error {
 public:
  Position position;
  std::string code;
  ErrorSeverity severity;
  std::string suggestion;

  SemanticError(std::string message, Position pos, std::string code_ = "SEM000",
                ErrorSeverity sev = ErrorSeverity::ERROR, std::string sug = "")
      : std::runtime_error(std::move(message)),
        position(pos),
        code(std::move(code_)),
        severity(sev),
        suggestion(std::move(sug)) {}

  std::string format_error() const {
    std::ostringstream oss;
    const char* sev_str = (severity == ErrorSeverity::ERROR)     ? "Error"
                          : (severity == ErrorSeverity::WARNING) ? "Warning"
                                                                 : "Note";

    oss << "[" << code << "] " << sev_str << " at " << position.line << ":"
        << position.column << ": " << what();

    if (!suggestion.empty()) {
      oss << "\n  Suggestion: " << suggestion;
    }
    return oss.str();
  }
};

class SemanticWarning : public SemanticError {
 public:
  SemanticWarning(std::string message, Position pos,
                  std::string code_ = "SEMW000", std::string sug = "")
      : SemanticError(std::move(message), pos, std::move(code_),
                      ErrorSeverity::WARNING, std::move(sug)) {}
};

class ErrorReporter {
  std::vector<SemanticError> errors_;
  std::vector<SemanticError> warnings_;

 public:
  void report_error(const std::string& message, Position pos,
                    const std::string& code = "SEM000",
                    const std::string& suggestion = "") {
    errors_.emplace_back(message, pos, code, ErrorSeverity::ERROR, suggestion);
  }

  void report_warning(const std::string& message, Position pos,
                      const std::string& code = "SEMW000",
                      const std::string& suggestion = "") {
    warnings_.emplace_back(message, pos, code, ErrorSeverity::WARNING,
                           suggestion);
  }

  void report_info(const std::string& message, Position pos,
                   const std::string& code = "SEMI000",
                   const std::string& suggestion = "") {
    warnings_.emplace_back(message, pos, code, ErrorSeverity::NOTE, suggestion);
  }

  const std::vector<SemanticError>& get_errors() const { return errors_; }
  const std::vector<SemanticError>& get_warnings() const { return warnings_; }

  bool has_errors() const { return !errors_.empty(); }
  bool has_warnings() const { return !warnings_.empty(); }

  void clear() {
    errors_.clear();
    warnings_.clear();
  }

  std::string format_all_errors() const {
    std::ostringstream oss;
    for (const auto& err : errors_) {
      oss << err.format_error() << "\n";
    }
    for (const auto& warn : warnings_) {
      oss << warn.format_error() << "\n";
    }
    return oss.str();
  }
};

}  // namespace sivert::semantic
