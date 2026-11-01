// Type Checker Unit Tests
// Tests for type checking, type inference, and type compatibility

#include "semantic/analyzer.hpp"
#include <gtest/gtest.h>
#include "lexer/lexer.hpp"
#include "parser/parser.hpp"

using namespace sivert;
using namespace sivert::semantic;
using namespace sivert::semantic::types;

class TypeCheckerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    analyzer = std::make_unique<SemanticAnalyzer>();
  }

  std::unique_ptr<ast::Program> parse(const std::string& code) {
    Lexer lexer(code);
    auto tokens = lexer.tokenize();
    Parser parser(tokens);
    return parser.parse();
  }

  std::unique_ptr<SemanticAnalyzer> analyzer;
};

// Primitive Type Tests
TEST_F(TypeCheckerTest, IntegerLiteralType) {
  auto ast = parse("let x = 42");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);

  auto* decl = dynamic_cast<ast::VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  ASSERT_NE(decl->initializer, nullptr);

  auto type = analyzer->get_node_type(decl->initializer.get());
  ASSERT_TRUE(type != nullptr);
  EXPECT_TRUE(type->is_integer());
}

TEST_F(TypeCheckerTest, FloatLiteralType) {
  auto ast = parse("let x = 3.14");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);

  auto* decl = dynamic_cast<ast::VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  ASSERT_NE(decl->initializer, nullptr);

  auto type = analyzer->get_node_type(decl->initializer.get());
  ASSERT_TRUE(type != nullptr);
  EXPECT_TRUE(type->is_floating());
}

TEST_F(TypeCheckerTest, BooleanLiteralType) {
  auto ast = parse("let x = true");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);

  auto* decl = dynamic_cast<ast::VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  ASSERT_NE(decl->initializer, nullptr);

  auto type = analyzer->get_node_type(decl->initializer.get());
  ASSERT_TRUE(type != nullptr);
  EXPECT_EQ(type->name, "bool");
}

TEST_F(TypeCheckerTest, StringLiteralType) {
  auto ast = parse(R"(let x = "hello")");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);

  auto* decl = dynamic_cast<ast::VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  ASSERT_NE(decl->initializer, nullptr);

  auto type = analyzer->get_node_type(decl->initializer.get());
  ASSERT_TRUE(type != nullptr);
  EXPECT_EQ(type->name, "string");
}

// Arithmetic Type Checking
TEST_F(TypeCheckerTest, IntegerAddition) {
  auto ast = parse("let x = 1 + 2");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, FloatAddition) {
  auto ast = parse("let x = 1.0 + 2.0");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, MixedArithmeticError) {
  auto ast = parse("let x = 1 + 2.0");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, IntegerMultiplication) {
  auto ast = parse("let x = 5 * 10");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, IntegerDivision) {
  auto ast = parse("let x = 10 / 2");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

// Comparison Type Checking
TEST_F(TypeCheckerTest, IntegerComparison) {
  auto ast = parse("let x = 5 > 3");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);

  // Result should be boolean
  auto* decl = dynamic_cast<ast::VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  ASSERT_NE(decl->initializer, nullptr);

  auto type = analyzer->get_node_type(decl->initializer.get());
  ASSERT_TRUE(type != nullptr);
  EXPECT_EQ(type->name, "bool");
}

TEST_F(TypeCheckerTest, EqualityComparison) {
  auto ast = parse("let x = 5 == 5");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, InvalidComparison) {
  auto ast = parse(R"(let x = "hello" > 42)");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

// Logical Operations
TEST_F(TypeCheckerTest, BooleanAnd) {
  auto ast = parse("let x = true && false");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, BooleanOr) {
  auto ast = parse("let x = true || false");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, BooleanNot) {
  auto ast = parse("let x = !true");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, InvalidLogicalOperation) {
  auto ast = parse("let x = 5 && 10");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

// Function Type Checking
TEST_F(TypeCheckerTest, FunctionReturnType) {
  auto ast = parse(R"(
        function add(a: i32, b: i32) -> i32 {
            return a + b
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, FunctionReturnTypeMismatch) {
  auto ast = parse(R"(
        function test() -> i32 {
            return "error"
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, FunctionParameterTypeChecking) {
  auto ast = parse(R"(
        function square(x: i32) -> i32 {
            return x * x
        }
        let result = square(5)
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, FunctionCallArgumentMismatch) {
  auto ast = parse(R"(
        function test(x: i32) -> i32 { return x }
        let result = test("wrong")
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, FunctionCallArgumentCountMismatch) {
  auto ast = parse(R"(
        function add(a: i32, b: i32) -> i32 { return a + b }
        let result = add(1, 2, 3)
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

// Struct Type Checking
TEST_F(TypeCheckerTest, StructFieldTypes) {
  auto ast = parse(R"(
        struct Point {
            x: i32,
            y: i32
        }
        let p = Point { x: 1, y: 2 }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, StructFieldTypeMismatch) {
  auto ast = parse(R"(
        struct Point {
            x: i32,
            y: i32
        }
        let p = Point { x: "wrong", y: 2 }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, StructMemberAccessType) {
  auto ast = parse(R"(
        struct Point { x: i32, y: i32 }
        let p = Point { x: 1, y: 2 }
        let x_val: i32 = p.x
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

// Array Type Checking
TEST_F(TypeCheckerTest, ArrayLiteralType) {
  auto ast = parse("let arr = [1, 2, 3, 4, 5]");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);

  auto* decl = dynamic_cast<ast::VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  ASSERT_NE(decl->initializer, nullptr);

  auto type = analyzer->get_node_type(decl->initializer.get());
  ASSERT_TRUE(type != nullptr);
  EXPECT_EQ(type->kind, TypeKind::ARRAY);
}

TEST_F(TypeCheckerTest, ArrayHomogeneousElements) {
  auto ast = parse("let arr = [1, 2, 3]");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, ArrayHeterogeneousElementsError) {
  auto ast = parse(R"(let arr = [1, "two", 3])");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, ArrayIndexType) {
  auto ast = parse(R"(
        let arr = [1, 2, 3]
        let x: i32 = arr[0]
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, ArrayIndexOutOfBoundsStatic) {
  auto ast = parse(R"(
        let arr = [1, 2, 3]
        let x = arr[10]
    )");
  ASSERT_TRUE(ast != nullptr);

  // Should warn or error about potential out of bounds
  analyzer->analyze(*ast);
}

// Option Type Checking
TEST_F(TypeCheckerTest, OptionTypeNone) {
  auto ast = parse("let x: Option<i32> = None");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
}

TEST_F(TypeCheckerTest, OptionTypeSome) {
  auto ast = parse("let x: Option<i32> = Some(42)");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
}

TEST_F(TypeCheckerTest, OptionTypeMismatch) {
  auto ast = parse(R"(let x: Option<i32> = Some("wrong"))");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_TRUE(analyzer->has_errors());
}

// Result Type Checking
TEST_F(TypeCheckerTest, ResultTypeOk) {
  auto ast = parse("let x: Result<i32, string> = Ok(42)");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
}

TEST_F(TypeCheckerTest, ResultTypeErr) {
  auto ast = parse(R"(let x: Result<i32, string> = Err("error"))");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
}

// Generic Type Checking
TEST_F(TypeCheckerTest, GenericFunctionInference) {
  auto ast = parse(R"(
        function identity<T>(x: T) -> T { return x }
        let x = identity(42)
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
}

TEST_F(TypeCheckerTest, GenericStructInstantiation) {
  auto ast = parse(R"(
        struct Box<T> { value: T }
        let b = Box { value: 42 }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors()) << analyzer->get_error_report();
}

// Trait Type Checking
TEST_F(TypeCheckerTest, TraitMethodCallTypeCheck) {
  auto ast = parse(R"(
        trait Printable {
            function print(&self) -> void
        }
        
        struct Message { text: string }
        
        impl Printable for Message {
            function print(&self) -> void { }
        }
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

// Type Coercion Tests
TEST_F(TypeCheckerTest, ImplicitIntegerWidening) {
  auto ast = parse(R"(
        let x: i32 = 42
        let y: i64 = x
    )");
  ASSERT_TRUE(ast != nullptr);

  // Should allow widening or error based on design
  analyzer->analyze(*ast);
}

TEST_F(TypeCheckerTest, ExplicitCast) {
  auto ast = parse(R"(
        let x = 42 as f64
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  // No strict expectation yet; just ensure it analyzes without crashing.
}

// Complex Expression Type Checking
TEST_F(TypeCheckerTest, ComplexExpression) {
  auto ast = parse(R"(
        let result = (5 + 3) * 2 - 4 / 2
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}

TEST_F(TypeCheckerTest, MixedOperations) {
  auto ast = parse(R"(
        let x = 5
        let y = 10
        let result = x * 2 + y / 5
    )");
  ASSERT_TRUE(ast != nullptr);

  analyzer->analyze(*ast);
  EXPECT_FALSE(analyzer->has_errors());
}
