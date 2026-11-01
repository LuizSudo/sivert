#include "lexer.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <istream>
#include <regex>
#include <sstream>
#include <stdexcept>
#include "token.hpp"

namespace sivert {

// Error formatting
std::string LexerError::format_error() const {
  std::ostringstream oss;
  oss << "Lexer Error at " << position.line << ":" << position.column << " - "
      << what();
  return oss.str();
}

// Constructors
Lexer::Lexer(const std::string& source_code, const std::string& filename,
             size_t max_errors)
    : source(source_code),
      filename(filename),
      current(0),
      start(0),
      position({1, 1, 0}),
      at_line_start(true),
      current_line_indent(0),
      brace_depth(0),
      in_string_interpolation(false),
      panic_mode(false),
      max_errors(max_errors),
      interpolation_state(InterpolationState::NONE) {
  remove_bom_if_present();
  indent_stack.push(0);
}

Lexer::Lexer(std::istream& input_stream, const std::string& filename,
             size_t max_errors)
    : source((std::istreambuf_iterator<char>(input_stream)),
             std::istreambuf_iterator<char>()),
      filename(filename),
      current(0),
      start(0),
      position({1, 1, 0}),
      at_line_start(true),
      current_line_indent(0),
      brace_depth(0),
      in_string_interpolation(false),
      panic_mode(false),
      max_errors(max_errors),
      interpolation_state(InterpolationState::NONE) {
  remove_bom_if_present();
  indent_stack.push(0);
}

// Main tokenization
std::vector<Token> Lexer::tokenize() {
  tokens.clear();
  errors.clear();

  while (!is_at_end()) {
    start = current;
    scan_token();
  }

  // Close remaining indentation levels
  while (indent_stack.size() > 1) {
    indent_stack.pop();
    tokens.push_back(Token(TokenType::DEDENT, {}, position));
  }

  tokens.push_back(Token(TokenType::EOF_TOKEN, {}, position));
  return tokens;
}

Token Lexer::next_token() {
  start = current;
  scan_token();
  return tokens.empty() ? Token(TokenType::EOF_TOKEN, {}, position)
                        : tokens.back();
}

bool Lexer::is_at_end() const {
  return current >= source.size();
}

void Lexer::reset() {
  current = start = 0;
  position = {1, 1, 0};
  at_line_start = true;
  current_line_indent = 0;
  brace_depth = 0;
  tokens.clear();
  errors.clear();
  in_string_interpolation = false;
  panic_mode = false;
  interpolation_state = InterpolationState::NONE;

  while (!interpolation_stack.empty()) {
    interpolation_stack.pop();
  }

  while (!indent_stack.empty()) {
    indent_stack.pop();
  }
  indent_stack.push(0);

  while (!string_delimiter_stack.empty()) {
    string_delimiter_stack.pop();
  }
}

void Lexer::set_source(const std::string& source_code) {
  source = source_code;
  remove_bom_if_present();
  reset();
}

void Lexer::remove_bom_if_present() {
  // Strip UTF-8 Byte Order Mark (BOM) if present at the beginning of source.
  // BOM bytes: 0xEF 0xBB 0xBF
  if (source.size() >= 3) {
    unsigned char b0 = static_cast<unsigned char>(source[0]);
    unsigned char b1 = static_cast<unsigned char>(source[1]);
    unsigned char b2 = static_cast<unsigned char>(source[2]);
    if (b0 == 0xEF && b1 == 0xBB && b2 == 0xBF) {
      source.erase(0, 3);
    }
  }
}

void Lexer::scan_token() {
  if (is_at_end())
    return;

  if (at_line_start && brace_depth == 0) {
    handle_indentation();
    at_line_start = false;
  } else if (at_line_start) {
    at_line_start = false;
  }

  skip_whitespace();

  if (is_at_end())
    return;

  start = current;
  char c = advance();

  switch (c) {
    case '(':
      tokens.push_back(make_token(TokenType::LPAREN));
      break;
    case ')':
      tokens.push_back(make_token(TokenType::RPAREN));
      break;
    case '{':
      ++brace_depth;
      tokens.push_back(make_token(TokenType::LBRACE));
      break;
    case '}':
      if (brace_depth > 0)
        --brace_depth;
      tokens.push_back(make_token(TokenType::RBRACE));
      break;
    case '[':
      tokens.push_back(make_token(TokenType::LBRACKET));
      break;
    case ']':
      tokens.push_back(make_token(TokenType::RBRACKET));
      break;
    case ';':
      tokens.push_back(make_token(TokenType::SEMICOLON));
      break;
    case ',':
      tokens.push_back(make_token(TokenType::COMMA));
      break;
    case '?':
      if (match('?')) {
        tokens.push_back(make_token(TokenType::NULL_COALESCE));
      } else if (match('.')) {
        tokens.push_back(make_token(TokenType::SAFE_NAVIGATION));
      } else {
        tokens.push_back(make_token(TokenType::QUESTION));
      }
      break;
    case '#':
      tokens.push_back(make_token(TokenType::HASH));
      break;
    case '@':
      tokens.push_back(make_token(TokenType::AT));
      break;

    case '.':
      if (match('.')) {
        if (match('.')) {
          tokens.push_back(make_token(TokenType::SPREAD));
        } else if (match('<')) {
          tokens.push_back(make_token(TokenType::RANGE_EXCLUSIVE));
        } else {
          tokens.push_back(make_token(TokenType::RANGE_INCLUSIVE));
        }
      } else {
        tokens.push_back(make_token(TokenType::DOT));
      }
      break;

    case '+':
      tokens.push_back(
          make_token(match('=') ? TokenType::PLUS_ASSIGN : TokenType::PLUS));
      break;

    case '-':
      if (match('>')) {
        tokens.push_back(make_token(TokenType::ARROW));
      } else {
        tokens.push_back(make_token(match('=') ? TokenType::MINUS_ASSIGN
                                               : TokenType::MINUS));
      }
      break;

    case '*':
      if (match('*')) {
        tokens.push_back(make_token(TokenType::POWER));
      } else {
        tokens.push_back(make_token(match('=') ? TokenType::MULT_ASSIGN
                                               : TokenType::MULTIPLY));
      }
      break;

    case '/':
      if (match('/')) {
        skip_line_comment();
      } else if (match('*')) {
        skip_block_comment();
      } else {
        // Check if this could be a regex literal
        // Regex literals can appear after: =, (, {, [, ,, ;, !, &, |, ?, :,
        // newline, return, etc.
        bool could_be_regex =
            tokens.empty() ||
            (tokens.back().type == TokenType::ASSIGN ||       // let x = /regex/
             tokens.back().type == TokenType::LPAREN ||       // func(/regex/)
             tokens.back().type == TokenType::LBRACE ||       // { /regex/ }
             tokens.back().type == TokenType::LBRACKET ||     // [/regex/]
             tokens.back().type == TokenType::COMMA ||        // x, /regex/
             tokens.back().type == TokenType::SEMICOLON ||    // x; /regex/
             tokens.back().type == TokenType::LOGICAL_NOT ||  // !/regex/
             tokens.back().type == TokenType::LOGICAL_AND ||  // &&/regex/
             tokens.back().type == TokenType::LOGICAL_OR ||   // ||/regex/
             tokens.back().type == TokenType::QUESTION ||     // ?/regex/
             tokens.back().type == TokenType::COLON ||        // :/regex/
             tokens.back().type == TokenType::NEWLINE ||      // \n/regex/
             tokens.back().type == TokenType::RETURN);        // return /regex/

        if (could_be_regex) {
          // Back up one character since advance() was already called
          current--;
          position.column--;
          position.offset--;
          advance();  // re-consume the '/'
          scan_regex();
        } else {
          tokens.push_back(make_token(match('=') ? TokenType::DIV_ASSIGN
                                                 : TokenType::DIVIDE));
        }
      }
      break;

    case '%':
      tokens.push_back(
          make_token(match('=') ? TokenType::MOD_ASSIGN : TokenType::MODULO));
      break;

    case '=':
      if (match('=')) {
        tokens.push_back(make_token(TokenType::EQUAL));
      } else if (match('>')) {
        tokens.push_back(make_token(TokenType::FAT_ARROW));
      } else {
        tokens.push_back(make_token(TokenType::ASSIGN));
      }
      break;

    case '!':
      tokens.push_back(make_token(match('=') ? TokenType::NOT_EQUAL
                                             : TokenType::LOGICAL_NOT));
      break;

    case '<':
      if (match('<')) {
        // Heredoc: <<DELIMITER
        tokens.push_back(scan_heredoc_string());
      } else {
        tokens.push_back(
            make_token(match('=') ? TokenType::LESS_EQUAL : TokenType::LESS));
      }
      break;

    case '>':
      tokens.push_back(make_token(match('=') ? TokenType::GREATER_EQUAL
                                             : TokenType::GREATER));
      break;

    case '&':
      tokens.push_back(make_token(match('&') ? TokenType::LOGICAL_AND
                                             : TokenType::AMPERSAND));
      break;

    case '|':
      if (match('|')) {
        tokens.push_back(make_token(TokenType::LOGICAL_OR));
      } else if (match('>')) {
        tokens.push_back(make_token(TokenType::PIPELINE));
      } else {
        tokens.push_back(make_token(TokenType::PIPE));
      }
      break;

    case ':':
      tokens.push_back(
          make_token(match(':') ? TokenType::DOUBLE_COLON : TokenType::COLON));
      break;

    case '"':
      // Check for multiline strings
      if (peek() == '"' && peek_next() == '"') {
        advance();  // consume second quote
        advance();  // consume third quote
        scan_multiline_string();
      } else {
        // Check if string contains interpolation
        size_t save_current = current;
        bool has_interpolation = false;

        // Quick scan to detect interpolation
        while (save_current < source.size() && source[save_current] != '"') {
          if (source[save_current] == '\\' &&
              save_current + 1 < source.size() &&
              source[save_current + 1] == '{') {
            has_interpolation = true;
            break;
          }
          save_current++;
        }

        if (has_interpolation) {
          // Scan as interpolated string
          auto interpolated_tokens = scan_interpolated_string();
          for (const auto& token : interpolated_tokens) {
            tokens.push_back(token);
          }
        } else {
          scan_string('"');
        }
      }
      break;

    case '\'':
      scan_character();
      break;

    case '`':
      scan_template_string();
      break;

    case 'r':
      if (peek() == '"') {
        advance();  // consume quote
        scan_raw_string();
      } else {
        scan_identifier();
      }
      break;

    case '\n':
      tokens.push_back(make_token(TokenType::NEWLINE));
      at_line_start = true;
      break;

    default:
      if (is_digit(c)) {
        scan_number();
      } else if (is_alpha(c) || c == '_') {
        scan_identifier();
      } else {
        report_error("Unexpected character: '" + std::string(1, c) + "'");
      }
      break;
  }
}

Token Lexer::make_token(TokenType type, TokenValue value) {
  std::string lexeme = source.substr(start, current - start);
  return Token(type, value, position, lexeme);
}

Token Lexer::error_token(const std::string& message) {
  report_error(message);
  return Token(TokenType::INVALID, {}, position, message);
}

char Lexer::advance() {
  if (is_at_end())
    return '\0';

  char c = source[current++];
  advance_position(c);
  return c;
}

char Lexer::peek() const {
  return is_at_end() ? '\0' : source[current];
}

char Lexer::peek_next() const {
  return (current + 1 >= source.size()) ? '\0' : source[current + 1];
}

bool Lexer::match(char expected) {
  if (is_at_end() || source[current] != expected)
    return false;
  current++;
  advance_position(expected);
  return true;
}

void Lexer::advance_position(char c) {
  if (c == '\n') {
    position.line++;
    position.column = 1;
  } else {
    position.column++;
  }
  position.offset++;
}

void Lexer::new_line() {
  position.line++;
  position.column = 1;
  position.offset++;
}

Token Lexer::scan_number() {
  // Handle hex, binary, octal prefixes
  if (source[start] == '0' && current < source.size()) {
    char next = source[current];
    if (next == 'x' || next == 'X') {
      advance();  // consume 'x'
      while (is_hex_digit(peek()))
        advance();
      std::string hex_str = source.substr(start + 2, current - start - 2);
      int64_t value = parse_integer(hex_str, 16);
      tokens.push_back(make_token(TokenType::INTEGER, value));
      return tokens.back();
    } else if (next == 'b' || next == 'B') {
      advance();  // consume 'b'
      while (is_binary_digit(peek()))
        advance();
      std::string bin_str = source.substr(start + 2, current - start - 2);
      int64_t value = parse_integer(bin_str, 2);
      tokens.push_back(make_token(TokenType::INTEGER, value));
      return tokens.back();
    } else if (is_octal_digit(next)) {
      while (is_octal_digit(peek()))
        advance();
      std::string oct_str = source.substr(start + 1, current - start - 1);
      int64_t value = parse_integer(oct_str, 8);
      tokens.push_back(make_token(TokenType::INTEGER, value));
      return tokens.back();
    }
  }

  // Regular decimal number
  while (is_digit(peek()))
    advance();

  // Decimal floats may use a fractional part, an exponent, or both.
  bool is_float = false;
  if (peek() == '.' && is_digit(peek_next())) {
    is_float = true;
    advance();
    while (is_digit(peek())) advance();
  }

  if (peek() == 'e' || peek() == 'E') {
    is_float = true;
    advance();
    if (peek() == '+' || peek() == '-') advance();
    const size_t exponent_start = current;
    while (is_digit(peek())) advance();
    if (current == exponent_start) {
      report_error("Malformed numeric exponent", position);
    }
  }

  if (is_float) {
    std::string float_str = source.substr(start, current - start);
    double value = parse_float(float_str);
    tokens.push_back(make_token(TokenType::FLOAT, value));
  } else {
    std::string int_str = source.substr(start, current - start);
    int64_t value = parse_integer(int_str, 10);
    tokens.push_back(make_token(TokenType::INTEGER, value));
  }

  return tokens.back();
}

Token Lexer::scan_string(char delimiter) {
  std::string value;

  while (peek() != delimiter && !is_at_end()) {
    if (peek() == '\n') {
      report_error("Unterminated string");
      break;
    }

    if (peek() == '\\') {
      advance();  // consume '\\'
      value += parse_escape_sequence();
    } else {
      value += advance();
    }
  }

  if (is_at_end()) {
    tokens.push_back(error_token("Unterminated string"));
    return tokens.back();
  }

  advance();  // consume closing quote
  tokens.push_back(make_token(TokenType::STRING, value));
  return tokens.back();
}

Token Lexer::scan_character() {
  char value = '\0';

  if (peek() == '\\') {
    advance();  // consume '\\'
    std::string escape = parse_escape_sequence();
    if (!escape.empty())
      value = escape[0];
  } else if (!is_at_end()) {
    value = advance();
  }

  if (peek() != '\'') {
    tokens.push_back(error_token("Unterminated character literal"));
    return tokens.back();
  }

  advance();  // consume closing quote
  tokens.push_back(make_token(TokenType::CHARACTER, value));
  return tokens.back();
}

Token Lexer::scan_identifier() {
  // Support Unicode identifier starts (non-ASCII first bytes)
  if (is_utf8_start(peek())) {
    char32_t cp = decode_utf8_char();
    if (cp != 0 && is_unicode_identifier_start(cp)) {
      // Continue consuming Unicode identifier characters
      while (!is_at_end()) {
        if (is_utf8_start(peek())) {
          // Save position to check if this is a valid continue character
          size_t saved_current = current;
          Position saved_pos = position;
          char32_t next_cp = decode_utf8_char();
          if (next_cp == 0 || !is_unicode_identifier_continue(next_cp)) {
            // Not a valid identifier character — backtrack
            current = saved_current;
            position = saved_pos;
            break;
          }
        } else if (is_alnum(peek()) || peek() == '_') {
          advance();
        } else {
          break;
        }
      }

      std::string text = source.substr(start, current - start);
      TokenType type = KeywordMap::get_keyword_type(text);
      if (type != TokenType::IDENTIFIER) {
        tokens.push_back(make_token(type));
      } else {
        tokens.push_back(make_token(TokenType::IDENTIFIER, text));
      }
      return tokens.back();
    }
    // Not a valid identifier start — fall through to error
    report_error("Invalid UTF-8 character in identifier");
    return error_token("Invalid identifier");
  }

  // ASCII path
  while (is_alnum(peek()) || peek() == '_') {
    advance();
  }

  std::string text = source.substr(start, current - start);
  TokenType type = KeywordMap::get_keyword_type(text);

  if (type == TokenType::TRUE) {
    tokens.push_back(make_token(TokenType::TRUE, true));
  } else if (type == TokenType::FALSE) {
    tokens.push_back(make_token(TokenType::FALSE, false));
  } else if (type != TokenType::IDENTIFIER) {
    tokens.push_back(make_token(type));
  } else {
    tokens.push_back(make_token(TokenType::IDENTIFIER, text));
  }

  return tokens.back();
}

Token Lexer::scan_raw_string() {
  std::string value;

  while (peek() != '"' && !is_at_end()) {
    value += advance();
  }

  if (is_at_end()) {
    tokens.push_back(error_token("Unterminated raw string"));
    return tokens.back();
  }

  advance();  // consume closing quote
  tokens.push_back(make_token(TokenType::STRING, value));
  return tokens.back();
}

Token Lexer::scan_multiline_string() {
  // Implementation for multiline strings (""")
  // Note: the opening """ has already been consumed by the caller
  // (scan_token consumes first '"', then peek/peek_next + two advance() calls
  // consume the remaining two quotes). We only read content until closing """.
  std::string value;

  while (!is_at_end()) {
    if (peek() == '"' && peek_next() == '"' && current + 2 < source.size() &&
        source[current + 2] == '"') {
      advance();
      advance();
      advance();  // consume closing """
      break;
    }
    value += advance();
  }

  tokens.push_back(make_token(TokenType::STRING, value));
  return tokens.back();
}

Token Lexer::scan_regex() {
  // Complete regex literal support with proper validation
  std::string pattern;

  while (peek() != '/' && !is_at_end()) {
    if (peek() == '\\') {
      // Handle escape sequences in regex
      pattern += advance();  // include the backslash
      if (!is_at_end()) {
        char escaped = peek();
        pattern += advance();  // include the escaped character

        // Validate common regex escape sequences
        if (escaped != '/' && escaped != '\\' && escaped != 'n' &&
            escaped != 't' && escaped != 'r' && escaped != 'd' &&
            escaped != 'w' && escaped != 's' && escaped != '.' &&
            escaped != '+' && escaped != '*' && escaped != '?' &&
            escaped != '^' && escaped != '$' && escaped != '(' &&
            escaped != ')' && escaped != '[' && escaped != ']' &&
            escaped != '{' && escaped != '}' && escaped != '|') {
          report_error("Unknown regex escape sequence: \\" +
                       std::string(1, escaped));
        }
      }
    } else if (peek() == '\n') {
      report_error("Unterminated regex literal (newline in pattern)");
      break;
    } else {
      pattern += advance();
    }
  }

  if (is_at_end()) {
    tokens.push_back(error_token("Unterminated regex literal"));
    return tokens.back();
  }

  advance();  // consume closing /

  // Handle regex flags (i, g, m, s, u, y)
  std::string flags;
  while (is_alpha(peek())) {
    char flag = peek();
    if (flag == 'i' || flag == 'g' || flag == 'm' || flag == 's' ||
        flag == 'u' || flag == 'y') {
      flags += advance();
    } else {
      report_error("Invalid regex flag: " + std::string(1, flag));
      advance();  // consume invalid flag and continue
    }
  }

  // Create RegexLiteral and add to tokens
  RegexLiteral regex_value(pattern, flags);
  tokens.push_back(make_token(TokenType::REGEX, regex_value));
  return tokens.back();
}

void Lexer::skip_line_comment() {
  while (peek() != '\n' && !is_at_end()) {
    advance();
  }
}

void Lexer::skip_block_comment() {
  int nesting = 1;

  while (nesting > 0 && !is_at_end()) {
    if (peek() == '/' && peek_next() == '*') {
      advance();
      advance();
      nesting++;
    } else if (peek() == '*' && peek_next() == '/') {
      advance();
      advance();
      nesting--;
    } else {
      advance();
    }
  }

  if (nesting > 0) {
    report_error("Unterminated block comment");
  }
}

void Lexer::skip_whitespace() {
  while (!is_at_end()) {
    char c = peek();
    if (c == ' ' || c == '\t' || c == '\r') {
      advance();
    } else {
      break;
    }
  }
}

void Lexer::handle_indentation() {
  size_t indent = count_leading_whitespace();
  current_line_indent = indent;

  // Ignore a common file-wide indentation prefix (for example, code inside a
  // raw string in a test or documentation snippet). Blank leading lines do
  // not establish the indentation level.
  const bool no_code_yet = std::all_of(tokens.begin(), tokens.end(),
                                       [](const Token& token) {
                                         return token.type == TokenType::NEWLINE;
                                       });
  if (no_code_yet && indent_stack.size() == 1) {
    indent_stack.top() = indent;
    return;
  }

  // A file-wide indentation prefix may end at a different column than it
  // began (notably the closing delimiter of an indented raw string).
  if (indent_stack.size() == 1 && indent < indent_stack.top()) {
    indent_stack.top() = indent;
    return;
  }

  if (indent > indent_stack.top()) {
    indent_stack.push(indent);
    tokens.push_back(make_token(TokenType::INDENT));
  } else if (indent < indent_stack.top()) {
    while (indent_stack.size() > 1 && indent < indent_stack.top()) {
      indent_stack.pop();
      tokens.push_back(make_token(TokenType::DEDENT));
    }

    if (indent != indent_stack.top()) {
      report_error("Indentation doesn't match any outer indentation level");
    }
  }
}

size_t Lexer::count_leading_whitespace() {
  size_t count = 0;
  size_t pos = current;

  while (pos < source.size()) {
    char c = source[pos];
    if (c == ' ') {
      count++;
    } else if (c == '\t') {
      count += 4;
    } else if (c == '\n' || c == '\r') {
      count = 0;
      pos++;
      continue;
    } else {
      break;
    }
    pos++;
  }

  return count;
}

bool Lexer::is_alpha(char c) const {
  return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool Lexer::is_digit(char c) const {
  return std::isdigit(static_cast<unsigned char>(c));
}

bool Lexer::is_alnum(char c) const {
  return std::isalnum(static_cast<unsigned char>(c));
}

bool Lexer::is_hex_digit(char c) const {
  return std::isxdigit(static_cast<unsigned char>(c));
}

bool Lexer::is_binary_digit(char c) const {
  return c == '0' || c == '1';
}

bool Lexer::is_octal_digit(char c) const {
  return c >= '0' && c <= '7';
}

bool Lexer::is_whitespace(char c) const {
  return c == ' ' || c == '\t' || c == '\r';
}

int64_t Lexer::parse_integer(const std::string& str, int base) {
  try {
    return std::stoll(str, nullptr, base);
  } catch (const std::exception&) {
    report_error("Invalid integer literal");
    return 0;
  }
}

double Lexer::parse_float(const std::string& str) {
  try {
    return std::stod(str);
  } catch (const std::exception&) {
    report_error("Invalid float literal");
    return 0.0;
  }
}

std::string Lexer::parse_escape_sequence() {
  if (is_at_end()) {
    report_error("Incomplete escape sequence");
    return "";
  }

  char c = advance();
  switch (c) {
    case 'n':
      return "\n";
    case 't':
      return "\t";
    case 'r':
      return "\r";
    case '\\':
      return "\\";
    case '"':
      return "\"";
    case '\'':
      return "'";
    case '0':
      return "\0";
    case 'x': {
      if (current + 1 < source.size() && is_hex_digit(source[current]) &&
          is_hex_digit(source[current + 1])) {
        std::string hex = source.substr(current, 2);
        current += 2;
        position.column += 2;
        position.offset += 2;

        int value = static_cast<int>(parse_integer(hex, 16));
        return std::string(1, static_cast<char>(value));
      } else {
        report_error("Invalid hexadecimal escape sequence");
        return "";
      }
    }
    default:
      report_error("Unknown escape sequence: \\" + std::string(1, c));
      return std::string(1, c);
  }
}

char Lexer::parse_char_escape(char c) {
  switch (c) {
    case 'n':
      return '\n';
    case 't':
      return '\t';
    case 'r':
      return '\r';
    case '\\':
      return '\\';
    case '"':
      return '"';
    case '\'':
      return '\'';
    case '0':
      return '\0';
    default:
      return c;
  }
}

void Lexer::report_error(const std::string& message) {
  if (should_continue_after_error()) {
    errors.emplace_back(LexerError(message, position));
    if (panic_mode) {
      synchronize();
    }
  }
}

void Lexer::report_error(const std::string& message, Position pos) {
  if (should_continue_after_error()) {
    errors.emplace_back(LexerError(message, pos));
  }
}

// Utility functions
std::vector<Token> tokenize_string(const std::string& source,
                                   const std::string& filename) {
  Lexer lexer(source, filename);
  return lexer.tokenize();
}

std::vector<Token> tokenize_file(const std::string& filename) {
  std::ifstream file(filename);
  if (!file.is_open()) {
    throw std::runtime_error("Cannot open file: " + filename);
  }

  Lexer lexer(file, filename);
  return lexer.tokenize();
}

// Missing method implementations from header

std::vector<Token> Lexer::scan_interpolated_string() {
  // Complete implementation for string interpolation like "Hello \{name}"
  std::vector<Token> result_tokens;
  std::string current_string_part;

  interpolation_state = InterpolationState::IN_STRING;

  while (peek() != '"' && !is_at_end()) {
    if (peek() == '\n') {
      report_error("Unterminated interpolated string");
      break;
    }

    if (peek() == '\\' && peek_next() == '{') {
      // Save any accumulated string part
      if (!current_string_part.empty()) {
        size_t string_start = start;
        start = current - current_string_part.length();
        result_tokens.push_back(
            make_token(TokenType::STRING_PART, current_string_part));
        start = string_start;
        current_string_part.clear();
      }

      advance();  // consume '\\'
      advance();  // consume '{'

      // Add interpolation start token
      result_tokens.push_back(make_token(TokenType::INTERPOLATION_START));

      // Collect expression until matching '}'
      std::string expr;
      int brace_count = 1;
      size_t expr_start = current;

      while (brace_count > 0 && !is_at_end()) {
        char c = peek();

        if (c == '{') {
          brace_count++;
        } else if (c == '}') {
          brace_count--;
        }

        if (brace_count > 0) {
          expr += advance();
        } else {
          advance();  // consume final '}'
        }
      }

      if (brace_count > 0) {
        report_error("Unterminated interpolation expression");
        break;
      }

      // Tokenize the expression
      if (!expr.empty()) {
        auto expr_tokens = tokenize_interpolation(expr);

        // Add all expression tokens except EOF
        for (const auto& token : expr_tokens) {
          if (token.type != TokenType::EOF_TOKEN) {
            result_tokens.push_back(token);
          }
        }
      }

      // Add interpolation end token
      result_tokens.push_back(make_token(TokenType::INTERPOLATION_END));

    } else if (peek() == '\\') {
      // Regular escape sequence
      advance();  // consume '\\'
      current_string_part += parse_escape_sequence();
    } else {
      // Regular character
      current_string_part += advance();
    }
  }

  if (is_at_end()) {
    report_error("Unterminated interpolated string");
    return result_tokens;
  }

  // Save final string part if any
  if (!current_string_part.empty()) {
    size_t string_start = start;
    start = current - current_string_part.length();
    result_tokens.push_back(
        make_token(TokenType::STRING_PART, current_string_part));
    start = string_start;
  }

  advance();  // consume closing quote
  interpolation_state = InterpolationState::NONE;

  return result_tokens;
}

std::vector<Token> Lexer::tokenize_interpolation(const std::string& expr) {
  // Create a temporary lexer for the interpolation expression
  Lexer temp_lexer(expr, filename + ":interpolation");
  return temp_lexer.tokenize();
}

// UTF-8 Support Methods
bool Lexer::is_utf8_start(char c) const {
  return (c & 0x80) != 0;  // Non-ASCII character
}

size_t Lexer::utf8_sequence_length(char c) const {
  if ((c & 0x80) == 0)
    return 1;  // 0xxxxxxx - ASCII
  if ((c & 0xE0) == 0xC0)
    return 2;  // 110xxxxx
  if ((c & 0xF0) == 0xE0)
    return 3;  // 1110xxxx
  if ((c & 0xF8) == 0xF0)
    return 4;  // 11110xxx
  return 0;    // Invalid UTF-8 start byte
}

char32_t Lexer::decode_utf8_char() {
  if (is_at_end())
    return 0;

  char first = source[current];
  if (!is_utf8_start(first)) {
    return static_cast<char32_t>(advance());
  }

  size_t len = utf8_sequence_length(first);
  if (len == 0 || current + len > source.size()) {
    report_error("Invalid UTF-8 sequence");
    return 0;
  }

  try {
    std::string utf8_seq = source.substr(current, len);
    // Manual UTF-8 decoding (replaces deprecated std::wstring_convert)
    unsigned char first_byte = static_cast<unsigned char>(utf8_seq[0]);
    char32_t codepoint;
    if (len == 1) {
      codepoint = first_byte;
    } else if (len == 2) {
      codepoint = (first_byte & 0x1F) << 6;
      codepoint |= (static_cast<unsigned char>(utf8_seq[1]) & 0x3F);
    } else if (len == 3) {
      codepoint = (first_byte & 0x0F) << 12;
      codepoint |= (static_cast<unsigned char>(utf8_seq[1]) & 0x3F) << 6;
      codepoint |= (static_cast<unsigned char>(utf8_seq[2]) & 0x3F);
    } else {
      codepoint = (first_byte & 0x07) << 18;
      codepoint |= (static_cast<unsigned char>(utf8_seq[1]) & 0x3F) << 12;
      codepoint |= (static_cast<unsigned char>(utf8_seq[2]) & 0x3F) << 6;
      codepoint |= (static_cast<unsigned char>(utf8_seq[3]) & 0x3F);
    }

    // Advance position for each byte in the sequence
    for (size_t i = 0; i < len; ++i) {
      advance();
    }

    return codepoint;
  } catch (const std::range_error&) {
    report_error("Invalid UTF-8 encoding");
    advance();  // Skip invalid byte
    return 0;
  }
}

bool Lexer::is_unicode_identifier_start(char32_t c) const {
  // Basic Unicode identifier start characters (simplified)
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' ||
         (c >= 0x00C0 && c <= 0x00D6) || (c >= 0x00D8 && c <= 0x00F6) ||
         (c >= 0x00F8 && c <= 0x02FF) || (c >= 0x0370 && c <= 0x037D) ||
         (c >= 0x037F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D) ||
         (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF) ||
         (c >= 0x3001 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFDCF) ||
         (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
}

bool Lexer::is_unicode_identifier_continue(char32_t c) const {
  return is_unicode_identifier_start(c) || (c >= '0' && c <= '9') ||
         (c >= 0x0300 && c <= 0x036F) || (c >= 0x1DC0 && c <= 0x1DFF) ||
         (c >= 0x20D0 && c <= 0x20FF) || (c >= 0xFE20 && c <= 0xFE2F);
}

// Advanced String Parsing
Token Lexer::scan_template_string() {
  // Template string with `backticks` — supports ${...} interpolation
  // Produces the same token sequence as interpolated regular strings
  std::vector<Token> result_tokens;
  std::string current_string_part;

  while (peek() != '`' && !is_at_end()) {
    if (peek() == '\n') {
      report_error("Unterminated template string");
      break;
    }

    if (peek() == '$' && peek_next() == '{') {
      // Flush accumulated string part
      if (!current_string_part.empty()) {
        size_t saved_start = start;
        start = current - current_string_part.length();
        result_tokens.push_back(
            make_token(TokenType::STRING_PART, current_string_part));
        start = saved_start;
        current_string_part.clear();
      }

      advance();  // consume '$'
      advance();  // consume '{'

      result_tokens.push_back(make_token(TokenType::INTERPOLATION_START));

      // Collect expression until matching '}'
      std::string expr;
      int brace_count = 1;

      while (brace_count > 0 && !is_at_end()) {
        char c = peek();
        if (c == '{')
          brace_count++;
        else if (c == '}')
          brace_count--;
        if (brace_count > 0)
          expr += advance();
        else
          advance();  // consume final '}'
      }

      if (brace_count > 0) {
        report_error("Unterminated template interpolation expression");
        break;
      }

      if (!expr.empty()) {
        auto expr_tokens = tokenize_interpolation(expr);
        for (const auto& token : expr_tokens) {
          if (token.type != TokenType::EOF_TOKEN) {
            result_tokens.push_back(token);
          }
        }
      }

      result_tokens.push_back(make_token(TokenType::INTERPOLATION_END));

    } else {
      current_string_part += advance();
    }
  }

  if (is_at_end()) {
    return error_token("Unterminated template string");
  }

  // Flush final string part
  if (!current_string_part.empty()) {
    size_t saved_start = start;
    start = current - current_string_part.length();
    result_tokens.push_back(
        make_token(TokenType::STRING_PART, current_string_part));
    start = saved_start;
  }

  advance();  // consume closing `

  // If there was only one string part and no interpolation, emit a simple STRING
  if (result_tokens.size() == 1 &&
      result_tokens[0].type == TokenType::STRING_PART) {
    return result_tokens[0];
  }

  // Emit the token sequence (interpolation or multi-part)
  for (const auto& tok : result_tokens) {
    tokens.push_back(tok);
  }
  return tokens.back();
}

Token Lexer::scan_heredoc_string() {
  // Heredoc strings like <<EOF ... EOF
  if (!match('<') || !match('<')) {
    return error_token("Invalid heredoc syntax");
  }

  // Read delimiter
  std::string delimiter;
  while (is_alnum(peek()) || peek() == '_') {
    delimiter += advance();
  }

  if (delimiter.empty()) {
    return error_token("Empty heredoc delimiter");
  }

  // Skip to next line
  while (peek() != '\n' && !is_at_end()) {
    advance();
  }
  if (peek() == '\n')
    advance();

  std::string value;
  std::string line;

  while (!is_at_end()) {
    if (peek() == '\n') {
      // Check if line matches delimiter
      if (line == delimiter) {
        break;
      }
      value += line + "\n";
      line.clear();
      advance();
    } else {
      line += advance();
    }
  }

  tokens.push_back(make_token(TokenType::STRING, value));
  return tokens.back();
}

// Error Recovery
void Lexer::synchronize() {
  panic_mode = false;

  while (!is_at_end()) {
    if (peek() == '\n') {
      at_line_start = true;
      return;
    }

    switch (peek()) {
      case ';':
      case '{':
      case '}':
        return;
    }

    advance();
  }
}

bool Lexer::should_continue_after_error() const {
  return errors.size() < max_errors;
}

}  // namespace sivert
