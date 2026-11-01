#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>

namespace sivert {

enum class TokenType {
  // Literals
  INTEGER,
  FLOAT,
  STRING,
  CHARACTER,
  BOOLEAN,

  // Identifiers and Keywords
  IDENTIFIER,
  KEYWORD,

  // Arithmetic Operators
  PLUS,      // +
  MINUS,     // -
  MULTIPLY,  // *
  DIVIDE,    // /
  POWER,     // **
  MODULO,    // %

  // Assignment Operators
  ASSIGN,        // =
  PLUS_ASSIGN,   // +=
  MINUS_ASSIGN,  // -=
  MULT_ASSIGN,   // *=
  DIV_ASSIGN,    // /=
  MOD_ASSIGN,    // %=

  // Comparison Operators
  EQUAL,          // ==
  NOT_EQUAL,      // !=
  LESS,           // <
  GREATER,        // >
  LESS_EQUAL,     // <=
  GREATER_EQUAL,  // >=

  // Logical Operators
  LOGICAL_AND,  // &&
  LOGICAL_OR,   // ||
  LOGICAL_NOT,  // !

  // Special Operators
  NULL_COALESCE,    // ??
  SAFE_NAVIGATION,  // ?.
  PIPELINE,         // |>
  SPREAD,           // ...
  RANGE_INCLUSIVE,  // ..
  RANGE_EXCLUSIVE,  // ..<

  // Delimiters
  LPAREN,        // (
  RPAREN,        // )
  LBRACE,        // {
  RBRACE,        // }
  LBRACKET,      // [
  RBRACKET,      // ]
  SEMICOLON,     // ;
  COMMA,         // ,
  DOT,           // .
  COLON,         // :
  DOUBLE_COLON,  // ::
  ARROW,         // ->
  FAT_ARROW,     // =>
  QUESTION,      // ?
  PIPE,          // |
  AMPERSAND,     // &
  HASH,          // #
  AT,            // @

  // Keywords - Variable Declaration
  LET,
  MUT,
  CONST,
  VAR,
  AUTO,

  // Keywords - Functions
  FUNCTION,
  DEF,
  EXTERN,
  ASYNC,
  AWAIT,
  RETURN,

  // Keywords - Classes and Types
  CLASS,
  STRUCT,
  INTERFACE,
  ENUM,
  TRAIT,
  IMPL,
  UNSAFE,

  // Keywords - Control Flow
  IF,
  ELIF,
  ELSE,
  UNLESS,
  FOR,
  WHILE,
  LOOP,
  MATCH,
  BREAK,
  CONTINUE,

  // Keywords - Modules
  IMPORT,
  EXPORT,
  FROM,
  MODULE,

  // Keywords - Error Handling
  TRY,
  CATCH,
  FINALLY,
  THROW,

  // Keywords - Types
  INT,
  FLOAT_TYPE,
  STRING_TYPE,
  BOOL_TYPE,
  VOID_TYPE,

  // Keywords - Special
  TRUE,
  FALSE,
  NULL_KW,
  SELF,
  SUPER,
  THIS,

  // Keywords - Memory Management
  MOVE,
  SHARED_PTR,
  WEAK_PTR,
  UNIQUE_PTR,

  // Keywords - Access Modifiers
  PUBLIC,
  PRIVATE,
  PROTECTED,

  // Keywords - Other
  STATIC,
  FINAL,
  ABSTRACT,
  OVERRIDE,
  VIRTUAL,

  // Special Tokens
  NEWLINE,
  INDENT,
  DEDENT,
  EOF_TOKEN,
  INVALID,

  // String Interpolation
  INTERPOLATION_START,  // ${
  INTERPOLATION_END,    // }
  STRING_PART,          // Part of interpolated string

  // Regular Expression
  REGEX  // Regular expression literal
};

struct Position {
  size_t line;
  size_t column;
  size_t offset;

  Position(size_t l = 1, size_t c = 1, size_t o = 0)
      : line(l), column(c), offset(o) {}

  bool operator==(const Position& other) const {
    return line == other.line && column == other.column &&
           offset == other.offset;
  }

  bool operator!=(const Position& other) const { return !(*this == other); }
};

// Regex literal structure
struct RegexLiteral {
  std::string pattern;
  std::string flags;

  RegexLiteral(std::string p = "", std::string f = "")
      : pattern(std::move(p)), flags(std::move(f)) {}

  bool operator==(const RegexLiteral& other) const {
    return pattern == other.pattern && flags == other.flags;
  }
};

using TokenValue = std::variant<std::monostate,  // for tokens without values
                                int64_t,         // integer literals
                                double,          // float literals
                                std::string,     // string literals, identifiers
                                char,            // character literals
                                bool,            // boolean literals
                                RegexLiteral     // regex literals
                                >;

struct Token {
  TokenType type;
  TokenValue value;
  Position position;
  std::string lexeme;

  Token(TokenType t = TokenType::INVALID, Position pos = Position{},
        std::string lex = "")
      : type(t), position(pos), lexeme(std::move(lex)) {}

  Token(TokenType t, TokenValue val, Position pos, std::string lex = "")
      : type(t), value(std::move(val)), position(pos), lexeme(std::move(lex)) {}

  // Utility methods
  bool is_literal() const;
  bool is_operator() const;
  bool is_keyword() const;
  bool is_delimiter() const;

  std::string to_string() const;

  // Comparison operators for testing
  bool operator==(const Token& other) const {
    return type == other.type && position == other.position &&
           lexeme == other.lexeme && value == other.value;
  }

  bool operator!=(const Token& other) const { return !(*this == other); }
};

// Utility functions
const char* token_type_to_string(TokenType type);
std::ostream& operator<<(std::ostream& os, const Token& token);
std::ostream& operator<<(std::ostream& os, const Position& pos);

// Keyword mapping
class KeywordMap {
 private:
  static std::unordered_map<std::string, TokenType> keywords;
  static bool initialized;
  static void initialize();

 public:
  static TokenType get_keyword_type(const std::string& identifier);
  static bool is_keyword(const std::string& identifier);
};

}  // namespace sivert
