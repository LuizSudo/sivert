#include <gtest/gtest.h>
#include "../../src/memory/borrow_checker.hpp"
#include "../../src/memory/lifetime_analyzer.hpp"
#include "../../src/memory/ownership_analyzer.hpp"
#include "../../src/parser/ast/expressions.hpp"
#include "../../src/parser/ast/statements.hpp"
#include "../../src/semantic/analyzer.hpp"

using namespace sivert::memory;
using namespace sivert::semantic;
using namespace sivert::parser::ast;

class MemorySafetyTest : public ::testing::Test {
 protected:
  void SetUp() override {
    error_reporter = std::make_unique<ErrorReporter>();
    ownership_analyzer = std::make_unique<OwnershipAnalyzer>(*error_reporter);
    lifetime_analyzer = std::make_unique<LifetimeAnalyzer>(*error_reporter);
    borrow_checker = std::make_unique<BorrowChecker>(*error_reporter);
  }

  std::unique_ptr<ErrorReporter> error_reporter;
  std::unique_ptr<OwnershipAnalyzer> ownership_analyzer;
  std::unique_ptr<LifetimeAnalyzer> lifetime_analyzer;
  std::unique_ptr<BorrowChecker> borrow_checker;
};

// Test Ownership Analysis
TEST_F(MemorySafetyTest, Ownership_BasicMove) {
  // Test: let a = vec![1, 2, 3]; let b = a; // a is moved
  auto vec_expr = std::make_shared<ArrayLiteralExpr>();
  vec_expr->elements = {std::make_shared<LiteralExpr>(1),
                        std::make_shared<LiteralExpr>(2),
                        std::make_shared<LiteralExpr>(3)};

  auto var_a = std::make_shared<VarDeclStmt>("a", nullptr, vec_expr);
  auto var_b = std::make_shared<VarDeclStmt>(
      "b", nullptr, std::make_shared<IdentifierExpr>("a"));

  // Analyze ownership
  ownership_analyzer->analyze_statement(*var_a);
  ownership_analyzer->analyze_statement(*var_b);

  // Verify ownership transfer
  EXPECT_TRUE(ownership_analyzer->is_moved("a"));
  EXPECT_TRUE(ownership_analyzer->is_owner("b"));
}

TEST_F(MemorySafetyTest, Ownership_UseAfterMove) {
  // Test: let a = vec![1]; let b = a; println(a); // Error: use after move
  auto vec_expr = std::make_shared<ArrayLiteralExpr>();
  vec_expr->elements = {std::make_shared<LiteralExpr>(1)};

  auto var_a = std::make_shared<VarDeclStmt>("a", nullptr, vec_expr);
  auto var_b = std::make_shared<VarDeclStmt>(
      "b", nullptr, std::make_shared<IdentifierExpr>("a"));
  auto use_a =
      std::make_shared<ExpressionStmt>(std::make_shared<IdentifierExpr>("a"));

  // Analyze ownership
  ownership_analyzer->analyze_statement(*var_a);
  ownership_analyzer->analyze_statement(*var_b);
  ownership_analyzer->analyze_statement(*use_a);

  // Should report use-after-move error
  EXPECT_FALSE(error_reporter->get_errors().empty());
  EXPECT_TRUE(std::any_of(
      error_reporter->get_errors().begin(), error_reporter->get_errors().end(),
      [](const auto& error) {
        return error.message.find("use after move") != std::string::npos;
      }));
}

TEST_F(MemorySafetyTest, Ownership_BorrowInsteadOfMove) {
  // Test: let a = vec![1]; let b = &a; println(a); // OK: borrow instead of move
  auto vec_expr = std::make_shared<ArrayLiteralExpr>();
  vec_expr->elements = {std::make_shared<LiteralExpr>(1)};

  auto var_a = std::make_shared<VarDeclStmt>("a", nullptr, vec_expr);
  auto borrow_expr = std::make_shared<UnaryExpr>(
      UnaryOp::REFERENCE, std::make_shared<IdentifierExpr>("a"));
  auto var_b = std::make_shared<VarDeclStmt>("b", nullptr, borrow_expr);
  auto use_a =
      std::make_shared<ExpressionStmt>(std::make_shared<IdentifierExpr>("a"));

  // Analyze ownership
  ownership_analyzer->analyze_statement(*var_a);
  ownership_analyzer->analyze_statement(*var_b);
  ownership_analyzer->analyze_statement(*use_a);

  // Should not report errors
  EXPECT_TRUE(error_reporter->get_errors().empty());
  EXPECT_TRUE(ownership_analyzer->is_owner("a"));
  EXPECT_TRUE(ownership_analyzer->is_borrower("b"));
}

// Test Lifetime Analysis
TEST_F(MemorySafetyTest, Lifetime_DanglingReference) {
  // Test: let r; { let x = 5; r = &x; } println(r); // Error: dangling reference
  auto inner_block = std::make_shared<BlockStmt>();
  auto var_x = std::make_shared<VarDeclStmt>("x", nullptr,
                                             std::make_shared<LiteralExpr>(5));
  auto borrow_x = std::make_shared<UnaryExpr>(
      UnaryOp::REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto assign_r = std::make_shared<AssignmentExpr>(
      std::make_shared<IdentifierExpr>("r"), borrow_x);

  inner_block->statements = {var_x, std::make_shared<ExpressionStmt>(assign_r)};

  auto var_r = std::make_shared<VarDeclStmt>("r", nullptr, nullptr);
  auto use_r =
      std::make_shared<ExpressionStmt>(std::make_shared<IdentifierExpr>("r"));

  // Analyze lifetimes
  lifetime_analyzer->analyze_statement(*var_r);
  lifetime_analyzer->analyze_statement(*inner_block);
  lifetime_analyzer->analyze_statement(*use_r);

  // Should report dangling reference error
  EXPECT_FALSE(error_reporter->get_errors().empty());
  EXPECT_TRUE(
      std::any_of(error_reporter->get_errors().begin(),
                  error_reporter->get_errors().end(), [](const auto& error) {
                    return error.message.find("dangling") != std::string::npos;
                  }));
}

TEST_F(MemorySafetyTest, Lifetime_ValidReference) {
  // Test: let x = 5; let r = &x; println(r); // OK: valid reference
  auto var_x = std::make_shared<VarDeclStmt>("x", nullptr,
                                             std::make_shared<LiteralExpr>(5));
  auto borrow_x = std::make_shared<UnaryExpr>(
      UnaryOp::REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r = std::make_shared<VarDeclStmt>("r", nullptr, borrow_x);
  auto use_r =
      std::make_shared<ExpressionStmt>(std::make_shared<IdentifierExpr>("r"));

  // Analyze lifetimes
  lifetime_analyzer->analyze_statement(*var_x);
  lifetime_analyzer->analyze_statement(*var_r);
  lifetime_analyzer->analyze_statement(*use_r);

  // Should not report errors
  EXPECT_TRUE(error_reporter->get_errors().empty());
}

// Test Borrow Checking
TEST_F(MemorySafetyTest, BorrowChecker_MutableAndImmutableBorrow) {
  // Test: let mut x = 5; let r1 = &x; let r2 = &mut x; // Error: mutable borrow while immutable exists
  auto var_x = std::make_shared<VarDeclStmt>("x", nullptr,
                                             std::make_shared<LiteralExpr>(5));
  var_x->is_mutable = true;

  auto immut_borrow = std::make_shared<UnaryExpr>(
      UnaryOp::REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r1 = std::make_shared<VarDeclStmt>("r1", nullptr, immut_borrow);

  auto mut_borrow = std::make_shared<UnaryExpr>(
      UnaryOp::MUTABLE_REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r2 = std::make_shared<VarDeclStmt>("r2", nullptr, mut_borrow);

  // Analyze borrows
  borrow_checker->analyze_statement(*var_x);
  borrow_checker->analyze_statement(*var_r1);
  borrow_checker->analyze_statement(*var_r2);

  // Should report borrow conflict error
  EXPECT_FALSE(error_reporter->get_errors().empty());
  EXPECT_TRUE(
      std::any_of(error_reporter->get_errors().begin(),
                  error_reporter->get_errors().end(), [](const auto& error) {
                    return error.message.find("borrow") != std::string::npos;
                  }));
}

TEST_F(MemorySafetyTest, BorrowChecker_MultipleMutableBorrows) {
  // Test: let mut x = 5; let r1 = &mut x; let r2 = &mut x; // Error: multiple mutable borrows
  auto var_x = std::make_shared<VarDeclStmt>("x", nullptr,
                                             std::make_shared<LiteralExpr>(5));
  var_x->is_mutable = true;

  auto mut_borrow1 = std::make_shared<UnaryExpr>(
      UnaryOp::MUTABLE_REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r1 = std::make_shared<VarDeclStmt>("r1", nullptr, mut_borrow1);

  auto mut_borrow2 = std::make_shared<UnaryExpr>(
      UnaryOp::MUTABLE_REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r2 = std::make_shared<VarDeclStmt>("r2", nullptr, mut_borrow2);

  // Analyze borrows
  borrow_checker->analyze_statement(*var_x);
  borrow_checker->analyze_statement(*var_r1);
  borrow_checker->analyze_statement(*var_r2);

  // Should report multiple mutable borrow error
  EXPECT_FALSE(error_reporter->get_errors().empty());
  EXPECT_TRUE(std::any_of(
      error_reporter->get_errors().begin(), error_reporter->get_errors().end(),
      [](const auto& error) {
        return error.message.find("multiple mutable") != std::string::npos;
      }));
}

TEST_F(MemorySafetyTest, BorrowChecker_ValidBorrowPattern) {
  // Test: let mut x = 5; { let r1 = &mut x; } let r2 = &mut x; // OK: non-overlapping borrows
  auto var_x = std::make_shared<VarDeclStmt>("x", nullptr,
                                             std::make_shared<LiteralExpr>(5));
  var_x->is_mutable = true;

  auto inner_block = std::make_shared<BlockStmt>();
  auto mut_borrow1 = std::make_shared<UnaryExpr>(
      UnaryOp::MUTABLE_REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r1 = std::make_shared<VarDeclStmt>("r1", nullptr, mut_borrow1);
  inner_block->statements = {var_r1};

  auto mut_borrow2 = std::make_shared<UnaryExpr>(
      UnaryOp::MUTABLE_REFERENCE, std::make_shared<IdentifierExpr>("x"));
  auto var_r2 = std::make_shared<VarDeclStmt>("r2", nullptr, mut_borrow2);

  // Analyze borrows
  borrow_checker->analyze_statement(*var_x);
  borrow_checker->analyze_statement(*inner_block);
  borrow_checker->analyze_statement(*var_r2);

  // Should not report errors
  EXPECT_TRUE(error_reporter->get_errors().empty());
}

// Test Advanced Memory Safety Patterns
TEST_F(MemorySafetyTest, AdvancedPatterns_IteratorInvalidation) {
  // Test iterator invalidation detection
  auto vec_expr = std::make_shared<ArrayLiteralExpr>();
  vec_expr->elements = {std::make_shared<LiteralExpr>(1),
                        std::make_shared<LiteralExpr>(2)};

  auto var_vec = std::make_shared<VarDeclStmt>("vec", nullptr, vec_expr);
  var_vec->is_mutable = true;

  // Create iterator
  auto iter_call = std::make_shared<CallExpr>(
      std::make_shared<MemberAccessExpr>(
          std::make_shared<IdentifierExpr>("vec"), "iter"),
      std::vector<std::shared_ptr<Expression>>{});
  auto var_iter = std::make_shared<VarDeclStmt>("iter", nullptr, iter_call);

  // Modify vector while iterator exists
  auto push_call = std::make_shared<CallExpr>(
      std::make_shared<MemberAccessExpr>(
          std::make_shared<IdentifierExpr>("vec"), "push"),
      std::vector<std::shared_ptr<Expression>>{
          std::make_shared<LiteralExpr>(3)});
  auto modify_vec = std::make_shared<ExpressionStmt>(push_call);

  // Use iterator after modification
  auto use_iter = std::make_shared<ExpressionStmt>(
      std::make_shared<IdentifierExpr>("iter"));

  // Analyze
  ownership_analyzer->analyze_statement(*var_vec);
  ownership_analyzer->analyze_statement(*var_iter);
  ownership_analyzer->analyze_statement(*modify_vec);
  ownership_analyzer->analyze_statement(*use_iter);

  // Should detect iterator invalidation
  EXPECT_FALSE(error_reporter->get_errors().empty());
}

TEST_F(MemorySafetyTest, AdvancedPatterns_ResourceLeakDetection) {
  // Test resource leak detection (file handle not closed)
  auto file_open = std::make_shared<CallExpr>(
      std::make_shared<IdentifierExpr>("File::open"),
      std::vector<std::shared_ptr<Expression>>{
          std::make_shared<LiteralExpr>("test.txt")});
  auto var_file = std::make_shared<VarDeclStmt>("file", nullptr, file_open);

  // Analyze without explicit close
  ownership_analyzer->analyze_statement(*var_file);

  // Should detect potential resource leak
  EXPECT_FALSE(error_reporter->get_warnings().empty());
  EXPECT_TRUE(std::any_of(
      error_reporter->get_warnings().begin(),
      error_reporter->get_warnings().end(), [](const auto& warning) {
        return warning.message.find("resource") != std::string::npos;
      }));
}

// Test Performance of Memory Safety Analysis
TEST_F(MemorySafetyTest, Performance_LargeFunction) {
  // Create function with many variables and operations
  const int num_vars = 1000;
  std::vector<std::shared_ptr<Statement>> statements;

  for (int i = 0; i < num_vars; ++i) {
    auto var_decl = std::make_shared<VarDeclStmt>(
        "var" + std::to_string(i), nullptr, std::make_shared<LiteralExpr>(i));
    statements.push_back(var_decl);
  }

  // Measure analysis time
  auto start = std::chrono::high_resolution_clock::now();
  for (const auto& stmt : statements) {
    ownership_analyzer->analyze_statement(*stmt);
    lifetime_analyzer->analyze_statement(*stmt);
    borrow_checker->analyze_statement(*stmt);
  }
  auto end = std::chrono::high_resolution_clock::now();

  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
  EXPECT_LT(duration.count(), 100);  // Should complete in less than 100ms
}

// Test Integration with Type System
TEST_F(MemorySafetyTest, Integration_TypeSystemMemorySafety) {
  // Test integration between type system and memory safety
  auto registry = std::make_unique<TypeRegistry>();

  // Create owned and borrowed types
  auto owned_string = registry->create_owned_type("String");
  auto borrowed_string = registry->create_borrowed_type("String");

  // Test ownership type compatibility
  EXPECT_TRUE(owned_string->is_compatible_with(*borrowed_string));
  EXPECT_FALSE(borrowed_string->is_compatible_with(*owned_string));

  // Test memory safety annotations
  EXPECT_TRUE(registry->is_owned_type(*owned_string));
  EXPECT_TRUE(registry->is_borrowed_type(*borrowed_string));
}
