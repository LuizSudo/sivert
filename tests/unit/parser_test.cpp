#include "parser/parser.hpp"
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include "lexer/lexer.hpp"
#include "parser/ast/ast.hpp"

using namespace sivert;
using namespace sivert::ast;

class ParserTest : public ::testing::Test {
 protected:
  void SetUp() override {}
  void TearDown() override {}

  std::unique_ptr<Program> parse(const std::string& source) {
    Parser parser(source, "test.sv");
    return parser.parse();
  }

  std::unique_ptr<Expression> parseExpression(const std::string& source) {
    Lexer lexer(source, "test.sv");
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens));
    return parser.parse_expression();
  }

  std::unique_ptr<Statement> parseStatement(const std::string& source) {
    Lexer lexer(source, "test.sv");
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens));
    return parser.parse_statement();
  }
};

// Basic Parsing Tests
TEST_F(ParserTest, EmptyProgram) {
  auto ast = parse("");
  ASSERT_NE(ast, nullptr);
  EXPECT_EQ(ast->declarations.size(), 0);
}

TEST_F(ParserTest, CommentsIgnored) {
  auto ast = parse("// Just a comment\n/* Block comment */");
  ASSERT_NE(ast, nullptr);
  EXPECT_EQ(ast->declarations.size(), 0);
}

// Literal Expressions
TEST_F(ParserTest, IntegerLiteral) {
  auto expr = parseExpression("42");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::INTEGER_LITERAL);

  auto* lit = dynamic_cast<IntegerLiteralNode*>(expr.get());
  ASSERT_NE(lit, nullptr);
  EXPECT_EQ(lit->value, 42);
}

TEST_F(ParserTest, FloatLiteral) {
  auto expr = parseExpression("3.14");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::FLOAT_LITERAL);

  auto* lit = dynamic_cast<FloatLiteralNode*>(expr.get());
  ASSERT_NE(lit, nullptr);
  EXPECT_DOUBLE_EQ(lit->value, 3.14);
}

TEST_F(ParserTest, StringLiteral) {
  auto expr = parseExpression("\"hello world\"");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::STRING_LITERAL);

  auto* lit = dynamic_cast<StringLiteralNode*>(expr.get());
  ASSERT_NE(lit, nullptr);
  EXPECT_EQ(lit->value, "hello world");
}

TEST_F(ParserTest, BooleanLiterals) {
  auto true_expr = parseExpression("true");
  ASSERT_NE(true_expr, nullptr);
  EXPECT_EQ(true_expr->type, NodeType::BOOLEAN_LITERAL);

  auto false_expr = parseExpression("false");
  ASSERT_NE(false_expr, nullptr);
  EXPECT_EQ(false_expr->type, NodeType::BOOLEAN_LITERAL);
}

TEST_F(ParserTest, NullLiteral) {
  auto expr = parseExpression("null");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::NULL_LITERAL);
}

// Array Literals
TEST_F(ParserTest, EmptyArrayLiteral) {
  auto expr = parseExpression("[]");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::ARRAY_LITERAL);

  auto* arr = dynamic_cast<ArrayLiteralNode*>(expr.get());
  ASSERT_NE(arr, nullptr);
  EXPECT_EQ(arr->elements.size(), 0);
}

TEST_F(ParserTest, ArrayLiteralWithElements) {
  auto expr = parseExpression("[1, 2, 3, 4, 5]");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::ARRAY_LITERAL);

  auto* arr = dynamic_cast<ArrayLiteralNode*>(expr.get());
  ASSERT_NE(arr, nullptr);
  EXPECT_EQ(arr->elements.size(), 5);
}

// Binary Operations
TEST_F(ParserTest, SimpleAddition) {
  auto expr = parseExpression("1 + 2");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::BINARY_OP);

  auto* bin = dynamic_cast<BinaryOpNode*>(expr.get());
  ASSERT_NE(bin, nullptr);
  EXPECT_EQ(bin->op, BinaryOperator::ADD);
  EXPECT_NE(bin->left, nullptr);
  EXPECT_NE(bin->right, nullptr);
}

TEST_F(ParserTest, MultiplicationPrecedence) {
  auto expr = parseExpression("1 + 2 * 3");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::BINARY_OP);

  // Should parse as: 1 + (2 * 3)
  auto* add = dynamic_cast<BinaryOpNode*>(expr.get());
  ASSERT_NE(add, nullptr);
  EXPECT_EQ(add->op, BinaryOperator::ADD);

  // Right side should be multiplication
  EXPECT_EQ(add->right->type, NodeType::BINARY_OP);
  auto* mul = dynamic_cast<BinaryOpNode*>(add->right.get());
  ASSERT_NE(mul, nullptr);
  EXPECT_EQ(mul->op, BinaryOperator::MULTIPLY);
}

TEST_F(ParserTest, ComparisonOperators) {
  auto expr1 = parseExpression("x < 10");
  ASSERT_NE(expr1, nullptr);
  EXPECT_EQ(expr1->type, NodeType::BINARY_OP);

  auto expr2 = parseExpression("x == y");
  ASSERT_NE(expr2, nullptr);
  EXPECT_EQ(expr2->type, NodeType::BINARY_OP);

  auto expr3 = parseExpression("x >= 5");
  ASSERT_NE(expr3, nullptr);
  EXPECT_EQ(expr3->type, NodeType::BINARY_OP);
}

TEST_F(ParserTest, LogicalOperators) {
  auto expr = parseExpression("x && y || z");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::BINARY_OP);

  // Should respect precedence: (x && y) || z
  auto* or_op = dynamic_cast<BinaryOpNode*>(expr.get());
  ASSERT_NE(or_op, nullptr);
  EXPECT_EQ(or_op->op, BinaryOperator::LOGICAL_OR);
}

// Unary Operations
TEST_F(ParserTest, UnaryMinus) {
  auto expr = parseExpression("-42");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::UNARY_OP);

  auto* unary = dynamic_cast<UnaryOpNode*>(expr.get());
  ASSERT_NE(unary, nullptr);
  EXPECT_EQ(unary->op, UnaryOperator::MINUS);
}

TEST_F(ParserTest, LogicalNot) {
  auto expr = parseExpression("!condition");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::UNARY_OP);

  auto* unary = dynamic_cast<UnaryOpNode*>(expr.get());
  ASSERT_NE(unary, nullptr);
  EXPECT_EQ(unary->op, UnaryOperator::LOGICAL_NOT);
}

// Variable Declarations
TEST_F(ParserTest, SimpleVariableDeclaration) {
  auto ast = parse("let x = 42");
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* decl = dynamic_cast<VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  EXPECT_EQ(decl->name, "x");
  EXPECT_EQ(decl->kind, VariableKind::LET);
  EXPECT_NE(decl->initializer, nullptr);
}

TEST_F(ParserTest, ConstVariableDeclaration) {
  auto ast = parse("const PI = 3.14");
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* decl = dynamic_cast<VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  EXPECT_EQ(decl->name, "PI");
  EXPECT_EQ(decl->kind, VariableKind::CONST);
}

TEST_F(ParserTest, VariableWithTypeAnnotation) {
  auto ast = parse("let x: int = 42");
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* decl = dynamic_cast<VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  EXPECT_EQ(decl->name, "x");
  EXPECT_NE(decl->declared_type, nullptr);
}

// Function Declarations
TEST_F(ParserTest, SimpleFunctionDeclaration) {
  const char* code = R"(
        function add(a: int, b: int) -> int {
            return a + b
        }
    )";

  auto ast = parse(code);
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* func = dynamic_cast<FunctionDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(func, nullptr);
  EXPECT_EQ(func->name, "add");
  EXPECT_EQ(func->parameters.size(), 2);
  EXPECT_NE(func->return_type, nullptr);
  EXPECT_NE(func->body, nullptr);
}

TEST_F(ParserTest, FunctionWithNoParameters) {
  const char* code = "function main() -> int { return 0 }";

  auto ast = parse(code);
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* func = dynamic_cast<FunctionDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(func, nullptr);
  EXPECT_EQ(func->name, "main");
  EXPECT_EQ(func->parameters.size(), 0);
}

TEST_F(ParserTest, FunctionWithDefaultParameters) {
  const char* code = "function greet(name: string = \"World\") -> void { }";

  auto ast = parse(code);
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* func = dynamic_cast<FunctionDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(func, nullptr);
  EXPECT_EQ(func->parameters.size(), 1);
}

// Control Flow
TEST_F(ParserTest, IfStatement) {
  auto stmt = parseStatement("if x > 0 { return x }");
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::IF_STMT);

  auto* if_stmt = dynamic_cast<IfStmtNode*>(stmt.get());
  ASSERT_NE(if_stmt, nullptr);
  EXPECT_NE(if_stmt->condition, nullptr);
  EXPECT_NE(if_stmt->then_body, nullptr);
}

TEST_F(ParserTest, IfElseStatement) {
  const char* code = "if x > 0 { return x } else { return -x }";
  auto stmt = parseStatement(code);
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::IF_STMT);

  auto* if_stmt = dynamic_cast<IfStmtNode*>(stmt.get());
  ASSERT_NE(if_stmt, nullptr);
  EXPECT_NE(if_stmt->else_body, nullptr);
}

TEST_F(ParserTest, WhileLoop) {
  auto stmt = parseStatement("while x > 0 { x = x - 1 }");
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::WHILE_STMT);

  auto* while_stmt = dynamic_cast<WhileStmtNode*>(stmt.get());
  ASSERT_NE(while_stmt, nullptr);
  EXPECT_NE(while_stmt->condition, nullptr);
  EXPECT_NE(while_stmt->body, nullptr);
}

TEST_F(ParserTest, ForLoop) {
  auto stmt = parseStatement("for i in 0..10 { println(i) }");
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::FOR_STMT);

  auto* for_stmt = dynamic_cast<ForStmtNode*>(stmt.get());
  ASSERT_NE(for_stmt, nullptr);
  EXPECT_EQ(for_stmt->loop_type, ForLoopType::RANGE);
  ASSERT_EQ(for_stmt->loop_variables.size(), 1);
  EXPECT_EQ(for_stmt->loop_variables[0], "i");
  EXPECT_NE(for_stmt->iterable, nullptr);
  EXPECT_NE(for_stmt->body, nullptr);
}

// Return Statements
TEST_F(ParserTest, ReturnWithValue) {
  auto stmt = parseStatement("return 42");
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::RETURN_STMT);

  auto* ret = dynamic_cast<ReturnStmtNode*>(stmt.get());
  ASSERT_NE(ret, nullptr);
  EXPECT_NE(ret->value, nullptr);
}

TEST_F(ParserTest, ReturnVoid) {
  auto stmt = parseStatement("return");
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::RETURN_STMT);

  auto* ret = dynamic_cast<ReturnStmtNode*>(stmt.get());
  ASSERT_NE(ret, nullptr);
  EXPECT_EQ(ret->value, nullptr);
}

// Function Calls
TEST_F(ParserTest, SimpleFunctionCall) {
  auto expr = parseExpression("println(\"Hello\")");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::CALL);

  auto* call = dynamic_cast<CallNode*>(expr.get());
  ASSERT_NE(call, nullptr);
  EXPECT_EQ(call->arguments.size(), 1);
}

TEST_F(ParserTest, FunctionCallMultipleArgs) {
  auto expr = parseExpression("add(1, 2, 3)");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::CALL);

  auto* call = dynamic_cast<CallNode*>(expr.get());
  ASSERT_NE(call, nullptr);
  EXPECT_EQ(call->arguments.size(), 3);
}

TEST_F(ParserTest, ChainedCalls) {
  auto expr = parseExpression("obj.method1().method2()");
  ASSERT_NE(expr, nullptr);
  // Should be nested CALL nodes
  EXPECT_EQ(expr->type, NodeType::CALL);
}

// Member Access
TEST_F(ParserTest, SimpleMemberAccess) {
  auto expr = parseExpression("obj.field");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::MEMBER_ACCESS);

  auto* member = dynamic_cast<MemberAccessNode*>(expr.get());
  ASSERT_NE(member, nullptr);
  EXPECT_EQ(member->member, "field");
}

TEST_F(ParserTest, ChainedMemberAccess) {
  auto expr = parseExpression("obj.field1.field2.field3");
  ASSERT_NE(expr, nullptr);
  // Should be nested MEMBER_ACCESS nodes
  EXPECT_EQ(expr->type, NodeType::MEMBER_ACCESS);
}

// Index Access
TEST_F(ParserTest, ArrayIndexing) {
  auto expr = parseExpression("arr[0]");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::INDEX_ACCESS);

  auto* index = dynamic_cast<IndexAccessNode*>(expr.get());
  ASSERT_NE(index, nullptr);
  EXPECT_NE(index->object, nullptr);
  EXPECT_NE(index->index, nullptr);
}

TEST_F(ParserTest, MultiDimensionalIndexing) {
  auto expr = parseExpression("matrix[i][j]");
  ASSERT_NE(expr, nullptr);
  // Should be nested INDEX_ACCESS nodes
  EXPECT_EQ(expr->type, NodeType::INDEX_ACCESS);
}

// Match Expression
TEST_F(ParserTest, SimpleMatchExpression) {
  const char* code = R"(
        match value {
            0 => "zero",
            1 => "one",
            _ => "other"
        }
    )";

  auto stmt = parseStatement(code);
  ASSERT_NE(stmt, nullptr);
  EXPECT_EQ(stmt->type, NodeType::MATCH_STMT);

  auto* match = dynamic_cast<MatchStmtNode*>(stmt.get());
  ASSERT_NE(match, nullptr);
  EXPECT_NE(match->expression, nullptr);
  EXPECT_GE(match->arms.size(), 3);
}

// Range Expressions
TEST_F(ParserTest, InclusiveRange) {
  auto expr = parseExpression("0..10");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::BINARY_OP);

  auto* range = dynamic_cast<BinaryOpNode*>(expr.get());
  ASSERT_NE(range, nullptr);
  EXPECT_EQ(range->op, BinaryOperator::RANGE_INCLUSIVE);
}

TEST_F(ParserTest, ExclusiveRange) {
  auto expr = parseExpression("0..<10");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::BINARY_OP);

  auto* range = dynamic_cast<BinaryOpNode*>(expr.get());
  ASSERT_NE(range, nullptr);
  EXPECT_EQ(range->op, BinaryOperator::RANGE_EXCLUSIVE);
}

// Complex Programs
TEST_F(ParserTest, FibonacciFunction) {
  const char* code = R"(
        function fibonacci(n: int) -> int {
            if n <= 1 {
                return n
            }
            return fibonacci(n - 1) + fibonacci(n - 2)
        }
    )";

  auto ast = parse(code);
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* func = dynamic_cast<FunctionDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(func, nullptr);
  EXPECT_EQ(func->name, "fibonacci");
}

TEST_F(ParserTest, HelloWorldProgram) {
  const char* code = R"(
        function main() -> int {
            println("Hello, World!")
            return 0
        }
    )";

  auto ast = parse(code);
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);
}

TEST_F(ParserTest, MultipleDeclarations) {
  const char* code = R"(
        const PI = 3.14
        let x = 42
        
        function double(n: int) -> int {
            return n * 2
        }
        
        function main() -> int {
            return 0
        }
    )";

  auto ast = parse(code);
  ASSERT_NE(ast, nullptr);
  EXPECT_EQ(ast->declarations.size(), 4);
}

// Error Recovery Tests
TEST_F(ParserTest, MissingSemicolon) {
  Parser parser("let x = 42 let y = 10", "test.sv");
  auto ast = parser.parse();
  // Should still parse despite missing delimiter
  EXPECT_NE(ast, nullptr);
}

TEST_F(ParserTest, UnbalancedParentheses) {
  Parser parser("function test( { }", "test.sv");
  auto ast = parser.parse();
  EXPECT_TRUE(parser.has_errors());
}

TEST_F(ParserTest, InvalidSyntax) {
  Parser parser("let = 42", "test.sv");
  auto ast = parser.parse();
  EXPECT_TRUE(parser.has_errors());
}

// Lambda Expressions
TEST_F(ParserTest, SimpleLambda) {
  auto expr = parseExpression("|x| x * 2");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::LAMBDA);

  auto* lambda = dynamic_cast<LambdaNode*>(expr.get());
  ASSERT_NE(lambda, nullptr);
  EXPECT_EQ(lambda->parameters.size(), 1);
}

TEST_F(ParserTest, LambdaWithBlock) {
  auto expr = parseExpression("|x, y| { return x + y }");
  ASSERT_NE(expr, nullptr);
  EXPECT_EQ(expr->type, NodeType::LAMBDA);
}

// Type Annotations
TEST_F(ParserTest, ArrayTypeAnnotation) {
  auto ast = parse("let numbers: int[] = []");
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);

  auto* decl = dynamic_cast<VariableDeclNode*>(ast->declarations[0].get());
  ASSERT_NE(decl, nullptr);
  EXPECT_NE(decl->declared_type, nullptr);
}

TEST_F(ParserTest, OptionalTypeAnnotation) {
  auto ast = parse("let value: int? = None");
  ASSERT_NE(ast, nullptr);
  ASSERT_EQ(ast->declarations.size(), 1);
}
