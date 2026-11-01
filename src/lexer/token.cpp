#include "token.hpp"
#include <sstream>

namespace sivert {

// Static keyword map initialization
std::unordered_map<std::string, TokenType> KeywordMap::keywords;
bool KeywordMap::initialized = false;

void KeywordMap::initialize() {
  if (initialized)
    return;

  // Variable Declaration Keywords
  keywords["let"] = TokenType::LET;
  keywords["mut"] = TokenType::MUT;
  keywords["const"] = TokenType::CONST;
  keywords["var"] = TokenType::VAR;
  keywords["auto"] = TokenType::AUTO;

  // Function Keywords
  keywords["function"] = TokenType::FUNCTION;
  keywords["def"] = TokenType::DEF;
  keywords["extern"] = TokenType::EXTERN;
  keywords["async"] = TokenType::ASYNC;
  keywords["await"] = TokenType::AWAIT;
  keywords["return"] = TokenType::RETURN;

  // Class and Type Keywords
  keywords["class"] = TokenType::CLASS;
  keywords["struct"] = TokenType::STRUCT;
  keywords["interface"] = TokenType::INTERFACE;
  keywords["enum"] = TokenType::ENUM;
  keywords["trait"] = TokenType::TRAIT;
  keywords["impl"] = TokenType::IMPL;
  keywords["unsafe"] = TokenType::UNSAFE;

  // Control Flow Keywords
  keywords["if"] = TokenType::IF;
  keywords["elif"] = TokenType::ELIF;
  keywords["else"] = TokenType::ELSE;
  keywords["unless"] = TokenType::UNLESS;
  keywords["for"] = TokenType::FOR;
  keywords["while"] = TokenType::WHILE;
  keywords["loop"] = TokenType::LOOP;
  keywords["match"] = TokenType::MATCH;
  keywords["break"] = TokenType::BREAK;
  keywords["continue"] = TokenType::CONTINUE;

  // Module Keywords
  keywords["import"] = TokenType::IMPORT;
  keywords["export"] = TokenType::EXPORT;
  keywords["from"] = TokenType::FROM;
  keywords["module"] = TokenType::MODULE;

  // Error Handling Keywords
  keywords["try"] = TokenType::TRY;
  keywords["catch"] = TokenType::CATCH;
  keywords["finally"] = TokenType::FINALLY;
  keywords["throw"] = TokenType::THROW;

  // Type Keywords
  keywords["int"] = TokenType::INT;
  keywords["float"] = TokenType::FLOAT_TYPE;
  keywords["string"] = TokenType::STRING_TYPE;
  keywords["bool"] = TokenType::BOOL_TYPE;
  keywords["void"] = TokenType::VOID_TYPE;

  // Special Keywords
  keywords["true"] = TokenType::TRUE;
  keywords["false"] = TokenType::FALSE;
  keywords["null"] = TokenType::NULL_KW;
  keywords["self"] = TokenType::SELF;
  keywords["super"] = TokenType::SUPER;
  keywords["this"] = TokenType::THIS;

  // Memory Management Keywords
  keywords["move"] = TokenType::MOVE;
  keywords["shared_ptr"] = TokenType::SHARED_PTR;
  keywords["weak_ptr"] = TokenType::WEAK_PTR;
  keywords["unique_ptr"] = TokenType::UNIQUE_PTR;

  // Access Modifier Keywords
  keywords["public"] = TokenType::PUBLIC;
  keywords["private"] = TokenType::PRIVATE;
  keywords["protected"] = TokenType::PROTECTED;

  // Other Keywords
  keywords["static"] = TokenType::STATIC;
  keywords["final"] = TokenType::FINAL;
  keywords["abstract"] = TokenType::ABSTRACT;
  keywords["override"] = TokenType::OVERRIDE;
  keywords["virtual"] = TokenType::VIRTUAL;

  initialized = true;
}

TokenType KeywordMap::get_keyword_type(const std::string& identifier) {
  initialize();
  auto it = keywords.find(identifier);
  return (it != keywords.end()) ? it->second : TokenType::IDENTIFIER;
}

bool KeywordMap::is_keyword(const std::string& identifier) {
  initialize();
  return keywords.find(identifier) != keywords.end();
}

// Token utility methods
bool Token::is_literal() const {
  return type == TokenType::INTEGER || type == TokenType::FLOAT ||
         type == TokenType::STRING || type == TokenType::CHARACTER ||
         type == TokenType::BOOLEAN || type == TokenType::TRUE ||
         type == TokenType::FALSE || type == TokenType::REGEX;
}

bool Token::is_operator() const {
  return (type >= TokenType::PLUS && type <= TokenType::MOD_ASSIGN) ||
         (type >= TokenType::EQUAL && type <= TokenType::LOGICAL_NOT) ||
         (type >= TokenType::NULL_COALESCE &&
          type <= TokenType::RANGE_EXCLUSIVE);
}

bool Token::is_keyword() const {
  return (type >= TokenType::LET && type <= TokenType::VIRTUAL);
}

bool Token::is_delimiter() const {
  return (type >= TokenType::LPAREN && type <= TokenType::AT);
}

std::string Token::to_string() const {
  std::ostringstream oss;
  oss << "Token{" << token_type_to_string(type) << ", \"" << lexeme << "\", "
      << position << "}";
  return oss.str();
}

// Utility functions
const char* token_type_to_string(TokenType type) {
  switch (type) {
    // Literals
    case TokenType::INTEGER:
      return "INTEGER";
    case TokenType::FLOAT:
      return "FLOAT";
    case TokenType::STRING:
      return "STRING";
    case TokenType::CHARACTER:
      return "CHARACTER";
    case TokenType::BOOLEAN:
      return "BOOLEAN";

    // Identifiers and Keywords
    case TokenType::IDENTIFIER:
      return "IDENTIFIER";
    case TokenType::KEYWORD:
      return "KEYWORD";

    // Arithmetic Operators
    case TokenType::PLUS:
      return "PLUS";
    case TokenType::MINUS:
      return "MINUS";
    case TokenType::MULTIPLY:
      return "MULTIPLY";
    case TokenType::DIVIDE:
      return "DIVIDE";
    case TokenType::POWER:
      return "POWER";
    case TokenType::MODULO:
      return "MODULO";

    // Assignment Operators
    case TokenType::ASSIGN:
      return "ASSIGN";
    case TokenType::PLUS_ASSIGN:
      return "PLUS_ASSIGN";
    case TokenType::MINUS_ASSIGN:
      return "MINUS_ASSIGN";
    case TokenType::MULT_ASSIGN:
      return "MULT_ASSIGN";
    case TokenType::DIV_ASSIGN:
      return "DIV_ASSIGN";
    case TokenType::MOD_ASSIGN:
      return "MOD_ASSIGN";

    // Comparison Operators
    case TokenType::EQUAL:
      return "EQUAL";
    case TokenType::NOT_EQUAL:
      return "NOT_EQUAL";
    case TokenType::LESS:
      return "LESS";
    case TokenType::GREATER:
      return "GREATER";
    case TokenType::LESS_EQUAL:
      return "LESS_EQUAL";
    case TokenType::GREATER_EQUAL:
      return "GREATER_EQUAL";

    // Logical Operators
    case TokenType::LOGICAL_AND:
      return "LOGICAL_AND";
    case TokenType::LOGICAL_OR:
      return "LOGICAL_OR";
    case TokenType::LOGICAL_NOT:
      return "LOGICAL_NOT";

    // Special Operators
    case TokenType::NULL_COALESCE:
      return "NULL_COALESCE";
    case TokenType::SAFE_NAVIGATION:
      return "SAFE_NAVIGATION";
    case TokenType::PIPELINE:
      return "PIPELINE";
    case TokenType::SPREAD:
      return "SPREAD";
    case TokenType::RANGE_INCLUSIVE:
      return "RANGE_INCLUSIVE";
    case TokenType::RANGE_EXCLUSIVE:
      return "RANGE_EXCLUSIVE";

    // Delimiters
    case TokenType::LPAREN:
      return "LPAREN";
    case TokenType::RPAREN:
      return "RPAREN";
    case TokenType::LBRACE:
      return "LBRACE";
    case TokenType::RBRACE:
      return "RBRACE";
    case TokenType::LBRACKET:
      return "LBRACKET";
    case TokenType::RBRACKET:
      return "RBRACKET";
    case TokenType::SEMICOLON:
      return "SEMICOLON";
    case TokenType::COMMA:
      return "COMMA";
    case TokenType::DOT:
      return "DOT";
    case TokenType::COLON:
      return "COLON";
    case TokenType::DOUBLE_COLON:
      return "DOUBLE_COLON";
    case TokenType::ARROW:
      return "ARROW";
    case TokenType::FAT_ARROW:
      return "FAT_ARROW";
    case TokenType::QUESTION:
      return "QUESTION";
    case TokenType::PIPE:
      return "PIPE";
    case TokenType::AMPERSAND:
      return "AMPERSAND";
    case TokenType::HASH:
      return "HASH";
    case TokenType::AT:
      return "AT";

    // Keywords
    case TokenType::LET:
      return "LET";
    case TokenType::MUT:
      return "MUT";
    case TokenType::CONST:
      return "CONST";
    case TokenType::VAR:
      return "VAR";
    case TokenType::AUTO:
      return "AUTO";
    case TokenType::FUNCTION:
      return "FUNCTION";
    case TokenType::DEF:
      return "DEF";
    case TokenType::EXTERN:
      return "EXTERN";
    case TokenType::ASYNC:
      return "ASYNC";
    case TokenType::AWAIT:
      return "AWAIT";
    case TokenType::RETURN:
      return "RETURN";
    case TokenType::CLASS:
      return "CLASS";
    case TokenType::STRUCT:
      return "STRUCT";
    case TokenType::INTERFACE:
      return "INTERFACE";
    case TokenType::ENUM:
      return "ENUM";
    case TokenType::TRAIT:
      return "TRAIT";
    case TokenType::IMPL:
      return "IMPL";
    case TokenType::IF:
      return "IF";
    case TokenType::ELIF:
      return "ELIF";
    case TokenType::ELSE:
      return "ELSE";
    case TokenType::UNLESS:
      return "UNLESS";
    case TokenType::FOR:
      return "FOR";
    case TokenType::WHILE:
      return "WHILE";
    case TokenType::LOOP:
      return "LOOP";
    case TokenType::MATCH:
      return "MATCH";
    case TokenType::BREAK:
      return "BREAK";
    case TokenType::CONTINUE:
      return "CONTINUE";
    case TokenType::IMPORT:
      return "IMPORT";
    case TokenType::EXPORT:
      return "EXPORT";
    case TokenType::FROM:
      return "FROM";
    case TokenType::MODULE:
      return "MODULE";
    case TokenType::TRY:
      return "TRY";
    case TokenType::CATCH:
      return "CATCH";
    case TokenType::FINALLY:
      return "FINALLY";
    case TokenType::THROW:
      return "THROW";
    case TokenType::INT:
      return "INT";
    case TokenType::FLOAT_TYPE:
      return "FLOAT_TYPE";
    case TokenType::STRING_TYPE:
      return "STRING_TYPE";
    case TokenType::BOOL_TYPE:
      return "BOOL_TYPE";
    case TokenType::VOID_TYPE:
      return "VOID_TYPE";
    case TokenType::TRUE:
      return "TRUE";
    case TokenType::FALSE:
      return "FALSE";
    case TokenType::NULL_KW:
      return "NULL_KW";
    case TokenType::SELF:
      return "SELF";
    case TokenType::SUPER:
      return "SUPER";
    case TokenType::THIS:
      return "THIS";
    case TokenType::MOVE:
      return "MOVE";
    case TokenType::SHARED_PTR:
      return "SHARED_PTR";
    case TokenType::WEAK_PTR:
      return "WEAK_PTR";
    case TokenType::UNIQUE_PTR:
      return "UNIQUE_PTR";
    case TokenType::PUBLIC:
      return "PUBLIC";
    case TokenType::PRIVATE:
      return "PRIVATE";
    case TokenType::PROTECTED:
      return "PROTECTED";
    case TokenType::STATIC:
      return "STATIC";
    case TokenType::FINAL:
      return "FINAL";
    case TokenType::ABSTRACT:
      return "ABSTRACT";
    case TokenType::OVERRIDE:
      return "OVERRIDE";
    case TokenType::VIRTUAL:
      return "VIRTUAL";

    // Special Tokens
    case TokenType::NEWLINE:
      return "NEWLINE";
    case TokenType::INDENT:
      return "INDENT";
    case TokenType::DEDENT:
      return "DEDENT";
    case TokenType::EOF_TOKEN:
      return "EOF_TOKEN";
    case TokenType::INVALID:
      return "INVALID";
    case TokenType::INTERPOLATION_START:
      return "INTERPOLATION_START";
    case TokenType::INTERPOLATION_END:
      return "INTERPOLATION_END";
    case TokenType::STRING_PART:
      return "STRING_PART";
    case TokenType::REGEX:
      return "REGEX";

    default:
      return "UNKNOWN";
  }
}

std::ostream& operator<<(std::ostream& os, const Token& token) {
  os << token.to_string();
  return os;
}

std::ostream& operator<<(std::ostream& os, const Position& pos) {
  os << pos.line << ":" << pos.column;
  return os;
}

}  // namespace sivert
