// Semantic Analyzer Unit Tests
// Tests for semantic analysis, symbol resolution, and scope management

#include <gtest/gtest.h>
#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"

using namespace sivert;
using namespace sivert::semantic;

class SemanticAnalyzerTest : public ::testing::Test {
 protected:
  void SetUp() override { analyzer = std::make_unique<SemanticAnalyzer>(); }

  std::unique_ptr<ast::Program> parse(const std::string& code) {
    Lexer lexer(code);
    auto tokens = lexer.tokenize();
    Parser parser(tokens);
    return parser.parse();
  }

  std::unique_ptr<SemanticAnalyzer> analyzer;
};

// Variable Declaration Tests
TEST_F(SemanticAnalyzerTest, SimpleVariableDeclaration) {
  auto ast = parse("let x: i32 = 42");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();

  auto& symbol_table = analyzer->get_symbol_table();
  auto symbol = symbol_table.lookup("x");
  ASSERT_TRUE(symbol != nullptr);
  EXPECT_EQ(symbol->name, "x");
}

TEST_F(SemanticAnalyzerTest, VariableTypeInference) {
  auto ast = parse("let x = 42");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());

  auto& symbol_table = analyzer->get_symbol_table();
  auto symbol = symbol_table.lookup("x");
  ASSERT_TRUE(symbol != nullptr);
  // Type should be inferred as i32
}

TEST_F(SemanticAnalyzerTest, UndeclaredVariableError) {
  auto ast = parse("let x = y + 1");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors()) << analyzer->get_error_report();

  auto errors = analyzer->get_errors();
  EXPECT_GT(errors.size(), 0);
  // Should report 'y' is undefined
}

TEST_F(SemanticAnalyzerTest, DuplicateVariableDeclaration) {
  auto ast = parse(R"(
        let x = 42
        let x = 24
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
  // Should report duplicate declaration
}

TEST_F(SemanticAnalyzerTest, VariableShadowing) {
  auto ast = parse(R"(
        let x = 42
        {
            let x = 24
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
  // Shadowing should be allowed in nested scope
}

// Function Declaration Tests
TEST_F(SemanticAnalyzerTest, SimpleFunctionDeclaration) {
  auto ast = parse(R"(
        function add(a: i32, b: i32) -> i32 {
            return a + b
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());

  auto& symbol_table = analyzer->get_symbol_table();
  auto symbol = symbol_table.lookup("add");
  ASSERT_TRUE(symbol != nullptr);
}

TEST_F(SemanticAnalyzerTest, FunctionParameterScope) {
  auto ast = parse(R"(
        function test(x: i32) -> i32 {
            return x + 1
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, FunctionReturnTypeMismatch) {
  auto ast = parse(R"(
        function test() -> i32 {
            return "hello"
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
  // Should report return type mismatch
}

TEST_F(SemanticAnalyzerTest, MissingReturnStatement) {
  auto ast = parse(R"(
        function test() -> i32 {
            let x = 42
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
  // Should report missing return
}

TEST_F(SemanticAnalyzerTest, FunctionOverloading) {
  auto ast = parse(R"(
        function add(a: i32, b: i32) -> i32 { return a + b }
        function add(a: f64, b: f64) -> f64 { return a + b }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  // Should support function overloading or report error based on design
}

// Type Checking Tests
TEST_F(SemanticAnalyzerTest, TypeCompatibilityCheck) {
  auto ast = parse(R"(
        let x: i32 = 42
        let y: i32 = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, TypeIncompatibilityError) {
  auto ast = parse(R"(
        let x: i32 = 42
        let y: string = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, ArithmeticTypeChecking) {
  auto ast = parse(R"(
        let x = 1 + 2
        let y = 1.0 + 2.0
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, InvalidArithmeticOperation) {
  auto ast = parse(R"(
        let x = "hello" + 42
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

// Struct Tests
TEST_F(SemanticAnalyzerTest, StructDeclaration) {
  auto ast = parse(R"(
        struct Point {
            x: i32,
            y: i32
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, StructInstantiation) {
  auto ast = parse(R"(
        struct Point { x: i32, y: i32 }
        let p = Point { x: 1, y: 2 }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, StructMemberAccess) {
  auto ast = parse(R"(
        struct Point { x: i32, y: i32 }
        let p = Point { x: 1, y: 2 }
        let x_val = p.x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, InvalidStructMember) {
  auto ast = parse(R"(
        struct Point { x: i32, y: i32 }
        let p = Point { x: 1, y: 2 }
        let z_val = p.z
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

// Scope Tests
TEST_F(SemanticAnalyzerTest, BlockScope) {
  auto ast = parse(R"(
        let x = 1
        {
            let y = 2
            let z = x + y
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, OutOfScopeVariable) {
  auto ast = parse(R"(
        {
            let x = 1
        }
        let y = x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, NestedScopes) {
  auto ast = parse(R"(
        let a = 1
        {
            let b = 2
            {
                let c = 3
                let sum = a + b + c
            }
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

// Control Flow Tests
TEST_F(SemanticAnalyzerTest, IfStatementAnalysis) {
  auto ast = parse(R"(
        let x = 10
        if x > 5 {
            let y = x * 2
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, IfElseStatementAnalysis) {
  auto ast = parse(R"(
        let x = 10
        if x > 5 {
            let y = x * 2
        } else {
            let y = x / 2
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
}

TEST_F(SemanticAnalyzerTest, WhileLoopAnalysis) {
  auto ast = parse(R"(
        let mut x = 0
        while x < 10 {
            x = x + 1
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, ForLoopAnalysis) {
  auto ast = parse(R"(
        for i in 0..10 {
            let x = i * 2
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
}

// Mutability Tests
TEST_F(SemanticAnalyzerTest, ImmutableVariableAssignment) {
  auto ast = parse(R"(
        let x = 42
        x = 24
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
  // Should report cannot assign to immutable variable
}

TEST_F(SemanticAnalyzerTest, MutableVariableAssignment) {
  auto ast = parse(R"(
        let mut x = 42
        x = 24
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

// Generic Tests
TEST_F(SemanticAnalyzerTest, GenericFunctionDeclaration) {
  auto ast = parse(R"(
        function identity<T>(x: T) -> T {
            return x
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
}

TEST_F(SemanticAnalyzerTest, GenericStructDeclaration) {
  auto ast = parse(R"(
        struct Box<T> {
            value: T
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
}

// Trait Tests
TEST_F(SemanticAnalyzerTest, TraitDeclaration) {
  auto ast = parse(R"(
        trait Drawable {
            function draw(&self) -> void
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, TraitImplementation) {
  auto ast = parse(R"(
        trait Drawable {
            function draw(&self) -> void
        }
        
        struct Circle { }
        
        impl Drawable for Circle {
            function draw(&self) -> void { }
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(SemanticAnalyzerTest, IncompleteTraitImplementation) {
  auto ast = parse(R"(
        trait Drawable {
            function draw(&self) -> void
            function color(&self) -> string
        }
        
        struct Circle { }
        
        impl Drawable for Circle {
            function draw(&self) -> void { }
        }
    )");
  ASSERT_TRUE(ast != nullptr);
  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors()) << analyzer->get_error_report();
  // Should report missing trait method
}
