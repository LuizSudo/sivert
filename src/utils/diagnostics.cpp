#include "diagnostics.hpp"
#include <algorithm>
#include <iostream>
#include <sstream>

namespace sivert::utils {

Diagnostics& Diagnostics::instance() {
  static Diagnostics inst;
  return inst;
}

void Diagnostics::report_note(const std::string& message, const Position& pos) {
  instance().add_diagnostic(Diagnostic(DiagnosticSeverity::NOTE, message, pos));
}

void Diagnostics::report_warning(const std::string& message,
                                 const Position& pos) {
  instance().add_diagnostic(
      Diagnostic(DiagnosticSeverity::WARNING, message, pos));
}

void Diagnostics::report_error(const std::string& message,
                               const Position& pos) {
  instance().add_diagnostic(
      Diagnostic(DiagnosticSeverity::ERROR, message, pos));
}

void Diagnostics::report_fatal(const std::string& message,
                               const Position& pos) {
  instance().add_diagnostic(
      Diagnostic(DiagnosticSeverity::FATAL, message, pos));
}

void Diagnostics::report_with_code(DiagnosticSeverity severity,
                                   const std::string& code,
                                   const std::string& message,
                                   const Position& pos) {
  Diagnostic diag(severity, message, pos);
  diag.code = code;
  instance().add_diagnostic(std::move(diag));
}

void Diagnostics::report_with_suggestion(DiagnosticSeverity severity,
                                         const std::string& message,
                                         const Position& pos,
                                         const std::string& suggestion) {
  Diagnostic diag(severity, message, pos);
  diag.suggestion = suggestion;
  instance().add_diagnostic(std::move(diag));
}

const std::vector<Diagnostic>& Diagnostics::get_diagnostics() {
  return instance().diagnostics_;
}

size_t Diagnostics::get_error_count() {
  return instance().error_count_;
}

size_t Diagnostics::get_warning_count() {
  return instance().warning_count_;
}

bool Diagnostics::has_errors() {
  return instance().error_count_ > 0;
}

bool Diagnostics::has_warnings() {
  return instance().warning_count_ > 0;
}

void Diagnostics::clear() {
  auto& inst = instance();
  inst.diagnostics_.clear();
  inst.error_count_ = 0;
  inst.warning_count_ = 0;
}

std::string Diagnostics::format_all(bool use_colors) {
  std::ostringstream oss;
  for (const auto& diag : instance().diagnostics_) {
    oss << diag.format(use_colors) << "\n";
  }
  return oss.str();
}

std::string Diagnostics::format_all_with_source(const std::string& source_code,
                                                bool use_colors) {
  std::ostringstream oss;
  for (const auto& diag : instance().diagnostics_) {
    oss << diag.format_with_source(source_code, use_colors) << "\n";
  }
  return oss.str();
}

void Diagnostics::set_max_errors(size_t max) {
  instance().max_errors_ = max;
}

void Diagnostics::set_warnings_as_errors(bool enable) {
  instance().warnings_as_errors_ = enable;
}

bool Diagnostics::are_warnings_as_errors() {
  return instance().warnings_as_errors_;
}

void Diagnostics::add_diagnostic(Diagnostic diag) {
  // Treat warnings as errors if configured
  if (warnings_as_errors_ && diag.severity == DiagnosticSeverity::WARNING) {
    diag.severity = DiagnosticSeverity::ERROR;
  }

  // Count errors and warnings
  if (diag.severity == DiagnosticSeverity::ERROR ||
      diag.severity == DiagnosticSeverity::FATAL) {
    error_count_++;
    if (error_count_ >= max_errors_) {
      diagnostics_.push_back(std::move(diag));
      throw std::runtime_error("Too many errors, stopping compilation");
    }
  } else if (diag.severity == DiagnosticSeverity::WARNING) {
    warning_count_++;
  }

  diagnostics_.push_back(std::move(diag));
}

std::string Diagnostic::format(bool use_colors) const {
  std::ostringstream oss;

  // Color codes
  const char* color_code = "";
  const char* reset_code = use_colors ? "\033[0m" : "";

  if (use_colors) {
    switch (severity) {
      case DiagnosticSeverity::NOTE:
        color_code = "\033[36m";
        break;  // Cyan
      case DiagnosticSeverity::WARNING:
        color_code = "\033[33m";
        break;  // Yellow
      case DiagnosticSeverity::ERROR:
        color_code = "\033[31m";
        break;  // Red
      case DiagnosticSeverity::FATAL:
        color_code = "\033[35m";
        break;  // Magenta
    }
  }

  // Severity label
  std::string severity_str;
  switch (severity) {
    case DiagnosticSeverity::NOTE:
      severity_str = "note";
      break;
    case DiagnosticSeverity::WARNING:
      severity_str = "warning";
      break;
    case DiagnosticSeverity::ERROR:
      severity_str = "error";
      break;
    case DiagnosticSeverity::FATAL:
      severity_str = "fatal error";
      break;
  }

  // Format: <line>:<column>: <severity>[<code>]: <message>
  oss << color_code;

  if (position.line > 0) {
    oss << position.line << ":" << position.column << ": ";
  }

  oss << severity_str;

  if (!code.empty()) {
    oss << "[" << code << "]";
  }

  oss << ": " << message << reset_code;

  // Add suggestion
  if (suggestion.has_value()) {
    oss << "\n" << color_code << "  help: " << suggestion.value() << reset_code;
  }

  // Add related positions
  for (const auto& rel_pos : related_positions) {
    oss << "\n  note: see also " << rel_pos.line << ":" << rel_pos.column;
  }

  return oss.str();
}

std::string Diagnostic::format_with_source(const std::string& source_code,
                                           bool use_colors) const {
  std::ostringstream oss;

  // Basic diagnostic message
  oss << format(use_colors);

  // Extract source line
  if (position.line > 0 && !source_code.empty()) {
    std::istringstream stream(source_code);
    std::string line;
    size_t current_line = 1;

    while (std::getline(stream, line)) {
      if (current_line == position.line) {
        oss << "\n  " << line;

        // Add caret indicator
        oss << "\n  ";
        for (size_t i = 1; i < position.column; ++i) {
          if (line[i - 1] == '\t') {
            oss << '\t';
          } else {
            oss << ' ';
          }
        }

        if (use_colors) {
          oss << "\033[32m^\033[0m";  // Green caret
        } else {
          oss << "^";
        }

        break;
      }
      current_line++;
    }
  } else if (source_line.has_value()) {
    // Use cached source line if available
    oss << "\n  " << source_line.value();
    oss << "\n  ";
    for (size_t i = 1; i < position.column; ++i) {
      oss << ' ';
    }
    oss << "^";
  }

  return oss.str();
}

void DiagnosticBuilder::emit() {
  Diagnostics::instance().add_diagnostic(std::move(diag_));
}

}  // namespace sivert::utils
