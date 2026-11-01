#include "lexer/lexer.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <string>
#include <vector>
#include "lexer/token.hpp"

using namespace sivert;

class LexerTest : public ::testing::Test {
 protected:
  void SetUp() override {}
  void TearDown() override {}

  std::vector<Token> tokenize(const std::string& source) {
    Lexer lexer(source, "test.sv");
    return lexer.tokenize();
  }

  void expectToken(const Token& token, TokenType expected_type,
                   const std::string& expected_value = "") {
    EXPECT_EQ(token.type, expected_type);
    if (!expected_value.empty() &&
        std::holds_alternative<std::string>(token.value)) {
      EXPECT_EQ(std::get<std::string>(token.value), expected_value);
    }
  }
};

// Basic Tokens Tests
TEST_F(LexerTest, EmptyInput) {
  auto tokens = tokenize("");
  ASSERT_EQ(tokens.size(), 1);
  EXPECT_EQ(tokens[0].type, TokenType::EOF_TOKEN);
}

TEST_F(LexerTest, WhitespaceOnly) {
  auto tokens = tokenize("   \t  \n  ");
  ASSERT_GE(tokens.size(), 1);
  EXPECT_EQ(tokens.back().type, TokenType::EOF_TOKEN);
}

TEST_F(LexerTest, SingleLineComment) {
  auto tokens = tokenize("// This is a comment\n42");
  ASSERT_GE(tokens.size(), 2);
  auto first_code_token = std::find_if(
      tokens.begin(), tokens.end(),
      [](const Token& token) { return token.type != TokenType::NEWLINE; });
  ASSERT_NE(first_code_token, tokens.end());
  expectToken(*first_code_token, TokenType::INTEGER);
}

TEST_F(LexerTest, MultiLineComment) {
  auto tokens = tokenize("/* Multi\nline\ncomment */ 42");
  ASSERT_GE(tokens.size(), 2);
  expectToken(tokens[0], TokenType::INTEGER);
}

// Integer Literals
TEST_F(LexerTest, IntegerLiterals) {
  auto tokens = tokenize("42 0 123 999");
  ASSERT_GE(tokens.size(), 5);  // 4 integers + EOF
  expectToken(tokens[0], TokenType::INTEGER);
  expectToken(tokens[1], TokenType::INTEGER);
  expectToken(tokens[2], TokenType::INTEGER);
  expectToken(tokens[3], TokenType::INTEGER);
}

TEST_F(LexerTest, HexadecimalLiterals) {
  auto tokens = tokenize("0xFF 0x10 0xABCD");
  ASSERT_GE(tokens.size(), 4);
  expectToken(tokens[0], TokenType::INTEGER);
  expectToken(tokens[1], TokenType::INTEGER);
  expectToken(tokens[2], TokenType::INTEGER);
}

TEST_F(LexerTest, BinaryLiterals) {
  auto tokens = tokenize("0b1010 0b0 0b11111111");
  ASSERT_GE(tokens.size(), 4);
  expectToken(tokens[0], TokenType::INTEGER);
  expectToken(tokens[1], TokenType::INTEGER);
  expectToken(tokens[2], TokenType::INTEGER);
}

// Float Literals
TEST_F(LexerTest, FloatLiterals) {
  auto tokens = tokenize("3.14 0.5 123.456");
  ASSERT_GE(tokens.size(), 4);
  expectToken(tokens[0], TokenType::FLOAT);
  expectToken(tokens[1], TokenType::FLOAT);
  expectToken(tokens[2], TokenType::FLOAT);
}

TEST_F(LexerTest, ScientificNotation) {
  auto tokens = tokenize("1e10 2.5e-3 3.14E+2");
  ASSERT_GE(tokens.size(), 4);
  expectToken(tokens[0], TokenType::FLOAT);
  expectToken(tokens[1], TokenType::FLOAT);
  expectToken(tokens[2], TokenType::FLOAT);
}

// String Literals
TEST_F(LexerTest, BasicStringLiteral) {
  auto tokens = tokenize("\"hello world\"");
  ASSERT_GE(tokens.size(), 2);
  expectToken(tokens[0], TokenType::STRING, "hello world");
}

TEST_F(LexerTest, EmptyString) {
  auto tokens = tokenize("\"\"");
  ASSERT_GE(tokens.size(), 2);
  expectToken(tokens[0], TokenType::STRING, "");
}

TEST_F(LexerTest, StringWithEscapes) {
  auto tokens = tokenize("\"hello\\nworld\\t!\"");
  ASSERT_GE(tokens.size(), 2);
  expectToken(tokens[0], TokenType::STRING);
}

TEST_F(LexerTest, RawString) {
  auto tokens = tokenize("r\"C:\\path\\to\\file\"");
  ASSERT_GE(tokens.size(), 2);
  // Raw strings are represented as normal STRING tokens in the current lexer
  expectToken(tokens[0], TokenType::STRING);
}

// Identifiers and Keywords
TEST_F(LexerTest, SimpleIdentifier) {
  auto tokens = tokenize("myVariable");
  ASSERT_GE(tokens.size(), 2);
  expectToken(tokens[0], TokenType::IDENTIFIER, "myVariable");
}

TEST_F(LexerTest, IdentifierWithNumbers) {
  auto tokens = tokenize("var123 x1 abc_def_456");
  ASSERT_GE(tokens.size(), 4);
  expectToken(tokens[0], TokenType::IDENTIFIER, "var123");
  expectToken(tokens[1], TokenType::IDENTIFIER, "x1");
  expectToken(tokens[2], TokenType::IDENTIFIER, "abc_def_456");
}

TEST_F(LexerTest, Keywords) {
  auto tokens = tokenize("function let const if else for while");
  ASSERT_GE(tokens.size(), 8);
  expectToken(tokens[0], TokenType::FUNCTION);
  expectToken(tokens[1], TokenType::LET);
  expectToken(tokens[2], TokenType::CONST);
  expectToken(tokens[3], TokenType::IF);
  expectToken(tokens[4], TokenType::ELSE);
  expectToken(tokens[5], TokenType::FOR);
  expectToken(tokens[6], TokenType::WHILE);
}

TEST_F(LexerTest, BooleanKeywords) {
  auto tokens = tokenize("true false");
  ASSERT_GE(tokens.size(), 3);
  expectToken(tokens[0], TokenType::TRUE);
  expectToken(tokens[1], TokenType::FALSE);
}

// Operators
TEST_F(LexerTest, ArithmeticOperators) {
  auto tokens = tokenize("+ - * / %");
  ASSERT_GE(tokens.size(), 6);
  expectToken(tokens[0], TokenType::PLUS);
  expectToken(tokens[1], TokenType::MINUS);
  expectToken(tokens[2], TokenType::MULTIPLY);
  expectToken(tokens[3], TokenType::DIVIDE);
  expectToken(tokens[4], TokenType::MODULO);
}

TEST_F(LexerTest, ComparisonOperators) {
  auto tokens = tokenize("== != < > <= >=");
  ASSERT_GE(tokens.size(), 7);
  expectToken(tokens[0], TokenType::EQUAL);
  expectToken(tokens[1], TokenType::NOT_EQUAL);
  expectToken(tokens[2], TokenType::LESS);
  expectToken(tokens[3], TokenType::GREATER);
  expectToken(tokens[4], TokenType::LESS_EQUAL);
  expectToken(tokens[5], TokenType::GREATER_EQUAL);
}

TEST_F(LexerTest, LogicalOperators) {
  auto tokens = tokenize("&& || !");
  ASSERT_GE(tokens.size(), 4);
  expectToken(tokens[0], TokenType::LOGICAL_AND);
  expectToken(tokens[1], TokenType::LOGICAL_OR);
  expectToken(tokens[2], TokenType::LOGICAL_NOT);
}

TEST_F(LexerTest, AssignmentOperators) {
  auto tokens = tokenize("= += -= *= /=");
  ASSERT_GE(tokens.size(), 6);
  expectToken(tokens[0], TokenType::ASSIGN);
  expectToken(tokens[1], TokenType::PLUS_ASSIGN);
  expectToken(tokens[2], TokenType::MINUS_ASSIGN);
  expectToken(tokens[3], TokenType::MULT_ASSIGN);
  expectToken(tokens[4], TokenType::DIV_ASSIGN);
}

// Delimiters
TEST_F(LexerTest, Parentheses) {
  auto tokens = tokenize("( )");
  ASSERT_GE(tokens.size(), 3);
  expectToken(tokens[0], TokenType::LPAREN);
  expectToken(tokens[1], TokenType::RPAREN);
}

TEST_F(LexerTest, Braces) {
  auto tokens = tokenize("{ }");
  ASSERT_GE(tokens.size(), 3);
  expectToken(tokens[0], TokenType::LBRACE);
  expectToken(tokens[1], TokenType::RBRACE);
}

TEST_F(LexerTest, Brackets) {
  auto tokens = tokenize("[ ]");
  ASSERT_GE(tokens.size(), 3);
  expectToken(tokens[0], TokenType::LBRACKET);
  expectToken(tokens[1], TokenType::RBRACKET);
}

TEST_F(LexerTest, SpecialDelimiters) {
  auto tokens = tokenize(", ; : . ->");
  ASSERT_GE(tokens.size(), 6);
  expectToken(tokens[0], TokenType::COMMA);
  expectToken(tokens[1], TokenType::SEMICOLON);
  expectToken(tokens[2], TokenType::COLON);
  expectToken(tokens[3], TokenType::DOT);
  expectToken(tokens[4], TokenType::ARROW);
}

// Complex Expressions
TEST_F(LexerTest, SimpleExpression) {
  auto tokens = tokenize("let x = 42 + 10");
  ASSERT_GE(tokens.size(), 6);
  expectToken(tokens[0], TokenType::LET);
  expectToken(tokens[1], TokenType::IDENTIFIER, "x");
  expectToken(tokens[2], TokenType::ASSIGN);
  expectToken(tokens[3], TokenType::INTEGER);
  expectToken(tokens[4], TokenType::PLUS);
  expectToken(tokens[5], TokenType::INTEGER);
}

TEST_F(LexerTest, FunctionDeclaration) {
  auto tokens = tokenize("function add(a: int, b: int) -> int");
  ASSERT_GE(tokens.size(), 13);
  expectToken(tokens[0], TokenType::FUNCTION);
  expectToken(tokens[1], TokenType::IDENTIFIER, "add");
  expectToken(tokens[2], TokenType::LPAREN);
  expectToken(tokens[3], TokenType::IDENTIFIER, "a");
  expectToken(tokens[4], TokenType::COLON);
  expectToken(tokens[5], TokenType::INT);
  expectToken(tokens[6], TokenType::COMMA);
}

TEST_F(LexerTest, ArrayLiteral) {
  auto tokens = tokenize("[1, 2, 3, 4, 5]");
  ASSERT_GE(tokens.size(), 11);  // [ 1 , 2 , 3 , 4 , 5 ] EOF
  expectToken(tokens[0], TokenType::LBRACKET);
  expectToken(tokens[1], TokenType::INTEGER);
  expectToken(tokens[2], TokenType::COMMA);
}

TEST_F(LexerTest, MapLiteral) {
  auto tokens = tokenize("{\"key\": \"value\"}");
  ASSERT_GE(tokens.size(), 5);
  expectToken(tokens[0], TokenType::LBRACE);
  expectToken(tokens[1], TokenType::STRING, "key");
  expectToken(tokens[2], TokenType::COLON);
  expectToken(tokens[3], TokenType::STRING, "value");
  expectToken(tokens[4], TokenType::RBRACE);
}

// Error Handling
TEST_F(LexerTest, UnterminatedString) {
  Lexer lexer("\"unterminated", "test.sv");
  auto tokens = lexer.tokenize();
  EXPECT_TRUE(lexer.has_errors());
}

TEST_F(LexerTest, InvalidCharacter) {
  Lexer lexer("let x = @invalid", "test.sv");
  auto tokens = lexer.tokenize();
  // Should handle gracefully, might have errors
  EXPECT_GE(tokens.size(), 1);
}

// Advanced Features
TEST_F(LexerTest, PipeOperator) {
  auto tokens = tokenize("value |> function");
  ASSERT_GE(tokens.size(), 3);
  expectToken(tokens[0], TokenType::IDENTIFIER, "value");
  expectToken(tokens[1], TokenType::PIPELINE);
  expectToken(tokens[2], TokenType::FUNCTION);
}

TEST_F(LexerTest, NullCoalescing) {
  auto tokens = tokenize("x ?? default");
  ASSERT_GE(tokens.size(), 3);
  expectToken(tokens[0], TokenType::IDENTIFIER, "x");
  expectToken(tokens[1], TokenType::NULL_COALESCE);
  expectToken(tokens[2], TokenType::IDENTIFIER, "default");
}

TEST_F(LexerTest, RangeOperators) {
  auto tokens = tokenize("0..10 0..<10");
  ASSERT_GE(tokens.size(), 5);
  expectToken(tokens[0], TokenType::INTEGER);
  expectToken(tokens[1], TokenType::RANGE_INCLUSIVE);
  expectToken(tokens[2], TokenType::INTEGER);
  expectToken(tokens[3], TokenType::INTEGER);
  expectToken(tokens[4], TokenType::RANGE_EXCLUSIVE);
}

TEST_F(LexerTest, MatchKeyword) {
  auto tokens = tokenize("match value { 1 => \"one\" }");
  ASSERT_GE(tokens.size(), 8);
  expectToken(tokens[0], TokenType::MATCH);
  expectToken(tokens[1], TokenType::IDENTIFIER, "value");
  expectToken(tokens[2], TokenType::LBRACE);
  expectToken(tokens[3], TokenType::INTEGER);
  expectToken(tokens[4], TokenType::FAT_ARROW);
}

// Real-world code snippet
TEST_F(LexerTest, RealWorldFunction) {
  const char* code = R"(
        function fibonacci(n: int) -> int {
            if n <= 1 {
                return n
            }
            return fibonacci(n - 1) + fibonacci(n - 2)
        }
    )";

  Lexer lexer(code, "test.sv");
  auto tokens = lexer.tokenize();

  EXPECT_FALSE(lexer.has_errors()) << lexer.get_errors().front().format_error();
  EXPECT_GT(tokens.size(), 20);  // Should have many tokens

  // Verify it starts with function keyword
  auto first_code_token = std::find_if(
      tokens.begin(), tokens.end(),
      [](const Token& token) { return token.type != TokenType::NEWLINE; });
  ASSERT_NE(first_code_token, tokens.end());
  EXPECT_EQ(first_code_token->type, TokenType::FUNCTION);
}

TEST_F(LexerTest, CompleteProgram) {
  const char* code = R"(
        // Hello World program
        function main() -> int {
            println("Hello, Sivert!")
            return 0
        }
    )";

  Lexer lexer(code, "test.sv");
  auto tokens = lexer.tokenize();

  EXPECT_FALSE(lexer.has_errors()) << lexer.get_errors().front().format_error();
  EXPECT_GT(tokens.size(), 10);
}

// Performance Test (optional, can be disabled)
TEST_F(LexerTest, DISABLED_LargeFilePerformance) {
  std::string large_code;
  for (int i = 0; i < 1000; i++) {
    large_code +=
        "let var" + std::to_string(i) + " = " + std::to_string(i) + "\n";
  }

  Lexer lexer(large_code, "large.sv");
  auto start = std::chrono::high_resolution_clock::now();
  auto tokens = lexer.tokenize();
  auto end = std::chrono::high_resolution_clock::now();

  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

  EXPECT_FALSE(lexer.has_errors());
  EXPECT_GT(tokens.size(), 4000);  // At least 4 tokens per line
  std::cout << "Tokenized 1000 lines in " << duration.count() << "ms"
            << std::endl;
}
