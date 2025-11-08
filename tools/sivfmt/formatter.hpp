#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>
#include "../../src/lexer/lexer.hpp"
#include "../../src/parser/ast/ast.hpp"

namespace sivert::formatter {

// Formatting configuration
struct FormattingOptions {
  // Indentation
  int indent_size = 4;
  bool use_tabs = false;
  int tab_size = 4;

  // Line length
  int max_line_length = 100;
  bool wrap_long_lines = true;

  // Spacing
  bool space_before_paren = false;
  bool space_after_comma = true;
  bool space_around_operators = true;
  bool space_before_brace = true;
  bool space_after_semicolon = true;

  // Braces
  enum class BraceStyle {
    SAME_LINE,  // if (condition) {
    NEW_LINE,   // if (condition)
                // {
    GNU_STYLE   // if (condition)
                //   {
  };
  BraceStyle brace_style = BraceStyle::SAME_LINE;
  bool brace_on_new_line_for_functions = false;

  // Alignment
  bool align_parameters = true;
  bool align_arguments = true;
  bool align_array_elements = true;
  bool align_struct_fields = true;

  // Blank lines
  int blank_lines_before_function = 1;
  int blank_lines_before_struct = 1;
  int blank_lines_before_enum = 1;
  int blank_lines_before_trait = 1;
  int max_blank_lines = 2;

  // Comments
  bool format_comments = true;
  bool preserve_comment_spacing = false;
  int comment_column = 40;

  // Imports
  bool sort_imports = true;
  bool group_imports = true;
  bool remove_unused_imports = false;

  // Advanced
  bool format_strings = false;
  bool normalize_whitespace = true;
  bool remove_trailing_whitespace = true;
  bool ensure_newline_at_eof = true;
};

// Formatting context
struct FormattingContext {
  int current_indent_level = 0;
  int current_line = 1;
  int current_column = 1;
  bool in_function_parameters = false;
  bool in_function_arguments = false;
  bool in_array_literal = false;
  bool in_struct_literal = false;
  bool suppress_newlines = false;
  std::string current_function_name;
};

// Formatted output
struct FormattedOutput {
  std::string content;
  std::vector<std::string> warnings;
  std::vector<std::string> errors;
  bool success = true;

  struct Statistics {
    int lines_formatted = 0;
    int lines_changed = 0;
    int indentation_fixes = 0;
    int spacing_fixes = 0;
    int brace_fixes = 0;
    int comment_fixes = 0;
  } stats;
};

class CodeFormatter {
 public:
  explicit CodeFormatter(
      const FormattingOptions& options = FormattingOptions{});

  // Main formatting methods
  FormattedOutput format_code(const std::string& source_code);
  FormattedOutput format_file(const std::string& file_path);
  FormattedOutput format_range(const std::string& source_code, int start_line,
                               int end_line);

  // Configuration
  void set_options(const FormattingOptions& options);
  const FormattingOptions& get_options() const;

  // Load configuration from file
  bool load_config(const std::string& config_path);
  void save_config(const std::string& config_path) const;

  // Validation
  bool validate_syntax(const std::string& source_code);
  std::vector<std::string> check_style_violations(
      const std::string& source_code);

 private:
  FormattingOptions options_;
  FormattingContext context_;

  // Core formatting methods
  std::string format_ast(const ast::Program& program);
  std::string format_declaration(const ast::Declaration& decl);
  std::string format_statement(const ast::Statement& stmt);
  std::string format_expression(const ast::Expression& expr);

  // Specific node formatters
  std::string format_function_declaration(const ast::FunctionDeclNode& func);
  std::string format_struct_declaration(const ast::StructDeclNode& struct_decl);
  std::string format_enum_declaration(const ast::EnumDeclNode& enum_decl);
  std::string format_trait_declaration(const ast::TraitDeclNode& trait_decl);
  std::string format_impl_declaration(const ast::ImplDeclNode& impl_decl);

  std::string format_if_statement(const ast::IfStmtNode& if_stmt);
  std::string format_while_statement(const ast::WhileStmtNode& while_stmt);
  std::string format_for_statement(const ast::ForStmtNode& for_stmt);
  std::string format_match_statement(const ast::MatchStmtNode& match_stmt);
  std::string format_block_statement(const ast::BlockStmtNode& block);

  std::string format_binary_expression(const ast::BinaryOpNode& binary);
  std::string format_unary_expression(const ast::UnaryOpNode& unary);
  std::string format_call_expression(const ast::CallNode& call);
  std::string format_array_literal(const ast::ArrayLiteralNode& array);
  std::string format_struct_literal(const ast::ObjectLiteralNode& struct_lit);

  // Utility methods
  std::string get_indent() const;
  std::string get_indent(int level) const;
  void increase_indent();
  void decrease_indent();

  std::string format_parameter_list(
      const std::vector<std::unique_ptr<ast::ParameterNode>>& params);
  std::string format_argument_list(
      const std::vector<std::shared_ptr<ast::Expression>>& args);
  std::string format_type_annotation(const ast::TypeNode& type);

  // Line and spacing management
  std::string ensure_blank_lines(int count);
  std::string wrap_line_if_needed(const std::string& line);
  std::string normalize_spacing(const std::string& text);
  std::string remove_trailing_whitespace(const std::string& text);
  int count_lines(const std::string& text);
  int calculate_changed_lines(const std::string& original,
                              const std::string& formatted);

  // Comment formatting
  std::string format_comments(const std::vector<std::string>& comments);
  std::string format_inline_comment(const std::string& comment);
  std::string format_block_comment(const std::string& comment);

  // Import formatting
  std::string format_imports(const ast::Program& program);
};

// Style checker for linting
class StyleChecker {
 public:
  explicit StyleChecker(const FormattingOptions& options);

  struct StyleViolation {
    int line;
    int column;
    std::string rule_name;
    std::string message;
    std::string severity;  // "error", "warning", "info"
    std::optional<std::string> suggestion;
  };

  std::vector<StyleViolation> check_style(const std::string& source_code);
  std::vector<StyleViolation> check_ast(const ast::Program& program);

 private:
  FormattingOptions options_;

  // Style rule checkers
  std::vector<StyleViolation> check_declaration(const ast::Declaration& decl);
  std::vector<StyleViolation> check_statement(const ast::Statement& stmt);
  std::vector<StyleViolation> check_indentation(const std::string& source_code);
  std::vector<StyleViolation> check_line_length(const std::string& source_code);
  std::vector<StyleViolation> check_spacing(const std::string& source_code);
  std::vector<StyleViolation> check_brace_style(const std::string& source_code);
  std::vector<StyleViolation> check_naming_conventions(
      const ast::ASTNode& node);
  std::vector<StyleViolation> check_comment_style(
      const std::string& source_code);

  // Naming convention helpers
  bool is_snake_case(const std::string& name);
  bool is_pascal_case(const std::string& name);
  bool is_screaming_snake_case(const std::string& name);
  std::string to_snake_case(const std::string& name);
  std::string to_pascal_case(const std::string& name);
};

// Configuration management
class ConfigManager {
 public:
  static std::optional<FormattingOptions> load_from_file(
      const std::string& file_path);
  static bool save_to_file(const FormattingOptions& options,
                           const std::string& file_path);

  static std::optional<FormattingOptions> find_config(
      const std::string& source_file_path);
  static std::optional<FormattingOptions> find_local_config();
  static std::string get_default_config_path();

  // Predefined styles
  static FormattingOptions get_default_style();
  static FormattingOptions get_google_style();
  static FormattingOptions get_mozilla_style();
  static FormattingOptions get_webkit_style();
  static FormattingOptions get_microsoft_style();

 private:
  static std::vector<std::string> get_config_search_paths(
      const std::string& source_file_path);
  static std::optional<FormattingOptions> parse_json_config(
      const std::string& content);
  static std::optional<FormattingOptions> parse_toml_config(
      const std::string& content);
  static std::string trim(const std::string& str);
};

// Command-line interface
class FormatterCLI {
 public:
  struct CLIOptions {
    std::vector<std::string> input_files;
    std::string output_file;
    std::string config_file;
    std::string style = "default";
    bool in_place = false;
    bool check_only = false;
    bool verbose = false;
    bool recursive = false;
    std::vector<std::string> exclude_patterns;
    bool show_stats = false;
    bool diff_mode = false;
    bool use_stdin = false;
  };

  static int run(int argc, char* argv[]);
  static CLIOptions parse_arguments(int argc, char* argv[]);
  static void print_help();
  static void print_version();

 private:
  static int format_files(const CLIOptions& options);
  static int check_files(const CLIOptions& options);
  static bool format_recursive(const std::string& path,
                               const CLIOptions& options);
  static int format_single_file(const std::string& path,
                                const CLIOptions& options);
  static bool check_single_file(const std::string& path,
                                const CLIOptions& options);
  static FormattingOptions load_style(const CLIOptions& options);
  static void print_statistics(const FormattedOutput::Statistics& stats);
  static void print_diff(const std::string& original,
                         const std::string& formatted);
};

// Integration with build systems
class BuildIntegration {
 public:
  // Generate format check for CI/CD
  static std::string generate_ci_script(const std::string& build_system);

  // Pre-commit hook
  static std::string generate_pre_commit_hook();

  // IDE integration files
  static void generate_vscode_settings(const std::string& project_path,
                                       const FormattingOptions& options);
  static void generate_clion_settings(const std::string& project_path,
                                      const FormattingOptions& options);
};

}  // namespace sivert::formatter
