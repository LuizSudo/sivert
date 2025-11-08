#include "formatter.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>
#include "../../src/parser/parser.hpp"

namespace sivert::formatter {

// CodeFormatter Implementation
CodeFormatter::CodeFormatter(const FormattingOptions& options)
    : options_(options) {}

FormattedOutput CodeFormatter::format_code(const std::string& source_code) {
  FormattedOutput output;

  try {
    // Validate syntax first
    if (!validate_syntax(source_code)) {
      output.success = false;
      output.errors.push_back("Syntax errors found in source code");
      return output;
    }

    // Parse the source code
    sivert::Lexer lexer(source_code);
    auto tokens = lexer.tokenize();

    sivert::Parser parser(tokens);
    auto ast = parser.parse();

    // Reset formatting context
    context_ = FormattingContext{};

    // Format the AST
    output.content = format_ast(*ast);

    // Post-processing
    if (options_.normalize_whitespace) {
      output.content = normalize_spacing(output.content);
    }

    if (options_.remove_trailing_whitespace) {
      output.content = remove_trailing_whitespace(output.content);
    }

    if (options_.ensure_newline_at_eof && !output.content.empty() &&
        output.content.back() != '\n') {
      output.content += '\n';
    }

    // Calculate statistics
    output.stats.lines_formatted = count_lines(output.content);
    output.stats.lines_changed =
        calculate_changed_lines(source_code, output.content);

    output.success = true;

  } catch (const std::exception& e) {
    output.success = false;
    output.errors.push_back("Formatting error: " + std::string(e.what()));
  }

  return output;
}

// --- Core formatting primitives (statements, expressions, types) ---

std::string CodeFormatter::format_statement(const ast::Statement& stmt) {
  // Try to dispatch to specific statement formatters based on type
  if (auto if_stmt = dynamic_cast<const ast::IfStmtNode*>(&stmt)) {
    return format_if_statement(*if_stmt);
  } else if (auto while_stmt = dynamic_cast<const ast::WhileStmtNode*>(&stmt)) {
    return format_while_statement(*while_stmt);
  } else if (auto for_stmt = dynamic_cast<const ast::ForStmtNode*>(&stmt)) {
    return format_for_statement(*for_stmt);
  } else if (auto match_stmt = dynamic_cast<const ast::MatchStmtNode*>(&stmt)) {
    return format_match_statement(*match_stmt);
  } else if (auto block_stmt = dynamic_cast<const ast::BlockStmtNode*>(&stmt)) {
    return format_block_statement(*block_stmt);
  } else if (auto return_stmt = dynamic_cast<const ast::ReturnStmtNode*>(&stmt)) {
    std::stringstream result;
    result << "return";
    if (return_stmt->value) {
      result << " " << format_expression(*return_stmt->value);
    }
    result << ";";
    return result.str();
  } else if (auto break_stmt = dynamic_cast<const ast::BreakStmtNode*>(&stmt)) {
    return "break;";
  } else if (auto continue_stmt = dynamic_cast<const ast::ContinueStmtNode*>(&stmt)) {
    return "continue;";
  } else if (auto var_decl = dynamic_cast<const ast::VariableDeclNode*>(&stmt)) {
    std::stringstream result;
    result << "let " << var_decl->name;
    if (var_decl->variable_type) {
      result << ": " << format_type_annotation(*var_decl->variable_type);
    }
    if (var_decl->initializer) {
      result << " = " << format_expression(*var_decl->initializer);
    }
    result << ";";
    return result.str();
  } else if (auto expr_stmt = dynamic_cast<const ast::ExpressionStmtNode*>(&stmt)) {
    return format_expression(*expr_stmt->expression) + ";";
  }
  
  // Fallback to AST string representation
  return stmt.to_string();
}

std::string CodeFormatter::format_expression(const ast::Expression& expr) {
  // Dispatch to specific expression formatters based on type
  if (auto binary = dynamic_cast<const ast::BinaryOpNode*>(&expr)) {
    return format_binary_expression(*binary);
  } else if (auto unary = dynamic_cast<const ast::UnaryOpNode*>(&expr)) {
    return format_unary_expression(*unary);
  } else if (auto call = dynamic_cast<const ast::CallNode*>(&expr)) {
    return format_call_expression(*call);
  } else if (auto array_lit = dynamic_cast<const ast::ArrayLiteralNode*>(&expr)) {
    return format_array_literal(*array_lit);
  } else if (auto struct_lit = dynamic_cast<const ast::ObjectLiteralNode*>(&expr)) {
    return format_struct_literal(*struct_lit);
  } else if (auto ident = dynamic_cast<const ast::IdentifierNode*>(&expr)) {
    return ident->name;
  } else if (auto literal = dynamic_cast<const ast::LiteralNode*>(&expr)) {
    return literal->to_string();
  }
  
  // Fallback to AST string representation
  return expr.to_string();
}

std::string CodeFormatter::format_type_annotation(const ast::TypeNode& type) {
  // Use the type node string form as the annotation text.
  return type.to_string();
}

FormattedOutput CodeFormatter::format_file(const std::string& file_path) {
  FormattedOutput output;

  try {
    std::ifstream file(file_path);
    if (!file.is_open()) {
      output.success = false;
      output.errors.push_back("Cannot open file: " + file_path);
      return output;
    }

    std::string source_code((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());
    file.close();

    return format_code(source_code);

  } catch (const std::exception& e) {
    output.success = false;
    output.errors.push_back("File error: " + std::string(e.what()));
    return output;
  }
}

int FormatterCLI::format_files(const CLIOptions& options) {
  FormattingOptions fmt_options;
  CodeFormatter formatter(fmt_options);

  bool all_ok = true;
  for (const auto& path : options.input_files) {
    auto result = formatter.format_file(path);
    if (!result.success) {
      all_ok = false;
      for (const auto& err : result.errors) {
        std::cerr << path << ": " << err << '\n';
      }
      continue;
    }

    if (options.in_place) {
      std::ofstream out(path);
      if (!out.is_open()) {
        std::cerr << "Cannot write file: " << path << '\n';
        all_ok = false;
        continue;
      }
      out << result.content;
    } else {
      std::cout << result.content;
    }

    if (options.show_stats) {
      print_statistics(result.stats);
    }
  }

  return all_ok ? 0 : 1;
}

int FormatterCLI::check_files(const CLIOptions& options) {
  FormattingOptions fmt_options;
  CodeFormatter formatter(fmt_options);

  bool all_formatted = true;
  for (const auto& path : options.input_files) {
    std::ifstream file(path);
    if (!file.is_open()) {
      std::cerr << "Cannot open file: " << path << '\n';
      all_formatted = false;
      continue;
    }
    std::string source((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());

    auto result = formatter.format_code(source);
    if (!result.success || result.content != source) {
      all_formatted = false;
      if (options.verbose) {
        std::cerr << "File not formatted: " << path << '\n';
      }
      if (options.diff_mode) {
        print_diff(source, result.content);
      }
    }
  }

  return all_formatted ? 0 : 1;
}

void FormatterCLI::print_statistics(
    const FormattedOutput::Statistics& stats) {
  std::cout << "Lines formatted: " << stats.lines_formatted << '\n';
  std::cout << "Lines changed:  " << stats.lines_changed << '\n';
}

void FormatterCLI::print_diff(const std::string& original,
                              const std::string& formatted) {
  // Very simple diff: just print both versions with separators. A proper
  // unified diff is not required for correctness of the CLI.
  std::cout << "--- original" << '\n';
  std::cout << original << '\n';
  std::cout << "--- formatted" << '\n';
  std::cout << formatted << '\n';
}

std::string CodeFormatter::format_ast(const ast::Program& program) {
  std::stringstream result;
  // TODO: honor program.imports/exports when formatter is extended

  // Format declarations
  bool first_decl = true;
  for (const auto& decl : program.declarations) {
    if (!first_decl) {
      // Add appropriate blank lines between declarations
      const auto* func_decl =
          dynamic_cast<const ast::FunctionDeclNode*>(decl.get());
      const auto* struct_decl =
          dynamic_cast<const ast::StructDeclNode*>(decl.get());
      const auto* enum_decl =
          dynamic_cast<const ast::EnumDeclNode*>(decl.get());
      const auto* trait_decl =
          dynamic_cast<const ast::TraitDeclNode*>(decl.get());

      if (func_decl) {
        result << ensure_blank_lines(options_.blank_lines_before_function);
      } else if (struct_decl) {
        result << ensure_blank_lines(options_.blank_lines_before_struct);
      } else if (enum_decl) {
        result << ensure_blank_lines(options_.blank_lines_before_enum);
      } else if (trait_decl) {
        result << ensure_blank_lines(options_.blank_lines_before_trait);
      } else {
        result << "\n";
      }
    }
    first_decl = false;

    result << format_declaration(*decl);
  }

  return result.str();
}

std::string CodeFormatter::format_declaration(const ast::Declaration& decl) {
  if (auto func_decl = dynamic_cast<const ast::FunctionDeclNode*>(&decl)) {
    return format_function_declaration(*func_decl);
  } else if (auto struct_decl =
                 dynamic_cast<const ast::StructDeclNode*>(&decl)) {
    return format_struct_declaration(*struct_decl);
  } else if (auto enum_decl = dynamic_cast<const ast::EnumDeclNode*>(&decl)) {
    return format_enum_declaration(*enum_decl);
  } else if (auto trait_decl = dynamic_cast<const ast::TraitDeclNode*>(&decl)) {
    return format_trait_declaration(*trait_decl);
  } else if (auto impl_decl = dynamic_cast<const ast::ImplDeclNode*>(&decl)) {
    return format_impl_declaration(*impl_decl);
  }

  return "// Unknown declaration type\n";
}

std::string CodeFormatter::format_function_declaration(
    const ast::FunctionDeclNode& func) {
  std::stringstream result;

  // Add visibility modifier
  if (func.is_exported) {
    result << "pub ";
  }

  // Add async modifier
  if (func.is_async) {
    result << "async ";
  }

  result << "function " << func.name;

  // Generic parameters
  if (!func.type_parameters.empty()) {
    result << "<";
    for (size_t i = 0; i < func.type_parameters.size(); ++i) {
      if (i > 0)
        result << ", ";
      result << func.type_parameters[i];
    }
    result << ">";
  }

  // Parameters
  result << "(";
  if (!func.parameters.empty()) {
    if (options_.space_before_paren) {
      result << " ";
    }

    context_.in_function_parameters = true;
    result << format_parameter_list(func.parameters);
    context_.in_function_parameters = false;
  }
  result << ")";

  // Return type
  if (func.return_type) {
    result << " -> " << format_type_annotation(*func.return_type);
  }

  // Where clause
  if (!func.constraints.empty()) {
    result << " where ";
    for (size_t i = 0; i < func.constraints.size(); ++i) {
      if (i > 0)
        result << ", ";
      // Format constraint
      result << "/* constraint */";
    }
  }

  // Function body
  if (func.body) {
    if (options_.brace_style == FormattingOptions::BraceStyle::SAME_LINE ||
        !options_.brace_on_new_line_for_functions) {
      if (options_.space_before_brace) {
        result << " ";
      }
      result << "{\n";
    } else {
      result << "\n" << get_indent() << "{\n";
    }

    increase_indent();
    result << format_statement(*func.body);
    decrease_indent();

    result << get_indent() << "}\n";
  } else {
    result << "\n";
  }

  return result.str();
}

std::string CodeFormatter::format_struct_declaration(
    const ast::StructDeclNode& struct_decl) {
  std::stringstream result;

  if (struct_decl.is_exported) {
    result << "pub ";
  }

  result << "struct " << struct_decl.name;

  // Generic parameters
  if (!struct_decl.type_parameters.empty()) {
    result << "<";
    for (size_t i = 0; i < struct_decl.type_parameters.size(); ++i) {
      if (i > 0)
        result << ", ";
      result << struct_decl.type_parameters[i]->name;
    }
    result << ">";
  }

  if (options_.space_before_brace) {
    result << " ";
  }
  result << "{\n";

  increase_indent();

  // NOTE: Current StructDeclNode stores members as generic declarations.
  // For now we do not inspect individual fields; just emit an empty body.

  decrease_indent();
  result << get_indent() << "}\n";

  return result.str();
}

std::string CodeFormatter::format_enum_declaration(
    const ast::EnumDeclNode& enum_decl) {
  std::stringstream result;

  if (enum_decl.is_exported) {
    result << "pub ";
  }

  result << "enum " << enum_decl.name;

  if (options_.space_before_brace) {
    result << " ";
  }
  result << "{\n";

  increase_indent();
  for (size_t i = 0; i < enum_decl.variants.size(); ++i) {
    const auto& variant = enum_decl.variants[i];
    result << get_indent() << variant.name;
    if (i + 1 < enum_decl.variants.size()) {
      result << ",";
    }
    result << "\n";
  }
  decrease_indent();

  result << get_indent() << "}\n";
  return result.str();
}

std::string CodeFormatter::format_trait_declaration(
    const ast::TraitDeclNode& trait_decl) {
  std::stringstream result;

  if (trait_decl.is_exported) {
    result << "pub ";
  }

  result << "trait " << trait_decl.name;

  if (!trait_decl.super_traits.empty()) {
    result << " : ";
    for (size_t i = 0; i < trait_decl.super_traits.size(); ++i) {
      if (i > 0) {
        result << ", ";
      }
      result << trait_decl.super_traits[i];
    }
  }

  if (options_.space_before_brace) {
    result << " ";
  }
  result << "{\n";

  // Current implementation does not inspect individual members.
  result << get_indent() << "// trait members\n";

  result << "}\n";
  return result.str();
}

std::string CodeFormatter::format_impl_declaration(
    const ast::ImplDeclNode& impl_decl) {
  std::stringstream result;

  result << "impl ";

  if (impl_decl.trait_type) {
    result << format_type_annotation(*impl_decl.trait_type.value())
           << " for ";
  }

  if (impl_decl.target_type) {
    result << format_type_annotation(*impl_decl.target_type);
  } else {
    result << "/* unknown type */";
  }

  if (options_.space_before_brace) {
    result << " ";
  }
  result << "{\n";

  // Current implementation does not format individual impl members.
  result << get_indent() << "// impl members\n";

  result << "}\n";
  return result.str();
}

std::string CodeFormatter::format_while_statement(
    const ast::WhileStmtNode& while_stmt) {
  std::stringstream result;

  result << "while ";
  if (options_.space_before_paren) {
    result << " ";
  }
  result << "(" << format_expression(*while_stmt.condition) << ")";

  if (options_.space_before_brace) {
    result << " ";
  }

  if (while_stmt.body) {
    result << "{\n";
    increase_indent();
    result << format_block_statement(*while_stmt.body);
    decrease_indent();
    result << get_indent() << "}";
  }

  return result.str();
}

std::string CodeFormatter::format_for_statement(
    const ast::ForStmtNode& for_stmt) {
  std::stringstream result;

  result << "for ";
  if (options_.space_before_paren) {
    result << " ";
  }
  result << "(";

  // Iterator variable
  if (for_stmt.iterator) {
    result << format_statement(*for_stmt.iterator);
  }

  result << "; ";

  // Condition
  if (for_stmt.condition) {
    result << format_expression(*for_stmt.condition);
  }

  result << "; ";

  // Increment
  if (for_stmt.increment) {
    result << format_expression(*for_stmt.increment);
  }

  result << ")";

  if (options_.space_before_brace) {
    result << " ";
  }

  if (for_stmt.body) {
    result << "{\n";
    increase_indent();
    result << format_block_statement(*for_stmt.body);
    decrease_indent();
    result << get_indent() << "}";
  }

  return result.str();
}

std::string CodeFormatter::format_match_statement(
    const ast::MatchStmtNode& match_stmt) {
  std::stringstream result;

  result << "match ";
  result << format_expression(*match_stmt.expression);

  if (options_.space_before_brace) {
    result << " ";
  }
  result << "{\n";

  increase_indent();

  // Format match arms
  for (size_t i = 0; i < match_stmt.arms.size(); ++i) {
    const auto& arm = match_stmt.arms[i];

    result << get_indent();

    // Pattern
    if (arm.pattern) {
      result << format_expression(*arm.pattern);
    }

    // Guard condition (if present)
    if (arm.guard) {
      result << " if ";
      result << format_expression(*arm.guard);
    }

    result << " => ";

    // Arm body
    if (arm.body) {
      // For simple expressions, put on same line
      bool is_simple = arm.body->get_node_type() == ast::NodeType::LITERAL_EXPR ||
                       arm.body->get_node_type() == ast::NodeType::IDENTIFIER_EXPR;

      if (is_simple) {
        result << format_expression(*arm.body);
      } else {
        result << "{\n";
        increase_indent();
        result << format_block_statement(
            *std::static_pointer_cast<ast::BlockStmtNode>(arm.body));
        decrease_indent();
        result << get_indent() << "}";
      }
    }

    if (i + 1 < match_stmt.arms.size()) {
      result << ",";
    }
    result << "\n";
  }

  decrease_indent();
  result << get_indent() << "}";

  return result.str();
}

std::string CodeFormatter::format_unary_expression(
    const ast::UnaryOpNode& unary) {
  std::stringstream result;

  // Format operator
  switch (unary.op) {
    case ast::UnaryOperator::NEGATE:
      result << "-";
      break;
    case ast::UnaryOperator::NOT:
      result << "!";
      break;
    case ast::UnaryOperator::BIT_NOT:
      result << "~";
      break;
    case ast::UnaryOperator::DEREF:
      result << "*";
      break;
    case ast::UnaryOperator::ADDR_OF:
      result << "&";
      break;
    case ast::UnaryOperator::PRE_INC:
      result << "++";
      break;
    case ast::UnaryOperator::PRE_DEC:
      result << "--";
      break;
    case ast::UnaryOperator::POST_INC:
    case ast::UnaryOperator::POST_DEC:
      // Handled after operand
      break;
    default:
      result << "/* unknown unary op */";
  }

  result << format_expression(*unary.operand);

  // Postfix operators
  if (unary.op == ast::UnaryOperator::POST_INC) {
    result << "++";
  } else if (unary.op == ast::UnaryOperator::POST_DEC) {
    result << "--";
  }

  return result.str();
}

std::string CodeFormatter::format_array_literal(
    const ast::ArrayLiteralNode& array) {
  std::stringstream result;

  result << "[";

  if (!array.elements.empty()) {
    if (options_.align_array_elements && array.elements.size() > 3) {
      // Multi-line array
      result << "\n";
      increase_indent();

      for (size_t i = 0; i < array.elements.size(); ++i) {
        result << get_indent() << format_expression(*array.elements[i]);
        if (i + 1 < array.elements.size()) {
          result << ",";
        }
        result << "\n";
      }

      decrease_indent();
      result << get_indent();
    } else {
      // Single-line array
      for (size_t i = 0; i < array.elements.size(); ++i) {
        if (i > 0) {
          result << ",";
          if (options_.space_after_comma) {
            result << " ";
          }
        }
        result << format_expression(*array.elements[i]);
      }
    }
  }

  result << "]";

  return result.str();
}

std::string CodeFormatter::format_struct_literal(
    const ast::ObjectLiteralNode& struct_lit) {
  std::stringstream result;

  // Type name if present
  if (!struct_lit.type_name.empty()) {
    result << struct_lit.type_name;
  }

  result << "{";

  if (!struct_lit.fields.empty()) {
    if (options_.align_struct_fields && struct_lit.fields.size() > 3) {
      // Multi-line struct literal
      result << "\n";
      increase_indent();

      for (size_t i = 0; i < struct_lit.fields.size(); ++i) {
        const auto& field = struct_lit.fields[i];
        result << get_indent() << field.name << ": "
               << format_expression(*field.value);
        if (i + 1 < struct_lit.fields.size()) {
          result << ",";
        }
        result << "\n";
      }

      decrease_indent();
      result << get_indent();
    } else {
      // Single-line struct literal
      for (size_t i = 0; i < struct_lit.fields.size(); ++i) {
        const auto& field = struct_lit.fields[i];
        if (i > 0) {
          result << ",";
          if (options_.space_after_comma) {
            result << " ";
          }
        }
        result << field.name << ": " << format_expression(*field.value);
      }
    }
  }

  result << "}";

  return result.str();
}

std::string CodeFormatter::format_block_statement(
    const ast::BlockStmtNode& block) {
  std::stringstream result;

  for (const auto& stmt : block.statements) {
    result << get_indent() << format_statement(*stmt) << "\n";
  }

  return result.str();
}

std::string CodeFormatter::format_if_statement(
    const ast::IfStmtNode& if_stmt) {
  std::stringstream result;

  result << "if ";
  if (options_.space_before_paren) {
    result << " ";
  }
  result << "(" << format_expression(*if_stmt.condition) << ")";

  if (options_.space_before_brace) {
    result << " ";
  }

  // Then branch
  if (if_stmt.then_body) {
    result << "{\n";
    increase_indent();
    result << format_block_statement(*if_stmt.then_body);
    decrease_indent();
    result << get_indent() << "}";
  }

  // Else-if branches
  for (const auto& elif : if_stmt.else_ifs) {
    result << " else if (" << format_expression(*elif.condition) << ")";
    if (options_.space_before_brace) {
      result << " ";
    }
    if (elif.body) {
      result << "{\n";
      increase_indent();
      result << format_block_statement(*elif.body);
      decrease_indent();
      result << get_indent() << "}";
    }
  }

  // Else branch
  if (if_stmt.else_body) {
    result << " else";
    if (options_.space_before_brace) {
      result << " ";
    }
    result << "{\n";
    increase_indent();
    result << format_block_statement(*if_stmt.else_body);
    decrease_indent();
    result << get_indent() << "}";
  }

  return result.str();
}

std::string CodeFormatter::format_binary_expression(
    const ast::BinaryOpNode& binary) {
  std::stringstream result;

  result << format_expression(*binary.left);

  if (options_.space_around_operators) {
    result << " ";
  }

  // Format operator using helper
  result << ast::BinaryOpNode::binary_op_to_string(binary.op);

  if (options_.space_around_operators) {
    result << " ";
  }

  result << format_expression(*binary.right);

  return result.str();
}

std::string CodeFormatter::format_call_expression(const ast::CallNode& call) {
  std::stringstream result;

  result << format_expression(*call.callee);
  result << "(";

  if (!call.arguments.empty()) {
    context_.in_function_arguments = true;
    for (size_t i = 0; i < call.arguments.size(); ++i) {
      if (i > 0) {
        result << ",";
        if (options_.space_after_comma) {
          result << " ";
        }
      }
      const auto& arg = call.arguments[i];
      if (arg.name) {
        result << *arg.name << ": ";
      }
      result << format_expression(*arg.value);
    }
    context_.in_function_arguments = false;
  }

  result << ")";

  return result.str();
}

std::string CodeFormatter::format_parameter_list(
    const std::vector<std::unique_ptr<ast::ParameterNode>>& params) {
  std::stringstream result;

  for (size_t i = 0; i < params.size(); ++i) {
    if (i > 0) {
      result << ",";
      if (options_.space_after_comma) {
        result << " ";
      }
    }

    const auto& param = *params[i];

    if (param.is_move) {
      result << "move ";
    }

    if (param.is_variadic) {
      result << "...";
    }

    result << param.name;

    if (param.parameter_type) {
      result << ": " << format_type_annotation(*param.parameter_type);
    }

    if (param.default_value) {
      result << " = " << format_expression(*param.default_value);
    }
  }

  return result.str();
}

std::string CodeFormatter::format_argument_list(
    const std::vector<std::shared_ptr<ast::Expression>>& args) {
  std::stringstream result;

  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      result << ",";
      if (options_.space_after_comma) {
        result << " ";
      }
    }

    result << format_expression(*args[i]);
  }

  return result.str();
}

std::string CodeFormatter::format_imports(const ast::Program& program) {
  // Placeholder: program.imports/exports exist but are not yet formatted.
  // Returning empty string keeps formatter behavior simple and compiling.
  (void)program;
  return "";
}

// Utility methods
std::string CodeFormatter::get_indent() const {
  return get_indent(context_.current_indent_level);
}

std::string CodeFormatter::get_indent(int level) const {
  if (options_.use_tabs) {
    return std::string(level, '\t');
  } else {
    return std::string(level * options_.indent_size, ' ');
  }
}

void CodeFormatter::increase_indent() {
  context_.current_indent_level++;
}

void CodeFormatter::decrease_indent() {
  if (context_.current_indent_level > 0) {
    context_.current_indent_level--;
  }
}

std::string CodeFormatter::ensure_blank_lines(int count) {
  return std::string(count, '\n');
}

int CodeFormatter::count_lines(const std::string& text) {
  if (text.empty())
    return 0;
  int lines = 1;
  for (char c : text) {
    if (c == '\n')
      ++lines;
  }
  return lines;
}

int CodeFormatter::calculate_changed_lines(const std::string& original,
                                           const std::string& formatted) {
  // Very conservative estimate: if content differs at all, report the
  // difference in line counts. A full diff is not required for correctness.
  if (original == formatted)
    return 0;
  return std::abs(count_lines(formatted) - count_lines(original));
}

std::string CodeFormatter::normalize_spacing(const std::string& text) {
  // Basic whitespace normalization: collapse runs of spaces and tabs inside
  // lines, but preserve newlines.
  std::string result;
  result.reserve(text.size());
  bool in_space = false;
  for (char c : text) {
    if (c == ' ' || c == '\t') {
      if (!in_space) {
        result.push_back(' ');
        in_space = true;
      }
    } else {
      if (c == '\n')
        in_space = false;
      else
        in_space = false;
      result.push_back(c);
    }
  }
  return result;
}

std::string CodeFormatter::remove_trailing_whitespace(const std::string& text) {
  std::stringstream in(text);
  std::stringstream out;
  std::string line;
  bool first = true;
  while (std::getline(in, line)) {
    // Strip spaces and tabs from end of line
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) {
      line.pop_back();
    }
    if (!first)
      out << '\n';
    first = false;
    out << line;
  }
  // Preserve trailing newline if the original had one
  if (!text.empty() && text.back() == '\n') {
    out << '\n';
  }
  return out.str();
}

bool CodeFormatter::validate_syntax(const std::string& source_code) {
  try {
    sivert::Lexer lexer(source_code);
    auto tokens = lexer.tokenize();

    sivert::Parser parser(tokens);
    auto ast = parser.parse();

    return true;
  } catch (const std::exception&) {
    return false;
  }
}

// StyleChecker Implementation
StyleChecker::StyleChecker(const FormattingOptions& options)
    : options_(options) {}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_style(
    const std::string& source_code) {
  std::vector<StyleViolation> violations;

  try {
    // Check line length
    auto line_violations = check_line_length(source_code);
    violations.insert(violations.end(), line_violations.begin(),
                      line_violations.end());

    // Parse and check AST
    sivert::Lexer lexer(source_code);
    auto tokens = lexer.tokenize();

    sivert::Parser parser(tokens);
    auto ast = parser.parse();

    auto ast_violations = check_ast(*ast);
    violations.insert(violations.end(), ast_violations.begin(),
                      ast_violations.end());

  } catch (const std::exception& e) {
    StyleViolation violation;
    violation.line = 1;
    violation.column = 1;
    violation.rule_name = "syntax_error";
    violation.message = "Syntax error: " + std::string(e.what());
    violation.severity = "error";
    violations.push_back(violation);
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_ast(
    const ast::Program& program) {
  std::vector<StyleViolation> violations;

  // Check all declarations
  for (const auto& decl : program.declarations) {
    auto decl_violations = check_declaration(*decl);
    violations.insert(violations.end(), decl_violations.begin(),
                      decl_violations.end());
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_declaration(
    const ast::Declaration& decl) {
  std::vector<StyleViolation> violations;

  if (auto func_decl = dynamic_cast<const ast::FunctionDeclNode*>(&decl)) {
    // Check function naming convention (snake_case)
    if (!is_snake_case(func_decl->name)) {
      StyleViolation violation;
      violation.line = 1;  // Would need actual position from AST
      violation.column = 1;
      violation.rule_name = "function_naming";
      violation.message = "Function name '" + func_decl->name +
                          "' should use snake_case";
      violation.severity = "warning";
      violation.suggestion = "Rename to: " + to_snake_case(func_decl->name);
      violations.push_back(violation);
    }

    // Check function body if exists
    if (func_decl->body) {
      auto body_violations = check_statement(*func_decl->body);
      violations.insert(violations.end(), body_violations.begin(),
                        body_violations.end());
    }
  } else if (auto struct_decl =
                 dynamic_cast<const ast::StructDeclNode*>(&decl)) {
    // Check struct naming convention (PascalCase)
    if (!is_pascal_case(struct_decl->name)) {
      StyleViolation violation;
      violation.line = 1;
      violation.column = 1;
      violation.rule_name = "struct_naming";
      violation.message = "Struct name '" + struct_decl->name +
                          "' should use PascalCase";
      violation.severity = "warning";
      violation.suggestion = "Rename to: " + to_pascal_case(struct_decl->name);
      violations.push_back(violation);
    }
  } else if (auto enum_decl = dynamic_cast<const ast::EnumDeclNode*>(&decl)) {
    // Check enum naming convention (PascalCase)
    if (!is_pascal_case(enum_decl->name)) {
      StyleViolation violation;
      violation.line = 1;
      violation.column = 1;
      violation.rule_name = "enum_naming";
      violation.message = "Enum name '" + enum_decl->name +
                          "' should use PascalCase";
      violation.severity = "warning";
      violation.suggestion = "Rename to: " + to_pascal_case(enum_decl->name);
      violations.push_back(violation);
    }

    // Check enum variant naming (PascalCase or SCREAMING_SNAKE_CASE)
    for (const auto& variant : enum_decl->variants) {
      if (!is_pascal_case(variant.name) && !is_screaming_snake_case(variant.name)) {
        StyleViolation violation;
        violation.line = 1;
        violation.column = 1;
        violation.rule_name = "enum_variant_naming";
        violation.message = "Enum variant '" + variant.name +
                            "' should use PascalCase or SCREAMING_SNAKE_CASE";
        violation.severity = "warning";
        violations.push_back(violation);
      }
    }
  } else if (auto trait_decl = dynamic_cast<const ast::TraitDeclNode*>(&decl)) {
    // Check trait naming convention (PascalCase)
    if (!is_pascal_case(trait_decl->name)) {
      StyleViolation violation;
      violation.line = 1;
      violation.column = 1;
      violation.rule_name = "trait_naming";
      violation.message = "Trait name '" + trait_decl->name +
                          "' should use PascalCase";
      violation.severity = "warning";
      violation.suggestion = "Rename to: " + to_pascal_case(trait_decl->name);
      violations.push_back(violation);
    }
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_statement(
    const ast::Statement& stmt) {
  std::vector<StyleViolation> violations;

  if (auto if_stmt = dynamic_cast<const ast::IfStmtNode*>(&stmt)) {
    // Check if statement follows brace style
    if (options_.brace_style == FormattingOptions::BraceStyle::SAME_LINE) {
      // Check that brace is on same line as condition
    }

    // Recursively check then body
    if (if_stmt->then_body) {
      auto body_violations = check_statement(*if_stmt->then_body);
      violations.insert(violations.end(), body_violations.begin(),
                        body_violations.end());
    }

    // Check else-if bodies
    for (const auto& elif : if_stmt->else_ifs) {
      if (elif.body) {
        auto body_violations = check_statement(*elif.body);
        violations.insert(violations.end(), body_violations.begin(),
                          body_violations.end());
      }
    }

    // Check else body
    if (if_stmt->else_body) {
      auto body_violations = check_statement(*if_stmt->else_body);
      violations.insert(violations.end(), body_violations.begin(),
                        body_violations.end());
    }
  } else if (auto while_stmt = dynamic_cast<const ast::WhileStmtNode*>(&stmt)) {
    if (while_stmt->body) {
      auto body_violations = check_statement(*while_stmt->body);
      violations.insert(violations.end(), body_violations.begin(),
                        body_violations.end());
    }
  } else if (auto for_stmt = dynamic_cast<const ast::ForStmtNode*>(&stmt)) {
    if (for_stmt->body) {
      auto body_violations = check_statement(*for_stmt->body);
      violations.insert(violations.end(), body_violations.begin(),
                        body_violations.end());
    }
  } else if (auto block_stmt = dynamic_cast<const ast::BlockStmtNode*>(&stmt)) {
    // Check all statements in block
    for (const auto& inner_stmt : block_stmt->statements) {
      auto stmt_violations = check_statement(*inner_stmt);
      violations.insert(violations.end(), stmt_violations.begin(),
                        stmt_violations.end());
    }
  } else if (auto var_decl = dynamic_cast<const ast::VariableDeclNode*>(&stmt)) {
    // Check variable naming convention (snake_case)
    if (!is_snake_case(var_decl->name)) {
      StyleViolation violation;
      violation.line = 1;
      violation.column = 1;
      violation.rule_name = "variable_naming";
      violation.message = "Variable name '" + var_decl->name +
                          "' should use snake_case";
      violation.severity = "warning";
      violation.suggestion = "Rename to: " + to_snake_case(var_decl->name);
      violations.push_back(violation);
    }
  }

  return violations;
}

// Naming convention helpers
bool StyleChecker::is_snake_case(const std::string& name) {
  for (char c : name) {
    if (std::isupper(c))
      return false;
    if (c == '-' || c == ' ')
      return false;
  }
  return true;
}

bool StyleChecker::is_pascal_case(const std::string& name) {
  if (name.empty())
    return false;
  if (!std::isupper(name[0]))
    return false;
  for (size_t i = 1; i < name.size(); ++i) {
    if (name[i] == '_' || name[i] == '-')
      return false;
  }
  return true;
}

bool StyleChecker::is_screaming_snake_case(const std::string& name) {
  for (char c : name) {
    if (std::islower(c))
      return false;
    if (c == '-' || c == ' ')
      return false;
  }
  return true;
}

std::string StyleChecker::to_snake_case(const std::string& name) {
  std::string result;
  for (size_t i = 0; i < name.size(); ++i) {
    char c = name[i];
    if (std::isupper(c)) {
      if (i > 0)
        result += '_';
      result += std::tolower(c);
    } else {
      result += c;
    }
  }
  return result;
}

std::string StyleChecker::to_pascal_case(const std::string& name) {
  std::string result;
  bool capitalize_next = true;
  for (char c : name) {
    if (c == '_' || c == '-') {
      capitalize_next = true;
    } else if (capitalize_next) {
      result += std::toupper(c);
      capitalize_next = false;
    } else {
      result += c;
    }
  }
  return result;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_indentation(
    const std::string& source_code) {
  std::vector<StyleViolation> violations;

  std::istringstream stream(source_code);
  std::string line;
  int line_number = 1;
  int expected_indent = 0;
  int brace_depth = 0;

  for (char c : source_code) {
    if (c == '{') brace_depth++;
    if (c == '}') brace_depth--;
  }

  while (std::getline(stream, line)) {
    // Skip empty lines
    if (line.empty() || line.find_first_not_of(" \t") == std::string::npos) {
      line_number++;
      continue;
    }

    // Count leading whitespace
    int leading_spaces = 0;
    int leading_tabs = 0;
    for (char c : line) {
      if (c == ' ') leading_spaces++;
      else if (c == '\t') leading_tabs++;
      else break;
    }

    // Check for mixed tabs and spaces
    if (leading_spaces > 0 && leading_tabs > 0) {
      StyleViolation violation;
      violation.line = line_number;
      violation.column = 1;
      violation.rule_name = "mixed_indentation";
      violation.message = "Mixed tabs and spaces for indentation";
      violation.severity = "warning";
      violation.suggestion = options_.use_tabs
                                ? "Use only tabs for indentation"
                                : "Use only spaces for indentation";
      violations.push_back(violation);
    }

    // Check indentation size
    int indent_level = options_.use_tabs ? leading_tabs : leading_spaces;
    if (!options_.use_tabs && leading_spaces % options_.indent_size != 0) {
      StyleViolation violation;
      violation.line = line_number;
      violation.column = 1;
      violation.rule_name = "incorrect_indentation";
      violation.message = "Indentation is not a multiple of " +
                          std::to_string(options_.indent_size);
      violation.severity = "warning";
      violation.suggestion = "Use " + std::to_string(options_.indent_size) +
                              " spaces per indentation level";
      violations.push_back(violation);
    }

    line_number++;
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_spacing(
    const std::string& source_code) {
  std::vector<StyleViolation> violations;

  std::istringstream stream(source_code);
  std::string line;
  int line_number = 1;

  // Operators that should have spaces around them
  std::vector<std::string> binary_ops = {
      "==", "!=", "<=", ">=", "&&", "||", "+=", "-=", "*=", "/=", "%=",
      "=",  "+",  "-",  "*",  "/",  "%",  "<",  ">",  "&",  "|",  "^"};

  while (std::getline(stream, line)) {
    // Check for missing spaces around operators
    for (const auto& op : binary_ops) {
      size_t pos = 0;
      while ((pos = line.find(op, pos)) != std::string::npos) {
        // Check if it's not part of a larger operator or string
        bool in_string = false;
        for (size_t i = 0; i < pos; ++i) {
          if (line[i] == '"' || line[i] == '\'') {
            in_string = !in_string;
          }
        }

        if (!in_string && options_.space_around_operators) {
          // Check if there's no space before or after
          bool space_before = (pos == 0) || std::isspace(line[pos - 1]);
          bool space_after = (pos + op.length() >= line.length()) ||
                              std::isspace(line[pos + op.length()]);

          // Skip if it's inside parentheses (function calls)
          bool in_call = false;
          for (size_t i = 0; i < pos; ++i) {
            if (line[i] == '(') in_call = true;
            if (line[i] == ')') in_call = false;
          }

          if (!space_before || (!space_after && !in_call)) {
            StyleViolation violation;
            violation.line = line_number;
            violation.column = static_cast<int>(pos + 1);
            violation.rule_name = "operator_spacing";
            violation.message = "Operator '" + op + "' should have spaces around it";
            violation.severity = "warning";
            violation.suggestion = "Add spaces around the operator";
            violations.push_back(violation);
          }
        }
        pos += op.length();
      }
    }

    // Check for multiple consecutive spaces (except in strings)
    size_t pos = 0;
    while ((pos = line.find("  ", pos)) != std::string::npos) {
      bool in_string = false;
      for (size_t i = 0; i < pos; ++i) {
        if (line[i] == '"' || line[i] == '\'') {
          in_string = !in_string;
        }
      }

      if (!in_string) {
        StyleViolation violation;
        violation.line = line_number;
        violation.column = static_cast<int>(pos + 1);
        violation.rule_name = "multiple_spaces";
        violation.message = "Multiple consecutive spaces found";
        violation.severity = "info";
        violation.suggestion = "Use single spaces";
        violations.push_back(violation);
        break; // One violation per line is enough
      }
      pos += 2;
    }

    line_number++;
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_brace_style(
    const std::string& source_code) {
  std::vector<StyleViolation> violations;

  std::istringstream stream(source_code);
  std::string line;
  int line_number = 1;
  std::string prev_line;

  while (std::getline(stream, line)) {
    // Trim the line
    size_t start = line.find_first_not_of(" \t");
    std::string trimmed = (start == std::string::npos) ? "" : line.substr(start);

    // Check opening brace style
    if (!trimmed.empty() && trimmed[0] == '{') {
      bool is_control_statement = false;
      std::vector<std::string> control_keywords = {"if",    "else", "while",
                                                  "for",   "match", "function",
                                                  "struct", "enum", "trait", "impl"};

      // Check if previous line ends with a control statement or condition
      std::string prev_trimmed;
      size_t prev_start = prev_line.find_first_not_of(" \t");
      if (prev_start != std::string::npos) {
        prev_trimmed = prev_line.substr(prev_start);
      }

      for (const auto& keyword : control_keywords) {
        if (prev_trimmed.find(keyword) == 0) {
          is_control_statement = true;
          break;
        }
      }

      if (is_control_statement) {
        if (options_.brace_style == FormattingOptions::BraceStyle::SAME_LINE) {
          // Opening brace should be on the same line as the statement
          if (!prev_line.empty()) {
            char last_non_space = ' ';
            for (auto it = prev_line.rbegin(); it != prev_line.rend(); ++it) {
              if (!std::isspace(*it)) {
                last_non_space = *it;
                break;
              }
            }
            if (last_non_space != '{') {
              StyleViolation violation;
              violation.line = line_number;
              violation.column = 1;
              violation.rule_name = "brace_style";
              violation.message = "Opening brace should be on the same line as the statement";
              violation.severity = "warning";
              violation.suggestion = "Move '{' to the end of the previous line";
              violations.push_back(violation);
            }
          }
        } else if (options_.brace_style ==
                   FormattingOptions::BraceStyle::NEW_LINE) {
          // Opening brace should be on its own line
          if (!prev_line.empty()) {
            char last_non_space = ' ';
            for (auto it = prev_line.rbegin(); it != prev_line.rend(); ++it) {
              if (!std::isspace(*it)) {
                last_non_space = *it;
                break;
              }
            }
            if (last_non_space == '{') {
              StyleViolation violation;
              violation.line = line_number;
              violation.column = 1;
              violation.rule_name = "brace_style";
              violation.message = "Opening brace should be on its own line";
              violation.severity = "warning";
              violation.suggestion = "Move '{' to a new line";
              violations.push_back(violation);
            }
          }
        }
      }
    }

    prev_line = line;
    line_number++;
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_naming_conventions(
    const ast::ASTNode& node) {
  (void)node;
  return {};  // Implemented in check_declaration and check_statement
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_comment_style(
    const std::string& source_code) {
  std::vector<StyleViolation> violations;

  std::istringstream stream(source_code);
  std::string line;
  int line_number = 1;

  while (std::getline(stream, line)) {
    // Check for TODO/FIXME comments
    size_t todo_pos = line.find("TODO");
    if (todo_pos != std::string::npos) {
      StyleViolation violation;
      violation.line = line_number;
      violation.column = static_cast<int>(todo_pos);
      violation.rule_name = "todo_comment";
      violation.message = "TODO comment found";
      violation.severity = "info";
      violation.suggestion = "Consider creating an issue instead";
      violations.push_back(violation);
    }

    // Check for FIXME comments
    size_t fixme_pos = line.find("FIXME");
    if (fixme_pos != std::string::npos) {
      StyleViolation violation;
      violation.line = line_number;
      violation.column = static_cast<int>(fixme_pos);
      violation.rule_name = "fixme_comment";
      violation.message = "FIXME comment found";
      violation.severity = "warning";
      violation.suggestion = "Address this issue before committing";
      violations.push_back(violation);
    }

    line_number++;
  }

  return violations;
}

std::vector<StyleChecker::StyleViolation> StyleChecker::check_line_length(
    const std::string& source_code) {
  std::vector<StyleViolation> violations;

  std::istringstream stream(source_code);
  std::string line;
  int line_number = 1;

  while (std::getline(stream, line)) {
    if (line.length() > options_.max_line_length) {
      StyleViolation violation;
      violation.line = line_number;
      violation.column = options_.max_line_length + 1;
      violation.rule_name = "line_too_long";
      violation.message = "Line exceeds maximum length of " +
                          std::to_string(options_.max_line_length) +
                          " characters";
      violation.severity = "warning";
      violation.suggestion = "Consider breaking this line into multiple lines";
      violations.push_back(violation);
    }
    line_number++;
  }

  return violations;
}

int FormatterCLI::format_files(const CLIOptions& options) {
  bool all_ok = true;
  for (const auto& path : options.input_files) {
    if (std::filesystem::is_directory(path)) {
      if (!format_recursive(path, options)) {
        all_ok = false;
      }
    } else {
      if (format_single_file(path, options) != 0) {
        all_ok = false;
      }
    }
  }
  return all_ok ? 0 : 1;
}

int FormatterCLI::check_files(const CLIOptions& options) {
  bool all_formatted = true;
  
  for (const auto& path : options.input_files) {
    if (std::filesystem::is_directory(path)) {
      // Check all files in directory
      for (const auto& entry : std::filesystem::recursive_directory_iterator(path)) {
        if (entry.is_regular_file()) {
          auto ext = entry.path().extension();
          if (ext == ".sv" || ext == ".sivert") {
            if (!check_single_file(entry.path().string(), options)) {
              all_formatted = false;
            }
          }
        }
      }
    } else {
      if (!check_single_file(path, options)) {
        all_formatted = false;
      }
    }
  }
  
  if (!all_formatted) {
    std::cerr << "Some files are not properly formatted." << std::endl;
    return 1;
  }
  
  if (options.verbose) {
    std::cout << "All files are properly formatted." << std::endl;
  }
  return 0;
}

bool FormatterCLI::check_single_file(const std::string& path,
                                     const CLIOptions& options) {
  FormattingOptions fmt_options = load_style(options);
  CodeFormatter formatter(fmt_options);
  
  // Read original content
  std::ifstream in(path);
  if (!in.is_open()) {
    std::cerr << "Cannot read file: " << path << std::endl;
    return false;
  }
  std::string original((std::istreambuf_iterator<char>(in)),
                      std::istreambuf_iterator<char>());
  in.close();
  
  // Format the code
  auto result = formatter.format_code(original);
  if (!result.success) {
    std::cerr << path << ": Failed to check formatting" << std::endl;
    return false;
  }
  
  // Compare original with formatted
  bool is_formatted = (original == result.content);
  
  if (!is_formatted) {
    std::cout << path << ": Needs formatting" << std::endl;
    if (options.diff_mode) {
      print_diff(original, result.content);
    }
  } else if (options.verbose) {
    std::cout << path << ": Already formatted" << std::endl;
  }
  
  return is_formatted;
}

void FormatterCLI::print_statistics(const FormattedOutput::Statistics& stats) {
  std::cout << "\nFormatting Statistics:" << std::endl;
  std::cout << "  Lines formatted: " << stats.lines_formatted << std::endl;
  std::cout << "  Lines changed: " << stats.lines_changed << std::endl;
  std::cout << "  Indentation fixes: " << stats.indentation_fixes << std::endl;
  std::cout << "  Spacing fixes: " << stats.spacing_fixes << std::endl;
  std::cout << "  Brace fixes: " << stats.brace_fixes << std::endl;
  std::cout << "  Comment fixes: " << stats.comment_fixes << std::endl;
}

void FormatterCLI::print_diff(const std::string& original,
                              const std::string& formatted) {
  std::istringstream orig_stream(original);
  std::istringstream fmt_stream(formatted);
  std::string orig_line, fmt_line;
  int line_num = 1;
  
  while (std::getline(orig_stream, orig_line) && std::getline(fmt_stream, fmt_line)) {
    if (orig_line != fmt_line) {
      std::cout << "  Line " << line_num << ":" << std::endl;
      std::cout << "    - " << orig_line << std::endl;
      std::cout << "    + " << fmt_line << std::endl;
    }
    line_num++;
  }
  
  // Handle remaining lines
  while (std::getline(orig_stream, orig_line)) {
    std::cout << "  Line " << line_num << " (removed):" << std::endl;
    std::cout << "    - " << orig_line << std::endl;
    line_num++;
  }
  
  while (std::getline(fmt_stream, fmt_line)) {
    std::cout << "  Line " << line_num << " (added):" << std::endl;
    std::cout << "    + " << fmt_line << std::endl;
    line_num++;
  }
}

bool FormatterCLI::format_recursive(const std::string& path,
                                  const CLIOptions& options) {
  std::filesystem::path dir(path);

  if (!std::filesystem::exists(dir)) {
    std::cerr << "Path does not exist: " << path << '\n';
    return false;
  }

  if (std::filesystem::is_regular_file(dir)) {
    // Single file - check extension
    if (dir.extension() == ".sv" || dir.extension() == ".sivert") {
      return format_single_file(path, options) == 0;
    }
    return true;  // Not a Sivert file, skip
  }

  if (!std::filesystem::is_directory(dir)) {
    std::cerr << "Not a file or directory: " << path << '\n';
    return false;
  }

  // Process directory recursively
  bool all_ok = true;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
    if (entry.is_regular_file()) {
      auto ext = entry.path().extension();
      if (ext == ".sv" || ext == ".sivert") {
        if (options.verbose) {
          std::cout << "Formatting: " << entry.path().string() << '\n';
        }
        if (format_single_file(entry.path().string(), options) != 0) {
          all_ok = false;
        }
      }
    }
  }

  return all_ok;
}

int FormatterCLI::format_single_file(const std::string& path,
                                     const CLIOptions& options) {
  FormattingOptions fmt_options = load_style(options);
  CodeFormatter formatter(fmt_options);

  auto result = formatter.format_file(path);
  if (!result.success) {
    for (const auto& err : result.errors) {
      std::cerr << path << ": " << err << '\n';
    }
    return 1;
  }

  if (options.in_place) {
    // Write back to file
    std::ofstream out(path);
    if (!out.is_open()) {
      std::cerr << "Cannot write file: " << path << '\n';
      return 1;
    }
    out << result.content;
  } else {
    std::cout << result.content;
  }

  if (options.show_stats) {
    print_statistics(result.stats);
  }

  return 0;
}

FormattingOptions FormatterCLI::load_style(const CLIOptions& options) {
  // Load configuration file if specified
  if (!options.config_file.empty()) {
    auto loaded = ConfigManager::load_from_file(options.config_file);
    if (loaded) {
      return *loaded;
    }
    std::cerr << "Warning: Could not load config file: " << options.config_file
              << '\n';
  }

  // Check for .sivfmt.toml in current directory
  auto local_config = ConfigManager::find_local_config();
  if (local_config) {
    return *local_config;
  }

  // Use predefined style
  if (options.style == "google") {
    return ConfigManager::get_google_style();
  } else if (options.style == "mozilla") {
    return ConfigManager::get_mozilla_style();
  } else if (options.style == "microsoft") {
    return ConfigManager::get_microsoft_style();
  } else if (options.style == "webkit") {
    return ConfigManager::get_webkit_style();
  }

  return ConfigManager::get_default_style();
}
FormattingOptions ConfigManager::get_default_style() {
  return FormattingOptions{};
}

FormattingOptions ConfigManager::get_google_style() {
  FormattingOptions options;
  options.indent_size = 2;
  options.max_line_length = 80;
  options.brace_style = FormattingOptions::BraceStyle::SAME_LINE;
  options.space_before_brace = true;
  options.space_around_operators = true;
  return options;
}

FormattingOptions ConfigManager::get_mozilla_style() {
  FormattingOptions options;
  options.indent_size = 2;
  options.max_line_length = 80;
  options.brace_style = FormattingOptions::BraceStyle::NEW_LINE;
  options.brace_on_new_line_for_functions = true;
  return options;
}

// FormatterCLI Implementation
int FormatterCLI::run(int argc, char* argv[]) {
  try {
    auto options = parse_arguments(argc, argv);

    // Handle stdin input
    if (options.use_stdin) {
      std::string input((std::istreambuf_iterator<char>(std::cin)),
                        std::istreambuf_iterator<char>());
      
      FormattingOptions fmt_options = load_style(options);
      CodeFormatter formatter(fmt_options);
      
      auto result = formatter.format_code(input);
      if (!result.success) {
        for (const auto& err : result.errors) {
          std::cerr << "Error: " << err << '\n';
        }
        return 1;
      }
      
      if (options.check_only) {
        bool is_formatted = (input == result.content);
        if (!is_formatted) {
          std::cerr << "Code is not properly formatted." << std::endl;
          if (options.diff_mode) {
            print_diff(input, result.content);
          }
          return 1;
        }
        if (options.verbose) {
          std::cout << "Code is properly formatted." << std::endl;
        }
        return 0;
      }
      
      std::cout << result.content;
      
      if (options.show_stats) {
        print_statistics(result.stats);
      }
      
      return 0;
    }

    // Handle recursive flag
    if (options.recursive) {
      bool all_ok = true;
      for (const auto& path : options.input_files) {
        if (!format_recursive(path, options)) {
          all_ok = false;
        }
      }
      return all_ok ? 0 : 1;
    }

    if (options.check_only) {
      return check_files(options);
    } else {
      return format_files(options);
    }

  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }
}

FormatterCLI::CLIOptions FormatterCLI::parse_arguments(int argc, char* argv[]) {
  CLIOptions options;

  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];

    if (arg == "--help" || arg == "-h") {
      print_help();
      exit(0);
    } else if (arg == "--version") {
      print_version();
      exit(0);
    } else if (arg == "--in-place" || arg == "-i") {
      options.in_place = true;
    } else if (arg == "--check") {
      options.check_only = true;
    } else if (arg == "--verbose" || arg == "-v") {
      options.verbose = true;
    } else if (arg == "--recursive" || arg == "-r") {
      options.recursive = true;
    } else if (arg == "--stats") {
      options.show_stats = true;
    } else if (arg == "--diff") {
      options.diff_mode = true;
    } else if (arg == "--stdin") {
      options.use_stdin = true;
    } else if (arg.starts_with("--style=")) {
      options.style = arg.substr(8);
    } else if (arg.starts_with("--config=")) {
      options.config_file = arg.substr(9);
    } else if (arg.starts_with("-")) {
      throw std::runtime_error("Unknown option: " + arg);
    } else {
      options.input_files.push_back(arg);
    }
  }

  // If no input files specified and not using stdin, default to stdin
  if (options.input_files.empty() && !options.use_stdin) {
    // Check if stdin has data (isatty check would be better but simplified here)
    options.use_stdin = true;
  }

  return options;
}

void FormatterCLI::print_help() {
  std::cout << R"(
Sivert Code Formatter (sivfmt) - Format Sivert source code

USAGE:
    sivfmt [OPTIONS] <files>...

OPTIONS:
    -i, --in-place          Format files in place
    --check                 Check if files are formatted (exit code 1 if not)
    -v, --verbose           Verbose output
    -r, --recursive         Process directories recursively
    --stats                 Show formatting statistics
    --diff                  Show diff of changes
    --style=<style>         Use predefined style (default, google, mozilla, webkit, microsoft)
    --config=<file>         Use configuration file
    -h, --help              Show this help message
    --version               Show version information

EXAMPLES:
    sivfmt src/main.sv                    # Format single file
    sivfmt -i src/*.sv                    # Format files in place
    sivfmt --check src/                   # Check formatting
    sivfmt --style=google src/            # Use Google style
    sivfmt --config=.sivfmt.toml src/     # Use custom config
)";
}

void FormatterCLI::print_version() {
  std::cout << "sivfmt 0.1.0 - Sivert Code Formatter" << std::endl;
}

// ConfigManager Implementation
std::optional<FormattingOptions> ConfigManager::load_from_file(
    const std::string& config_path) {
  try {
    std::ifstream file(config_path);
    if (!file.is_open()) {
      return std::nullopt;
    }

    std::string content((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
    file.close();

    // Try to parse as JSON
    if (config_path.ends_with(".json")) {
      return parse_json_config(content);
    }

    // Try to parse as TOML-like format
    if (config_path.ends_with(".toml") || config_path.ends_with(".sivfmt")) {
      return parse_toml_config(content);
    }

    return std::nullopt;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<FormattingOptions> ConfigManager::find_local_config() {
  // Check common config file names
  std::vector<std::string> config_names = {
      ".sivfmt.toml", ".sivfmt.json", "sivfmt.toml", "sivfmt.json"};

  for (const auto& name : config_names) {
    if (std::filesystem::exists(name)) {
      return load_from_file(name);
    }
  }

  return std::nullopt;
}

std::optional<FormattingOptions> ConfigManager::parse_json_config(
    const std::string& content) {
  try {
    auto json = nlohmann::json::parse(content);
    FormattingOptions options;

    if (json.contains("indent_size")) {
      options.indent_size = json["indent_size"].get<int>();
    }
    if (json.contains("use_tabs")) {
      options.use_tabs = json["use_tabs"].get<bool>();
    }
    if (json.contains("max_line_length")) {
      options.max_line_length = json["max_line_length"].get<int>();
    }
    if (json.contains("brace_style")) {
      std::string style = json["brace_style"].get<std::string>();
      if (style == "same_line") {
        options.brace_style = FormattingOptions::BraceStyle::SAME_LINE;
      } else if (style == "new_line") {
        options.brace_style = FormattingOptions::BraceStyle::NEW_LINE;
      }
    }
    if (json.contains("space_before_brace")) {
      options.space_before_brace = json["space_before_brace"].get<bool>();
    }
    if (json.contains("space_around_operators")) {
      options.space_around_operators =
          json["space_around_operators"].get<bool>();
    }

    return options;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<FormattingOptions> ConfigManager::parse_toml_config(
    const std::string& content) {
  // Simplified TOML parser - handles basic key-value pairs
  FormattingOptions options;
  std::istringstream stream(content);
  std::string line;

  while (std::getline(stream, line)) {
    // Skip comments and empty lines
    if (line.empty() || line[0] == '#')
      continue;

    // Parse key = value
    auto pos = line.find('=');
    if (pos == std::string::npos)
      continue;

    std::string key = trim(line.substr(0, pos));
    std::string value = trim(line.substr(pos + 1));

    if (key == "indent_size") {
      options.indent_size = std::stoi(value);
    } else if (key == "use_tabs") {
      options.use_tabs = (value == "true");
    } else if (key == "max_line_length") {
      options.max_line_length = std::stoi(value);
    } else if (key == "brace_style") {
      if (value == "\"same_line\"" || value == "same_line") {
        options.brace_style = FormattingOptions::BraceStyle::SAME_LINE;
      } else if (value == "\"new_line\"" || value == "new_line") {
        options.brace_style = FormattingOptions::BraceStyle::NEW_LINE;
      }
    } else if (key == "space_before_brace") {
      options.space_before_brace = (value == "true");
    } else if (key == "space_around_operators") {
      options.space_around_operators = (value == "true");
    }
  }

  return options;
}

bool ConfigManager::save_to_file(const std::string& config_path,
                                  const FormattingOptions& options) {
  try {
    std::ofstream file(config_path);
    if (!file.is_open()) {
      return false;
    }

    if (config_path.ends_with(".json")) {
      nlohmann::json json;
      json["indent_size"] = options.indent_size;
      json["use_tabs"] = options.use_tabs;
      json["max_line_length"] = options.max_line_length;
      json["brace_style"] =
          options.brace_style == FormattingOptions::BraceStyle::SAME_LINE
              ? "same_line"
              : "new_line";
      json["space_before_brace"] = options.space_before_brace;
      json["space_around_operators"] = options.space_around_operators;
      file << json.dump(2);
    } else {
      // TOML format
      file << "# Sivert Formatter Configuration\n";
      file << "indent_size = " << options.indent_size << "\n";
      file << "use_tabs = " << (options.use_tabs ? "true" : "false") << "\n";
      file << "max_line_length = " << options.max_line_length << "\n";
      file << "brace_style = \""
           << (options.brace_style == FormattingOptions::BraceStyle::SAME_LINE
                   ? "same_line"
                   : "new_line")
           << "\"\n";
      file << "space_before_brace = "
           << (options.space_before_brace ? "true" : "false") << "\n";
      file << "space_around_operators = "
           << (options.space_around_operators ? "true" : "false") << "\n";
    }

    return true;
  } catch (const std::exception&) {
    return false;
  }
}

std::string ConfigManager::trim(const std::string& str) {
  size_t start = str.find_first_not_of(" \t\n\r");
  if (start == std::string::npos)
    return "";
  size_t end = str.find_last_not_of(" \t\n\r");
  return str.substr(start, end - start + 1);
}

FormattingOptions ConfigManager::get_microsoft_style() {
  FormattingOptions options;
  options.indent_size = 4;
  options.max_line_length = 120;
  options.brace_style = FormattingOptions::BraceStyle::SAME_LINE;
  options.space_before_brace = true;
  options.space_around_operators = true;
  return options;
}

FormattingOptions ConfigManager::get_webkit_style() {
  FormattingOptions options;
  options.indent_size = 4;
  options.max_line_length = 100;
  options.brace_style = FormattingOptions::BraceStyle::NEW_LINE;
  options.space_before_brace = true;
  return options;
}

// BuildIntegration Implementation
std::string BuildIntegration::generate_ci_script(const std::string& build_system) {
  if (build_system == "github") {
    return R"(
name: Format Check
on: [push, pull_request]
jobs:
  format-check:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v3
      - name: Check formatting
        run: |
          sivfmt --check --recursive src/
)";
  } else if (build_system == "gitlab") {
    return R"(
format-check:
  script:
    - sivfmt --check --recursive src/
  only:
    - merge_requests
    - main
)";
  } else if (build_system == "circleci") {
    return R"(
version: 2.1
jobs:
  format-check:
    docker:
      - image: cimg/base:stable
    steps:
      - checkout
      - run: sivfmt --check --recursive src/
workflows:
  format-check:
    jobs:
      - format-check
)";
  }
  return "";
}

std::string BuildIntegration::generate_pre_commit_hook() {
  return R"(#!/bin/bash
# Pre-commit hook for Sivert code formatting
files=$(git diff --cached --name-only --diff-filter=ACM | grep '\.sv$')
if [ -n "$files" ]; then
    echo "Running sivfmt on staged files..."
    echo "$files" | xargs sivfmt -i
    echo "$files" | xargs git add
fi
)";
}

void BuildIntegration::generate_vscode_settings(
    const std::string& project_path,
    const FormattingOptions& options) {
  std::filesystem::path vscode_dir = std::filesystem::path(project_path) / ".vscode";
  std::filesystem::create_directories(vscode_dir);

  nlohmann::json settings;
  settings["sivert.formatter.indentSize"] = options.indent_size;
  settings["sivert.formatter.useTabs"] = options.use_tabs;
  settings["sivert.formatter.maxLineLength"] = options.max_line_length;
  settings["editor.formatOnSave"] = true;

  std::ofstream file(vscode_dir / "settings.json");
  file << settings.dump(2);
}

void BuildIntegration::generate_clion_settings(
    const std::string& project_path,
    const FormattingOptions& options) {
  // CLion uses .idea directory
  std::filesystem::path idea_dir = std::filesystem::path(project_path) / ".idea";
  std::filesystem::create_directories(idea_dir);

  std::ofstream file(idea_dir / "sivert-formatter.xml");
  file << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
  file << "<component name=\"SivertFormatterSettings\">\n";
  file << "  <option name=\"indentSize\" value=\"" << options.indent_size
       << "\"/>\n";
  file << "  <option name=\"useTabs\" value=\"" << (options.use_tabs ? "true" : "false")
       << "\"/>\n";
  file << "  <option name=\"maxLineLength\" value=\"" << options.max_line_length
       << "\"/>\n";
  file << "</component>\n";
}

}  // namespace sivert::formatter
