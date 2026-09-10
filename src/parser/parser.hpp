#pragma once
#include <memory>
#include <stack>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
#include "../lexer/lexer.hpp"
#include "ast/ast.hpp"
#include "ast/declarations.hpp"
#include "ast/expressions.hpp"
#include "ast/statements.hpp"

namespace sivert {

// PARSER EXCEPTIONS

class ParseError : public std::runtime_error {
 public:
  Position position;

  ParseError(const std::string& message, Position pos)
      : std::runtime_error(message), position(pos) {}

  std::string format_error() const;
};

class SyntaxError : public ParseError {
 public:
  TokenType expected;
  TokenType actual;

  SyntaxError(const std::string& message, Position pos, TokenType exp,
              TokenType act)
      : ParseError(message, pos), expected(exp), actual(act) {}
};

// PARSER CONFIGURATION

struct ParserConfig {
  bool allow_top_level_expressions = true;
  bool require_semicolons = false;
  bool allow_python_style_indentation = true;
  bool strict_typing = false;
  bool enable_async_await = true;
  bool enable_pattern_matching = true;
  bool enable_generics = true;
  bool enable_traits = true;
  bool enable_operator_overloading = true;
  size_t max_recursion_depth = 500;
  size_t max_errors = 100;
};

// OPERATOR PRECEDENCE

enum class Precedence {
  NONE,
  ASSIGNMENT,     // =, +=, -=, etc.
  NULL_COALESCE,  // ??
  LOGICAL_OR,     // ||
  LOGICAL_AND,    // &&
  PIPE,           // |>
  EQUALITY,       // ==, !=
  COMPARISON,     // <, >, <=, >=
  RANGE,          // .., ..<
  TERM,           // +, -
  FACTOR,         // *, /, %
  POWER,          // **
  UNARY,          // !, -, +, typeof, await
  CALL,           // (), [], .
  PRIMARY
};

// PARSER STATE

struct ParseState {
  size_t recursion_depth = 0;
  bool in_function = false;
  bool in_class = false;
  bool in_loop = false;
  bool in_async_context = false;
  bool allow_await = false;
  std::stack<std::string> label_stack;
  std::unordered_map<std::string, bool> declared_variables;
};

// MAIN PARSER CLASS

class Parser {
 private:
  std::vector<Token> tokens;
  size_t current;
  mutable std::vector<ParseError> errors;
  ParserConfig config;
  ParseState state;

  // Indentation handling for syntax
  std::stack<size_t> indent_stack;
  bool at_line_start;

  // Error recovery
  mutable bool panic_mode;

 public:
  // Constructors
  explicit Parser(std::vector<Token> tokens,
                  ParserConfig config = ParserConfig{});
  explicit Parser(const std::string& source,
                  const std::string& filename = "<input>",
                  ParserConfig config = ParserConfig{});

  // Main parsing interface
  std::unique_ptr<ast::Program> parse();
  std::unique_ptr<ast::Expression> parse_expression();
  std::unique_ptr<ast::Statement> parse_statement();

  // Error handling
  const std::vector<ParseError>& get_errors() const { return errors; }
  bool has_errors() const { return !errors.empty(); }
  void clear_errors() { errors.clear(); }

  // Utility methods
  void reset();
  void set_config(const ParserConfig& new_config) { config = new_config; }
  const ParserConfig& get_config() const { return config; }

 private:
  // CORE PARSING METHODS

  // Token management
  const Token& peek() const;
  const Token& peek_next() const;
  const Token& previous() const;
  Token advance();
  bool is_at_end() const;
  bool check(TokenType type) const;
  bool match(TokenType type);
  bool match(std::initializer_list<TokenType> types);
  Token consume(TokenType type, const std::string& message);

  // Error handling and recovery
  void error(const std::string& message) const;
  void error_at_token(const Token& token, const std::string& message) const;
  void synchronize();
  bool should_continue_parsing() const;

  // Safe token value access. Instead of throwing std::bad_variant_access when a
  // token (e.g. an INVALID token created from an anonymous source) does not
  // hold a string value, these helpers throw a recoverable ParseError with a
  // useful diagnostic, or fall back to the lexeme when available.
  const std::string& string_value(const Token& token) const;
  std::string string_value_copy(const Token& token) const;

  // Recursion depth management
  void enter_recursion();
  void exit_recursion();

  // RAII guard that increments the recursion counter on construction and
  // decrements it on destruction, so that every nested expression/declaration
  // parser call is protected against unbounded native stack recursion.
  class RecursionGuard {
  public:
    explicit RecursionGuard(Parser& parser) : parser_(parser) {
      parser_.enter_recursion();
    }
    ~RecursionGuard() { parser_.exit_recursion(); }

    RecursionGuard(const RecursionGuard&) = delete;
    RecursionGuard& operator=(const RecursionGuard&) = delete;

  private:
    Parser& parser_;
  };

  // PROGRAM AND DECLARATION PARSING

  std::unique_ptr<ast::Program> parse_program();
  ast::DeclarationPtr parse_declaration();
  ast::DeclarationPtr parse_top_level_declaration();

  // Variable declarations
  ast::DeclarationPtr parse_variable_declaration();
  ast::DeclarationPtr parse_let_declaration();
  ast::DeclarationPtr parse_const_declaration();
  ast::DeclarationPtr parse_var_declaration();
  ast::DeclarationPtr parse_auto_declaration();

  // Function declarations
  ast::DeclarationPtr parse_function_declaration(bool is_extern = false);
  ast::DeclarationPtr parse_def_declaration();
  ast::DeclarationPtr parse_method_declaration();
  ast::DeclarationPtr parse_constructor_declaration();
  ast::DeclarationPtr parse_operator_declaration();

  // Class-like declarations
  ast::DeclarationPtr parse_class_declaration();
  ast::DeclarationPtr parse_struct_declaration();
  ast::DeclarationPtr parse_interface_declaration();
  ast::DeclarationPtr parse_enum_declaration();
  ast::DeclarationPtr parse_trait_declaration();
  ast::DeclarationPtr parse_impl_declaration();

  // Module system
  ast::DeclarationPtr parse_import_declaration();
  ast::DeclarationPtr parse_export_declaration();
  ast::DeclarationPtr parse_module_declaration();

  // STATEMENT PARSING

  ast::StatementPtr parse_statement_internal();
  ast::StatementPtr parse_block_statement();
  ast::StatementPtr parse_expression_statement();

  // Control flow
  ast::StatementPtr parse_if_statement();
  ast::StatementPtr parse_unless_statement();
  ast::StatementPtr parse_for_statement();
  ast::StatementPtr parse_while_statement();
  ast::StatementPtr parse_loop_statement();
  ast::StatementPtr parse_match_statement();

  // Error handling
  ast::StatementPtr parse_try_statement();

  // Jump statements
  ast::StatementPtr parse_return_statement();
  ast::StatementPtr parse_break_statement();
  ast::StatementPtr parse_continue_statement();
  ast::StatementPtr parse_throw_statement();

  // EXPRESSION PARSING

  ast::ExpressionPtr parse_expression_internal();
  ast::ExpressionPtr parse_assignment();
  ast::ExpressionPtr parse_ternary();
  ast::ExpressionPtr parse_binary_expression(Precedence min_precedence);
  ast::ExpressionPtr parse_unary();
  ast::ExpressionPtr parse_postfix();
  ast::ExpressionPtr parse_call();
  ast::ExpressionPtr parse_primary();

  // Specific expression types
  ast::ExpressionPtr parse_lambda();
  ast::ExpressionPtr parse_array_literal();
  ast::ExpressionPtr parse_object_literal();
  ast::ExpressionPtr parse_string_literal();
  ast::ExpressionPtr parse_interpolated_string();
  ast::ExpressionPtr parse_regex_literal();
  ast::ExpressionPtr parse_range_expression();

  // Member access and calls
  ast::ExpressionPtr finish_call(ast::ExpressionPtr callee);
  ast::ExpressionPtr parse_member_access(ast::ExpressionPtr object);
  ast::ExpressionPtr parse_index_access(ast::ExpressionPtr object);
  std::vector<ast::Argument> parse_argument_list();

  // TYPE PARSING

  ast::TypeNodePtr parse_type();
  ast::TypeNodePtr parse_type_annotation();
  ast::TypeNodePtr parse_primary_type();
  ast::TypeNodePtr parse_array_type();
  ast::TypeNodePtr parse_function_type();
  ast::TypeNodePtr parse_generic_type();
  ast::TypeNodePtr parse_optional_type();
  ast::TypeNodePtr parse_union_type();
  ast::TypeNodePtr parse_intersection_type();

  // Generic type parameters
  std::vector<std::unique_ptr<ast::TypeParameterNode>>
  parse_type_parameter_list();
  std::unique_ptr<ast::TypeParameterNode> parse_type_parameter();
  std::vector<std::unique_ptr<ast::ConstraintNode>> parse_where_clause();

  // Helper methods for complex declarations
  std::unique_ptr<ast::Declaration> parse_class_member();
  std::unique_ptr<ast::Declaration> parse_trait_item();
  std::unique_ptr<ast::Declaration> parse_impl_item();

  // Decorator and attribute parsing helpers
  std::vector<ast::ExpressionPtr> parse_decorator_arguments();
  std::vector<ast::ExpressionPtr> parse_attribute_parameters();

  // Pattern parsing helpers
  struct VariantAnalysisResult {
    bool is_variant;
    std::string enum_type;
    std::vector<std::string> associated_types;
    bool requires_semantic_check;
  };
  
  bool is_potential_unit_variant(const std::string& name) const;
  VariantAnalysisResult analyze_potential_variant(const std::string& name, Position pos) const;
  
  // Contextual analysis helpers
  bool is_in_match_pattern_context() const;
  bool has_potential_enum_siblings(const std::string& name) const;
  bool is_likely_variant_context() const;

  // PATTERN PARSING

  ast::PatternPtr parse_pattern();
  ast::PatternPtr parse_or_pattern();
  ast::PatternPtr parse_primary_pattern();
  ast::PatternPtr parse_literal_pattern();
  ast::PatternPtr parse_identifier_pattern();
  ast::PatternPtr parse_wildcard_pattern();
  ast::PatternPtr parse_array_pattern();
  ast::PatternPtr parse_object_pattern();
  ast::PatternPtr parse_guard_pattern(ast::PatternPtr base_pattern);
  ast::PatternPtr parse_range_pattern();
  ast::PatternPtr parse_tuple_pattern(const std::string& variant_name,
                                      Position pos);
  ast::PatternPtr parse_array_pattern_internal(Position pos);
  ast::PatternPtr parse_object_pattern_internal(const std::string& variant_name,
                                                Position pos);
  ast::PatternPtr parse_tuple_pattern_internal(Position pos);

  // Match arms
  std::vector<ast::MatchArm> parse_match_arms();
  ast::MatchArm parse_match_arm();

  // HELPER PARSING METHODS

  // Parameter and argument parsing
  std::vector<std::unique_ptr<ast::ParameterNode>> parse_parameter_list();
  std::unique_ptr<ast::ParameterNode> parse_parameter();
  std::vector<std::unique_ptr<ast::ArgumentNode>> parse_argument_list_nodes();
  std::unique_ptr<ast::ArgumentNode> parse_argument();

  // Decorators and attributes
  std::vector<std::unique_ptr<ast::DecoratorNode>> parse_decorators();
  std::unique_ptr<ast::DecoratorNode> parse_decorator();
  std::vector<std::unique_ptr<ast::AttributeNode>> parse_attributes();
  std::unique_ptr<ast::AttributeNode> parse_attribute();

  // Access modifiers and other keywords
  ast::AccessModifier parse_access_modifier();
  bool parse_static_modifier();
  bool parse_async_modifier();
  bool parse_virtual_modifier();
  bool parse_override_modifier();
  bool parse_final_modifier();
  bool parse_abstract_modifier();

  // Import/Export specifiers
  std::vector<ast::ImportSpecifier> parse_import_specifiers();
  std::vector<ast::ExportSpecifier> parse_export_specifiers();

  // PRECEDENCE AND OPERATOR UTILITIES

  Precedence get_precedence(TokenType type) const;
  ast::BinaryOperator token_to_binary_operator(TokenType type) const;
  ast::UnaryOperator token_to_unary_operator(TokenType type) const;
  ast::AssignmentOperator token_to_assignment_operator(TokenType type) const;

  bool is_assignment_operator(TokenType type) const;
  bool is_binary_operator(TokenType type) const;
  bool is_unary_operator(TokenType type) const;
  bool is_postfix_operator(TokenType type) const;

  // INDENTATION HANDLING

  void handle_indentation();
  bool expect_indent();
  bool expect_dedent();
  void skip_newlines();
  bool at_statement_boundary() const;

  // SEMANTIC HELPERS

  bool is_type_keyword(TokenType type) const;
  bool is_declaration_start(TokenType type) const;
  bool is_statement_start(TokenType type) const;
  bool is_expression_start(TokenType type) const;
  bool can_start_pattern(TokenType type) const;

  // Variable scope management
  void declare_variable(const std::string& name);
  bool is_variable_declared(const std::string& name) const;

  // Decorator and attribute attachment
  void attach_decorators_and_attributes(
      ast::Declaration* decl,
      std::vector<std::unique_ptr<ast::DecoratorNode>>& decorators,
      std::vector<std::unique_ptr<ast::AttributeNode>>& attributes);

  // Decorator validation methods
  bool is_decorator_valid_for_variable(
      const ast::DecoratorNode* decorator) const;
  bool is_decorator_valid_for_function(
      const ast::DecoratorNode* decorator) const;
  bool is_decorator_valid_for_class(const ast::DecoratorNode* decorator) const;
  bool is_decorator_valid_for_enum(const ast::DecoratorNode* decorator) const;
  bool is_decorator_valid_for_trait(const ast::DecoratorNode* decorator) const;

  // Attribute validation methods
  bool is_attribute_valid_for_variable(
      const ast::AttributeNode* attribute) const;
  bool is_attribute_valid_for_function(
      const ast::AttributeNode* attribute) const;
  bool is_attribute_valid_for_class(const ast::AttributeNode* attribute) const;
  bool is_attribute_valid_for_enum(const ast::AttributeNode* attribute) const;
  bool is_attribute_valid_for_trait(const ast::AttributeNode* attribute) const;

  // UTILITY METHODS

  std::string token_to_string(const Token& token) const;
  Position get_current_position() const;

  // String parsing helpers
  std::string parse_string_content(const std::string& content);
  std::vector<ast::ExpressionPtr> parse_string_interpolations(
      const std::vector<Token>& interpolation_tokens);
};

// UTILITY FUNCTIONS

// High-level parsing functions
std::unique_ptr<ast::Program> parse_file(const std::string& filename,
                                         ParserConfig config = ParserConfig{});
std::unique_ptr<ast::Program> parse_string(
    const std::string& source, const std::string& filename = "<input>",
    ParserConfig config = ParserConfig{});
std::unique_ptr<ast::Expression> parse_expression_string(
    const std::string& source, ParserConfig config = ParserConfig{});

// Error formatting
std::string format_parse_errors(const std::vector<ParseError>& errors,
                                const std::string& source);

}  // namespace sivert
