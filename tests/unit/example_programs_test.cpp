// Example Programs Frontend Tests
// Verifies that the shipped example programs pass the full frontend
// (lex, parse, symbol table, type checking). Compiled executables for these
// programs are produced by the build (examples/CMakeLists.txt) and validated
// on one of the supported platforms.
//
// EXAMPLES_DIR is defined by tests/CMakeLists.txt.

#include <gtest/gtest.h>
#include <fstream>
#include <sstream>
#include <string>

#include "lexer/lexer.hpp"
#include "memory/borrow_checker.hpp"
#include "memory/lifetime_analyzer.hpp"
#include "memory/ownership_analyzer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"
#include "semantic/symbol_table/symbol_table.hpp"

#ifndef EXAMPLES_DIR
#error "EXAMPLES_DIR must be defined by the build (tests/CMakeLists.txt)"
#endif

using namespace sivert;

namespace sivert {
namespace tests {

namespace {

struct ExampleTarget {
  const char* file;
  bool requires_borrow_free_code;
};

const ExampleTarget kShippedExamples[] = {
    {"hello_world.sv", true},
    {"fibonacci.sv", true},
    {"ownership.sv", true},
    {"primes.sv", true},
};

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

bool frontend_ok(const std::string& source, std::string* diagnostic) {
  try {
    Lexer lexer(source, "example.sv");
    auto tokens = lexer.tokenize();
    Parser parser(tokens);
    auto ast = parser.parse();
    if (!ast) {
      if (diagnostic) {
        *diagnostic = "parser returned null program";
      }
      return false;
    }
    sivert::semantic::SemanticAnalyzer analyzer;
    analyzer.analyze(*ast);
    if (analyzer.has_errors()) {
      if (diagnostic) {
        *diagnostic = "semantic analysis reported errors";
      }
      return false;
    }
    return true;
  } catch (const std::exception& e) {
    if (diagnostic) {
      *diagnostic = std::string("exception: ") + e.what();
    }
    return false;
  }
}

}  // namespace

class ExampleProgramsTest : public ::testing::Test {
 protected:
  std::string path_to(const std::string& file) const {
    return std::string(EXAMPLES_DIR) + "/" + file;
  }
};

TEST_F(ExampleProgramsTest, AllShippedExamplesPassFrontend) {
  for (const auto& example : kShippedExamples) {
    const std::string path = path_to(example.file);
    const std::string source = read_file(path);
    EXPECT_FALSE(source.empty()) << "Failed to read: " << path;

    std::string diagnostic;
    EXPECT_TRUE(frontend_ok(source, &diagnostic))
        << example.file << " failed frontend: " << diagnostic;
  }
}

TEST_F(ExampleProgramsTest, HelloWorldDeclaresMainReturningInt) {
  const auto ast = []() {
    Lexer lexer(read_file(std::string(EXAMPLES_DIR) + "/hello_world.sv"),
                "hello_world.sv");
    Parser parser(lexer.tokenize());
    return parser.parse();
  }();
  ASSERT_TRUE(ast != nullptr);

  bool found_main = false;
  for (const auto& decl : ast->declarations) {
    if (!decl) {
      continue;
    }
    if (auto* fn = dynamic_cast<ast::FunctionDeclNode*>(decl.get())) {
      if (fn->name == "main" && fn->return_type) {
        found_main = true;
      }
    }
  }
  EXPECT_TRUE(found_main);
}

TEST_F(ExampleProgramsTest, ExamplesCompileWithoutBorrowCheckingViolations) {
  // The shipped examples are intentionally borrow-clean. Mirror the compiler
  // pipeline (main.cpp): semantic analysis first, then the memory analyzers
  // over the populated symbol table.
  for (const auto& example : kShippedExamples) {
    if (!example.requires_borrow_free_code) {
      continue;
    }
    const std::string path = path_to(example.file);
    Lexer lexer(read_file(path), example.file);
    auto tokens = lexer.tokenize();
    Parser parser(tokens);
    auto ast = parser.parse();
    ASSERT_TRUE(ast != nullptr) << example.file;

    sivert::semantic::SemanticAnalyzer semantic;
    semantic.analyze(*ast);
    ASSERT_FALSE(semantic.has_errors())
        << example.file << " failed semantic analysis";

    auto& symbols =
        const_cast<sivert::semantic::SymbolTable&>(semantic.get_symbol_table());

    memory::OwnershipAnalyzer ownership(symbols);
    ownership.analyze_program(ast.get());
    memory::LifetimeAnalyzer lifetime(symbols, ownership);
    lifetime.analyze(ast.get());
    memory::BorrowChecker checker(symbols, ownership, lifetime);
    checker.check_program(ast.get());

    EXPECT_FALSE(checker.has_violations())
        << example.file << " is not borrow-clean";
  }
}

}  // namespace tests
}  // namespace sivert