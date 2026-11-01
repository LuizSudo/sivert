#pragma once
#include <fstream>
#include <memory>
#include <stack>
#include <string>
#include <vector>
#include "token.hpp"

namespace sivert {

class LexerError : public std::runtime_error {
 public:
  Position position;

  LexerError(const std::string& message, Position pos)
      : std::runtime_error(message), position(pos) {}

  std::string format_error() const;
};

class Lexer {
 private:
  std::string source;
  std::string filename;
  size_t current;
  size_t start;
  Position position;
  std::vector<Token> tokens;

  // Indentation handling for Python-like syntax
  std::stack<size_t> indent_stack;
  bool at_line_start;
  size_t current_line_indent;
  size_t brace_depth;

  // State tracking
  bool in_string_interpolation;
  std::stack<char> string_delimiter_stack;

  // UTF-8 support (manual decoding — std::wstring_convert is deprecated)

  // Error recovery
  bool panic_mode;
  size_t max_errors;
  static constexpr size_t DEFAULT_MAX_ERRORS = 10;

 public:
  // Constructors
  explicit Lexer(const std::string& source_code,
                 const std::string& filename = "<input>",
                 size_t max_errors = DEFAULT_MAX_ERRORS);
  explicit Lexer(std::istream& input_stream,
                 const std::string& filename = "<stream>",
                 size_t max_errors = DEFAULT_MAX_ERRORS);

  // Main tokenization methods
  std::vector<Token> tokenize();
  Token next_token();

  // Utility methods
  bool is_at_end() const;
  void reset();
  void set_source(const std::string& source_code);

  // Error handling
  std::vector<LexerError> get_errors() const { return errors; }
  bool has_errors() const { return !errors.empty(); }

 private:
  std::vector<LexerError> errors;

  // Core tokenization methods
  void scan_token();
  Token make_token(TokenType type, TokenValue value = std::monostate{});
  Token error_token(const std::string& message);

  // Character access and manipulation
  char advance();
  char peek() const;
  char peek_next() const;
  bool match(char expected);

  // Position tracking
  void advance_position(char c);
  void new_line();

  // Literal parsing
  Token scan_number();
  Token scan_string(char delimiter);
  Token scan_character();
  Token scan_identifier();
  Token scan_raw_string();
  Token scan_multiline_string();
  Token scan_regex();

  // Advanced string parsing
  std::vector<Token> scan_interpolated_string();
  Token scan_template_string();
  Token scan_heredoc_string();
  std::vector<Token> tokenize_interpolation(const std::string& expr);

  // Interpolation state management
  enum class InterpolationState { NONE, IN_STRING, IN_EXPRESSION };

  InterpolationState interpolation_state;
  std::stack<InterpolationState> interpolation_stack;

  // Comment handling
  void skip_line_comment();
  void skip_block_comment();

  // Whitespace and indentation
  void skip_whitespace();
  void handle_indentation();
  size_t count_leading_whitespace();

  // Helper methods
  bool is_alpha(char c) const;
  bool is_digit(char c) const;
  bool is_alnum(char c) const;
  bool is_hex_digit(char c) const;
  bool is_binary_digit(char c) const;
  bool is_octal_digit(char c) const;
  bool is_whitespace(char c) const;
  void remove_bom_if_present();

  // UTF-8 support methods
  bool is_utf8_start(char c) const;
  size_t utf8_sequence_length(char c) const;
  char32_t decode_utf8_char();
  bool is_unicode_identifier_start(char32_t c) const;
  bool is_unicode_identifier_continue(char32_t c) const;

  // Number parsing helpers
  int64_t parse_integer(const std::string& str, int base = 10);
  double parse_float(const std::string& str);

  // String parsing helpers
  std::string parse_escape_sequence();
  char parse_char_escape(char c);

  // Error reporting and recovery
  void report_error(const std::string& message);
  void report_error(const std::string& message, Position pos);
  void synchronize();  // Error recovery
  bool should_continue_after_error() const;
};

// Utility functions for external use
std::vector<Token> tokenize_string(const std::string& source,
                                   const std::string& filename = "<input>");
std::vector<Token> tokenize_file(const std::string& filename);

}  // namespace sivert
