#include "parser.hpp"
#include <algorithm>
#include <cassert>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include "ast/types.hpp"

namespace sivert {

// Import frequently used types to avoid fully qualified names
using CatchClause = ast::CatchClause;
using MatchArm = ast::MatchArm;
using Token = sivert::Token;
using TokenType = sivert::TokenType;
using Position = sivert::Position;

// PARSER ERROR IMPLEMENTATION

std::string ParseError::format_error() const {
  std::ostringstream oss;
  oss << "Parse Error at " << position.line << ":" << position.column << " - "
      << what();
  return oss.str();
}

// PARSER CONSTRUCTORS

Parser::Parser(std::vector<Token> tokens, ParserConfig config)
    : tokens(std::move(tokens)),
      current(0),
      config(config),
      at_line_start(true),
      panic_mode(false) {
  indent_stack.push(0);
}

Parser::Parser(const std::string& source, const std::string& filename,
               ParserConfig config)
    : current(0), config(config), at_line_start(true), panic_mode(false) {
  Lexer lexer(source, filename);
  tokens = lexer.tokenize();

  // Copy lexer errors to parser errors
  for (const auto& lexer_error : lexer.get_errors()) {
    errors.emplace_back(lexer_error.what(), lexer_error.position);
  }

  indent_stack.push(0);
}

//  MAIN PARSING INTERFACE

std::unique_ptr<ast::Program> Parser::parse() {
  try {
    return parse_program();
  } catch (const std::exception& e) {
    error("Internal parser error: " + std::string(e.what()));
    return nullptr;
  }
}

std::unique_ptr<ast::Expression> Parser::parse_expression() {
  try {
    return parse_expression_internal();
  } catch (const std::exception& e) {
    error("Internal parser error in expression: " + std::string(e.what()));
    return nullptr;
  }
}

std::unique_ptr<ast::Statement> Parser::parse_statement() {
  try {
    return parse_statement_internal();
  } catch (const std::exception& e) {
    error("Internal parser error in statement: " + std::string(e.what()));
    return nullptr;
  }
}

// UTILITY METHODS

void Parser::reset() {
  current = 0;
  errors.clear();
  state = ParseState{};
  at_line_start = true;
  panic_mode = false;

  while (!indent_stack.empty()) {
    indent_stack.pop();
  }
  indent_stack.push(0);
}

// TOKEN MANAGEMENT

const Token& Parser::peek() const {
  if (current >= tokens.size()) {
    static Token eof_token(TokenType::EOF_TOKEN, Position{}, "");
    return eof_token;
  }
  return tokens[current];
}

const Token& Parser::peek_next() const {
  if (current + 1 >= tokens.size()) {
    static Token eof_token(TokenType::EOF_TOKEN, Position{}, "");
    return eof_token;
  }
  return tokens[current + 1];
}

const Token& Parser::previous() const {
  if (current == 0) {
    static Token start_token(TokenType::INVALID, Position{}, "");
    return start_token;
  }
  return tokens[current - 1];
}

Token Parser::advance() {
  if (!is_at_end()) {
    current++;
  }
  return previous();
}

bool Parser::is_at_end() const {
  return current >= tokens.size() || peek().type == TokenType::EOF_TOKEN;
}

bool Parser::check(TokenType type) const {
  if (is_at_end())
    return false;
  return peek().type == type;
}

bool Parser::match(TokenType type) {
  if (check(type)) {
    advance();
    return true;
  }
  return false;
}

bool Parser::match(std::initializer_list<TokenType> types) {
  for (TokenType type : types) {
    if (check(type)) {
      advance();
      return true;
    }
  }
  return false;
}

Token Parser::consume(TokenType type, const std::string& message) {
  if (check(type)) {
    return advance();
  }

  error_at_token(peek(), message);
  return Token(TokenType::INVALID, get_current_position(), "");
}

// ERROR HANDLING

void Parser::error(const std::string& message) const {
  error_at_token(peek(), message);
}

void Parser::error_at_token(const Token& token,
                            const std::string& message) const {
  if (panic_mode)
    return;

  if (errors.size() >= config.max_errors) {
    return;
  }

  errors.emplace_back(message, token.position);

  if (errors.size() >= config.max_errors) {
    panic_mode = true;
  }
}

void Parser::synchronize() {
  panic_mode = false;
  advance();

  while (!is_at_end()) {
    if (previous().type == TokenType::SEMICOLON)
      return;
    if (previous().type == TokenType::NEWLINE)
      return;

    switch (peek().type) {
      case TokenType::CLASS:
      case TokenType::FUNCTION:
      case TokenType::DEF:
      case TokenType::VAR:
      case TokenType::LET:
      case TokenType::CONST:
      case TokenType::FOR:
      case TokenType::IF:
      case TokenType::WHILE:
      case TokenType::RETURN:
      case TokenType::IMPORT:
      case TokenType::EXPORT:
        return;
      default:
        break;
    }

    advance();
  }
}

bool Parser::should_continue_parsing() const {
  return errors.size() < config.max_errors && !is_at_end();
}

// RECURSION DEPTH MANAGEMENT

void Parser::enter_recursion() {
  state.recursion_depth++;
  if (state.recursion_depth > config.max_recursion_depth) {
    throw std::runtime_error("Maximum recursion depth exceeded");
  }
}

void Parser::exit_recursion() {
  if (state.recursion_depth > 0) {
    state.recursion_depth--;
  }
}

// PROGRAM PARSING

std::unique_ptr<ast::Program> Parser::parse_program() {
  enter_recursion();
  auto program = std::make_unique<ast::Program>(get_current_position());

  // Skip initial newlines
  skip_newlines();

  while (!is_at_end() && should_continue_parsing()) {
    size_t loop_start_current = current;
    if (match(TokenType::NEWLINE)) {
      continue;
    }

    try {
      if (auto decl = parse_top_level_declaration()) {
        program->declarations.push_back(std::move(decl));
      }
    } catch (const std::exception& e) {
      error("Error parsing declaration: " + std::string(e.what()));
      synchronize();
    }

    skip_newlines();
    if (current == loop_start_current && !is_at_end()) {
      error("Parser made no progress; skipping token to avoid infinite loop");
      advance();
    }
  }

  exit_recursion();
  return program;
}

// DECLARATION PARSING

ast::DeclarationPtr Parser::parse_declaration() {
  return parse_top_level_declaration();
}

ast::DeclarationPtr Parser::parse_top_level_declaration() {
  enter_recursion();

  // Parse decorators first
  auto decorators = parse_decorators();

  // Parse attributes
  auto attributes = parse_attributes();

  ast::DeclarationPtr result = nullptr;

  try {
    // Handle export declarations
    if (check(TokenType::EXPORT)) {
      result = parse_export_declaration();
    }
    // Handle import declarations
    else if (check(TokenType::IMPORT)) {
      result = parse_import_declaration();
    }
    // Handle module declarations
    else if (check(TokenType::MODULE)) {
      result = parse_module_declaration();
    }
    // Handle variable declarations
    else if (check(TokenType::LET)) {
      result = parse_let_declaration();
    } else if (check(TokenType::CONST)) {
      result = parse_const_declaration();
    } else if (check(TokenType::VAR)) {
      result = parse_var_declaration();
    } else if (check(TokenType::AUTO)) {
      result = parse_auto_declaration();
    }
    // Handle function declarations
    else if (check(TokenType::FUNCTION)) {
      result = parse_function_declaration();
    } else if (check(TokenType::DEF)) {
      result = parse_def_declaration();
    }
    // Handle class-like declarations
    else if (check(TokenType::CLASS)) {
      result = parse_class_declaration();
    } else if (check(TokenType::STRUCT)) {
      result = parse_struct_declaration();
    } else if (check(TokenType::INTERFACE)) {
      result = parse_interface_declaration();
    } else if (check(TokenType::ENUM)) {
      result = parse_enum_declaration();
    } else if (check(TokenType::TRAIT)) {
      result = parse_trait_declaration();
    } else if (check(TokenType::IMPL)) {
      result = parse_impl_declaration();
    }
    // If config allows top-level expressions, try parsing as expression
    // statement
    else if (config.allow_top_level_expressions &&
             is_expression_start(peek().type)) {
      auto expr = parse_expression_internal();
      if (expr) {
        result = std::make_unique<ast::VariableDeclNode>(
            ast::VariableKind::LET, "_expr_" + std::to_string(current),
            expr->position);
        static_cast<ast::VariableDeclNode*>(result.get())->initializer =
            std::move(expr);
      }
    } else {
      error("Expected declaration");
      synchronize();
    }

    // Attach decorators and attributes to the declaration (type-specific)
    if (result) {
      attach_decorators_and_attributes(result.get(), decorators, attributes);
    }

  } catch (const std::exception& e) {
    error("Error in declaration: " + std::string(e.what()));
    synchronize();
  }

  exit_recursion();
  return result;
}

// VARIABLE DECLARATIONS

ast::DeclarationPtr Parser::parse_variable_declaration() {
  if (check(TokenType::LET))
    return parse_let_declaration();
  if (check(TokenType::CONST))
    return parse_const_declaration();
  if (check(TokenType::VAR))
    return parse_var_declaration();
  if (check(TokenType::AUTO))
    return parse_auto_declaration();

  error("Expected variable declaration keyword");
  return nullptr;
}

ast::DeclarationPtr Parser::parse_let_declaration() {
  Token let_token = consume(TokenType::LET, "Expected 'let'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected variable name");

  auto decl = std::make_unique<ast::VariableDeclNode>(
      ast::VariableKind::LET, std::get<std::string>(name_token.value),
      let_token.position);

  // Optional type annotation
  if (match(TokenType::COLON)) {
    decl->declared_type = parse_type();
  }

  // Optional initializer
  if (match(TokenType::ASSIGN)) {
    decl->initializer = parse_expression_internal();
  }

  // Require initializer for let without type annotation
  if (!decl->declared_type && !decl->initializer) {
    error("'let' declaration requires either type annotation or initializer");
  }

  declare_variable(decl->name);

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);  // Optional semicolon
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after variable declaration");
  }

  return std::move(decl);
}

ast::DeclarationPtr Parser::parse_const_declaration() {
  Token const_token = consume(TokenType::CONST, "Expected 'const'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected constant name");

  auto decl = std::make_unique<ast::VariableDeclNode>(
      ast::VariableKind::CONST, std::get<std::string>(name_token.value),
      const_token.position);

  // Optional type annotation
  if (match(TokenType::COLON)) {
    decl->declared_type = parse_type();
  }

  // Require initializer for const
  consume(TokenType::ASSIGN, "Constant declarations require an initializer");
  decl->initializer = parse_expression_internal();

  declare_variable(decl->name);

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after constant declaration");
  }

  return std::move(decl);
}

ast::DeclarationPtr Parser::parse_var_declaration() {
  Token var_token = consume(TokenType::VAR, "Expected 'var'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected variable name");

  auto decl = std::make_unique<ast::VariableDeclNode>(
      ast::VariableKind::VAR, std::get<std::string>(name_token.value),
      var_token.position);

  // Optional type annotation
  if (match(TokenType::COLON)) {
    decl->declared_type = parse_type();
  }

  // Optional initializer
  if (match(TokenType::ASSIGN)) {
    decl->initializer = parse_expression_internal();
  }

  declare_variable(decl->name);

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after variable declaration");
  }

  return std::move(decl);
}

ast::DeclarationPtr Parser::parse_auto_declaration() {
  Token auto_token = consume(TokenType::AUTO, "Expected 'auto'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected variable name");

  auto decl = std::make_unique<ast::VariableDeclNode>(
      ast::VariableKind::AUTO, std::get<std::string>(name_token.value),
      auto_token.position);

  // Require initializer for auto
  consume(TokenType::ASSIGN, "Auto declarations require an initializer");
  decl->initializer = parse_expression_internal();

  declare_variable(decl->name);

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after auto declaration");
  }

  return decl;
}

// INDENTATION HANDLING

void Parser::skip_newlines() {
  while (match(TokenType::NEWLINE) || match(TokenType::INDENT) ||
         match(TokenType::DEDENT)) {}
}

bool Parser::at_statement_boundary() const {
  return check(TokenType::NEWLINE) || check(TokenType::SEMICOLON) ||
         check(TokenType::EOF_TOKEN) || check(TokenType::RBRACE);
}

// HELPER METHODS

bool Parser::is_declaration_start(TokenType type) const {
  switch (type) {
    case TokenType::LET:
    case TokenType::CONST:
    case TokenType::VAR:
    case TokenType::AUTO:
    case TokenType::FUNCTION:
    case TokenType::DEF:
    case TokenType::CLASS:
    case TokenType::STRUCT:
    case TokenType::INTERFACE:
    case TokenType::ENUM:
    case TokenType::TRAIT:
    case TokenType::IMPL:
    case TokenType::IMPORT:
    case TokenType::EXPORT:
    case TokenType::MODULE:
    case TokenType::PUBLIC:
    case TokenType::PRIVATE:
    case TokenType::PROTECTED:
    case TokenType::STATIC:
    case TokenType::ASYNC:
    case TokenType::VIRTUAL:
    case TokenType::OVERRIDE:
    case TokenType::FINAL:
    case TokenType::ABSTRACT:
      return true;
    default:
      return false;
  }
}

bool Parser::is_statement_start(TokenType type) const {
  switch (type) {
    case TokenType::IF:
    case TokenType::UNLESS:
    case TokenType::FOR:
    case TokenType::WHILE:
    case TokenType::LOOP:
    case TokenType::MATCH:
    case TokenType::TRY:
    case TokenType::RETURN:
    case TokenType::BREAK:
    case TokenType::CONTINUE:
    case TokenType::THROW:
    case TokenType::LBRACE:
      return true;
    default:
      return is_declaration_start(type) || is_expression_start(type);
  }
}

bool Parser::is_expression_start(TokenType type) const {
  switch (type) {
    case TokenType::INTEGER:
    case TokenType::FLOAT:
    case TokenType::STRING:
    case TokenType::CHARACTER:
    case TokenType::BOOLEAN:
    case TokenType::TRUE:
    case TokenType::FALSE:
    case TokenType::NULL_KW:
    case TokenType::IDENTIFIER:
    case TokenType::LPAREN:
    case TokenType::LBRACKET:
    case TokenType::LBRACE:
    case TokenType::PLUS:
    case TokenType::MINUS:
    case TokenType::LOGICAL_NOT:
    case TokenType::AWAIT:
    case TokenType::MOVE:
    case TokenType::AMPERSAND:
    case TokenType::MULTIPLY:
    case TokenType::PIPE:
    case TokenType::REGEX:
      return true;
    default:
      return false;
  }
}

bool Parser::is_type_keyword(TokenType type) const {
  switch (type) {
    case TokenType::INT:
    case TokenType::FLOAT_TYPE:
    case TokenType::STRING_TYPE:
    case TokenType::BOOL_TYPE:
    case TokenType::VOID_TYPE:
      return true;
    default:
      return false;
  }
}

void Parser::declare_variable(const std::string& name) {
  state.declared_variables[name] = true;
}

bool Parser::is_variable_declared(const std::string& name) const {
  return state.declared_variables.find(name) != state.declared_variables.end();
}

std::string Parser::token_to_string(const Token& token) const {
  return token.lexeme.empty() ? token_type_to_string(token.type) : token.lexeme;
}

Position Parser::get_current_position() const {
  return peek().position;
}

// UTILITY FUNCTIONS

std::unique_ptr<ast::Program> parse_file(const std::string& filename,
                                         ParserConfig config) {
  std::ifstream file(filename);
  if (!file.is_open()) {
    throw std::runtime_error("Cannot open file: " + filename);
  }

  std::string source((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());

  Parser parser(source, filename, config);
  return parser.parse();
}

std::unique_ptr<ast::Program> parse_string(const std::string& source,
                                           const std::string& filename,
                                           ParserConfig config) {
  Parser parser(source, filename, config);
  return parser.parse();
}

std::unique_ptr<ast::Expression> parse_expression_string(
    const std::string& source, ParserConfig config) {
  Parser parser(source, "<expression>", config);
  return parser.parse_expression();
}

std::string format_parse_errors(const std::vector<ParseError>& errors,
                                const std::string& source) {
  if (errors.empty())
    return "";

  std::ostringstream oss;
  std::vector<std::string> lines;

  // Split source into lines for context
  std::istringstream source_stream(source);
  std::string line;
  while (std::getline(source_stream, line)) {
    lines.push_back(line);
  }

  for (const auto& error : errors) {
    oss << error.format_error() << "\n";

    // Show source context if available
    if (error.position.line > 0 && error.position.line <= lines.size()) {
      const auto& error_line = lines[error.position.line - 1];
      oss << "  " << error.position.line << " | " << error_line << "\n";

      // Show caret pointing to error column
      if (error.position.column > 0) {
        oss << "  "
            << std::string(std::to_string(error.position.line).length(), ' ')
            << " | " << std::string(error.position.column - 1, ' ') << "^\n";
      }
    }
    oss << "\n";
  }

  return oss.str();
}

// EXPRESSION PARSING

ast::ExpressionPtr Parser::parse_expression_internal() {
  enter_recursion();
  auto result = parse_assignment();
  exit_recursion();
  return result;
}

ast::ExpressionPtr Parser::parse_assignment() {
  auto expr = parse_ternary();

  if (is_assignment_operator(peek().type)) {
    Token op_token = advance();
    auto right = parse_assignment();

    auto assignment = std::make_unique<ast::AssignmentNode>(
        token_to_assignment_operator(op_token.type), std::move(expr),
        std::move(right), op_token.position);
    return std::move(assignment);
  }

  return expr;
}

ast::ExpressionPtr Parser::parse_ternary() {
  auto expr = parse_binary_expression(Precedence::NULL_COALESCE);

  if (match(TokenType::QUESTION)) {
    auto true_expr = parse_expression_internal();
    consume(TokenType::COLON, "Expected ':' after ternary true expression");
    auto false_expr = parse_ternary();

    return std::make_unique<ast::TernaryNode>(
        std::move(expr), std::move(true_expr), std::move(false_expr),
        expr->position);
  }

  return expr;
}

ast::ExpressionPtr Parser::parse_binary_expression(Precedence min_precedence) {
  auto left = parse_unary();

  while (!is_at_end()) {
    TokenType op_type = peek().type;
    Precedence precedence = get_precedence(op_type);

    if (precedence < min_precedence) {
      break;
    }

    Token op_token = advance();
    auto right = parse_binary_expression(
        static_cast<Precedence>(static_cast<int>(precedence) + 1));

    left = std::make_unique<ast::BinaryOpNode>(
        token_to_binary_operator(op_type), std::move(left), std::move(right),
        op_token.position);
  }

  return left;
}

ast::ExpressionPtr Parser::parse_unary() {
  if (check(TokenType::AMPERSAND)) {
    Token amp_token = advance();
    bool is_mut = false;
    if (check(TokenType::IDENTIFIER) &&
        std::get<std::string>(peek().value) == "mut") {
      advance();
      is_mut = true;
    }

    auto operand = parse_unary();
    return std::make_unique<ast::UnaryOpNode>(
        is_mut ? ast::UnaryOperator::REF_MUT : ast::UnaryOperator::REF,
        std::move(operand),
        false,  // prefix
        amp_token.position);
  }

  if (is_unary_operator(peek().type)) {
    Token op_token = advance();
    auto operand = parse_unary();

    return std::make_unique<ast::UnaryOpNode>(
        token_to_unary_operator(op_token.type), std::move(operand),
        false,  // prefix
        op_token.position);
  }

  return parse_postfix();
}

ast::ExpressionPtr Parser::parse_postfix() {
  auto expr = parse_call();

  while (is_postfix_operator(peek().type)) {
    Token op_token = advance();
    expr = std::make_unique<ast::UnaryOpNode>(
        token_to_unary_operator(op_token.type), std::move(expr),
        true,  // postfix
        op_token.position);
  }

  return expr;
}

ast::ExpressionPtr Parser::parse_call() {
  auto expr = parse_primary();

  while (true) {
    if (match(TokenType::LPAREN)) {
      expr = finish_call(std::move(expr));
    } else if (match(TokenType::LBRACE)) {
      auto* ident = dynamic_cast<ast::IdentifierNode*>(expr.get());
      if (!ident) {
        current--;  // put back '{'
        break;
      }

      auto object_init = parse_object_literal();
      auto call = std::make_unique<ast::CallNode>(std::move(expr),
                                                  get_current_position());
      call->arguments.push_back(std::move(object_init));
      expr = std::move(call);
    } else if (match(TokenType::DOT)) {
      expr = parse_member_access(std::move(expr));
    } else if (match(TokenType::SAFE_NAVIGATION)) {
      expr = parse_member_access(std::move(expr));
      static_cast<ast::MemberAccessNode*>(expr.get())->is_safe_navigation =
          true;
    } else if (match(TokenType::LBRACKET)) {
      expr = parse_index_access(std::move(expr));
    } else {
      break;
    }
  }

  return expr;
}

// ARRAY LITERAL PARSING

ast::ExpressionPtr Parser::parse_array_literal() {
  Token start_token = previous();  // '[' already consumed
  auto array = std::make_unique<ast::ArrayLiteralNode>(start_token.position);

  if (!check(TokenType::RBRACKET)) {
    do {
      if (match(TokenType::SPREAD)) {
        array->has_spread = true;
        // Create SpreadElement node for array spread syntax: [...arr]
        auto spread_expr = parse_expression_internal();
        auto spread_element = std::make_unique<ast::SpreadElementNode>(
            std::move(spread_expr),
            false,  // is_object_spread = false for arrays
            previous().position);
        array->elements.push_back(std::move(spread_element));
      } else {
        array->elements.push_back(parse_expression_internal());
      }
    } while (match(TokenType::COMMA));
  }

  consume(TokenType::RBRACKET, "Expected ']' after array elements");
  return std::move(array);
}

ast::ExpressionPtr Parser::parse_object_literal() {
  Token start_token = previous();  // '{' already consumed
  auto object = std::make_unique<ast::ObjectLiteralNode>(start_token.position);

  if (!check(TokenType::RBRACE)) {
    do {
      // Check for object spread syntax: {...obj}
      if (match(TokenType::SPREAD)) {
        object->has_spread = true;
        // Create SpreadElement node for object spread
        auto spread_expr = parse_expression_internal();
        auto spread_element = std::make_unique<ast::SpreadElementNode>(
            std::move(spread_expr),
            true,  // is_object_spread = true for objects
            previous().position);

        // Add spread element as a special property
        ast::ObjectProperty spread_prop(
            "...spread",
            std::unique_ptr<ast::Expression>(spread_element.release()), false);
        spread_prop.is_spread = true;  // Mark as spread property
        object->properties.push_back(std::move(spread_prop));

        continue;  // Skip normal property parsing
      }

      std::string key;
      bool is_computed = false;

      if (match(TokenType::LBRACKET)) {
        // Computed property key
        is_computed = true;
        auto key_expr = parse_expression_internal();
        consume(TokenType::RBRACKET,
                "Expected ']' after computed property key");

        // For simplicity, convert expression to string representation
        key = key_expr->to_string();
      } else if (match(TokenType::IDENTIFIER)) {
        key = std::get<std::string>(previous().value);
      } else if (match(TokenType::STRING)) {
        key = std::get<std::string>(previous().value);
      } else {
        error("Expected property key");
        key = "__error__";
      }

      consume(TokenType::COLON, "Expected ':' after property key");
      auto value = parse_expression_internal();

      object->properties.emplace_back(key, std::move(value), is_computed);

    } while (match(TokenType::COMMA));
  }

  consume(TokenType::RBRACE, "Expected '}' after object properties");
  return std::move(object);
}

ast::ExpressionPtr Parser::parse_lambda() {
  Position start_pos = get_current_position();
  auto lambda = std::make_unique<ast::LambdaNode>(start_pos);

  // Parse parameter list
  if (match(TokenType::PIPE)) {
    // |param1, param2| syntax
    if (!check(TokenType::PIPE)) {
      do {
        Token param_token =
            consume(TokenType::IDENTIFIER, "Expected parameter name");
        auto param = std::make_unique<ast::ParameterNode>(
            std::get<std::string>(param_token.value), param_token.position);
        lambda->parameters.push_back(std::move(param));
      } while (match(TokenType::COMMA));
    }
    consume(TokenType::PIPE, "Expected '|' after lambda parameters");
  } else if (match(TokenType::LPAREN)) {
    // (param1, param2) => syntax
    if (!check(TokenType::RPAREN)) {
      lambda->parameters = parse_parameter_list();
    }
    consume(TokenType::RPAREN, "Expected ')' after lambda parameters");
    consume(TokenType::FAT_ARROW, "Expected '=>' after lambda parameters");
  }

  // Parse body
  if (check(TokenType::LBRACE)) {
    lambda->body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  } else {
    // Expression body
    auto expr = parse_expression_internal();
    auto block = std::make_unique<ast::BlockStmtNode>(expr->position);
    block->statements.push_back(
        std::make_unique<ast::ReturnStmtNode>(std::move(expr), expr->position));
    lambda->body = std::move(block);
  }

  return std::move(lambda);
}

ast::ExpressionPtr Parser::finish_call(ast::ExpressionPtr callee) {
  auto call = std::make_unique<ast::CallNode>(std::move(callee),
                                              get_current_position());

  if (!check(TokenType::RPAREN)) {
    do {
      call->arguments.push_back(parse_expression_internal());
    } while (match(TokenType::COMMA));
  }

  consume(TokenType::RPAREN, "Expected ')' after function arguments");
  return std::move(call);
}

ast::ExpressionPtr Parser::parse_member_access(ast::ExpressionPtr object) {
  Token member_token = consume(TokenType::IDENTIFIER, "Expected property name");
  return std::make_unique<ast::MemberAccessNode>(
      std::move(object), std::get<std::string>(member_token.value), false,
      member_token.position);
}

ast::ExpressionPtr Parser::parse_index_access(ast::ExpressionPtr object) {
  auto index = parse_expression_internal();
  consume(TokenType::RBRACKET, "Expected ']' after index");

  return std::make_unique<ast::IndexAccessNode>(
      std::move(object), std::move(index), get_current_position());
}

ast::ExpressionPtr Parser::parse_primary() {
  // Handle literals
  if (match(TokenType::TRUE)) {
    return std::make_unique<ast::BooleanLiteralNode>(true, previous().position);
  }

  if (match(TokenType::FALSE)) {
    return std::make_unique<ast::BooleanLiteralNode>(false,
                                                     previous().position);
  }

  if (match(TokenType::NULL_KW)) {
    return std::make_unique<ast::NullLiteralNode>(previous().position);
  }

  if (match(TokenType::INTEGER)) {
    return std::make_unique<ast::IntegerLiteralNode>(
        std::get<int64_t>(previous().value), previous().position);
  }

  if (match(TokenType::FLOAT)) {
    return std::make_unique<ast::FloatLiteralNode>(
        std::get<double>(previous().value), previous().position);
  }

  if (match(TokenType::STRING)) {
    return std::make_unique<ast::StringLiteralNode>(
        std::get<std::string>(previous().value), previous().position);
  }

  if (match(TokenType::CHARACTER)) {
    return std::make_unique<ast::StringLiteralNode>(
        std::string(1, std::get<char>(previous().value)), previous().position);
  }

  if (match(TokenType::REGEX)) {
    auto regex_literal = std::get<RegexLiteral>(previous().value);
    return std::make_unique<ast::RegexLiteralNode>(
        regex_literal.pattern, regex_literal.flags, previous().position);
  }

  if (match(TokenType::IDENTIFIER)) {
    return std::make_unique<ast::IdentifierNode>(
        std::get<std::string>(previous().value), previous().position);
  }

  // Handle parenthesized expressions
  if (match(TokenType::LPAREN)) {
    auto expr = parse_expression_internal();
    consume(TokenType::RPAREN, "Expected ')' after expression");
    return expr;
  }

  // Handle array literals
  if (match(TokenType::LBRACKET)) {
    return parse_array_literal();
  }

  // Handle object literals
  if (match(TokenType::LBRACE)) {
    return parse_object_literal();
  }

  // Handle lambda expressions
  if (match(TokenType::PIPE) ||
      (check(TokenType::LBRACKET) && peek_next().type == TokenType::RBRACKET)) {
    current--;  // back up
    return parse_lambda();
  }

  error("Expected expression");
  return std::make_unique<ast::NullLiteralNode>(get_current_position());
}

// STATEMENT PARSING

ast::StatementPtr Parser::parse_statement_internal() {
  enter_recursion();

  ast::StatementPtr result = nullptr;

  if (check(TokenType::IF)) {
    result = parse_if_statement();
  } else if (check(TokenType::UNLESS)) {
    result = parse_unless_statement();
  } else if (check(TokenType::FOR)) {
    result = parse_for_statement();
  } else if (check(TokenType::WHILE)) {
    result = parse_while_statement();
  } else if (check(TokenType::LOOP)) {
    result = parse_loop_statement();
  } else if (check(TokenType::MATCH)) {
    result = parse_match_statement();
  } else if (check(TokenType::TRY)) {
    result = parse_try_statement();
  } else if (check(TokenType::RETURN)) {
    result = parse_return_statement();
  } else if (check(TokenType::BREAK)) {
    result = parse_break_statement();
  } else if (check(TokenType::CONTINUE)) {
    result = parse_continue_statement();
  } else if (check(TokenType::THROW)) {
    result = parse_throw_statement();
  } else if (check(TokenType::LBRACE)) {
    result = parse_block_statement();
  } else if (is_declaration_start(peek().type)) {
    // Convert declaration to statement using DeclarationStmtNode wrapper
    auto decl = parse_declaration();
    if (decl) {
      Position pos = decl->position;  // Save position before move
      result = std::make_unique<ast::DeclarationStmtNode>(std::move(decl), pos);
    }
  } else {
    result = parse_expression_statement();
  }

  exit_recursion();
  return result;
}

ast::StatementPtr Parser::parse_block_statement() {
  Token start_token = consume(TokenType::LBRACE, "Expected '{'");
  auto block = std::make_unique<ast::BlockStmtNode>(start_token.position);

  skip_newlines();

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    size_t loop_start_current = current;
    if (auto stmt = parse_statement_internal()) {
      block->statements.push_back(std::move(stmt));
    }
    skip_newlines();
    if (current == loop_start_current && !is_at_end()) {
      error(
          "Parser made no progress in block; skipping token to avoid infinite "
          "loop");
      advance();
      skip_newlines();
    }
  }

  consume(TokenType::RBRACE, "Expected '}'");
  return std::move(block);
}

ast::StatementPtr Parser::parse_expression_statement() {
  auto expr = parse_expression_internal();

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after expression");
  }

  return std::make_unique<ast::ExpressionStmtNode>(std::move(expr),
                                                   expr->position);
}

ast::StatementPtr Parser::parse_if_statement() {
  Token if_token = consume(TokenType::IF, "Expected 'if'");
  auto condition = parse_expression_internal();
  auto then_body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto if_stmt = std::make_unique<ast::IfStmtNode>(
      std::move(condition), std::move(then_body), if_token.position);

  // Handle else if clauses
  while (match(TokenType::ELIF)) {
    auto elif_condition = parse_expression_internal();
    auto elif_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
    if_stmt->else_ifs.emplace_back(std::move(elif_condition),
                                   std::move(elif_body));
  }

  // Handle else clause
  if (match(TokenType::ELSE)) {
    if_stmt->else_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  }

  return std::move(if_stmt);
}

ast::StatementPtr Parser::parse_unless_statement() {
  Token unless_token = consume(TokenType::UNLESS, "Expected 'unless'");
  auto condition = parse_expression_internal();
  auto then_body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto unless_stmt = std::make_unique<ast::IfStmtNode>(
      std::move(condition), std::move(then_body), unless_token.position);
  unless_stmt->is_unless = true;

  // Handle else clause
  if (match(TokenType::ELSE)) {
    unless_stmt->else_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  }

  return std::move(unless_stmt);
}

ast::StatementPtr Parser::parse_for_statement() {
  Token for_token = consume(TokenType::FOR, "Expected 'for'");

  // Check for traditional for loop: for (init; condition; update)
  if (match(TokenType::LPAREN)) {
    auto for_stmt = std::make_unique<ast::ForStmtNode>(
        ast::ForLoopType::TRADITIONAL, for_token.position);

    // Parse init
    if (!check(TokenType::SEMICOLON)) {
      for_stmt->init = parse_statement_internal();
    } else {
      advance();  // consume semicolon
    }

    // Parse condition
    if (!check(TokenType::SEMICOLON)) {
      for_stmt->condition = parse_expression_internal();
    }
    consume(TokenType::SEMICOLON, "Expected ';' after for condition");

    // Parse update
    if (!check(TokenType::RPAREN)) {
      for_stmt->update = parse_expression_internal();
    }
    consume(TokenType::RPAREN, "Expected ')' after for clauses");

    for_stmt->body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

    return for_stmt;
  }

  // Parse for-in loop: for var in iterable
  Token var_token = consume(TokenType::IDENTIFIER, "Expected variable name");

  ast::ForLoopType loop_type;
  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "in") {
    advance();  // consume 'in'
    loop_type = ast::ForLoopType::FOR_IN;
  } else {
    error("Expected 'in' after for variable");
    loop_type = ast::ForLoopType::FOR_IN;
  }

  auto iterable = parse_expression_internal();
  auto body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto for_stmt =
      std::make_unique<ast::ForStmtNode>(loop_type, for_token.position);
  for_stmt->loop_variables.push_back(std::get<std::string>(var_token.value));
  for_stmt->iterable = std::move(iterable);
  for_stmt->body = std::move(body);

  return for_stmt;
}

ast::StatementPtr Parser::parse_while_statement() {
  Token while_token = consume(TokenType::WHILE, "Expected 'while'");
  auto condition = parse_expression_internal();
  auto body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  return std::make_unique<ast::WhileStmtNode>(
      std::move(condition), std::move(body), while_token.position);
}

ast::StatementPtr Parser::parse_loop_statement() {
  Token loop_token = consume(TokenType::LOOP, "Expected 'loop'");

  std::optional<std::string> label;
  if (match(TokenType::IDENTIFIER) && match(TokenType::COLON)) {
    label = std::get<std::string>(tokens[current - 2].value);
  }

  auto body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto loop_stmt =
      std::make_unique<ast::LoopStmtNode>(std::move(body), loop_token.position);
  loop_stmt->label = label;

  return std::move(loop_stmt);
}

ast::StatementPtr Parser::parse_return_statement() {
  Token return_token = consume(TokenType::RETURN, "Expected 'return'");

  ast::ExpressionPtr value = nullptr;
  if (!at_statement_boundary()) {
    value = parse_expression_internal();
  }

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after return statement");
  }

  return std::make_unique<ast::ReturnStmtNode>(std::move(value),
                                               return_token.position);
}

ast::StatementPtr Parser::parse_break_statement() {
  Token break_token = consume(TokenType::BREAK, "Expected 'break'");

  std::optional<std::string> label;
  if (match(TokenType::IDENTIFIER)) {
    label = std::get<std::string>(previous().value);
  }

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after break statement");
  }

  return std::make_unique<ast::BreakStmtNode>(label, break_token.position);
}

ast::StatementPtr Parser::parse_continue_statement() {
  Token continue_token = consume(TokenType::CONTINUE, "Expected 'continue'");

  std::optional<std::string> label;
  if (match(TokenType::IDENTIFIER)) {
    label = std::get<std::string>(previous().value);
  }

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after continue statement");
  }

  return std::make_unique<ast::ContinueStmtNode>(label,
                                                 continue_token.position);
}

ast::StatementPtr Parser::parse_throw_statement() {
  Token throw_token = consume(TokenType::THROW, "Expected 'throw'");
  auto expression = parse_expression_internal();

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after throw statement");
  }

  return std::make_unique<ast::ThrowStmtNode>(std::move(expression),
                                              throw_token.position);
}

// PRECEDENCE AND OPERATOR UTILITIES

Precedence Parser::get_precedence(TokenType type) const {
  switch (type) {
    // Assignment operators
    case TokenType::ASSIGN:
    case TokenType::PLUS_ASSIGN:
    case TokenType::MINUS_ASSIGN:
    case TokenType::MULT_ASSIGN:
    case TokenType::DIV_ASSIGN:
    case TokenType::MOD_ASSIGN:
      return Precedence::ASSIGNMENT;

    // Null coalescing
    case TokenType::NULL_COALESCE:
      return Precedence::NULL_COALESCE;

    // Logical OR
    case TokenType::LOGICAL_OR:
      return Precedence::LOGICAL_OR;

    // Logical AND
    case TokenType::LOGICAL_AND:
      return Precedence::LOGICAL_AND;

    // Pipeline
    case TokenType::PIPELINE:
      return Precedence::PIPE;

    // Equality
    case TokenType::EQUAL:
    case TokenType::NOT_EQUAL:
      return Precedence::EQUALITY;

    // Comparison
    case TokenType::LESS:
    case TokenType::GREATER:
    case TokenType::LESS_EQUAL:
    case TokenType::GREATER_EQUAL:
      return Precedence::COMPARISON;

    // Range
    case TokenType::RANGE_INCLUSIVE:
    case TokenType::RANGE_EXCLUSIVE:
      return Precedence::RANGE;

    // Term (addition, subtraction)
    case TokenType::PLUS:
    case TokenType::MINUS:
      return Precedence::TERM;

    // Factor (multiplication, division, modulo)
    case TokenType::MULTIPLY:
    case TokenType::DIVIDE:
    case TokenType::MODULO:
      return Precedence::FACTOR;

    // Power
    case TokenType::POWER:
      return Precedence::POWER;

    default:
      return Precedence::NONE;
  }
}

ast::BinaryOperator Parser::token_to_binary_operator(TokenType type) const {
  switch (type) {
    case TokenType::PLUS:
      return ast::BinaryOperator::ADD;
    case TokenType::MINUS:
      return ast::BinaryOperator::SUBTRACT;
    case TokenType::MULTIPLY:
      return ast::BinaryOperator::MULTIPLY;
    case TokenType::DIVIDE:
      return ast::BinaryOperator::DIVIDE;
    case TokenType::POWER:
      return ast::BinaryOperator::POWER;
    case TokenType::MODULO:
      return ast::BinaryOperator::MODULO;
    case TokenType::EQUAL:
      return ast::BinaryOperator::EQUAL;
    case TokenType::NOT_EQUAL:
      return ast::BinaryOperator::NOT_EQUAL;
    case TokenType::LESS:
      return ast::BinaryOperator::LESS;
    case TokenType::GREATER:
      return ast::BinaryOperator::GREATER;
    case TokenType::LESS_EQUAL:
      return ast::BinaryOperator::LESS_EQUAL;
    case TokenType::GREATER_EQUAL:
      return ast::BinaryOperator::GREATER_EQUAL;
    case TokenType::LOGICAL_AND:
      return ast::BinaryOperator::LOGICAL_AND;
    case TokenType::LOGICAL_OR:
      return ast::BinaryOperator::LOGICAL_OR;
    case TokenType::NULL_COALESCE:
      return ast::BinaryOperator::NULL_COALESCE;
    case TokenType::PIPELINE:
      return ast::BinaryOperator::PIPELINE;
    case TokenType::RANGE_INCLUSIVE:
      return ast::BinaryOperator::RANGE_INCLUSIVE;
    case TokenType::RANGE_EXCLUSIVE:
      return ast::BinaryOperator::RANGE_EXCLUSIVE;
    default:
      error("Unknown binary operator");
      return ast::BinaryOperator::ADD;  // fallback
  }
}

ast::UnaryOperator Parser::token_to_unary_operator(TokenType type) const {
  switch (type) {
    case TokenType::PLUS:
      return ast::UnaryOperator::PLUS;
    case TokenType::MINUS:
      return ast::UnaryOperator::MINUS;
    case TokenType::LOGICAL_NOT:
      return ast::UnaryOperator::LOGICAL_NOT;
    case TokenType::AMPERSAND:
      return ast::UnaryOperator::REF;
    case TokenType::MULTIPLY:
      return ast::UnaryOperator::DEREFERENCE;
    case TokenType::AWAIT:
      return ast::UnaryOperator::AWAIT;
    case TokenType::MOVE:
      return ast::UnaryOperator::MOVE;
    default:
      error("Unknown unary operator");
      return ast::UnaryOperator::PLUS;  // fallback
  }
}

ast::AssignmentOperator Parser::token_to_assignment_operator(
    TokenType type) const {
  switch (type) {
    case TokenType::ASSIGN:
      return ast::AssignmentOperator::ASSIGN;
    case TokenType::PLUS_ASSIGN:
      return ast::AssignmentOperator::PLUS_ASSIGN;
    case TokenType::MINUS_ASSIGN:
      return ast::AssignmentOperator::MINUS_ASSIGN;
    case TokenType::MULT_ASSIGN:
      return ast::AssignmentOperator::MULTIPLY_ASSIGN;
    case TokenType::DIV_ASSIGN:
      return ast::AssignmentOperator::DIVIDE_ASSIGN;
    case TokenType::MOD_ASSIGN:
      return ast::AssignmentOperator::MODULO_ASSIGN;
    default:
      error("Unknown assignment operator");
      return ast::AssignmentOperator::ASSIGN;  // fallback
  }
}

bool Parser::is_assignment_operator(TokenType type) const {
  switch (type) {
    case TokenType::ASSIGN:
    case TokenType::PLUS_ASSIGN:
    case TokenType::MINUS_ASSIGN:
    case TokenType::MULT_ASSIGN:
    case TokenType::DIV_ASSIGN:
    case TokenType::MOD_ASSIGN:
      return true;
    default:
      return false;
  }
}

bool Parser::is_binary_operator(TokenType type) const {
  switch (type) {
    case TokenType::PLUS:
    case TokenType::MINUS:
    case TokenType::MULTIPLY:
    case TokenType::DIVIDE:
    case TokenType::POWER:
    case TokenType::MODULO:
    case TokenType::EQUAL:
    case TokenType::NOT_EQUAL:
    case TokenType::LESS:
    case TokenType::GREATER:
    case TokenType::LESS_EQUAL:
    case TokenType::GREATER_EQUAL:
    case TokenType::LOGICAL_AND:
    case TokenType::LOGICAL_OR:
    case TokenType::NULL_COALESCE:
    case TokenType::PIPELINE:
    case TokenType::RANGE_INCLUSIVE:
    case TokenType::RANGE_EXCLUSIVE:
      return true;
    default:
      return false;
  }
}

bool Parser::is_unary_operator(TokenType type) const {
  switch (type) {
    case TokenType::PLUS:
    case TokenType::MINUS:
    case TokenType::LOGICAL_NOT:
    case TokenType::AMPERSAND:
    case TokenType::MULTIPLY:
    case TokenType::AWAIT:
    case TokenType::MOVE:
      return true;
    default:
      return false;
  }
}

bool Parser::is_postfix_operator(TokenType type) const {
  // Add postfix operators when needed (e.g., ++, --)
  return false;
}

std::vector<std::unique_ptr<ast::DecoratorNode>> Parser::parse_decorators() {
  std::vector<std::unique_ptr<ast::DecoratorNode>> decorators;

  while (match(TokenType::AT)) {
    Token name_token =
        consume(TokenType::IDENTIFIER, "Expected decorator name");
    auto decorator = std::make_unique<ast::DecoratorNode>(
        std::get<std::string>(name_token.value), name_token.position);

    // Parse optional arguments
    if (match(TokenType::LPAREN)) {
      if (!check(TokenType::RPAREN)) {
        decorator->arguments = parse_argument_list_nodes();
      }
      consume(TokenType::RPAREN, "Expected ')' after decorator arguments");
    }

    decorators.push_back(std::move(decorator));
  }

  return decorators;
}

std::vector<std::unique_ptr<ast::AttributeNode>> Parser::parse_attributes() {
  std::vector<std::unique_ptr<ast::AttributeNode>> attributes;

  while (match(TokenType::HASH) && match(TokenType::LBRACKET)) {
    Token name_token =
        consume(TokenType::IDENTIFIER, "Expected attribute name");
    auto attribute = std::make_unique<ast::AttributeNode>(
        std::get<std::string>(name_token.value), name_token.position);

    // Parse optional arguments
    if (match(TokenType::LPAREN)) {
      attribute->arguments = parse_argument_list_nodes();
      consume(TokenType::RPAREN, "Expected ')' after attribute arguments");
    }

    consume(TokenType::RBRACKET, "Expected ']' after attribute");
    attributes.push_back(std::move(attribute));
  }

  return attributes;
}

std::vector<std::unique_ptr<ast::ParameterNode>>
Parser::parse_parameter_list() {
  std::vector<std::unique_ptr<ast::ParameterNode>> parameters;

  if (!check(TokenType::RPAREN)) {
    do {
      Token param_token =
          consume(TokenType::IDENTIFIER, "Expected parameter name");
      auto param = std::make_unique<ast::ParameterNode>(
          std::get<std::string>(param_token.value), param_token.position);

      // Optional type annotation
      if (match(TokenType::COLON)) {
        param->parameter_type = parse_type();
      }

      // Optional default value
      if (match(TokenType::ASSIGN)) {
        param->default_value = parse_expression_internal();
      }

      parameters.push_back(std::move(param));
    } while (match(TokenType::COMMA));
  }

  return parameters;
}

std::vector<std::unique_ptr<ast::TypeParameterNode>>
Parser::parse_type_parameter_list() {
  std::vector<std::unique_ptr<ast::TypeParameterNode>> params;

  do {
    Token type_param_token =
        consume(TokenType::IDENTIFIER, "Expected type parameter name");
    auto type_param = std::make_unique<ast::TypeParameterNode>(
        std::get<std::string>(type_param_token.value),
        type_param_token.position);

    // Optional bounds: T: Trait1 + Trait2
    if (match(TokenType::COLON)) {
      do {
        type_param->bounds.push_back(parse_type());
      } while (match(TokenType::PLUS));
    }

    params.push_back(std::move(type_param));
  } while (match(TokenType::COMMA));

  return params;
}

std::unique_ptr<ast::ArgumentNode> Parser::parse_argument() {
  // Parse a single argument: optionally spread, optionally named.
  bool is_spread = false;
  if (match(TokenType::SPREAD)) {
    is_spread = true;
  }

  std::optional<std::string> name;

  // Named argument: name = expr
  if (check(TokenType::IDENTIFIER) && peek_next().type == TokenType::ASSIGN) {
    Token name_token = advance();
    name = std::get<std::string>(name_token.value);
    advance();  // consume '='
  }

  auto expr = parse_expression_internal();
  Position pos = expr ? expr->position : get_current_position();

  auto arg = std::make_unique<ast::ArgumentNode>(std::move(expr), pos);
  arg->name = name;
  arg->is_spread = is_spread;
  return arg;
}

std::vector<std::unique_ptr<ast::ArgumentNode>>
Parser::parse_argument_list_nodes() {
  std::vector<std::unique_ptr<ast::ArgumentNode>> args;

  if (!check(TokenType::RPAREN)) {
    do {
      args.push_back(parse_argument());
    } while (match(TokenType::COMMA) && !check(TokenType::RPAREN));
  }

  return args;
}

// ============================================================================
// Declaration Parsing Implementation
// ============================================================================

ast::DeclarationPtr Parser::parse_struct_declaration() {
  Token struct_token = consume(TokenType::STRUCT, "Expected 'struct'");

  // Parse struct name
  Token name_token = consume(TokenType::IDENTIFIER, "Expected struct name");
  std::string name = std::get<std::string>(name_token.value);

  auto struct_decl =
      std::make_unique<ast::StructDeclNode>(name, struct_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    struct_decl->type_parameters = parse_type_parameter_list();
    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse struct body
  consume(TokenType::LBRACE, "Expected '{' before struct body");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE)) {
      break;
    }

    // Parse field declaration
    Token field_name_token =
        consume(TokenType::IDENTIFIER, "Expected field name");
    std::string field_name = std::get<std::string>(field_name_token.value);

    consume(TokenType::COLON, "Expected ':' after field name");
    auto field_type = parse_type();

    // Optional default value
    ast::ExpressionPtr default_value = nullptr;
    if (match(TokenType::ASSIGN)) {
      default_value = parse_expression_internal();
    }

    // Create field (using VariableDeclNode as FieldNode doesn't exist)
    auto field = std::make_unique<ast::VariableDeclNode>(
        ast::VariableKind::LET, field_name, field_name_token.position);
    field->declared_type = std::move(field_type);
    field->initializer = std::move(default_value);

    struct_decl->members.emplace_back(
        std::unique_ptr<ast::Declaration>(field.release()));

    // Allow newline-separated fields, including a trailing newline before '}'
    skip_newlines();

    // Optional comma or semicolon
    if (!check(TokenType::RBRACE)) {
      if (!match(TokenType::COMMA) && !match(TokenType::SEMICOLON)) {
        break;
      }
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after struct body");

  return struct_decl;
}

ast::DeclarationPtr Parser::parse_class_declaration() {
  Token class_token = consume(TokenType::CLASS, "Expected 'class'");

  // Parse class name
  Token name_token = consume(TokenType::IDENTIFIER, "Expected class name");
  std::string name = std::get<std::string>(name_token.value);

  auto class_decl =
      std::make_unique<ast::ClassDeclNode>(name, class_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    class_decl->type_parameters = parse_type_parameter_list();
    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse optional inheritance
  if (match(TokenType::COLON)) {
    Token base_name =
        consume(TokenType::IDENTIFIER, "Expected base class name");
    class_decl->base_classes.emplace_back(
        std::get<std::string>(base_name.value));

    while (match(TokenType::COMMA)) {
      Token base_more =
          consume(TokenType::IDENTIFIER, "Expected base class name");
      class_decl->base_classes.emplace_back(
          std::get<std::string>(base_more.value));
    }
  }

  // Parse class body
  consume(TokenType::LBRACE, "Expected '{' before class body");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    // Parse member declaration
    auto member = parse_class_member();
    if (member) {
      class_decl->members.push_back(std::move(member));
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after class body");

  return class_decl;
}

#if 0
ast::DeclarationPtr Parser::parse_enum_declaration() {
  Token enum_token = consume(TokenType::ENUM, "Expected 'enum'");

  // Parse enum name
  Token name_token = consume(TokenType::IDENTIFIER, "Expected enum name");
  std::string name = std::get<std::string>(name_token.value);

  auto enum_decl =
      std::make_unique<ast::EnumDeclNode>(name, enum_token.position);

  // Parse optional type parameters (EnumDeclNode doesn't have this field)
  if (match(TokenType::LESS)) {
    auto type_params = parse_type_parameter_list();
    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse enum body
  consume(TokenType::LBRACE, "Expected '{' before enum body");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    // Parse variant
    Token variant_name_token =
        consume(TokenType::IDENTIFIER, "Expected variant name");
    std::string variant_name = std::get<std::string>(variant_name_token.value);

    auto variant = std::make_unique<ast::EnumVariantNode>(
        variant_name, variant_name_token.position);

    // Parse variant data (tuple or struct style)
    if (match(TokenType::LPAREN)) {
      // Tuple variant: Variant(Type1, Type2)
      if (!check(TokenType::RPAREN)) {
        do {
          variant->associated_types.push_back(parse_type());
        } while (match(TokenType::COMMA));
      }
      consume(TokenType::RPAREN, "Expected ')' after tuple fields");
    } else if (match(TokenType::LBRACE)) {
      // Struct variant: Variant { field1: Type1, field2: Type2 }
      while (!check(TokenType::RBRACE) && !is_at_end()) {
        Token field_name_token =
            consume(TokenType::IDENTIFIER, "Expected field name");
        std::string field_name = std::get<std::string>(field_name_token.value);

        consume(TokenType::COLON, "Expected ':' after field name");
        auto field_type = parse_type();

        auto param = std::make_unique<ast::ParameterNode>(field_name, field_name_token.position);
        param->parameter_type = std::move(field_type);
        variant->parameters.push_back(std::move(param));

        if (!check(TokenType::RBRACE)) {
          if (!match(TokenType::COMMA)) {
            break;
          }
        }
      }
      consume(TokenType::RBRACE, "Expected '}' after struct fields");
    }

    // Optional discriminant value
    if (match(TokenType::ASSIGN)) {
      variant->value = parse_expression_internal();
    }

    // EnumVariant is a struct, not a unique_ptr
    ast::EnumVariant ev;
    ev.name = variant->name;
    ev.value = std::move(variant->value);
    ev.associated_types = std::move(variant->associated_types);
    ev.parameters = std::move(variant->parameters);
    ev.position = variant->position;
    enum_decl->variants.push_back(std::move(ev));

    // Optional comma
    if (!check(TokenType::RBRACE)) {
      if (!match(TokenType::COMMA)) {
        break;
      }
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after enum body");

  return enum_decl;
}
#endif

ast::DeclarationPtr Parser::parse_trait_declaration() {
  Token trait_token = consume(TokenType::TRAIT, "Expected 'trait'");

  // Parse trait name
  Token name_token = consume(TokenType::IDENTIFIER, "Expected trait name");
  std::string name = std::get<std::string>(name_token.value);

  auto trait_decl =
      std::make_unique<ast::TraitDeclNode>(name, trait_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    trait_decl->type_parameters = parse_type_parameter_list();
    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse optional supertraits
  if (match(TokenType::COLON)) {
    do {
      Token st = consume(TokenType::IDENTIFIER, "Expected supertrait name");
      trait_decl->super_traits.push_back(std::get<std::string>(st.value));
    } while (match(TokenType::PLUS));
  }

  // Parse trait body
  consume(TokenType::LBRACE, "Expected '{' before trait body");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    // Parse trait item (method signature, associated type, etc.)
    auto item = parse_trait_item();
    if (item) {
      trait_decl->members.push_back(std::move(item));
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after trait body");

  return trait_decl;
}

ast::DeclarationPtr Parser::parse_impl_declaration() {
  Token impl_token = consume(TokenType::IMPL, "Expected 'impl'");

  std::vector<std::unique_ptr<ast::TypeParameterNode>> type_parameters;

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    type_parameters = parse_type_parameter_list();
    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse trait or type
  auto first_type = parse_type();
  ast::TypeNodePtr target_type = nullptr;
  std::optional<ast::TypeNodePtr> trait_type;

  if (match(TokenType::FOR)) {
    trait_type = std::move(first_type);
    target_type = parse_type();
  } else {
    target_type = std::move(first_type);
  }

  auto impl_decl = std::make_unique<ast::ImplDeclNode>(std::move(target_type),
                                                       impl_token.position);
  impl_decl->trait_type = std::move(trait_type);
  impl_decl->type_parameters = std::move(type_parameters);

  // Parse optional where clause (TokenType::WHERE not defined)
  // TODO: Add WHERE token type if needed
  // if (check(TokenType::WHERE)) {
  //   auto where_clauses = parse_where_clause();
  // }

  // Parse impl body
  consume(TokenType::LBRACE, "Expected '{' before impl body");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    // Parse impl item (method, associated type, etc.)
    auto item = parse_impl_item();
    if (item) {
      impl_decl->members.push_back(std::move(item));
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after impl body");

  return impl_decl;
}

ast::DeclarationPtr Parser::parse_function_declaration() {
  Token func_token = consume(TokenType::FUNCTION, "Expected 'function'");

  // Parse function name
  Token name_token = consume(TokenType::IDENTIFIER, "Expected function name");
  std::string name = std::get<std::string>(name_token.value);

  auto func_decl = std::make_unique<ast::FunctionDeclNode>(
      ast::FunctionKind::FUNCTION, name, func_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    do {
      Token type_param_token =
          consume(TokenType::IDENTIFIER, "Expected type parameter name");
      auto type_param = std::make_unique<ast::TypeParameterNode>(
          std::get<std::string>(type_param_token.value),
          type_param_token.position);

      // Parse optional constraints
      if (match(TokenType::COLON)) {
        do {
          type_param->bounds.push_back(parse_type());
        } while (match(TokenType::PLUS));
      }

      func_decl->type_parameters.push_back(std::move(type_param));
    } while (match(TokenType::COMMA));

    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse parameter list
  consume(TokenType::LPAREN, "Expected '(' after function name");
  func_decl->parameters = parse_parameter_list();
  consume(TokenType::RPAREN, "Expected ')' after parameters");

  // Parse optional return type
  if (match(TokenType::COLON) || match(TokenType::ARROW)) {
    func_decl->return_type = parse_type();
  }

  // Parse optional throws clause or noexcept specification
  if (check(TokenType::IDENTIFIER)) {
    std::string keyword = std::get<std::string>(peek().value);

    if (keyword == "throws") {
      advance();  // consume 'throws'
      do {
        // Parse exception types that can be thrown
        func_decl->throws_types.push_back(parse_type());
      } while (match(TokenType::COMMA));
    } else if (keyword == "noexcept") {
      advance();  // consume 'noexcept'
      func_decl->is_noexcept = true;

      // Optional condition: noexcept(condition)
      if (match(TokenType::LPAREN)) {
        // Parse the condition expression for conditional noexcept
        // This expression determines at compile-time if the function is noexcept
        // Example: noexcept(std::is_nothrow_move_constructible<T>::value)
        func_decl->noexcept_condition = parse_expression_internal();

        consume(TokenType::RPAREN, "Expected ')' after noexcept condition");
      }
    }
  }

  // Parse function body
  if (match(TokenType::ASSIGN)) {
    // Expression body: function name() = expression
    auto expr = parse_expression_internal();
    auto block = std::make_unique<ast::BlockStmtNode>(expr->position);
    block->statements.push_back(
        std::make_unique<ast::ReturnStmtNode>(std::move(expr), expr->position));
    func_decl->body = std::move(block);
  } else {
    // Block body
    func_decl->body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  }

  return std::move(func_decl);
}

ast::DeclarationPtr Parser::parse_def_declaration() {
  Token def_token = consume(TokenType::DEF, "Expected 'def'");

  // Parse function name
  Token name_token = consume(TokenType::IDENTIFIER, "Expected function name");
  std::string name = std::get<std::string>(name_token.value);

  auto func_decl = std::make_unique<ast::FunctionDeclNode>(
      ast::FunctionKind::DEF, name, def_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    do {
      Token type_param_token =
          consume(TokenType::IDENTIFIER, "Expected type parameter name");
      auto type_param = std::make_unique<ast::TypeParameterNode>(
          std::get<std::string>(type_param_token.value),
          type_param_token.position);

      // Parse optional constraints
      if (match(TokenType::COLON)) {
        do {
          type_param->bounds.push_back(parse_type());
        } while (match(TokenType::PLUS));
      }

      func_decl->type_parameters.push_back(std::move(type_param));
    } while (match(TokenType::COMMA));

    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse parameter list
  consume(TokenType::LPAREN, "Expected '(' after function name");
  func_decl->parameters = parse_parameter_list();
  consume(TokenType::RPAREN, "Expected ')' after parameters");

  // Parse optional return type
  if (match(TokenType::COLON) || match(TokenType::ARROW)) {
    func_decl->return_type = parse_type();
  }

  // Parse optional throws clause or noexcept specification
  if (check(TokenType::IDENTIFIER)) {
    std::string keyword = std::get<std::string>(peek().value);

    if (keyword == "throws") {
      advance();  // consume 'throws'
      do {
        // Parse exception types that can be thrown
        func_decl->throws_types.push_back(parse_type());
      } while (match(TokenType::COMMA));
    } else if (keyword == "noexcept") {
      advance();  // consume 'noexcept'
      func_decl->is_noexcept = true;

      // Optional condition: noexcept(condition)
      if (match(TokenType::LPAREN)) {
        // Parse the condition expression for conditional noexcept
        // This expression determines at compile-time if the function is noexcept
        // Example: noexcept(std::is_nothrow_move_constructible<T>::value)
        func_decl->noexcept_condition = parse_expression_internal();

        consume(TokenType::RPAREN, "Expected ')' after noexcept condition");
      }
    }
  }

  // Parse function body (def always has a block body)
  func_decl->body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  return std::move(func_decl);
}

#if 0
ast::DeclarationPtr Parser::parse_class_declaration() {
  Token class_token = consume(TokenType::CLASS, "Expected 'class'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected class name");
  std::string name = std::get<std::string>(name_token.value);

  auto class_decl =
      std::make_unique<ast::ClassDeclNode>(name, class_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    do {
      Token type_param_token =
          consume(TokenType::IDENTIFIER, "Expected type parameter name");
      auto type_param = std::make_unique<ast::TypeParameterNode>(
          std::get<std::string>(type_param_token.value),
          type_param_token.position);

      // Parse optional constraints
      if (match(TokenType::COLON)) {
        do {
          type_param->bounds.push_back(parse_type());
        } while (match(TokenType::PLUS));
      }

      class_decl->type_parameters.push_back(std::move(type_param));
    } while (match(TokenType::COMMA));

    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse optional inheritance
  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "extends") {
    advance();  // consume 'extends'
    do {
      Token base_name_token =
          consume(TokenType::IDENTIFIER, "Expected base class name");
      std::string base_name = std::get<std::string>(base_name_token.value);
      class_decl->base_classes.emplace_back(base_name);
    } while (match(TokenType::COMMA));
  }

  // Parse optional interface implementations
  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "implements") {
    advance();  // consume 'implements'
    do {
      Token interface_name_token =
          consume(TokenType::IDENTIFIER, "Expected interface name");
      std::string interface_name =
          std::get<std::string>(interface_name_token.value);
      class_decl->implemented_interfaces.push_back(interface_name);
    } while (match(TokenType::COMMA));
  }

  // Parse class body
  consume(TokenType::LBRACE, "Expected '{' after class header");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE))
      break;

    // Parse access modifier
    ast::AccessModifier access = ast::AccessModifier::PUBLIC;
    if (match(TokenType::PRIVATE)) {
      access = ast::AccessModifier::PRIVATE;
    } else if (match(TokenType::PROTECTED)) {
      access = ast::AccessModifier::PROTECTED;
    } else if (match(TokenType::PUBLIC)) {
      access = ast::AccessModifier::PUBLIC;
    }

    // Parse member modifiers
    bool is_static = match(TokenType::STATIC);
    bool is_virtual = match(TokenType::VIRTUAL);
    bool is_override = match(TokenType::OVERRIDE);
    bool is_final = match(TokenType::FINAL);
    bool is_abstract = match(TokenType::ABSTRACT);

    // Parse member declaration
    if (check(TokenType::FUNCTION) || check(TokenType::DEF)) {
      // Method declaration
      auto method = (check(TokenType::FUNCTION)) ? parse_function_declaration()
                                                 : parse_def_declaration();
      if (method) {
        auto func_decl = static_cast<ast::FunctionDeclNode*>(method.get());
        func_decl->access = access;
        func_decl->is_static = is_static;
        func_decl->is_virtual = is_virtual;
        func_decl->is_override = is_override;
        func_decl->is_final = is_final;
        func_decl->is_abstract = is_abstract;
        class_decl->members.push_back(std::move(method));
      }
    } else if (check(TokenType::LET) || check(TokenType::CONST) ||
               check(TokenType::VAR)) {
      // Field declaration
      auto field = parse_variable_declaration();
      if (field) {
        auto var_decl = static_cast<ast::VariableDeclNode*>(field.get());
        var_decl->is_static = is_static;
        class_decl->members.push_back(std::move(field));
      }
    } else {
      error("Expected class member declaration");
      synchronize();
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after class body");
  return std::move(class_decl);
}
#endif

#if 0
ast::DeclarationPtr Parser::parse_struct_declaration() {
  Token struct_token = consume(TokenType::STRUCT, "Expected 'struct'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected struct name");
  std::string name = std::get<std::string>(name_token.value);

  auto struct_decl =
      std::make_unique<ast::StructDeclNode>(name, struct_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    do {
      Token type_param_token =
          consume(TokenType::IDENTIFIER, "Expected type parameter name");
      auto type_param = std::make_unique<ast::TypeParameterNode>(
          std::get<std::string>(type_param_token.value),
          type_param_token.position);

      // Parse optional constraints
      if (match(TokenType::COLON)) {
        do {
          type_param->bounds.push_back(parse_type());
        } while (match(TokenType::PLUS));
      }

      struct_decl->type_parameters.push_back(std::move(type_param));
    } while (match(TokenType::COMMA));

    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse optional base structs
  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "extends") {
    advance();  // consume 'extends'
    do {
      Token base_name_token =
          consume(TokenType::IDENTIFIER, "Expected base struct name");
      std::string base_name = std::get<std::string>(base_name_token.value);
      struct_decl->base_structs.emplace_back(base_name);
    } while (match(TokenType::COMMA));
  }

  // Parse struct body
  consume(TokenType::LBRACE, "Expected '{' after struct header");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE))
      break;

    // Parse access modifier (structs default to public)
    ast::AccessModifier access = ast::AccessModifier::PUBLIC;
    if (match(TokenType::PRIVATE)) {
      access = ast::AccessModifier::PRIVATE;
    } else if (match(TokenType::PROTECTED)) {
      access = ast::AccessModifier::PROTECTED;
    } else if (match(TokenType::PUBLIC)) {
      access = ast::AccessModifier::PUBLIC;
    }

    // Parse member modifiers
    bool is_static = match(TokenType::STATIC);

    // Parse member declaration
    if (check(TokenType::FUNCTION) || check(TokenType::DEF)) {
      // Method declaration
      auto method = (check(TokenType::FUNCTION)) ? parse_function_declaration()
                                                 : parse_def_declaration();
      if (method) {
        auto func_decl = static_cast<ast::FunctionDeclNode*>(method.get());
        func_decl->access = access;
        func_decl->is_static = is_static;
        struct_decl->members.push_back(std::move(method));
      }
    } else if (check(TokenType::LET) || check(TokenType::CONST) ||
               check(TokenType::VAR)) {
      // Field declaration
      auto field = parse_variable_declaration();
      if (field) {
        auto var_decl = static_cast<ast::VariableDeclNode*>(field.get());
        var_decl->is_static = is_static;
        struct_decl->members.push_back(std::move(field));
      }
    } else {
      error("Expected struct member declaration");
      synchronize();
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after struct body");
  return std::move(struct_decl);
}
#endif

ast::DeclarationPtr Parser::parse_interface_declaration() {
  Token interface_token = consume(TokenType::INTERFACE, "Expected 'interface'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected interface name");
  std::string name = std::get<std::string>(name_token.value);

  auto interface_decl =
      std::make_unique<ast::InterfaceDeclNode>(name, interface_token.position);

  // Parse optional type parameters
  if (match(TokenType::LESS)) {
    do {
      Token type_param_token =
          consume(TokenType::IDENTIFIER, "Expected type parameter name");
      auto type_param = std::make_unique<ast::TypeParameterNode>(
          std::get<std::string>(type_param_token.value),
          type_param_token.position);

      // Parse optional constraints
      if (match(TokenType::COLON)) {
        do {
          type_param->bounds.push_back(parse_type());
        } while (match(TokenType::PLUS));
      }

      interface_decl->type_parameters.push_back(std::move(type_param));
    } while (match(TokenType::COMMA));

    consume(TokenType::GREATER, "Expected '>' after type parameters");
  }

  // Parse optional extended interfaces
  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "extends") {
    advance();  // consume 'extends'
    do {
      Token extended_name_token =
          consume(TokenType::IDENTIFIER, "Expected interface name");
      std::string extended_name =
          std::get<std::string>(extended_name_token.value);
      interface_decl->extended_interfaces.push_back(extended_name);
    } while (match(TokenType::COMMA));
  }

  // Parse interface body
  consume(TokenType::LBRACE, "Expected '{' after interface header");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE))
      break;

    // All interface methods are public and abstract by default
    ast::AccessModifier access = ast::AccessModifier::PUBLIC;
    bool is_abstract = true;

    if (check(TokenType::FUNCTION) || check(TokenType::DEF)) {
      auto method = (check(TokenType::FUNCTION)) ? parse_function_declaration()
                                                 : parse_def_declaration();
      if (method) {
        auto func_decl = static_cast<ast::FunctionDeclNode*>(method.get());
        func_decl->access = access;
        func_decl->is_abstract = is_abstract;
        interface_decl->members.push_back(std::move(method));
      }
    } else {
      error("Expected interface method declaration");
      synchronize();
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after interface body");
  return std::move(interface_decl);
}

ast::DeclarationPtr Parser::parse_enum_declaration() {
  Token enum_token = consume(TokenType::ENUM, "Expected 'enum'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected enum name");
  std::string name = std::get<std::string>(name_token.value);

  auto enum_decl =
      std::make_unique<ast::EnumDeclNode>(name, enum_token.position);

  // Note: EnumDeclNode doesn't support generic type parameters yet
  // If you encounter '<' after enum name, it's not supported
  if (check(TokenType::LESS)) {
    error("Generic enums are not currently supported");
  }

  // Parse enum body
  consume(TokenType::LBRACE, "Expected '{' after enum header");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE))
      break;

    // Enum variants
    Token variant_token =
        consume(TokenType::IDENTIFIER, "Expected enum variant name");
    std::string variant_name = std::get<std::string>(variant_token.value);

    // Optional variant parameters (for tuple-like enums)
    std::vector<ast::TypeNodePtr> parameters;
    if (match(TokenType::LPAREN)) {
      do {
        parameters.push_back(parse_type());
      } while (match(TokenType::COMMA));

      consume(TokenType::RPAREN, "Expected ')' after variant parameters");
    }

    ast::EnumVariant variant(variant_name);
    for (auto& param : parameters) {
      variant.associated_types.push_back(std::move(param));
    }

    enum_decl->variants.push_back(std::move(variant));

    if (!match(TokenType::COMMA) && check(TokenType::RBRACE))
      break;
  }

  consume(TokenType::RBRACE, "Expected '}' after enum body");
  return std::move(enum_decl);
}

ast::DeclarationPtr Parser::parse_import_declaration() {
  Token import_token = consume(TokenType::IMPORT, "Expected 'import'");

  auto import_decl =
      std::make_unique<ast::ImportDeclNode>("", import_token.position);

  if (match(TokenType::LBRACE)) {
    // Named imports: import { name1, name2 } from "module"
    do {
      Token name_token = consume(TokenType::IDENTIFIER, "Expected import name");
      std::string import_name = std::get<std::string>(name_token.value);

      std::string alias = import_name;
      if (check(TokenType::IDENTIFIER) &&
          std::get<std::string>(peek().value) == "as") {
        advance();  // consume 'as'
        Token alias_token =
            consume(TokenType::IDENTIFIER, "Expected alias name");
        alias = std::get<std::string>(alias_token.value);
      }

      import_decl->specifiers.emplace_back(import_name, alias);
    } while (match(TokenType::COMMA));

    consume(TokenType::RBRACE, "Expected '}' after import list");
  } else if (match(TokenType::MULTIPLY)) {
    // Wildcard import: import * as name from "module"
    if (check(TokenType::IDENTIFIER) &&
        std::get<std::string>(peek().value) == "as") {
      advance();  // consume 'as'
    } else {
      error("Expected 'as' after '*' in import");
    }
    Token alias_token = consume(TokenType::IDENTIFIER, "Expected alias name");
    import_decl->is_namespace_import = true;
    import_decl->namespace_alias = std::get<std::string>(alias_token.value);
  } else {
    // Default import: import name from "module"
    Token name_token = consume(TokenType::IDENTIFIER, "Expected import name");
    import_decl->specifiers.emplace_back(
        std::get<std::string>(name_token.value), std::nullopt);
  }

  consume(TokenType::FROM, "Expected 'from' in import declaration");
  Token module_token =
      consume(TokenType::STRING, "Expected module path string");
  import_decl->module_path = std::get<std::string>(module_token.value);

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else {
    consume(TokenType::SEMICOLON, "Expected ';' after import declaration");
  }

  return std::move(import_decl);
}

ast::DeclarationPtr Parser::parse_export_declaration() {
  Token export_token = consume(TokenType::EXPORT, "Expected 'export'");

  auto export_decl =
      std::make_unique<ast::ExportDeclNode>(export_token.position);

  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "default") {
    advance();  // consume 'default'
    // Default export: export default expression
    export_decl->is_default_export = true;

    if (is_declaration_start(peek().type)) {
      // export default class/function/etc.
      export_decl->declaration = parse_declaration();
    } else {
      // export default expression - wrap in a variable declaration
      auto expr = parse_expression_internal();
      auto var_decl = std::make_unique<ast::VariableDeclNode>(
          ast::VariableKind::CONST, "__default_export__", expr->position);
      var_decl->initializer = std::move(expr);
      export_decl->declaration = std::move(var_decl);
    }
  } else if (match(TokenType::LBRACE)) {
    // Named exports: export { name1, name2 }
    do {
      Token name_token = consume(TokenType::IDENTIFIER, "Expected export name");
      std::string export_name = std::get<std::string>(name_token.value);

      std::string alias = export_name;
      if (check(TokenType::IDENTIFIER) &&
          std::get<std::string>(peek().value) == "as") {
        advance();  // consume 'as'
        Token alias_token =
            consume(TokenType::IDENTIFIER, "Expected alias name");
        alias = std::get<std::string>(alias_token.value);
      }

      export_decl->specifiers.emplace_back(export_name, alias);
    } while (match(TokenType::COMMA));

    consume(TokenType::RBRACE, "Expected '}' after export list");

    // Optional re-export from another module
    if (match(TokenType::FROM)) {
      Token module_token =
          consume(TokenType::STRING, "Expected module path string");
      export_decl->module_path = std::get<std::string>(module_token.value);
    }
  } else if (match(TokenType::MULTIPLY)) {
    // Re-export all: export * from "module"
    export_decl->is_namespace_export = true;
    consume(TokenType::FROM, "Expected 'from' after '*' in export");
    Token module_token =
        consume(TokenType::STRING, "Expected module path string");
    export_decl->module_path = std::get<std::string>(module_token.value);
  } else {
    // Export declaration: export function/class/etc.
    export_decl->declaration = parse_declaration();
  }

  if (!export_decl->declaration && export_decl->specifiers.empty() &&
      !export_decl->is_namespace_export) {
    error("Invalid export declaration");
  }

  if (!config.require_semicolons) {
    match(TokenType::SEMICOLON);
  } else if (!export_decl->declaration) {  // Don't require semicolon after
                                           // declaration exports
    consume(TokenType::SEMICOLON, "Expected ';' after export declaration");
  }

  return std::move(export_decl);
}

ast::DeclarationPtr Parser::parse_module_declaration() {
  Token module_token = consume(TokenType::MODULE, "Expected 'module'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected module name");
  std::string name = std::get<std::string>(name_token.value);

  auto module_decl =
      std::make_unique<ast::ModuleDeclNode>(name, module_token.position);

  // Parse module body
  consume(TokenType::LBRACE, "Expected '{' after module name");

  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE))
      break;

    auto decl = parse_top_level_declaration();
    if (decl) {
      module_decl->declarations.push_back(std::move(decl));
    }

    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after module body");
  return std::move(module_decl);
}

// ============================================================================
// Statement Parsing Implementation
// ============================================================================

#if 0
ast::StatementPtr Parser::parse_unless_statement() {
  Token unless_token = consume(TokenType::UNLESS, "Expected 'unless'");

  // Parse condition (note: unless is the opposite of if)
  auto condition = parse_expression_internal();

  // Parse then body
  auto then_body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  // Optional else clause
  std::unique_ptr<ast::BlockStmtNode> else_body = nullptr;
  if (match(TokenType::ELSE)) {
    else_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  }

  // Create if statement with negated condition (unless x = if !x)
  auto negated_condition = std::make_unique<ast::UnaryOpNode>(
      ast::UnaryOperator::NOT, std::move(condition), unless_token.position);

  auto if_stmt = std::make_unique<ast::IfStmtNode>(std::move(negated_condition),
                                                   std::move(then_body),
                                                   unless_token.position);

  if (else_body) {
    if_stmt->else_body = std::move(else_body);
  }

  return std::move(if_stmt);
}

ast::StatementPtr Parser::parse_loop_statement() {
  Token loop_token = consume(TokenType::LOOP, "Expected 'loop'");

  // Optional label
  std::optional<std::string> label;
  if (check(TokenType::IDENTIFIER) && peek_ahead(1).type == TokenType::COLON) {
    Token label_token = advance();
    label = std::get<std::string>(label_token.value);
    consume(TokenType::COLON, "Expected ':' after loop label");
  }

  // Parse loop body
  auto body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto loop_stmt =
      std::make_unique<ast::LoopStmtNode>(std::move(body), loop_token.position);
  loop_stmt->label = label;

  return std::move(loop_stmt);
}

ast::StatementPtr Parser::parse_if_statement() {
  Token if_token = consume(TokenType::IF, "Expected 'if'");

  // Parse condition
  auto condition = parse_expression_internal();

  // Parse then body
  auto then_body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto if_stmt = std::make_unique<ast::IfStmtNode>(
      std::move(condition), std::move(then_body), if_token.position);

  // Parse optional else if clauses
  while (match(TokenType::ELSE) && check(TokenType::IF)) {
    advance();  // consume 'if'

    auto elif_condition = parse_expression_internal();
    auto elif_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

    ast::ElseIf elif (std::move(elif_condition), std::move(elif_body));
    if_stmt->else_if_clauses.push_back(std::move(elif));
  }

  // Parse optional else clause
  if (previous().type == TokenType::ELSE && !check(TokenType::IF)) {
    // We already consumed 'else' in the while loop condition
    if_stmt->else_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  } else if (match(TokenType::ELSE)) {
    // Fresh else clause
    if_stmt->else_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  }

  return std::move(if_stmt);
}

ast::StatementPtr Parser::parse_for_statement() {
  Token for_token = consume(TokenType::FOR, "Expected 'for'");

  // Parse iterator variable
  Token var_token =
      consume(TokenType::IDENTIFIER, "Expected iterator variable");
  std::string iterator_var = std::get<std::string>(var_token.value);

  consume(TokenType::IN, "Expected 'in' after iterator variable");

  // Parse iterable expression
  auto iterable = parse_expression_internal();

  // Parse loop body
  auto body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto for_stmt = std::make_unique<ast::ForStmtNode>(
      iterator_var, std::move(iterable), std::move(body), for_token.position);

  return std::move(for_stmt);
}

ast::StatementPtr Parser::parse_while_statement() {
  Token while_token = consume(TokenType::WHILE, "Expected 'while'");

  // Parse condition
  auto condition = parse_expression_internal();

  // Parse loop body
  auto body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto while_stmt = std::make_unique<ast::WhileStmtNode>(
      std::move(condition), std::move(body), while_token.position);

  return std::move(while_stmt);
}

ast::StatementPtr Parser::parse_return_statement() {
  Token return_token = consume(TokenType::RETURN, "Expected 'return'");

  // Optional return value
  ast::ExpressionPtr value = nullptr;
  if (!check(TokenType::SEMICOLON) && !check(TokenType::NEWLINE) &&
      !is_at_end()) {
    value = parse_expression_internal();
  }

  auto return_stmt = std::make_unique<ast::ReturnStmtNode>(
      std::move(value), return_token.position);

  // Optional semicolon
  match(TokenType::SEMICOLON);

  return std::move(return_stmt);
}

ast::StatementPtr Parser::parse_break_statement() {
  Token break_token = consume(TokenType::BREAK, "Expected 'break'");

  // Optional label
  std::optional<std::string> label;
  if (check(TokenType::IDENTIFIER)) {
    Token label_token = advance();
    label = std::get<std::string>(label_token.value);
  }

  auto break_stmt = std::make_unique<ast::BreakStmtNode>(break_token.position);
  break_stmt->label = label;

  // Optional semicolon
  match(TokenType::SEMICOLON);

  return std::move(break_stmt);
}

ast::StatementPtr Parser::parse_continue_statement() {
  Token continue_token = consume(TokenType::CONTINUE, "Expected 'continue'");

  // Optional label
  std::optional<std::string> label;
  if (check(TokenType::IDENTIFIER)) {
    Token label_token = advance();
    label = std::get<std::string>(label_token.value);
  }

  auto continue_stmt =
      std::make_unique<ast::ContinueStmtNode>(continue_token.position);
  continue_stmt->label = label;

  // Optional semicolon
  match(TokenType::SEMICOLON);

  return std::move(continue_stmt);
}

ast::StatementPtr Parser::parse_throw_statement() {
  Token throw_token = consume(TokenType::THROW, "Expected 'throw'");

  // Parse exception expression
  auto exception = parse_expression_internal();

  auto throw_stmt = std::make_unique<ast::ThrowStmtNode>(std::move(exception),
                                                         throw_token.position);

  // Optional semicolon
  match(TokenType::SEMICOLON);

  return std::move(throw_stmt);
}

#endif

ast::StatementPtr Parser::parse_match_statement() {
  Token match_token = consume(TokenType::MATCH, "Expected 'match'");
  auto subject = parse_expression_internal();

  auto match_stmt = std::make_unique<ast::MatchStmtNode>(std::move(subject),
                                                         match_token.position);

  consume(TokenType::LBRACE, "Expected '{' after match expression");

  // Parse match arms
  while (!check(TokenType::RBRACE) && !is_at_end()) {
    skip_newlines();
    if (check(TokenType::RBRACE))
      break;

    // Parse pattern
    auto pattern = parse_pattern();

    // Optional guard condition
    ast::ExpressionPtr guard = nullptr;
    if (match(TokenType::IF)) {
      guard = parse_expression_internal();
    }

    consume(TokenType::FAT_ARROW, "Expected '=>' after match pattern");

    // Parse arm body
    ast::StatementPtr body = nullptr;
    if (check(TokenType::LBRACE)) {
      body = parse_block_statement();
    } else {
      // Expression statement
      auto expr = parse_expression_internal();
      body = std::make_unique<ast::ExpressionStmtNode>(std::move(expr),
                                                       expr->position);
    }

    MatchArm arm(std::move(pattern),
                 std::unique_ptr<ast::BlockStmtNode>(
                     static_cast<ast::BlockStmtNode*>(body.release())));

    if (guard) {
      arm.guard = std::move(guard);
    }

    match_stmt->arms.push_back(std::move(arm));

    // Optional comma between arms
    match(TokenType::COMMA);
    skip_newlines();
  }

  consume(TokenType::RBRACE, "Expected '}' after match arms");
  return match_stmt;
}

ast::StatementPtr Parser::parse_try_statement() {
  Token try_token = consume(TokenType::TRY, "Expected 'try'");

  auto try_body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

  auto try_stmt = std::make_unique<ast::TryStmtNode>(std::move(try_body),
                                                     try_token.position);

  // Parse catch clauses
  while (match(TokenType::CATCH)) {
    // Optional catch parameter (parse first)
    std::optional<std::string> param_name;
    std::vector<ast::TypeNodePtr> exception_types;

    if (match(TokenType::LPAREN)) {
      Token param_token =
          consume(TokenType::IDENTIFIER, "Expected catch parameter name");
      param_name = std::get<std::string>(param_token.value);

      // Optional type annotation
      if (match(TokenType::COLON)) {
        auto exception_type = parse_type();
        exception_types.push_back(std::move(exception_type));
      }

      consume(TokenType::RPAREN, "Expected ')' after catch parameter");
    }

    // Parse catch block
    auto catch_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));

    CatchClause catch_clause(std::move(catch_body));
    catch_clause.variable_name = param_name;
    catch_clause.exception_types = std::move(exception_types);

    try_stmt->catch_clauses.push_back(std::move(catch_clause));
  }

  // Optional finally clause
  if (match(TokenType::FINALLY)) {
    try_stmt->finally_body = std::unique_ptr<ast::BlockStmtNode>(
        static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  }

  // Require at least one catch or finally clause
  if (try_stmt->catch_clauses.empty() && !try_stmt->finally_body) {
    error("Try statement must have at least one catch or finally clause");
  }

  return try_stmt;
}

// TYPE PARSING

ast::TypeNodePtr Parser::parse_type() {
  enter_recursion();
  auto result = parse_union_type();
  exit_recursion();
  return result;
}

ast::TypeNodePtr Parser::parse_type_annotation() {
  consume(TokenType::COLON, "Expected ':' for type annotation");
  return parse_type();
}

ast::TypeNodePtr Parser::parse_primary_type() {
  if (match(TokenType::AMPERSAND)) {
    Position ref_pos = previous().position;
    bool is_mut = false;
    if (check(TokenType::IDENTIFIER) &&
        std::get<std::string>(peek().value) == "mut") {
      advance();
      is_mut = true;
    }
    auto inner = parse_primary_type();
    return std::make_unique<ast::ReferenceTypeNode>(std::move(inner), is_mut,
                                                    ref_pos);
  }

  if (match(TokenType::LPAREN)) {
    // Function type or tuple type
    if (check(TokenType::RPAREN)) {
      // Empty tuple type: ()
      advance();
      auto tuple = std::make_unique<ast::TupleTypeNode>(get_current_position());
      return std::move(tuple);
    }

    auto first_type = parse_type();

    if (match(TokenType::COMMA)) {
      // Tuple type: (T1, T2, ...)
      auto tuple = std::make_unique<ast::TupleTypeNode>(get_current_position());
      tuple->element_types.push_back(std::move(first_type));

      do {
        tuple->element_types.push_back(parse_type());
      } while (match(TokenType::COMMA));

      consume(TokenType::RPAREN, "Expected ')' after tuple type");
      return std::move(tuple);
    } else if (match(TokenType::RPAREN)) {
      if (match(TokenType::FAT_ARROW)) {
        // Function type: (T1) => T2
        auto func_type =
            std::make_unique<ast::FunctionTypeNode>(get_current_position());
        func_type->parameter_types.push_back(std::move(first_type));
        func_type->return_type = parse_type();
        return std::move(func_type);
      } else {
        // Parenthesized type: (T)
        return first_type;
      }
    } else {
      error("Expected ',' or ')' in type expression");
      return nullptr;
    }
  }

  if (match(TokenType::LBRACKET)) {
    // Array type: [T] or []
    if (match(TokenType::RBRACKET)) {
      // Empty array type: []
      error("Array type requires element type");
      return nullptr;
    }

    auto element_type = parse_type();
    consume(TokenType::RBRACKET, "Expected ']' after array element type");

    return std::make_unique<ast::ArrayTypeNode>(std::move(element_type),
                                                get_current_position());
  }

  // Simple type or generic type
  if (match(TokenType::IDENTIFIER)) {
    std::string name = std::get<std::string>(previous().value);
    Position pos = previous().position;

    // Check for generic type arguments
    if (match(TokenType::LESS)) {
      auto generic_type = std::make_unique<ast::GenericTypeNode>(name, pos);

      do {
        generic_type->type_arguments.push_back(parse_type());
      } while (match(TokenType::COMMA));

      consume(TokenType::GREATER, "Expected '>' after generic type arguments");
      return std::move(generic_type);
    }

    // Identifiers are user-defined types; primitives are lexed as dedicated tokens.
    return std::make_unique<ast::SimpleTypeNode>(name, pos, false);
  }

  // Built-in types
  if (match({TokenType::INT, TokenType::FLOAT_TYPE, TokenType::STRING_TYPE,
             TokenType::BOOL_TYPE, TokenType::VOID_TYPE})) {
    std::string type_name;
    switch (previous().type) {
      case TokenType::INT:
        type_name = "int";
        break;
      case TokenType::FLOAT_TYPE:
        type_name = "float";
        break;
      case TokenType::STRING_TYPE:
        type_name = "string";
        break;
      case TokenType::BOOL_TYPE:
        type_name = "bool";
        break;
      case TokenType::VOID_TYPE:
        type_name = "void";
        break;
      default:
        type_name = token_type_to_string(previous().type);
        break;
    }
    return std::make_unique<ast::SimpleTypeNode>(type_name, previous().position,
                                                 true);
  }

  error("Expected type");
  return nullptr;
}

ast::TypeNodePtr Parser::parse_array_type() {
  auto base_type = parse_primary_type();

  while (match(TokenType::LBRACKET)) {
    if (match(TokenType::RBRACKET)) {
      // Dynamic array: T[]
      base_type = std::make_unique<ast::ArrayTypeNode>(std::move(base_type),
                                                       get_current_position());
    } else {
      // Fixed-size array: T[n]
      auto size_expr = parse_expression_internal();
      consume(TokenType::RBRACKET, "Expected ']' after array size");

      auto array_type = std::make_unique<ast::ArrayTypeNode>(
          std::move(base_type), get_current_position());
      array_type->size = std::move(size_expr);
      array_type->is_slice = false;
      base_type = std::move(array_type);
    }
  }

  return base_type;
}

ast::TypeNodePtr Parser::parse_function_type() {
  auto base_type = parse_array_type();

  if (match(TokenType::FAT_ARROW)) {
    auto func_type =
        std::make_unique<ast::FunctionTypeNode>(get_current_position());

    // If base_type is a tuple, extract parameter types
    if (auto tuple = dynamic_cast<ast::TupleTypeNode*>(base_type.get())) {
      for (auto& elem : tuple->element_types) {
        func_type->parameter_types.push_back(std::move(elem));
      }
      base_type.release();  // Transfer ownership
    } else {
      func_type->parameter_types.push_back(std::move(base_type));
    }

    func_type->return_type = parse_type();
    return std::move(func_type);
  }

  return base_type;
}

ast::TypeNodePtr Parser::parse_optional_type() {
  auto base_type = parse_function_type();

  if (match(TokenType::QUESTION)) {
    return std::make_unique<ast::OptionalTypeNode>(std::move(base_type),
                                                   get_current_position());
  }

  return base_type;
}

ast::TypeNodePtr Parser::parse_union_type() {
  auto first_type = parse_optional_type();

  if (match(TokenType::PIPE)) {
    auto union_type =
        std::make_unique<ast::UnionTypeNode>(get_current_position());
    union_type->types.push_back(std::move(first_type));

    do {
      union_type->types.push_back(parse_optional_type());
    } while (match(TokenType::PIPE));

    return std::move(union_type);
  }

  return first_type;
}

ast::TypeNodePtr Parser::parse_intersection_type() {
  // For future implementation of intersection types (T & U)
  return parse_union_type();
}

// PATTERN PARSING

ast::PatternPtr Parser::parse_pattern() {
  enter_recursion();
  auto result = parse_or_pattern();
  exit_recursion();
  return result;
}

ast::PatternPtr Parser::parse_or_pattern() {
  // Parse first pattern
  auto first_pattern = parse_primary_pattern();

  // Check if we have OR patterns (|)
  if (!match(TokenType::PIPE)) {
    return first_pattern;
  }

  // We have OR patterns, create OrPatternNode
  auto or_pattern =
      std::make_unique<ast::OrPatternNode>(first_pattern->position);
  or_pattern->alternatives.push_back(std::move(first_pattern));

  // Parse additional alternatives
  do {
    auto alternative = parse_primary_pattern();
    or_pattern->alternatives.push_back(std::move(alternative));
  } while (match(TokenType::PIPE));

  return std::move(or_pattern);
}

ast::PatternPtr Parser::parse_primary_pattern() {
  // Wildcard pattern
  if (check(TokenType::IDENTIFIER) &&
      std::get<std::string>(peek().value) == "_") {
    advance();  // consume '_'
    return std::make_unique<ast::WildcardPatternNode>(previous().position);
  }

  // Literal patterns
  if (match(TokenType::INTEGER)) {
    return std::make_unique<ast::LiteralPatternNode>(
        std::make_unique<ast::IntegerLiteralNode>(
            std::get<int64_t>(previous().value), previous().position),
        previous().position);
  }

  if (match(TokenType::FLOAT)) {
    return std::make_unique<ast::LiteralPatternNode>(
        std::make_unique<ast::FloatLiteralNode>(
            std::get<double>(previous().value), previous().position),
        previous().position);
  }

  if (match(TokenType::STRING)) {
    return std::make_unique<ast::LiteralPatternNode>(
        std::make_unique<ast::StringLiteralNode>(
            std::get<std::string>(previous().value), previous().position),
        previous().position);
  }

  if (match(TokenType::TRUE) || match(TokenType::FALSE)) {
    bool value = previous().type == TokenType::TRUE;
    return std::make_unique<ast::LiteralPatternNode>(
        std::make_unique<ast::BooleanLiteralNode>(value, previous().position),
        previous().position);
  }

  if (match(TokenType::NULL_KW)) {
    return std::make_unique<ast::LiteralPatternNode>(
        std::make_unique<ast::NullLiteralNode>(previous().position),
        previous().position);
  }

  // Identifier pattern (variable binding or enum variant)
  if (match(TokenType::IDENTIFIER)) {
    std::string name = std::get<std::string>(previous().value);
    Position pos = previous().position;

    // Check if it's a tuple-style enum variant: Variant(pattern, ...)
    if (match(TokenType::LPAREN)) {
      // Parse tuple pattern with comprehensive support
      return parse_tuple_pattern(name, pos);
    }

    // Check if it's a struct-style pattern: Variant { field: pattern, ... }
    if (match(TokenType::LBRACE)) {
      // Parse comprehensive object pattern
      return parse_object_pattern_internal(name, pos);
    }

    // Check if this might be a unit variant (enum variant with no data)
    // Use enhanced detection with contextual analysis
    auto variant_info = analyze_potential_variant(name, pos);
    if (variant_info.is_variant) {
      auto variant_pattern = std::make_unique<ast::VariantPatternNode>(
          name, ast::VariantPatternKind::UNIT, pos);

      // Store semantic information from analysis
      variant_pattern->variant_name = name;
      variant_pattern->enum_type_name =
          variant_info.enum_type.empty()
              ? std::nullopt
              : std::optional<std::string>(variant_info.enum_type);
      variant_pattern->requires_semantic_validation =
          variant_info.requires_semantic_check;
      variant_pattern->expected_field_types = variant_info.associated_types;

      return std::move(variant_pattern);
    }

    // Simple identifier (variable binding)
    return std::make_unique<ast::IdentifierPatternNode>(name, pos);
  }

  // Tuple pattern: (pattern1, pattern2, ...)
  if (match(TokenType::LPAREN)) {
    // Parse comprehensive tuple pattern
    return parse_tuple_pattern_internal(previous().position);
  }

  // Array pattern: [pattern1, pattern2, ...]
  if (match(TokenType::LBRACKET)) {
    return parse_array_pattern_internal(previous().position);
  }

  error("Expected pattern");
  return std::make_unique<ast::WildcardPatternNode>(get_current_position());
}

// DESTRUCTURING ASSIGNMENT - COMMENTED OUT (not declared in parser.hpp)
#if 0
ast::StatementPtr Parser::parse_destructuring_declaration() {
  Position start_pos = peek().position;
  bool is_const = match(TokenType::CONST);
  if (!is_const) consume(TokenType::LET, "Expected 'let' or 'const'");
  
  // Tuple: let (x, y) = ...
  if (check(TokenType::LPAREN)) {
    return parse_tuple_destructuring(is_const, start_pos);
  }
  // Object: let { name, age } = ...
  if (check(TokenType::LBRACE)) {
    return parse_object_destructuring(is_const, start_pos);
  }
  // Array: let [first, second] = ...
  if (check(TokenType::LBRACKET)) {
    return parse_array_destructuring(is_const, start_pos);
  }
  
  // Regular variable declaration
  Token name_token = consume(TokenType::IDENTIFIER, "Expected variable name");
  auto var_decl = std::make_unique<ast::VariableDeclNode>(name_token.position);
  var_decl->name = std::get<std::string>(name_token.value);
  var_decl->is_const = is_const;
  
  if (match(TokenType::COLON)) {
    var_decl->type_annotation = parse_type();
  }
  if (match(TokenType::ASSIGN)) {
    var_decl->initializer = parse_expression_internal();
  }
  return std::move(var_decl);
}

ast::StatementPtr Parser::parse_tuple_destructuring(bool is_const, Position start_pos) {
  consume(TokenType::LPAREN, "Expected '('");
  
  auto tuple_node = std::make_unique<ast::TupleDestructuringNode>(start_pos);
  tuple_node->is_const = is_const;
  
  while (!check(TokenType::RPAREN) && !is_at_end()) {
    if (match(TokenType::MULTIPLY)) {  // *rest
      tuple_node->has_rest = true;
      Token rest_token = consume(TokenType::IDENTIFIER, "Expected rest variable name");
      tuple_node->rest_name = std::get<std::string>(rest_token.value);
      break;
    }
    Token name = consume(TokenType::IDENTIFIER, "Expected variable name");
    tuple_node->names.push_back(std::get<std::string>(name.value));
    if (!check(TokenType::RPAREN)) consume(TokenType::COMMA, "Expected ','");
  }
  consume(TokenType::RPAREN, "Expected ')'");
  consume(TokenType::ASSIGN, "Expected '='");
  
  tuple_node->initializer = parse_expression_internal();
  return std::move(tuple_node);
}

ast::StatementPtr Parser::parse_object_destructuring(bool is_const, Position start_pos) {
  consume(TokenType::LBRACE, "Expected '{'");
  
  auto object_node = std::make_unique<ast::ObjectDestructuringNode>(start_pos);
  object_node->is_const = is_const;
  
  while (!check(TokenType::RBRACE) && !is_at_end()) {
    Token prop = consume(TokenType::IDENTIFIER, "Expected property name");
    std::string property_name = std::get<std::string>(prop.value);
    std::string binding_name = property_name;
    
    // Support renaming: { name: userName }
    if (match(TokenType::COLON)) {
      Token binding = consume(TokenType::IDENTIFIER, "Expected binding name");
      binding_name = std::get<std::string>(binding.value);
    }
    
    object_node->properties.emplace_back(property_name, binding_name);
    if (!check(TokenType::RBRACE)) consume(TokenType::COMMA, "Expected ','");
  }
  consume(TokenType::RBRACE, "Expected '}'");
  consume(TokenType::ASSIGN, "Expected '='");
  
  object_node->initializer = parse_expression_internal();
  return std::move(object_node);
}

ast::StatementPtr Parser::parse_array_destructuring(bool is_const, Position start_pos) {
  consume(TokenType::LBRACKET, "Expected '['");
  
  auto array_node = std::make_unique<ast::ArrayDestructuringNode>(start_pos);
  array_node->is_const = is_const;
  
  while (!check(TokenType::RBRACKET) && !is_at_end()) {
    if (match(TokenType::SPREAD)) {  // ...rest
      array_node->has_rest = true;
      Token rest = consume(TokenType::IDENTIFIER, "Expected rest variable name");
      array_node->rest_name = std::get<std::string>(rest.value);
      break;
    }
    if (check(TokenType::COMMA)) {
      array_node->names.push_back("");  // Skip element
      advance();
      continue;
    }
    Token name = consume(TokenType::IDENTIFIER, "Expected variable name");
    array_node->names.push_back(std::get<std::string>(name.value));
    if (!check(TokenType::RBRACKET)) consume(TokenType::COMMA, "Expected ','");
  }
  consume(TokenType::RBRACKET, "Expected ']'");
  consume(TokenType::ASSIGN, "Expected '='");
  
  array_node->initializer = parse_expression_internal();
  return std::move(array_node);
}

// 2. ASYNC/AWAIT PARSING
ast::DeclPtr Parser::parse_async_function() {
  consume(TokenType::ASYNC, "Expected 'async'");
  Token func_token = consume(TokenType::FUNCTION, "Expected 'function'");
  Token name_token = consume(TokenType::IDENTIFIER, "Expected function name");
  
  auto func = std::make_unique<ast::FunctionDeclNode>(func_token.position);
  func->name = std::get<std::string>(name_token.value);
  
  // Parse parameters
  consume(TokenType::LPAREN, "Expected '('");
  if (!check(TokenType::RPAREN)) {
    func->parameters = parse_parameter_list();
  }
  consume(TokenType::RPAREN, "Expected ')'");
  
  // Parse return type
  if (match(TokenType::ARROW)) {
    func->return_type = parse_type();
  }
  
  // Parse body
  state.in_async_context = true;
  func->body = std::unique_ptr<ast::BlockStmtNode>(
      static_cast<ast::BlockStmtNode*>(parse_block_statement().release()));
  state.in_async_context = false;
  
  return std::move(func);
}

ast::ExprPtr Parser::parse_await_expression() {
  Token await_token = consume(TokenType::AWAIT, "Expected 'await'");
  
  if (!state.in_async_context) {
    error("'await' can only be used in async functions");
  }
  
  auto await_expr = std::make_unique<ast::UnaryOpNode>(await_token.position);
  await_expr->op = ast::UnaryOperator::AWAIT;
  await_expr->operand = parse_unary();
  
  return std::move(await_expr);
}

#if 0
// 3. NAMED IMPORTS
ast::DeclPtr Parser::parse_import_declaration() {
  Token import_token = consume(TokenType::IMPORT, "Expected 'import'");
  auto import_decl =
      std::make_unique<ast::ImportDeclNode>(import_token.position);
  
  // Named imports: import { x, y } from "module"
  if (match(TokenType::LBRACE)) {
    while (!check(TokenType::RBRACE) && !is_at_end()) {
      Token name = consume(TokenType::IDENTIFIER, "Expected import name");
      std::string import_name = std::get<std::string>(name.value);
      std::string alias = import_name;
      
      if (match(TokenType::AS)) {
        Token alias_token = consume(TokenType::IDENTIFIER, "Expected alias");
        alias = std::get<std::string>(alias_token.value);
      }
      
      // Store in import_decl (simplified)
      if (!check(TokenType::RBRACE))
        consume(TokenType::COMMA, "Expected ','");
    }
    consume(TokenType::RBRACE, "Expected '}'");
    consume(TokenType::FROM, "Expected 'from'");
    Token module = consume(TokenType::STRING, "Expected module path");
    import_decl->module_path = std::get<std::string>(module.value);
  }
  // Namespace: import * as Name from "module"
  else if (match(TokenType::MULTIPLY)) {
    consume(TokenType::AS, "Expected 'as'");
    Token alias = consume(TokenType::IDENTIFIER, "Expected alias");
    consume(TokenType::FROM, "Expected 'from'");
    Token module = consume(TokenType::STRING, "Expected module path");
    import_decl->module_path = std::get<std::string>(module.value);
  }
  // Simple: import module
  else {
    Token module = consume(TokenType::IDENTIFIER, "Expected module name");
    import_decl->module_path = std::get<std::string>(module.value);
  }
  
  return std::move(import_decl);
}
#endif

// 4. DECORATORS/ATTRIBUTES
std::vector<std::string> Parser::parse_decorators() {
  std::vector<std::string> decorators;
  
  while (match(TokenType::AT)) {  // @decorator
    Token decorator = consume(TokenType::IDENTIFIER, "Expected decorator name");
    decorators.push_back(std::get<std::string>(decorator.value));
    
    // Optional arguments: @decorator(args)
    if (match(TokenType::LPAREN)) {
      // Parse decorator arguments as expressions
      parse_decorator_arguments();
    }
  }
  
  return decorators;
}

std::vector<std::string> Parser::parse_attributes() {
  std::vector<std::string> attributes;
  
  while (match(TokenType::HASH)) {  // #[attribute]
    consume(TokenType::LBRACKET, "Expected '['");
    Token attr = consume(TokenType::IDENTIFIER, "Expected attribute name");
    attributes.push_back(std::get<std::string>(attr.value));
    
    // Optional parameters: #[attribute(params)]
    if (match(TokenType::LPAREN)) {
      // Parse attribute parameters as expressions
      parse_attribute_parameters();
    }
    
    consume(TokenType::RBRACKET, "Expected ']'");
  }
  
  return attributes;
}

// 5. RESULT TYPES
TypeNodePtr Parser::parse_result_type() {
  Position start_pos = peek().position;
  
  // Result<T, E>
  consume(TokenType::IDENTIFIER, "Expected 'Result'");
  consume(TokenType::LESS, "Expected '<'");
  
  auto ok_type = parse_type();
  consume(TokenType::COMMA, "Expected ','");
  auto error_type = parse_type();
  
  consume(TokenType::GREATER, "Expected '>'");
  
  return std::make_unique<ast::ResultTypeNode>(
      std::move(ok_type), std::move(error_type), start_pos);
}

// 6. NULLABLE TYPES
TypeNodePtr Parser::parse_nullable_type() {
  auto base_type = parse_base_type();
  
  // Type?
  if (match(TokenType::QUESTION)) {
    Position pos = previous().position;
    return std::make_unique<ast::OptionalTypeNode>(std::move(base_type), pos);
  }
  
  return base_type;
}

// 7. TRY OPERATOR (?)
ast::ExprPtr Parser::parse_try_operator() {
  auto expr = parse_postfix();
  
  // expr?
  if (match(TokenType::QUESTION)) {
    auto try_op = std::make_unique<ast::UnaryOpNode>(previous().position);
    try_op->op = ast::UnaryOperator::TRY;
    try_op->operand = std::move(expr);
    return std::move(try_op);
  }
  
  return expr;
}

// 8. NULL COALESCE (??)
ast::ExprPtr Parser::parse_null_coalesce() {
  auto left = parse_logical_or();
  
  // expr ?? default
  if (match(TokenType::NULL_COALESCE)) {
    auto right = parse_logical_or();
    auto binary = std::make_unique<ast::BinaryOpNode>(left->position);
    binary->op = ast::BinaryOperator::NULL_COALESCE;
    binary->left = std::move(left);
    binary->right = std::move(right);
    return std::move(binary);
  }
  
  return left;
}

// 9-14. HELPER FUNCTIONS FOR PATTERN MATCHING WITH GUARDS AND RANGES

// Parse pattern with guard: pattern if condition
ast::PatternPtr Parser::parse_pattern_with_guard() {
  auto pattern = parse_pattern();
  
  // Optional guard: if condition
  if (match(TokenType::IF)) {
    // Parse guard expression and create GuardPatternNode
    auto guard_expr = parse_expression_internal();
    
    // Create guard pattern that wraps the base pattern
    auto guard_pattern = std::make_unique<ast::GuardPatternNode>(
        std::move(pattern), std::move(guard_expr), guard_expr->position);
    
    return std::move(guard_pattern);
  }
  
  return pattern;
}

// Parse range pattern: 1..10 or 1..<10
ast::PatternPtr Parser::parse_range_pattern() {
  Position start_pos = peek().position;
  auto start_expr = parse_primary();
  
  bool is_inclusive = true;
  if (match(TokenType::RANGE_INCLUSIVE)) {  // ..
    is_inclusive = true;
  } else if (match(TokenType::RANGE_EXCLUSIVE)) {  // ..<
    is_inclusive = false;
  } else {
    error("Expected range operator");
    return std::make_unique<ast::WildcardPatternNode>(get_current_position());
  }
  
  auto end_expr = parse_primary();
  
  return std::make_unique<ast::RangePatternNode>(
      std::move(start_expr), std::move(end_expr), is_inclusive, start_pos);
}

// Safe navigation: obj?.method()
ast::ExprPtr Parser::parse_safe_navigation() {
  auto object = parse_primary();
  
  while (match(TokenType::SAFE_NAVIGATION)) {  // ?.
    Position safe_pos = previous().position;
    Token member = consume(TokenType::IDENTIFIER, "Expected member name");
    
    // Create safe navigation member access
    auto access = std::make_unique<ast::MemberAccessNode>(
        std::move(object),
        std::get<std::string>(member.value),
        false,  // not computed
        safe_pos);
    access->is_safe_navigation = true;  // Mark as safe navigation
    
    // Optional method call: obj?.method()
    if (match(TokenType::LPAREN)) {
      auto call = std::make_unique<ast::CallNode>(std::move(access), previous().position);
      if (!check(TokenType::RPAREN)) {
        call->arguments = parse_argument_list();
      }
      consume(TokenType::RPAREN, "Expected ')'");
      object = std::move(call);
    } else {
      object = std::move(access);
    }
  }
  
  return object;
}
#endif  // End of commented out parser functions

// ============================================================================
// Decorator and Attribute Attachment
// ============================================================================

void Parser::attach_decorators_and_attributes(
    ast::Declaration* decl,
    std::vector<std::unique_ptr<ast::DecoratorNode>>& decorators,
    std::vector<std::unique_ptr<ast::AttributeNode>>& attributes) {

  if (!decl)
    return;

  // Type-specific attachment based on declaration type
  switch (decl->type) {
    case ast::NodeType::VARIABLE_DECL: {
      auto* var_decl = static_cast<ast::VariableDeclNode*>(decl);

      // Move decorators to the variable declaration
      for (auto& decorator : decorators) {
        // Validate decorator is applicable to variables
        if (is_decorator_valid_for_variable(decorator.get())) {
          var_decl->decorators.push_back(std::move(decorator));
        } else {
          error("Decorator '@" + decorator->name +
                "' is not valid for variable declarations");
        }
      }

      // Move attributes to the variable declaration
      for (auto& attribute : attributes) {
        // Validate attribute is applicable to variables
        if (is_attribute_valid_for_variable(attribute.get())) {
          var_decl->attributes.push_back(std::move(attribute));
        } else {
          error("Attribute '#[" + attribute->name +
                "]' is not valid for variable declarations");
        }
      }
      break;
    }

    case ast::NodeType::FUNCTION_DECL: {
      auto* func_decl = static_cast<ast::FunctionDeclNode*>(decl);

      // Move decorators to the function declaration
      for (auto& decorator : decorators) {
        if (is_decorator_valid_for_function(decorator.get())) {
          func_decl->decorators.push_back(std::move(decorator));
        } else {
          error("Decorator '@" + decorator->name +
                "' is not valid for function declarations");
        }
      }

      // Move attributes to the function declaration
      for (auto& attribute : attributes) {
        if (is_attribute_valid_for_function(attribute.get())) {
          func_decl->attributes.push_back(std::move(attribute));
        } else {
          error("Attribute '#[" + attribute->name +
                "]' is not valid for function declarations");
        }
      }
      break;
    }

    case ast::NodeType::CLASS_DECL: {
      auto* class_decl = static_cast<ast::ClassDeclNode*>(decl);

      // Move decorators to the class declaration
      for (auto& decorator : decorators) {
        if (is_decorator_valid_for_class(decorator.get())) {
          class_decl->decorators.push_back(std::move(decorator));
        } else {
          error("Decorator '@" + decorator->name +
                "' is not valid for class declarations");
        }
      }

      // Move attributes to the class declaration
      for (auto& attribute : attributes) {
        if (is_attribute_valid_for_class(attribute.get())) {
          class_decl->attributes.push_back(std::move(attribute));
        } else {
          error("Attribute '#[" + attribute->name +
                "]' is not valid for class declarations");
        }
      }
      break;
    }

    case ast::NodeType::ENUM_DECL: {
      auto* enum_decl = static_cast<ast::EnumDeclNode*>(decl);

      // Move decorators to the enum declaration
      for (auto& decorator : decorators) {
        if (is_decorator_valid_for_enum(decorator.get())) {
          enum_decl->decorators.push_back(std::move(decorator));
        } else {
          error("Decorator '@" + decorator->name +
                "' is not valid for enum declarations");
        }
      }

      // Move attributes to the enum declaration
      for (auto& attribute : attributes) {
        if (is_attribute_valid_for_enum(attribute.get())) {
          enum_decl->attributes.push_back(std::move(attribute));
        } else {
          error("Attribute '#[" + attribute->name +
                "]' is not valid for enum declarations");
        }
      }
      break;
    }

    case ast::NodeType::TRAIT_DECL: {
      auto* trait_decl = static_cast<ast::TraitDeclNode*>(decl);

      // Move decorators to the trait declaration
      for (auto& decorator : decorators) {
        if (is_decorator_valid_for_trait(decorator.get())) {
          trait_decl->decorators.push_back(std::move(decorator));
        } else {
          error("Decorator '@" + decorator->name +
                "' is not valid for trait declarations");
        }
      }

      // Move attributes to the trait declaration
      for (auto& attribute : attributes) {
        if (is_attribute_valid_for_trait(attribute.get())) {
          trait_decl->attributes.push_back(std::move(attribute));
        } else {
          error("Attribute '#[" + attribute->name +
                "]' is not valid for trait declarations");
        }
      }
      break;
    }

    default: {
      // For unsupported declaration types, store as annotations (fallback)
      for (size_t i = 0; i < decorators.size(); ++i) {
        if (decorators[i]) {
          decl->set_annotation("decorator_" + std::to_string(i),
                               decorators[i]->name);
        }
      }
      for (size_t i = 0; i < attributes.size(); ++i) {
        if (attributes[i]) {
          decl->set_annotation("attribute_" + std::to_string(i),
                               attributes[i]->name);
        }
      }
      break;
    }
  }

  // Clear the vectors since we've moved the contents
  decorators.clear();
  attributes.clear();
}

// ============================================================================
// Decorator and Attribute Validation
// ============================================================================

bool Parser::is_decorator_valid_for_variable(
    const ast::DecoratorNode* decorator) const {
  if (!decorator)
    return false;

  // Define valid decorators for variables
  static const std::unordered_set<std::string> valid_variable_decorators = {
      "deprecated",    // @deprecated - mark variable as deprecated
      "readonly",      // @readonly - make variable read-only
      "volatile",      // @volatile - prevent optimization
      "thread_local",  // @thread_local - thread-local storage
      "export",        // @export - export variable
      "inline",        // @inline - inline variable (C++17 style)
      "no_mangle",     // @no_mangle - prevent name mangling
      "align",         // @align(N) - specify alignment
      "section"        // @section("name") - place in specific section
  };

  return valid_variable_decorators.find(decorator->name) !=
         valid_variable_decorators.end();
}

bool Parser::is_decorator_valid_for_function(
    const ast::DecoratorNode* decorator) const {
  if (!decorator)
    return false;

  // Define valid decorators for functions
  static const std::unordered_set<std::string> valid_function_decorators = {
      "deprecated",  // @deprecated - mark function as deprecated
      "inline",      // @inline - suggest inlining
      "noinline",    // @noinline - prevent inlining
      "pure",        // @pure - function has no side effects
      "const",       // @const - function doesn't modify global state
      "noreturn",    // @noreturn - function never returns
      "export",      // @export - export function
      "extern",      // @extern - external linkage
      "no_mangle",   // @no_mangle - prevent name mangling
      "hot",         // @hot - optimize for frequent execution
      "cold",        // @cold - optimize for infrequent execution
      "target",      // @target("arch") - target specific architecture
      "optimize",    // @optimize("level") - optimization level
      "async",       // @async - asynchronous function
      "test",        // @test - unit test function
      "benchmark"    // @benchmark - benchmark function
  };

  return valid_function_decorators.find(decorator->name) !=
         valid_function_decorators.end();
}

bool Parser::is_decorator_valid_for_class(
    const ast::DecoratorNode* decorator) const {
  if (!decorator)
    return false;

  // Define valid decorators for classes
  static const std::unordered_set<std::string> valid_class_decorators = {
      "deprecated",    // @deprecated - mark class as deprecated
      "final",         // @final - prevent inheritance
      "abstract",      // @abstract - abstract class
      "export",        // @export - export class
      "packed",        // @packed - pack struct members
      "align",         // @align(N) - specify alignment
      "repr",          // @repr("C") - representation format
      "derive",        // @derive(Debug, Clone) - auto-derive traits
      "serializable",  // @serializable - enable serialization
      "thread_safe",   // @thread_safe - thread-safe class
      "immutable",     // @immutable - immutable class
      "singleton",     // @singleton - singleton pattern
      "component"      // @component - component class
  };

  return valid_class_decorators.find(decorator->name) !=
         valid_class_decorators.end();
}

bool Parser::is_decorator_valid_for_enum(
    const ast::DecoratorNode* decorator) const {
  if (!decorator)
    return false;

  // Define valid decorators for enums
  static const std::unordered_set<std::string> valid_enum_decorators = {
      "deprecated",     // @deprecated - mark enum as deprecated
      "export",         // @export - export enum
      "repr",           // @repr("u32") - underlying representation
      "derive",         // @derive(Debug, Clone) - auto-derive traits
      "flags",          // @flags - bitfield enum
      "exhaustive",     // @exhaustive - exhaustive pattern matching required
      "non_exhaustive"  // @non_exhaustive - allow adding variants
  };

  return valid_enum_decorators.find(decorator->name) !=
         valid_enum_decorators.end();
}

bool Parser::is_decorator_valid_for_trait(
    const ast::DecoratorNode* decorator) const {
  if (!decorator)
    return false;

  // Define valid decorators for traits
  static const std::unordered_set<std::string> valid_trait_decorators = {
      "deprecated",  // @deprecated - mark trait as deprecated
      "export",      // @export - export trait
      "marker",      // @marker - marker trait (no methods)
      "unsafe",      // @unsafe - unsafe trait
      "auto",        // @auto - auto trait
      "fundamental"  // @fundamental - fundamental trait
  };

  return valid_trait_decorators.find(decorator->name) !=
         valid_trait_decorators.end();
}

bool Parser::is_attribute_valid_for_variable(
    const ast::AttributeNode* attribute) const {
  if (!attribute)
    return false;

  // Define valid attributes for variables
  static const std::unordered_set<std::string> valid_variable_attributes = {
      "doc",           // #[doc = "documentation"]
      "cfg",           // #[cfg(feature = "name")]
      "allow",         // #[allow(unused_variables)]
      "warn",          // #[warn(deprecated)]
      "deny",          // #[deny(unsafe_code)]
      "forbid",        // #[forbid(unsafe_code)]
      "must_use",      // #[must_use]
      "link_name",     // #[link_name = "symbol"]
      "link_section",  // #[link_section = ".data"]
      "used",          // #[used] - prevent removal
      "no_debug"       // #[no_debug] - exclude from debug info
  };

  return valid_variable_attributes.find(attribute->name) !=
         valid_variable_attributes.end();
}

bool Parser::is_attribute_valid_for_function(
    const ast::AttributeNode* attribute) const {
  if (!attribute)
    return false;

  // Define valid attributes for functions
  static const std::unordered_set<std::string> valid_function_attributes = {
      "doc",             // #[doc = "documentation"]
      "cfg",             // #[cfg(target_os = "linux")]
      "allow",           // #[allow(unused_variables)]
      "warn",            // #[warn(deprecated)]
      "deny",            // #[deny(unsafe_code)]
      "forbid",          // #[forbid(unsafe_code)]
      "must_use",        // #[must_use]
      "deprecated",      // #[deprecated(since = "1.0")]
      "inline",          // #[inline(always)]
      "cold",            // #[cold]
      "hot",             // #[hot]
      "target_feature",  // #[target_feature(enable = "sse")]
      "link_name",       // #[link_name = "symbol"]
      "export_name",     // #[export_name = "symbol"]
      "no_mangle",       // #[no_mangle]
      "test",            // #[test]
      "bench",           // #[bench]
      "should_panic",    // #[should_panic]
      "ignore"           // #[ignore]
  };

  return valid_function_attributes.find(attribute->name) !=
         valid_function_attributes.end();
}

bool Parser::is_attribute_valid_for_class(
    const ast::AttributeNode* attribute) const {
  if (!attribute)
    return false;

  // Define valid attributes for classes
  static const std::unordered_set<std::string> valid_class_attributes = {
      "doc",            // #[doc = "documentation"]
      "cfg",            // #[cfg(feature = "serde")]
      "allow",          // #[allow(dead_code)]
      "warn",           // #[warn(missing_docs)]
      "deny",           // #[deny(unsafe_code)]
      "forbid",         // #[forbid(unsafe_code)]
      "derive",         // #[derive(Debug, Clone)]
      "repr",           // #[repr(C, packed)]
      "deprecated",     // #[deprecated]
      "must_use",       // #[must_use]
      "non_exhaustive"  // #[non_exhaustive]
  };

  return valid_class_attributes.find(attribute->name) !=
         valid_class_attributes.end();
}

bool Parser::is_attribute_valid_for_enum(
    const ast::AttributeNode* attribute) const {
  if (!attribute)
    return false;

  // Define valid attributes for enums
  static const std::unordered_set<std::string> valid_enum_attributes = {
      "doc",            // #[doc = "documentation"]
      "cfg",            // #[cfg(feature = "name")]
      "allow",          // #[allow(dead_code)]
      "warn",           // #[warn(missing_docs)]
      "deny",           // #[deny(unsafe_code)]
      "forbid",         // #[forbid(unsafe_code)]
      "derive",         // #[derive(Debug, Clone)]
      "repr",           // #[repr(u32)]
      "deprecated",     // #[deprecated]
      "must_use",       // #[must_use]
      "non_exhaustive"  // #[non_exhaustive]
  };

  return valid_enum_attributes.find(attribute->name) !=
         valid_enum_attributes.end();
}

bool Parser::is_attribute_valid_for_trait(
    const ast::AttributeNode* attribute) const {
  if (!attribute)
    return false;

  // Define valid attributes for traits
  static const std::unordered_set<std::string> valid_trait_attributes = {
      "doc",         // #[doc = "documentation"]
      "cfg",         // #[cfg(feature = "name")]
      "allow",       // #[allow(dead_code)]
      "warn",        // #[warn(missing_docs)]
      "deny",        // #[deny(unsafe_code)]
      "forbid",      // #[forbid(unsafe_code)]
      "deprecated",  // #[deprecated]
      "must_use",    // #[must_use]
      "marker",      // #[marker]
      "fundamental"  // #[fundamental]
  };

  return valid_trait_attributes.find(attribute->name) !=
         valid_trait_attributes.end();
}

// ============================================================================
// Helper Methods for Complex Declarations
// ============================================================================

std::unique_ptr<ast::Declaration> Parser::parse_class_member() {
  // Parse visibility modifier
  // Visibility parsing removed - not implemented in AST yet
  if (match(TokenType::PUBLIC)) {
    // Public member
  } else if (match(TokenType::PRIVATE)) {
    // Private member
  } else if (match(TokenType::PROTECTED)) {
    // Protected member
  }

  // Parse member type
  if (check(TokenType::FUNCTION) || check(TokenType::DEF)) {
    auto method = parse_function_declaration();
    // Set visibility on method
    // Function visibility would be set here if implemented
    // if (auto* func_decl = dynamic_cast<ast::FunctionDeclNode*>(member.get())) {
    //   func_decl->visibility = visibility;
    // }
    return method;
  } else if (check(TokenType::STATIC)) {
    advance();  // consume 'static'
    auto member = parse_class_member();
    // Mark as static
    if (auto* func_decl = dynamic_cast<ast::FunctionDeclNode*>(member.get())) {
      func_decl->is_static = true;
    }
    return member;
  } else {
    // Field declaration
    Token name_token = consume(TokenType::IDENTIFIER, "Expected member name");
    std::string name = std::get<std::string>(name_token.value);

    consume(TokenType::COLON, "Expected ':' after field name");
    auto field_type = parse_type();

    // Optional default value
    ast::ExpressionPtr default_value = nullptr;
    if (match(TokenType::ASSIGN)) {
      default_value = parse_expression();
    }

    auto field = std::make_unique<ast::VariableDeclNode>(
        ast::VariableKind::LET, name, name_token.position);
    field->declared_type = std::move(field_type);
    field->initializer = std::move(default_value);
    return std::unique_ptr<ast::Declaration>(field.release());
  }
}

std::unique_ptr<ast::Declaration> Parser::parse_trait_item() {
  // Minimal implementation: only parse function-like items for now.
  if (check(TokenType::FUNCTION) || check(TokenType::DEF)) {
    return parse_function_declaration();
  }
  error("Expected trait item");
  return nullptr;
}

std::unique_ptr<ast::Declaration> Parser::parse_impl_item() {
  // Minimal implementation: only parse function-like items for now.
  if (check(TokenType::FUNCTION) || check(TokenType::DEF)) {
    return parse_function_declaration();
  }
  error("Expected impl item");
  return nullptr;
}

// ============================================================================
// Advanced Pattern Parsing Implementation
// ============================================================================

ast::PatternPtr Parser::parse_tuple_pattern(const std::string& variant_name,
                                            Position pos) {
  // Parse tuple pattern: Variant(pattern1, pattern2, ...pattern_n)
  // or anonymous tuple: (pattern1, pattern2, ...pattern_n)

  auto tuple_elements = std::vector<ast::PatternPtr>{};

  // Parse tuple elements
  if (!check(TokenType::RPAREN)) {
    do {
      // Check for spread pattern: ...pattern
      bool is_spread = false;
      if (match(TokenType::SPREAD)) {
        is_spread = true;
      }

      auto element_pattern = parse_pattern();

      // If it's a spread pattern, wrap it appropriately
      if (is_spread) {
        // Create a dedicated SpreadPatternNode for better AST representation
        auto spread_pattern = std::make_unique<ast::SpreadPatternNode>(
            std::move(element_pattern), true, element_pattern->position);
        tuple_elements.push_back(std::move(spread_pattern));
      } else {
        tuple_elements.push_back(std::move(element_pattern));
      }

    } while (match(TokenType::COMMA));
  }

  consume(TokenType::RPAREN, "Expected ')' after tuple pattern");

  // Create appropriate pattern node based on whether we have a variant name
  if (!variant_name.empty()) {
    // Enum variant tuple pattern - use VariantPatternNode
    auto variant_pattern = std::make_unique<ast::VariantPatternNode>(
        variant_name, ast::VariantPatternKind::TUPLE, pos);

    variant_pattern->tuple_elements.reserve(tuple_elements.size());
    for (auto& elem : tuple_elements) {
      variant_pattern->tuple_elements.push_back(std::move(elem));
    }

    return std::move(variant_pattern);
  } else {
    // Anonymous tuple pattern - use TuplePatternNode
    auto tuple_pattern =
        std::make_unique<ast::TuplePatternNode>(std::nullopt, pos);
    tuple_pattern->elements.reserve(tuple_elements.size());

    for (auto& elem : tuple_elements) {
      tuple_pattern->elements.push_back(std::move(elem));
    }

    return std::move(tuple_pattern);
  }
}

ast::PatternPtr Parser::parse_array_pattern_internal(Position pos) {
  // Parse comprehensive array pattern: [pattern1, pattern2, ...rest, pattern3]

  auto array_pattern = std::make_unique<ast::ArrayPatternNode>(pos);

  if (!check(TokenType::RBRACKET)) {
    do {
      // Check for spread/rest pattern: ...pattern or ...
      if (match(TokenType::SPREAD)) {
        // Rest pattern found
        if (check(TokenType::RBRACKET)) {
          // Anonymous rest: [...]
          auto wildcard =
              std::make_unique<ast::WildcardPatternNode>(previous().position);
          auto spread_pattern = std::make_unique<ast::SpreadPatternNode>(
              std::move(wildcard), true, previous().position);
          array_pattern->elements.emplace_back(std::move(spread_pattern),
                                               false);
        } else if (check(TokenType::COMMA)) {
          // Anonymous rest in middle: [..., pattern]
          auto wildcard =
              std::make_unique<ast::WildcardPatternNode>(previous().position);
          auto spread_pattern = std::make_unique<ast::SpreadPatternNode>(
              std::move(wildcard), true, previous().position);
          array_pattern->elements.emplace_back(std::move(spread_pattern),
                                               false);
        } else {
          // Named rest: [...rest] or [...rest, pattern]
          auto rest_pattern = parse_pattern();
          auto spread_pattern = std::make_unique<ast::SpreadPatternNode>(
              std::move(rest_pattern), true, rest_pattern->position);
          array_pattern->elements.emplace_back(std::move(spread_pattern),
                                               false);
        }

        // After rest pattern, we can only have more elements, not another rest
        if (match(TokenType::COMMA) && !check(TokenType::RBRACKET)) {
          do {
            auto pattern = parse_pattern();
            array_pattern->elements.emplace_back(std::move(pattern), false);
          } while (match(TokenType::COMMA) && !check(TokenType::RBRACKET));
        }
        break;
      } else {
        // Regular pattern
        auto pattern = parse_pattern();
        array_pattern->elements.emplace_back(std::move(pattern), false);
      }
    } while (match(TokenType::COMMA) && !check(TokenType::RBRACKET));
  }

  consume(TokenType::RBRACKET, "Expected ']' after array pattern");
  return std::move(array_pattern);
}

ast::PatternPtr Parser::parse_tuple_pattern_internal(Position pos) {
  // Parse comprehensive tuple pattern: (pattern1, pattern2, ...rest, pattern3)
  // Supports spread elements, nested patterns, and empty tuples

  // Check for empty tuple: ()
  if (check(TokenType::RPAREN)) {
    consume(TokenType::RPAREN, "Expected ')' for empty tuple");
    auto empty_tuple =
        std::make_unique<ast::TuplePatternNode>(std::nullopt, pos);
    return std::move(empty_tuple);
  }

  auto tuple_elements = std::vector<ast::PatternPtr>{};
  bool has_rest = false;

  do {
    // Check for spread/rest pattern: ...pattern or ...
    if (match(TokenType::SPREAD)) {
      // Rest pattern found
      if (has_rest) {
        error("Multiple rest patterns not allowed in tuple");
        break;
      }
      has_rest = true;

      if (check(TokenType::RPAREN)) {
        // Anonymous rest: (...)
        auto wildcard =
            std::make_unique<ast::WildcardPatternNode>(previous().position);
        tuple_elements.push_back(std::move(wildcard));
      } else if (check(TokenType::COMMA)) {
        // Anonymous rest in middle: (..., pattern)
        auto wildcard =
            std::make_unique<ast::WildcardPatternNode>(previous().position);
        tuple_elements.push_back(std::move(wildcard));
      } else {
        // Named rest: (...rest) or (...rest, pattern)
        auto rest_pattern = parse_pattern();
        tuple_elements.push_back(std::move(rest_pattern));
      }

      // After rest pattern, we can only have more elements, not another rest
      if (match(TokenType::COMMA) && !check(TokenType::RPAREN)) {
        do {
          auto pattern = parse_pattern();
          tuple_elements.push_back(std::move(pattern));
        } while (match(TokenType::COMMA) && !check(TokenType::RPAREN));
      }
      break;
    } else {
      // Regular pattern
      auto pattern = parse_pattern();
      tuple_elements.push_back(std::move(pattern));
    }
  } while (match(TokenType::COMMA) && !check(TokenType::RPAREN));

  consume(TokenType::RPAREN, "Expected ')' after tuple pattern");

  // Create dedicated TuplePatternNode for proper AST representation
  auto tuple_pattern =
      std::make_unique<ast::TuplePatternNode>(std::nullopt, pos);
  tuple_pattern->elements.reserve(tuple_elements.size());

  for (auto& elem : tuple_elements) {
    tuple_pattern->elements.push_back(std::move(elem));
  }

  return std::move(tuple_pattern);
}

ast::PatternPtr Parser::parse_object_pattern_internal(
    const std::string& variant_name, Position pos) {
  // Parse comprehensive object pattern: { field1, field2: pattern, ...rest }
  // or enum variant: Variant { field1, field2: pattern, ...rest }

  auto object_pattern = std::make_unique<ast::ObjectPatternNode>(pos);

  if (!check(TokenType::RBRACE)) {
    do {
      // Check for rest pattern: ...rest or ...
      if (match(TokenType::SPREAD)) {
        // Rest pattern found
        if (object_pattern->has_rest) {
          error("Multiple rest patterns not allowed in object pattern");
          break;
        }
        object_pattern->has_rest = true;

        if (check(TokenType::RBRACE)) {
          // Anonymous rest: { field1, ... }
          object_pattern->rest_name = std::nullopt;
        } else if (check(TokenType::COMMA)) {
          // Anonymous rest in middle: { field1, ..., field2 }
          object_pattern->rest_name = std::nullopt;
        } else {
          // Named rest: { field1, ...rest } or { field1, ...rest, field2 }
          Token rest_token =
              consume(TokenType::IDENTIFIER, "Expected rest pattern name");
          object_pattern->rest_name = std::get<std::string>(rest_token.value);
        }

        // After rest pattern, we can continue with more fields
        if (match(TokenType::COMMA) && !check(TokenType::RBRACE)) {
          continue;
        }
        break;
      } else {
        // Regular field pattern
        Token field_token =
            consume(TokenType::IDENTIFIER, "Expected field name");
        std::string field_name = std::get<std::string>(field_token.value);

        if (match(TokenType::COLON)) {
          // Explicit pattern: field: pattern
          auto field_pattern = parse_pattern();
          object_pattern->properties.emplace_back(
              field_name, std::move(field_pattern), false);
        } else {
          // Shorthand: field (equivalent to field: field)
          auto identifier_pattern =
              std::make_unique<ast::IdentifierPatternNode>(
                  field_name, field_token.position);
          object_pattern->properties.emplace_back(
              field_name, std::move(identifier_pattern), false);
        }
      }
    } while (match(TokenType::COMMA) && !check(TokenType::RBRACE));
  }

  consume(TokenType::RBRACE, "Expected '}' after object pattern");

  // If we have a variant name, create a dedicated VariantPatternNode
  if (!variant_name.empty()) {
    auto variant_pattern = std::make_unique<ast::VariantPatternNode>(
        variant_name, ast::VariantPatternKind::STRUCT, pos);

    // Move object pattern data to variant pattern
    variant_pattern->struct_fields = std::move(object_pattern->properties);
    variant_pattern->has_rest = object_pattern->has_rest;
    variant_pattern->rest_name = object_pattern->rest_name;

    return std::move(variant_pattern);
  }

  return std::move(object_pattern);
}

// ============================================================================
// Decorator and Attribute Argument Parsing
// ============================================================================

std::vector<ast::ExpressionPtr> Parser::parse_decorator_arguments() {
  // Parse decorator arguments: @decorator(arg1, arg2, key=value, ...)

  std::vector<ast::ExpressionPtr> arguments;

  if (!check(TokenType::RPAREN)) {
    do {
      // Parse argument expression
      auto arg_expr = parse_expression();
      arguments.push_back(std::move(arg_expr));
    } while (match(TokenType::COMMA));
  }

  consume(TokenType::RPAREN, "Expected ')' after decorator arguments");

  return arguments;
}

std::vector<ast::ExpressionPtr> Parser::parse_attribute_parameters() {
  // Parse attribute parameters: #[attribute(param1, param2, key=value, ...)]

  std::vector<ast::ExpressionPtr> parameters;

  if (!check(TokenType::RPAREN)) {
    do {
      // Check for named parameter: key = value
      if (check(TokenType::IDENTIFIER) &&
          peek_next().type == TokenType::ASSIGN) {
        // Named parameter
        Token key_token = advance();
        std::string key = std::get<std::string>(key_token.value);

        consume(TokenType::ASSIGN, "Expected '=' after parameter name");

        auto value_expr = parse_expression();

        // Create assignment expression for named parameter
        ast::ExpressionPtr key_expr =
            std::make_unique<ast::IdentifierNode>(key, key_token.position);
        auto assignment = std::make_unique<ast::AssignmentNode>(
            ast::AssignmentOperator::ASSIGN, std::move(key_expr),
            std::move(value_expr), key_token.position);

        parameters.push_back(std::move(assignment));
      } else {
        // Positional parameter
        auto param_expr = parse_expression();
        parameters.push_back(std::move(param_expr));
      }
    } while (match(TokenType::COMMA));
  }

  consume(TokenType::RPAREN, "Expected ')' after attribute parameters");

  return parameters;
}

// ============================================================================
// Pattern Parsing Helper Methods
// ============================================================================

bool Parser::is_potential_unit_variant(const std::string& name) const {
  // Legacy method - use analyze_potential_variant for more comprehensive analysis
  return analyze_potential_variant(name, Position{}).is_variant;
}

Parser::VariantAnalysisResult Parser::analyze_potential_variant(
    const std::string& name, Position pos) const {
  VariantAnalysisResult result = {false, "", {}, false};

  if (name.empty())
    return result;

  // Multi-layered analysis for variant detection

  // 1. Syntactic Analysis - naming conventions
  bool follows_variant_convention = false;
  if (std::isupper(name[0])) {
    follows_variant_convention = true;
  }

  // 2. Known Standard Library Variants
  static const std::unordered_map<std::string, std::string> stdlib_variants = {
      {"Some", "Option"},
      {"None", "Option"},
      {"Ok", "Result"},
      {"Err", "Result"},
      {"Success", "Result"},
      {"Failure", "Result"},
      {"True", "Bool"},
      {"False", "Bool"},
      {"Active", "Status"},
      {"Inactive", "Status"},
      {"Enabled", "State"},
      {"Disabled", "State"},
      {"Open", "ConnectionState"},
      {"Closed", "ConnectionState"},
      {"Connected", "NetworkState"},
      {"Disconnected", "NetworkState"},
      {"Ready", "ProcessState"},
      {"Pending", "ProcessState"},
      {"Complete", "ProcessState"},
      {"Error", "ProcessState"}};

  auto stdlib_it = stdlib_variants.find(name);
  if (stdlib_it != stdlib_variants.end()) {
    result.is_variant = true;
    result.enum_type = stdlib_it->second;
    result.requires_semantic_check = false;  // Known stdlib variants
    return result;
  }

  // 3. Contextual Analysis - look at surrounding code patterns
  bool in_match_context = is_in_match_pattern_context();
  bool follows_enum_pattern = follows_variant_convention && in_match_context;

  // 4. Pattern Analysis - check for enum-like patterns in current scope
  bool has_enum_siblings = has_potential_enum_siblings(name);

  // 5. Type System Integration (when available)
  // In a complete implementation, we would check:
  // - Symbol table for enum definitions
  // - Import statements for enum types
  // - Type annotations in current scope

  // Decision logic
  if (follows_enum_pattern || has_enum_siblings) {
    result.is_variant = true;
    result.requires_semantic_check = true;  // Need semantic analysis to confirm
  } else if (follows_variant_convention && is_likely_variant_context()) {
    result.is_variant = true;
    result.requires_semantic_check = true;
  }

  return result;
}

bool Parser::is_in_match_pattern_context() const {
  // Check if we're currently parsing within a match statement
  // This is a simplified check - in a complete implementation,
  // we would maintain a parsing context stack

  // Look back in the token stream for recent 'match' keyword
  for (size_t i = (current > 10 ? current - 10 : 0); i < current; i++) {
    if (i < tokens.size() && tokens[i].type == TokenType::MATCH) {
      return true;
    }
  }
  return false;
}

bool Parser::has_potential_enum_siblings(const std::string& name) const {
  // Check if there are other identifiers in the current context
  // that look like enum variants (suggesting this might be one too)

  int variant_like_count = 0;
  size_t start = (current > 20 ? current - 20 : 0);
  size_t end = std::min(tokens.size(), current + 20);
  for (size_t i = start; i < end; i++) {
    if (i != current && tokens[i].type == TokenType::IDENTIFIER) {
      std::string other_name = std::get<std::string>(tokens[i].value);
      if (!other_name.empty() && std::isupper(other_name[0])) {
        variant_like_count++;
      }
    }
  }

  return variant_like_count >= 2;  // Multiple PascalCase identifiers nearby
}

bool Parser::is_likely_variant_context() const {
  // Additional contextual clues that suggest we're dealing with variants

  // Check for common variant-related keywords nearby
  static const std::unordered_set<TokenType> variant_keywords = {
      TokenType::MATCH, TokenType::IF};

  size_t start = (current > 5 ? current - 5 : 0);
  size_t end = std::min(tokens.size(), current + 5);
  for (size_t i = start; i < end; i++) {
    if (variant_keywords.count(tokens[i].type)) {
      return true;
    }
  }

  return false;
}

}  // namespace sivert
