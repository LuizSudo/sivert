// Memory Safety Comprehensive Unit Tests
// Exercises the full memory-safety pipeline (ownership, lifetimes,
// borrow checking) against real Sivert source snippets.

#include <chrono>
#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "lexer/lexer.hpp"
#include "memory/borrow_checker.hpp"
#include "memory/lifetime_analyzer.hpp"
#include "memory/ownership_analyzer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"

using namespace sivert;
using namespace sivert::memory;

namespace {

struct AnalysisResult {
  std::unique_ptr<semantic::SemanticAnalyzer> semantic;
  std::unique_ptr<OwnershipAnalyzer> ownership;
  std::unique_ptr<LifetimeAnalyzer> lifetime;
  std::unique_ptr<BorrowChecker> checker;
  const std::vector<MemoryViolation>& violations() const {
    return checker->get_violations();
  }
  bool has_borrow_violations() const { return checker->has_violations(); }
  bool has_ownership_violations() const {
    return ownership->has_violations();
  }
};

// Parse + run the semantic analyzer so the memory analyzers see a populated
// symbol table, then run ownership/lifetime/borrow in the production order.
AnalysisResult analyze(const std::string& code) {
  AnalysisResult result;
  result.semantic = std::make_unique<semantic::SemanticAnalyzer>();

  Lexer lexer(code);
  auto tokens = lexer.tokenize();
  Parser parser(tokens);
  auto program = parser.parse();
  if (!program) {
    return result;
  }

  result.semantic->analyze(*program);
  auto& symbols = const_cast<semantic::SymbolTable&>(
      result.semantic->get_symbol_table());

  result.ownership = std::make_unique<OwnershipAnalyzer>(symbols);
  result.lifetime =
      std::make_unique<LifetimeAnalyzer>(symbols, *result.ownership);
  result.checker = std::make_unique<BorrowChecker>(symbols, *result.ownership,
                                                   *result.lifetime);

  result.ownership->analyze(program.get());
  result.lifetime->analyze(program.get());
  result.checker->check(program.get());
  return result;
}

}  // namespace

class MemorySafetyTest : public ::testing::Test {
 protected:
  // Violation kind searcher: returns true iff a violation of `kind` exists.
  static bool has_kind(const std::vector<MemoryViolation>& violations,
                       MemoryViolationKind kind) {
    for (const auto& v : violations) {
      if (v.kind == kind) {
        return true;
      }
    }
    return false;
  }
};

// ============================================================================
// OWNERSHIP
// ============================================================================

TEST_F(MemorySafetyTest, SimpleVariableOwnership) {
  auto result = analyze(R"(
        let x = 42
        let y = x
        let z = x
    )");
  // Integers are Copy types: no move happens.
  EXPECT_FALSE(result.has_ownership_violations());
  EXPECT_FALSE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, VectorMoveTransfersOwnership) {
  auto result = analyze(R"(
        let a = vec![1, 2, 3]
        let b = a
    )");
  EXPECT_FALSE(result.has_ownership_violations());
}

TEST_F(MemorySafetyTest, UseAfterMoveDetected) {
  auto result = analyze(R"(
        let a = vec![1, 2, 3]
        let b = a
        let c = a
    )");
  EXPECT_TRUE(result.has_ownership_violations());
  EXPECT_TRUE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, BorrowInsteadOfMoveOk) {
  auto result = analyze(R"(
        let a = vec![1, 2, 3]
        let b = &a
        let c = a
    )");
  // `a` is only borrowed, never moved.
  EXPECT_FALSE(result.has_ownership_violations());
  EXPECT_FALSE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, FunctionParameterMove) {
  auto result = analyze(R"(
        function consume(v: Vec<int>) { }
        let x = vec![1, 2, 3]
        consume(x)
    )");
  EXPECT_FALSE(result.has_ownership_violations());
  EXPECT_FALSE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, UseOfMovedFunctionArgument) {
  auto result = analyze(R"(
        function consume(v: Vec<int>) { }
        let x = vec![1, 2, 3]
        consume(x)
        let y = x
    )");
  EXPECT_TRUE(result.has_ownership_violations());
}

// ============================================================================
// BORROW CHECKING
// ============================================================================

TEST_F(MemorySafetyTest, TwoMutableBorrowsConflict) {
  auto result = analyze(R"(
        let mut x = vec![1, 2, 3]
        let r1 = &mut x
        let r2 = &mut x
    )");
  EXPECT_TRUE(result.has_borrow_violations());
  EXPECT_TRUE(
      has_kind(result.violations(), MemoryViolationKind::MULTIPLE_MUTABLE_BORROWS));
}

TEST_F(MemorySafetyTest, MutableAndImmutableBorrowConflict) {
  auto result = analyze(R"(
        let mut x = vec![1, 2, 3]
        let r1 = &x
        let r2 = &mut x
    )");
  EXPECT_TRUE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, MultipleImmutableBorrowsAllowed) {
  auto result = analyze(R"(
        let x = vec![1, 2, 3]
        let r1 = &x
        let r2 = &x
        let r3 = &x
    )");
  EXPECT_FALSE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, PartialMoveFromStruct) {
  auto result = analyze(R"(
        struct Pair { a: Vec<int>, b: Vec<int> }
        let p = Pair { a: vec![1], b: vec![2] }
        let r = &p
        let x = p.a
    )");
  EXPECT_TRUE(result.has_borrow_violations());
  EXPECT_TRUE(has_kind(result.violations(), MemoryViolationKind::PARTIAL_MOVE));
}

TEST_F(MemorySafetyTest, VectorReallocationInvalidatesReference) {
  auto result = analyze(R"(
        let mut vec = vec![1, 2, 3]
        let r = &vec[0]
        vec.push(4)
    )");
  EXPECT_TRUE(result.has_borrow_violations());
  EXPECT_TRUE(has_kind(result.violations(),
                       MemoryViolationKind::REFERENCE_INVALIDATION));
}

TEST_F(MemorySafetyTest, CannotMutateImmutableVariable) {
  auto result = analyze(R"(
        let x = 42
        x = 24
    )");
  EXPECT_TRUE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, CannotMutateWhileImmutablyBorrowed) {
  auto result = analyze(R"(
        let mut x = vec![1, 2, 3]
        let r = &x
        x.push(4)
    )");
  EXPECT_TRUE(result.has_borrow_violations());
  EXPECT_TRUE(has_kind(result.violations(),
                       MemoryViolationKind::MUTATION_WHILE_BORROWED));
}

TEST_F(MemorySafetyTest, MutationThroughMutableReferenceAllowed) {
  auto result = analyze(R"(
        let mut x = 42
        let r = &mut x
        *r = 24
    )");
  EXPECT_FALSE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, ScopedBorrowsDoNotConflict) {
  auto result = analyze(R"(
        let mut x = vec![1, 2, 3]
        {
            let r1 = &x
            println(r1)
        }
        let r2 = &mut x
    )");
  EXPECT_FALSE(result.has_borrow_violations());
}

// ============================================================================
// LIFETIME ANALYSIS
// ============================================================================

TEST_F(MemorySafetyTest, ReturnLocalReferenceDetected) {
  auto result = analyze(R"(
        function dangling() -> &int {
            let x = 42
            return &x
        }
    )");
  EXPECT_TRUE(result.has_borrow_violations());
  EXPECT_TRUE(has_kind(result.violations(), MemoryViolationKind::LIFETIME_ERROR));
}

TEST_F(MemorySafetyTest, ReturnBorrowedParameterAllowed) {
  auto result = analyze(R"(
        function first(v: &Vec<int>) -> &int {
            return &v[0]
        }
    )");
  EXPECT_FALSE(result.has_borrow_violations());
}

TEST_F(MemorySafetyTest, ReferenceOutlivesValueDetected) {
  auto result = analyze(R"(
        let r;
        {
            let x = vec![1, 2, 3]
            r = &x
        }
        println(r)
    )");
  EXPECT_TRUE(result.has_borrow_violations());
}

// ============================================================================
// STATS / PERFORMANCE
// ============================================================================

TEST_F(MemorySafetyTest, StatsAreTracked) {
  auto result = analyze(R"(
        let mut x = vec![1, 2, 3]
        let r1 = &x
        let r2 = &x
        let r3 = &mut x
        let y = x
    )");
  auto stats = result.checker->get_stats();
  EXPECT_GT(stats.total_imm_borrows, 0);
  EXPECT_GT(stats.total_mut_borrows, 0);
  EXPECT_GT(stats.total_moves, 0);
  EXPECT_GT(stats.total_violations, 0);
}

TEST_F(MemorySafetyTest, LargeFunctionAnalyzesWithinBudget) {
  std::string code = "function large() {\n";
  for (int i = 0; i < 500; ++i) {
    code += "    let var" + std::to_string(i) + " = " + std::to_string(i) +
            "\n";
  }
  code += "}\n";

  auto start = std::chrono::high_resolution_clock::now();
  auto result = analyze(code);
  auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::high_resolution_clock::now() - start);

  EXPECT_FALSE(result.has_borrow_violations());
  EXPECT_LT(duration.count(), 1000);  // generous CI budget
}