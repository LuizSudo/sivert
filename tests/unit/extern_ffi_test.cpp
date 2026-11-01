// Extern FFI Declaration Tests
// Verifies the `extern function` extension: the lexer recognizes the EXTERN
// keyword, the parser produces a FunctionDeclNode without a body
// (is_external=true), and the semantic phase registers its type so that calls
// resolve (previously this produced SEM700 "Cannot determine type of function
// being called"). Code generation emits a prototype only; body generation is
// already gated on `body != nullptr` in llvm_codegen.cpp.

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"

using namespace sivert;

namespace sivert {
namespace tests {

namespace {

bool parse_ok(const std::string& source,
              std::unique_ptr<ast::Program>* out_program) {
  Lexer lexer(source, "extern_test.sv");
  auto tokens = lexer.tokenize();
  Parser parser(tokens);
  auto ast = parser.parse();
  if (!ast || parser.has_errors()) {
    return false;
  }
  if (out_program) {
    *out_program = std::move(ast);
  }
  return true;
}

const ast::FunctionDeclNode* find_function(ast::Program& program,
                                           const std::string& name) {
  for (auto& decl : program.declarations) {
    if (!decl) {
      continue;
    }
    if (auto* fn = dynamic_cast<ast::FunctionDeclNode*>(decl.get())) {
      if (fn->name == name) {
        return fn;
      }
    }
  }
  return nullptr;
}

}  // namespace

class ExternFfiTest : public ::testing::Test {
 protected:
  sivert::semantic::SemanticAnalyzer analyzer_;
};

TEST_F(ExternFfiTest, ExternTokenizedAsKeyword) {
  Lexer lexer("extern", "extern_test.sv");
  auto tokens = lexer.tokenize();
  ASSERT_GE(tokens.size(), 1);
  EXPECT_EQ(tokens[0].type, TokenType::EXTERN);
}

TEST_F(ExternFfiTest, ExternFunctionDeclaredWithoutBody) {
  std::unique_ptr<ast::Program> ast;
  ASSERT_TRUE(parse_ok("extern function sqlite3_libversion() -> string", &ast));

  auto* fn = find_function(*ast, "sqlite3_libversion");
  ASSERT_NE(fn, nullptr);
  EXPECT_TRUE(fn->is_external);
  EXPECT_EQ(fn->body, nullptr);
}

TEST_F(ExternFfiTest, ExternFunctionCallsResolve) {
  const char* source =
      "extern function sqlite3_libversion() -> string\n"
      "function main() -> int {\n"
      "    let v = sqlite3_libversion()\n"
      "    return 0\n"
      "}\n";
  std::unique_ptr<ast::Program> ast;
  ASSERT_TRUE(parse_ok(source, &ast));
  analyzer_.analyze(*ast);
  EXPECT_FALSE(analyzer_.has_errors()) << analyzer_.get_error_report();
}

TEST_F(ExternFfiTest, ExternFunctionWithPointerParameters) {
  const char* source =
      "extern function sqlite3_open(filename: string, db: &long) -> int\n"
      "function main() -> int {\n"
      "    var handle: long = 0\n"
      "    let rc = sqlite3_open(\"test.db\", &handle)\n"
      "    return rc\n"
      "}\n";
  std::unique_ptr<ast::Program> ast;
  ASSERT_TRUE(parse_ok(source, &ast));
  analyzer_.analyze(*ast);
  EXPECT_FALSE(analyzer_.has_errors()) << analyzer_.get_error_report();
}

TEST_F(ExternFfiTest, UndeclaredFunctionCallStillFails) {
  const char* source =
      "function main() -> int {\n"
      "    return sqlite3_libversion()\n"
      "}\n";
  std::unique_ptr<ast::Program> ast;
  ASSERT_TRUE(parse_ok(source, &ast));
  analyzer_.analyze(*ast);
  EXPECT_TRUE(analyzer_.has_errors());
}

TEST_F(ExternFfiTest, ExternWithBodyIsRejected) {
  Lexer lexer("extern function foo() -> int { return 0 }", "extern_test.sv");
  Parser parser(lexer.tokenize());
  parser.parse();
  EXPECT_TRUE(parser.has_errors());
}

TEST_F(ExternFfiTest, ExternRequiresFunctionKeyword) {
  Lexer lexer("extern 42", "extern_test.sv");
  Parser parser(lexer.tokenize());
  parser.parse();
  EXPECT_TRUE(parser.has_errors());
}

}  // namespace tests
}  // namespace sivert
