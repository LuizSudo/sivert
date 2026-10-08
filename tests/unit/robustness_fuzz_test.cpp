// Robustness / Minimal Fuzz Tests
// Guarantees that a corpus of adversarial, truncated, empty, and valid inputs
// never crashes or hangs the frontend (lex, parse, semantic analysis).
//
// Underlying protections exercised here:
//   - Lexer error caps (max_errors) and unterminated-input handling
//   - Parser minimum-progress guard and recursion depth limit
//     (Parser::enter_recursion throws std::runtime_error instead of
//      overflowing the native stack)
//   - Parser top-level loop recovery instead of infinite loops

#include <gtest/gtest.h>
#include <chrono>
#include <string>
#include <vector>

#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"

using namespace sivert;

namespace sivert {
namespace tests {

namespace {

struct FuzzCase {
  std::string source;
  bool run_semantic;
};

std::vector<FuzzCase> build_corpus() {
  const std::string  deep_parentheses(5000, '(');
  const std::string  deep_braces(8000, '{');
  const std::string  hundreds_of_ops(2000, '&');

  std::vector<FuzzCase> corpus;
  auto add = [&](const std::string& src, bool semantic = false) {
    corpus.push_back({src, semantic});
  };

  // Empty / whitespace / comments only
  add("");
  add("\n\n\n\n");
  add("// just a comment");
  add("   \t  \n   ");

  // Unterminated tokens
  add("\"unterminated string");
  add("'");
  add("/* unterminated block comment");
  add("0x");
  add("0b");
  add("1e");
  add("-");
  add("1.");

  // Bare / partial keywords
  add("function");
  add("function function function");
  add("let");
  add("let =");
  add("let x =");
  add("return");
  add("struct");
  add("interface");
  add("enum");
  add("trait");
  add("impl");
  add("use");
  add("match");
  add("async");
  add("await");

  // Deep nesting (recursion guard must throw, not stack-overflow)
  add(deep_parentheses);
  add(deep_braces);
  add(hundreds_of_ops);
  add("(" + deep_parentheses + ")");
  add(std::string(3000, '['));

  // Unbalanced / mismatched delimiters
  add("((((((((((((");
  add("{{{{{{{{{{{{");
  add("[[[[[[[[[[[[");
  add("(((();)));");
  add("function main( { ) ]");

  // Operator soup
  add("1 + * 2");
  add("1 / / 2");
  add("< < < <");
  add("> > > >");
  add("&& & | ||");
  add("== != <= => >= ==");
  add(".. . .. . <");
  add("0..");
  add("..10");
  add("0..<");

  // Malformed declarations / statements
  add("struct { }");
  add("struct A {");
  add("struct A { x: , y: int }");
  add("enum E { A(, int) }");
  add("for in 0..10 {");
  add("for i { }");
  add("for i in { }");
  add("while while while");
  add("if if if { }");
  add("match x { _ =>");

  // Random bytes
  add("@#$%^&*()!~`{}[]:;\"'\\|/?.,<>");
  add("\x01\x02\x03\xFF\xFE\xFD");

  // Valid programs (must also complete promptly and without crashing)
  add("function main() -> int { return 0 }", true);
  add("let x = 42", true);
  add("let mut x = 0 while x < 100 { x = x + 1 }", true);
  add("struct Point { x: int, y: int }", true);
  add("function add(a: int, b: int) -> int { return a + b }", true);
  add("for i in 0..10 { if i % 2 == 0 { println(i) } }", true);
  add("function fact(n: int) -> int { if n <= 1 { return 1 } return n * fact(n - 1) }",
      true);

  return corpus;
}

constexpr auto kPerInputBudget = std::chrono::milliseconds(1500);

}  // namespace

class RobustnessFuzzTest : public ::testing::Test {
 protected:
  void RunFrontend(const std::string& source, bool run_semantic) {
    try {
      auto start = std::chrono::steady_clock::now();

      Lexer lexer(source, "fuzz.sv", 100);
      auto tokens = lexer.tokenize();
      Parser parser(tokens);
      auto ast = parser.parse();

      if (run_semantic && ast) {
        sivert::semantic::SemanticAnalyzer analyzer;
        analyzer.analyze(*ast);
        (void)analyzer.has_errors();
      }

      auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - start);
      EXPECT_LE(elapsed, kPerInputBudget)
          << "input: \"" << Summary(source) << "\"";
    } catch (const std::exception& e) {
      // Bounded rejection (e.g. the parser's recursion-depth guard) is a safe
      // outcome for adversarial input: the frontend terminates without a
      // crash. An infinite loop or stack overflow would not be catchable here,
      // and would instead be reported by the test harness as a hang/crash.
      (void)e;
    }
  }

  static std::string Summary(const std::string& source) {
    if (source.size() <= 60) {
      return source;
    }
    return source.substr(0, 57) + "...(truncated)";
  }
};

TEST_F(RobustnessFuzzTest, FrontendNeverCrashesOrHangs) {
  const auto corpus = build_corpus();
  ASSERT_GT(corpus.size(), 40u) << "fuzz corpus must cover a broad input space";

  for (const auto& input : corpus) {
    RunFrontend(input.source, input.run_semantic);
  }
}

TEST_F(RobustnessFuzzTest, CorruptionsOfValidProgramsDoNotHang) {
  // Minimal directed fuzzing: truncate and mutate a valid program at several
  // points. The pipeline must terminate quickly for every prefix.
  const std::string base =
      "function main() -> int {\n"
      "    let x = 10\n"
      "    if x > 5 { println(x.to_string()) }\n"
      "    return 0\n"
      "}\n";

  std::vector<std::string> variants;
  for (size_t cut = 1; cut < base.size(); cut += base.size() / 7 + 1) {
    variants.push_back(base.substr(0, cut));
    variants.push_back(base.substr(0, cut) + "{{{{{{");
    variants.push_back(base.substr(0, cut) + "\"");
  }

  for (const auto& variant : variants) {
    RunFrontend(variant, /*run_semantic=*/false);
  }
}

}  // namespace tests
}  // namespace sivert