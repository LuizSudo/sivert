#pragma once
#include <string>
#include <vector>
#include "options.hpp"

namespace sivert {
namespace ast {
class ASTNode;
}
}  // namespace sivert

namespace sivert::cli {

class CLI {
 public:
  CLI();

  // Parse command line arguments
  bool parse_arguments(int argc, char* argv[]);

  // Execute the compiler with parsed options
  int execute();

  // Get parsed options
  const CompilerOptions& get_options() const { return options_; }

  // Print help message
  void print_help() const;

  // Print version information
  void print_version() const;

 private:
  CompilerOptions options_;
  std::string program_name_;

  // Argument parsing helpers
  bool parse_option(const std::string& arg, int& i, int argc, char* argv[]);
  bool parse_short_option(const std::string& arg, int& i, int argc,
                          char* argv[]);
  bool parse_long_option(const std::string& arg, int& i, int argc,
                         char* argv[]);

  // Get next argument value
  std::string get_next_arg(int& i, int argc, char* argv[],
                           const std::string& option);

  // Validation
  bool validate_options();

  // Error reporting
  void error(const std::string& message);
  void warning(const std::string& message);

  // AST printing helpers (defined in cli.cpp)
  void print_indent(int indent);
  void print_ast(ast::ASTNode* node, int indent);
};

}  // namespace sivert::cli
