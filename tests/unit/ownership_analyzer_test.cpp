// Ownership Analyzer Unit Tests
// Tests for ownership analysis, move semantics, and resource management

#include "memory/ownership_analyzer.hpp"
#include <gtest/gtest.h>
#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "semantic/symbol_table/symbol_table.hpp"

using namespace sivert;
using namespace sivert::memory;

class OwnershipAnalyzerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    symbol_table = std::make_unique<semantic::SymbolTable>();
    analyzer = std::make_unique<OwnershipAnalyzer>(*symbol_table);
  }

  std::unique_ptr<ast::Program> parse(const std::string& code) {
    Lexer lexer(code);
    auto tokens = lexer.tokenize();
    Parser parser(tokens);
    return parser.parse();
  }

  std::unique_ptr<semantic::SymbolTable> symbol_table;
  std::unique_ptr<OwnershipAnalyzer> analyzer;
};

// Basic Ownership Tests
TEST_F(OwnershipAnalyzerTest, SimpleVariableOwnership) {
  auto ast = parse("let x = 42");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

TEST_F(OwnershipAnalyzerTest, OwnershipTransfer) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        let y = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  // x should be moved to y
}

TEST_F(OwnershipAnalyzerTest, UseAfterMove) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        let y = x
        let z = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_TRUE(analyzer->has_violations());
  // Should report use of moved value
}

TEST_F(OwnershipAnalyzerTest, CopySemantics) {
  auto ast = parse(R"(
        let x = 42
        let y = x
        let z = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // Integers are Copy, so no move
}

// Function Parameter Ownership
TEST_F(OwnershipAnalyzerTest, FunctionTakesOwnership) {
  auto ast = parse(R"(
        function consume(v: Vec<i32>) -> void { }
        
        let x = vec![1, 2, 3]
        consume(x)
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

TEST_F(OwnershipAnalyzerTest, UseAfterFunctionMove) {
  auto ast = parse(R"(
        function consume(v: Vec<i32>) -> void { }
        
        let x = vec![1, 2, 3]
        consume(x)
        let y = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_TRUE(analyzer->has_violations());
  // x was moved into consume
}

TEST_F(OwnershipAnalyzerTest, BorrowInFunctionParameter) {
  auto ast = parse(R"(
        function use_ref(v: &Vec<i32>) -> void { }
        
        let x = vec![1, 2, 3]
        use_ref(&x)
        let y = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // x is borrowed, not moved
}

// Return Value Ownership
TEST_F(OwnershipAnalyzerTest, FunctionReturnsOwnership) {
  auto ast = parse(R"(
        function create() -> Vec<i32> {
            let v = vec![1, 2, 3]
            return v
        }
        
        let x = create()
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

TEST_F(OwnershipAnalyzerTest, ReturnLocalReference) {
  auto ast = parse(R"(
        function dangling() -> &i32 {
            let x = 42
            return &x
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_TRUE(analyzer->has_violations());
  // Cannot return reference to local variable
}

// Struct Field Ownership
TEST_F(OwnershipAnalyzerTest, StructOwnsFields) {
  auto ast = parse(R"(
        struct Container {
            data: Vec<i32>
        }
        
        let c = Container { data: vec![1, 2, 3] }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

TEST_F(OwnershipAnalyzerTest, MoveFromStructField) {
  auto ast = parse(R"(
        struct Container { data: Vec<i32> }
        
        let c = Container { data: vec![1, 2, 3] }
        let d = c.data
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  // Should handle partial move
}

// Drop and Cleanup
TEST_F(OwnershipAnalyzerTest, AutomaticDrop) {
  auto ast = parse(R"(
        {
            let x = vec![1, 2, 3]
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // x should be dropped at end of scope
}

TEST_F(OwnershipAnalyzerTest, ConditionalOwnership) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        if true {
            let y = x
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  // x is moved in if branch
}

// Clone and Copy
TEST_F(OwnershipAnalyzerTest, ExplicitClone) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        let y = x.clone()
        let z = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // clone creates a new owned value
}

// Multiple Ownership Scenarios
TEST_F(OwnershipAnalyzerTest, ChainedMoves) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        let y = x
        let z = y
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // Ownership transferred: x -> y -> z
}

TEST_F(OwnershipAnalyzerTest, PartialMove) {
  auto ast = parse(R"(
        struct Pair {
            first: Vec<i32>,
            second: Vec<i32>
        }
        
        let p = Pair {
            first: vec![1, 2],
            second: vec![3, 4]
        }
        let f = p.first
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  // first is moved, second still owned by p
}

// Loop Ownership
TEST_F(OwnershipAnalyzerTest, MoveInLoop) {
  auto ast = parse(R"(
        function consume(x: Vec<i32>) -> void { }
        
        let v = vec![1, 2, 3]
        for i in 0..3 {
            consume(v)
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_TRUE(analyzer->has_violations());
  // v cannot be moved multiple times
}

TEST_F(OwnershipAnalyzerTest, BorrowInLoop) {
  auto ast = parse(R"(
        function use_ref(x: &Vec<i32>) -> void { }
        
        let v = vec![1, 2, 3]
        for i in 0..3 {
            use_ref(&v)
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // Borrowing is fine in loops
}

// Match Expression Ownership
TEST_F(OwnershipAnalyzerTest, MatchMoveArm) {
  auto ast = parse(R"(
        let opt = Some(vec![1, 2, 3])
        match opt {
            Some(v) => { let x = v },
            None => { }
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  // v is moved out of option
}

TEST_F(OwnershipAnalyzerTest, MatchBorrowArm) {
  auto ast = parse(R"(
        let opt = Some(vec![1, 2, 3])
        match &opt {
            Some(v) => { },
            None => { }
        }
        let y = opt
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // opt is still owned after match
}

// Reference Ownership
TEST_F(OwnershipAnalyzerTest, SharedReference) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        let r1 = &x
        let r2 = &x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
  // Multiple immutable references allowed
}

TEST_F(OwnershipAnalyzerTest, MutableReference) {
  auto ast = parse(R"(
        let mut x = vec![1, 2, 3]
        let r = &mut x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

// Complex Scenarios
TEST_F(OwnershipAnalyzerTest, NestedStructOwnership) {
  auto ast = parse(R"(
        struct Inner { value: Vec<i32> }
        struct Outer { inner: Inner }
        
        let o = Outer {
            inner: Inner { value: vec![1, 2, 3] }
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

TEST_F(OwnershipAnalyzerTest, ConditionalReturn) {
  auto ast = parse(R"(
        function get_vec(flag: bool) -> Vec<i32> {
            let v1 = vec![1, 2, 3]
            let v2 = vec![4, 5, 6]
            if flag {
                return v1
            } else {
                return v2
            }
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());
  EXPECT_FALSE(analyzer->has_violations());
}

TEST_F(OwnershipAnalyzerTest, Statistics) {
  auto ast = parse(R"(
        let x = vec![1, 2, 3]
        let y = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze_program(ast.get());

  auto stats = analyzer->get_stats();
  EXPECT_GT(stats.total_moves, 0);
}
