#include "cli.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

// Generated version header (from ${CMAKE_BINARY_DIR}/include)
#include <sivert/version.hpp>

// Lexer
#include "../lexer/lexer.hpp"
#include "../lexer/token.hpp"

// Parser
#include "../parser/ast/ast.hpp"
#include "../parser/parser.hpp"

// Semantic Analysis
#include "../semantic/analyzer.hpp"

// Memory Analysis
#include "../memory/ownership_analyzer.hpp"
#include "../memory/lifetime_analyzer.hpp"
#include "../memory/borrow_checker.hpp"

// Code Generation
#include "../codegen/codegen.hpp"
#include "../codegen/llvm/llvm_codegen.hpp"

// Forward declaration of the main compilation pipeline
int compile_file(const sivert::cli::CompilerOptions& options);

namespace sivert::cli {

CLI::CLI() : program_name_("sivert") {}

bool CLI::parse_arguments(int argc, char* argv[]) {
  if (argc < 1)
    return false;

  program_name_ = std::filesystem::path(argv[0]).filename().string();

  // No arguments - show help
  if (argc == 1) {
    print_help();
    return false;
  }

  // Parse arguments
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];

    // Help or version
    if (arg == "-h" || arg == "--help") {
      print_help();
      return false;
    }
    if (arg == "-v" || arg == "--version") {
      print_version();
      return false;
    }

    // Options
    if (arg[0] == '-') {
      if (!parse_option(arg, i, argc, argv)) {
        return false;
      }
    } else {
      // Input file
      options_.input_files.push_back(arg);
    }
  }

  return validate_options();
}

bool CLI::parse_option(const std::string& arg, int& i, int argc, char* argv[]) {
  if (arg.size() > 1 && arg[1] == '-') {
    return parse_long_option(arg, i, argc, argv);
  } else {
    return parse_short_option(arg, i, argc, argv);
  }
}

bool CLI::parse_short_option(const std::string& arg, int& i, int argc,
                             char* argv[]) {
  // Handle combined short options like -O2
  if (arg.size() > 2 && arg[1] == 'O') {
    try {
      options_.optimization_level = string_to_optimization_level(arg.substr(2));
      return true;
    } catch (const std::exception& e) {
      error(e.what());
      return false;
    }
  }

  char opt = arg.size() > 1 ? arg[1] : '\0';

  switch (opt) {
    case 'o':
      options_.output_file = get_next_arg(i, argc, argv, "-o");
      return !options_.output_file.empty();

    case 'c':
      options_.output_format = OutputFormat::OBJECT;
      return true;

    case 'S':
      options_.output_format = OutputFormat::ASSEMBLY;
      return true;

    case 'g':
      options_.generate_debug_info = true;
      return true;

    case 'v':
      options_.verbose = true;
      return true;

    case 'W':
      if (arg == "-Werror") {
        options_.warnings_as_errors = true;
      } else if (arg == "-Wall") {
        // Enable all warnings (default)
      } else if (arg == "-w") {
        options_.no_warnings = true;
      }
      return true;

    case 'I':
      options_.include_paths.push_back(get_next_arg(i, argc, argv, "-I"));
      return true;

    case 'L':
      options_.library_paths.push_back(get_next_arg(i, argc, argv, "-L"));
      return true;

    case 'l':
      options_.libraries.push_back(get_next_arg(i, argc, argv, "-l"));
      return true;

    default:
      error("Unknown option: " + arg);
      return false;
  }
}

bool CLI::parse_long_option(const std::string& arg, int& i, int argc,
                            char* argv[]) {
  // Extract option name and value (for --option=value syntax)
  std::string opt_name = arg;
  std::string opt_value;

  size_t eq_pos = arg.find('=');
  if (eq_pos != std::string::npos) {
    opt_name = arg.substr(0, eq_pos);
    opt_value = arg.substr(eq_pos + 1);
  }

  // Output options
  if (opt_name == "--output" || opt_name == "--out") {
    options_.output_file =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    return !options_.output_file.empty();
  }

  if (opt_name == "--emit") {
    std::string format =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    try {
      options_.output_format = string_to_output_format(format);
      return true;
    } catch (const std::exception& e) {
      error(e.what());
      return false;
    }
  }

  // Optimization
  if (opt_name == "--opt" || opt_name == "--optimize") {
    std::string level =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    try {
      options_.optimization_level = string_to_optimization_level(level);
      return true;
    } catch (const std::exception& e) {
      error(e.what());
      return false;
    }
  }

  if (opt_name == "--lto") {
    options_.enable_lto = true;
    return true;
  }

  // Target
  if (opt_name == "--target") {
    std::string arch =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    try {
      options_.target_arch = string_to_target_arch(arch);
      return true;
    } catch (const std::exception& e) {
      error(e.what());
      return false;
    }
  }

  if (opt_name == "--target-triple") {
    options_.target_triple =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    return true;
  }

  if (opt_name == "--target-cpu") {
    options_.target_cpu =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    return true;
  }

  // Debug
  if (opt_name == "--debug" || opt_name == "--debug-info") {
    options_.generate_debug_info = true;
    return true;
  }

  if (opt_name == "--emit-llvm") {
    options_.emit_llvm_ir = true;
    return true;
  }

  if (opt_name == "--emit-asm") {
    options_.emit_assembly = true;
    return true;
  }

  if (opt_name == "--dump-ast") {
    options_.dump_ast = true;
    return true;
  }

  if (opt_name == "--dump-tokens") {
    options_.dump_tokens = true;
    return true;
  }

  if (opt_name == "--verbose") {
    options_.verbose = true;
    return true;
  }

  // Analysis
  if (opt_name == "--check" || opt_name == "--check-only") {
    options_.check_only = true;
    return true;
  }

  // Memory safety
  if (opt_name == "--no-ownership-check") {
    options_.enable_ownership_analysis = false;
    return true;
  }

  if (opt_name == "--no-lifetime-check") {
    options_.enable_lifetime_analysis = false;
    return true;
  }

  if (opt_name == "--no-borrow-check") {
    options_.enable_borrow_checking = false;
    return true;
  }

  if (opt_name == "--strict-memory") {
    options_.strict_memory_safety = true;
    return true;
  }

  // JIT
  if (opt_name == "--jit") {
    options_.enable_jit = true;
    return true;
  }

  if (opt_name == "--jit-entry") {
    options_.jit_entry_point =
        opt_value.empty() ? get_next_arg(i, argc, argv, opt_name) : opt_value;
    return true;
  }

  // Linking
  if (opt_name == "--static") {
    options_.static_link = true;
    return true;
  }

  // Timing
  if (opt_name == "--time" || opt_name == "--timings") {
    options_.show_timings = true;
    return true;
  }

  if (opt_name == "--stats" || opt_name == "--statistics") {
    options_.show_statistics = true;
    return true;
  }

  // Color
  if (opt_name == "--color") {
    std::string value = opt_value.empty() ? "always" : opt_value;
    options_.color_output = (value == "always" || value == "auto");
    return true;
  }

  if (opt_name == "--no-color") {
    options_.color_output = false;
    return true;
  }

  error("Unknown option: " + opt_name);
  return false;
}

std::string CLI::get_next_arg(int& i, int argc, char* argv[],
                              const std::string& option) {
  if (i + 1 >= argc) {
    error("Option " + option + " requires an argument");
    return "";
  }
  return argv[++i];
}

bool CLI::validate_options() {
  // Check for input files
  if (options_.input_files.empty()) {
    error("No input files specified");
    return false;
  }

  // Set default output file if not specified
  if (options_.output_file.empty() && !options_.check_only) {
    std::string base =
        std::filesystem::path(options_.input_files[0]).stem().string();
    options_.output_file = base + options_.get_output_extension();
  }

  return true;
}

int CLI::execute() {
  return ::compile_file(options_);
}

void CLI::print_help() const {
  std::cout << "Sivert Compiler - A modern systems programming language\n\n";
  std::cout << "USAGE:\n";
  std::cout << "  " << program_name_ << " [OPTIONS] <input-files>\n\n";

  std::cout << "OPTIONS:\n";
  std::cout << "  -h, --help                 Show this help message\n";
  std::cout << "  -v, --version              Show version information\n";
  std::cout << "  -o, --output <file>        Write output to <file>\n";
  std::cout << "  -c                         Compile to object file\n";
  std::cout << "  -S                         Compile to assembly\n";
  std::cout << "  --emit <format>            Emit specific format "
               "(exe|obj|asm|ll|bc|ast)\n\n";

  std::cout << "OPTIMIZATION:\n";
  std::cout << "  -O0                        No optimization (default)\n";
  std::cout << "  -O1                        Basic optimization\n";
  std::cout << "  -O2                        Moderate optimization\n";
  std::cout << "  -O3                        Aggressive optimization\n";
  std::cout << "  -Os                        Optimize for size\n";
  std::cout << "  -Oz                        Optimize aggressively for size\n";
  std::cout << "  --lto                      Enable link-time optimization\n\n";

  std::cout << "TARGET:\n";
  std::cout << "  --target <arch>            Target architecture "
               "(x86_64|aarch64|riscv64|wasm32)\n";
  std::cout << "  --target-triple <triple>   LLVM target triple\n";
  std::cout
      << "  --target-cpu <cpu>         Target CPU (e.g., native, haswell)\n\n";

  std::cout << "DEBUG:\n";
  std::cout << "  -g, --debug                Generate debug information\n";
  std::cout << "  --emit-llvm                Emit LLVM IR (.ll file)\n";
  std::cout << "  --emit-asm                 Emit assembly (.s file)\n";
  std::cout << "  --dump-ast                 Dump AST to file\n";
  std::cout << "  --dump-tokens              Dump tokens to stdout\n";
  std::cout << "  --verbose                  Verbose output\n\n";

  std::cout << "ANALYSIS:\n";
  std::cout << "  --check                    Only run semantic analysis\n";
  std::cout << "  -Werror                    Treat warnings as errors\n";
  std::cout << "  -w                         Disable warnings\n\n";

  std::cout << "MEMORY SAFETY:\n";
  std::cout << "  --no-ownership-check       Disable ownership analysis\n";
  std::cout << "  --no-lifetime-check        Disable lifetime analysis\n";
  std::cout << "  --no-borrow-check          Disable borrow checking\n";
  std::cout
      << "  --strict-memory            Enable strict memory safety mode\n\n";

  std::cout << "JIT:\n";
  std::cout
      << "  --jit                      Enable JIT compilation and execution\n";
  std::cout
      << "  --jit-entry <name>         JIT entry point (default: main)\n\n";

  std::cout << "LINKING:\n";
  std::cout << "  -L <path>                  Add library search path\n";
  std::cout << "  -l <lib>                   Link with library\n";
  std::cout << "  --static                   Static linking\n\n";

  std::cout << "OTHER:\n";
  std::cout << "  -I <path>                  Add include path\n";
  std::cout << "  --time                     Show compilation timings\n";
  std::cout << "  --stats                    Show compilation statistics\n";
  std::cout
      << "  --color <when>             Colorize output (always|auto|never)\n";
  std::cout << "  --no-color                 Disable colored output\n\n";

  std::cout << "EXAMPLES:\n";
  std::cout << "  " << program_name_
            << " main.sv                    # Compile to executable\n";
  std::cout << "  " << program_name_
            << " -O2 -o app main.sv         # Optimized build\n";
  std::cout << "  " << program_name_
            << " -c module.sv               # Compile to object file\n";
  std::cout << "  " << program_name_
            << " --emit ll main.sv          # Emit LLVM IR\n";
  std::cout << "  " << program_name_
            << " --jit main.sv              # JIT compile and run\n";
  std::cout << "  " << program_name_
            << " --check main.sv            # Check syntax only\n";
}

void CLI::print_version() const {
  std::cout << "Sivert Compiler "
            << sivert::version::get_full_version_string() << "\n";
  std::cout << "LLVM version: " << LLVM_VERSION_STRING << "\n";
  std::cout << "Build date: " << __DATE__ << " " << __TIME__ << "\n";
}

void CLI::error(const std::string& message) {
  if (options_.color_output) {
    std::cerr << "\033[1;31merror:\033[0m " << message << "\n";
  } else {
    std::cerr << "error: " << message << "\n";
  }
}

void CLI::warning(const std::string& message) {
  if (options_.no_warnings)
    return;

  if (options_.color_output) {
    std::cerr << "\033[1;33mwarning:\033[0m " << message << "\n";
  } else {
    std::cerr << "warning: " << message << "\n";
  }
}

void CLI::print_indent(int indent) {
  for (int i = 0; i < indent; ++i) {
    std::cout << "  ";
  }
}

void CLI::print_ast(ast::ASTNode* node, int indent) {
  if (!node)
    return;

  print_indent(indent);

  // Print node type and basic info
  switch (node->type) {
    case ast::NodeType::PROGRAM: {
      auto* prog = static_cast<ast::Program*>(node);
      std::cout << "Program (" << prog->declarations.size()
                << " declarations)\n";
      for (const auto& decl : prog->declarations) {
        print_ast(decl.get(), indent + 1);
      }
      break;
    }

    case ast::NodeType::VARIABLE_DECL: {
      auto* var = static_cast<ast::VariableDeclNode*>(node);
      std::cout << "VariableDecl: " << var->name;
      if (var->declared_type) {
        std::cout << " : " << var->declared_type->to_string();
      }
      std::cout << "\n";
      if (var->initializer) {
        print_ast(var->initializer.get(), indent + 1);
      }
      break;
    }

    case ast::NodeType::FUNCTION_DECL: {
      auto* func = static_cast<ast::FunctionDeclNode*>(node);
      std::cout << "FunctionDecl: " << func->name;
      std::cout << " (" << func->parameters.size() << " params)";
      if (func->return_type) {
        std::cout << " -> " << func->return_type->to_string();
      }
      std::cout << "\n";

      // Print parameters
      for (const auto& param : func->parameters) {
        print_indent(indent + 1);
        std::cout << "Param: " << param->name;
        if (param->parameter_type) {
          std::cout << " : " << param->parameter_type->to_string();
        }
        std::cout << "\n";
      }

      // Print body
      if (func->body) {
        print_ast(func->body.get(), indent + 1);
      }
      break;
    }

    case ast::NodeType::CLASS_DECL: {
      auto* cls = static_cast<ast::ClassDeclNode*>(node);
      std::cout << "ClassDecl: " << cls->name << "\n";
      for (const auto& member : cls->members) {
        print_ast(member.get(), indent + 1);
      }
      break;
    }

    case ast::NodeType::BLOCK_STMT: {
      auto* block = static_cast<ast::BlockStmtNode*>(node);
      std::cout << "Block (" << block->statements.size() << " statements)\n";
      for (const auto& stmt : block->statements) {
        print_ast(stmt.get(), indent + 1);
      }
      break;
    }

    case ast::NodeType::IF_STMT: {
      auto* if_stmt = static_cast<ast::IfStmtNode*>(node);
      std::cout << "IfStmt\n";
      print_indent(indent + 1);
      std::cout << "Condition:\n";
      print_ast(if_stmt->condition.get(), indent + 2);
      print_indent(indent + 1);
      std::cout << "Then:\n";
      print_ast(if_stmt->then_body.get(), indent + 2);
      if (if_stmt->else_body) {
        print_indent(indent + 1);
        std::cout << "Else:\n";
        print_ast(if_stmt->else_body.get(), indent + 2);
      }
      break;
    }

    case ast::NodeType::WHILE_STMT: {
      auto* while_stmt = static_cast<ast::WhileStmtNode*>(node);
      std::cout << "WhileStmt\n";
      print_indent(indent + 1);
      std::cout << "Condition:\n";
      print_ast(while_stmt->condition.get(), indent + 2);
      print_indent(indent + 1);
      std::cout << "Body:\n";
      print_ast(while_stmt->body.get(), indent + 2);
      break;
    }

    case ast::NodeType::FOR_STMT: {
      auto* for_stmt = static_cast<ast::ForStmtNode*>(node);
      std::cout << "ForStmt\n";
      if (for_stmt->init) {
        print_indent(indent + 1);
        std::cout << "Init:\n";
        print_ast(for_stmt->init.get(), indent + 2);
      }
      if (for_stmt->condition) {
        print_indent(indent + 1);
        std::cout << "Condition:\n";
        print_ast(for_stmt->condition.get(), indent + 2);
      }
      if (for_stmt->update) {
        print_indent(indent + 1);
        std::cout << "Update:\n";
        print_ast(for_stmt->update.get(), indent + 2);
      }
      if (for_stmt->body) {
        print_indent(indent + 1);
        std::cout << "Body:\n";
        print_ast(for_stmt->body.get(), indent + 2);
      }
      if (for_stmt->else_body) {
        print_indent(indent + 1);
        std::cout << "Else:\n";
        print_ast(for_stmt->else_body.get(), indent + 2);
      }
      break;
    }

    case ast::NodeType::RETURN_STMT: {
      auto* ret = static_cast<ast::ReturnStmtNode*>(node);
      std::cout << "ReturnStmt\n";
      if (ret->value) {
        print_ast(ret->value.get(), indent + 1);
      }
      break;
    }

    case ast::NodeType::EXPRESSION_STMT: {
      auto* expr_stmt = static_cast<ast::ExpressionStmtNode*>(node);
      std::cout << "ExpressionStmt\n";
      print_ast(expr_stmt->expression.get(), indent + 1);
      break;
    }

    case ast::NodeType::BINARY_OP: {
      auto* binop = static_cast<ast::BinaryOpNode*>(node);
      std::cout << "BinaryOp: " << binop->op << "\n";
      print_indent(indent + 1);
      std::cout << "Left:\n";
      print_ast(binop->left.get(), indent + 2);
      print_indent(indent + 1);
      std::cout << "Right:\n";
      print_ast(binop->right.get(), indent + 2);
      break;
    }

    case ast::NodeType::UNARY_OP: {
      auto* unop = static_cast<ast::UnaryOpNode*>(node);
      std::cout << "UnaryOp: " << unop->op << "\n";
      print_ast(unop->operand.get(), indent + 1);
      break;
    }

    case ast::NodeType::CALL: {
      auto* call = static_cast<ast::CallNode*>(node);
      std::cout << "Call (" << call->arguments.size() << " args)\n";
      print_indent(indent + 1);
      std::cout << "Callee:\n";
      print_ast(call->callee.get(), indent + 2);
      for (size_t i = 0; i < call->arguments.size(); ++i) {
        print_indent(indent + 1);
        std::cout << "Arg[" << i << "]:\n";
        print_ast(call->arguments[i].value.get(), indent + 2);
      }
      break;
    }

    case ast::NodeType::MEMBER_ACCESS: {
      auto* member = static_cast<ast::MemberAccessNode*>(node);
      std::cout << "MemberAccess: ." << member->member << "\n";
      print_ast(member->object.get(), indent + 1);
      break;
    }

    case ast::NodeType::INDEX_ACCESS: {
      auto* index = static_cast<ast::IndexAccessNode*>(node);
      std::cout << "IndexAccess\n";
      print_indent(indent + 1);
      std::cout << "Object:\n";
      print_ast(index->object.get(), indent + 2);
      print_indent(indent + 1);
      std::cout << "Index:\n";
      print_ast(index->index.get(), indent + 2);
      break;
    }

    case ast::NodeType::ASSIGNMENT: {
      auto* assign = static_cast<ast::AssignmentNode*>(node);
      std::cout << "Assignment\n";
      print_indent(indent + 1);
      std::cout << "Target:\n";
      print_ast(assign->left.get(), indent + 2);
      print_indent(indent + 1);
      std::cout << "Value:\n";
      print_ast(assign->right.get(), indent + 2);
      break;
    }

    case ast::NodeType::IDENTIFIER: {
      auto* ident = static_cast<ast::IdentifierNode*>(node);
      std::cout << "Identifier: " << ident->name << "\n";
      break;
    }

    case ast::NodeType::INTEGER_LITERAL: {
      auto* lit = static_cast<ast::IntegerLiteralNode*>(node);
      std::cout << "IntegerLiteral: " << lit->value << "\n";
      break;
    }

    case ast::NodeType::FLOAT_LITERAL: {
      auto* lit = static_cast<ast::FloatLiteralNode*>(node);
      std::cout << "FloatLiteral: " << lit->value << "\n";
      break;
    }

    case ast::NodeType::STRING_LITERAL: {
      auto* lit = static_cast<ast::StringLiteralNode*>(node);
      std::cout << "StringLiteral: \"" << lit->value << "\"\n";
      break;
    }

    case ast::NodeType::BOOLEAN_LITERAL: {
      auto* lit = static_cast<ast::BooleanLiteralNode*>(node);
      std::cout << "BooleanLiteral: " << (lit->value ? "true" : "false")
                << "\n";
      break;
    }

    case ast::NodeType::ARRAY_LITERAL: {
      auto* arr = static_cast<ast::ArrayLiteralNode*>(node);
      std::cout << "ArrayLiteral (" << arr->elements.size() << " elements)\n";
      for (size_t i = 0; i < arr->elements.size(); ++i) {
        print_indent(indent + 1);
        std::cout << "[" << i << "]:\n";
        print_ast(arr->elements[i].get(), indent + 2);
      }
      break;
    }

    case ast::NodeType::BREAK_STMT:
      std::cout << "BreakStmt\n";
      break;

    case ast::NodeType::CONTINUE_STMT:
      std::cout << "ContinueStmt\n";
      break;

    default:
      std::cout << "<Unknown Node Type: " << static_cast<int>(node->type)
                << ">\n";
      break;
  }
}

}  // namespace sivert::cli
