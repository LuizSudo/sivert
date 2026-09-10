#include <gtest/gtest.h>

#include "cli/cli.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace sivert::tests {

// End-to-end tests through the real CLI: parse_arguments() + execute().
// `compile_file` (invoked by CLI::execute) runs the full pipeline
// (lexer -> parser -> semantic -> memory safety -> codegen). Most cases use
// --check (stops after semantic analysis) or --emit-llvm (avoids the system
// linker) so the suite stays hermetic, while the strict-memory case exercises
// the ownership phase before any codegen.

class EndToEndCompilationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    test_dir = std::filesystem::temp_directory_path() / "sivert_end_to_end";
    std::filesystem::create_directories(test_dir);
  }

  void TearDown() override { std::filesystem::remove_all(test_dir); }

  std::filesystem::path create_test_file(const std::string& filename,
                                         const std::string& content) {
    auto path = test_dir / filename;
    std::ofstream file(path);
    file << content;
    file.close();
    return path;
  }

  int run_cli(const std::filesystem::path& source,
              const std::vector<std::string>& extra_args = {}) {
    std::vector<std::string> args;
    args.reserve(2 + extra_args.size());
    args.push_back("sivert");
    args.push_back(source.string());
    for (const auto& arg : extra_args) {
      args.push_back(arg);
    }

    std::vector<char*> argv;
    argv.reserve(args.size());
    for (auto& arg : args) {
      argv.push_back(arg.data());
    }

    cli::CLI cli;
    if (!cli.parse_arguments(static_cast<int>(argv.size()), argv.data())) {
      return -1;
    }
    return cli.execute();
  }

  std::filesystem::path test_dir;
};

// A minimal, dependency-free program the frontend unambiguously accepts.
std::string minimal_program() {
  return "function main() -> int {\n    return 0\n}\n";
}

TEST_F(EndToEndCompilationTest, ValidProgram_PassesSemanticCheck) {
  auto source = create_test_file("valid.sv", minimal_program());

  EXPECT_EQ(run_cli(source, {"--check"}), 0);
}

TEST_F(EndToEndCompilationTest, ValidProgram_EmitsLLVMIR) {
  auto source = create_test_file("valid.sv", minimal_program());
  auto ir_path = test_dir / "valid.ll";

  EXPECT_EQ(run_cli(source, {"--emit-llvm", "-o", ir_path.string()}), 0);
  ASSERT_TRUE(std::filesystem::exists(ir_path));

  std::ifstream ir_file(ir_path);
  std::string ir_content((std::istreambuf_iterator<char>(ir_file)),
                         std::istreambuf_iterator<char>());

  EXPECT_NE(ir_content.find("define"), std::string::npos);
  EXPECT_NE(ir_content.find("main"), std::string::npos);
}

TEST_F(EndToEndCompilationTest, SyntaxError_FailsCompilation) {
  auto source = create_test_file("syntax_error.sv", R"(
function main() -> int {
    let x = 
    return 0
}
)");

  EXPECT_NE(run_cli(source, {"--check"}), 0);
}

TEST_F(EndToEndCompilationTest, SemanticError_TypeMismatch) {
  auto source = create_test_file("type_error.sv", R"(
function main() -> int {
    let x: int = "hello"
    return 0
}
)");

  EXPECT_NE(run_cli(source, {"--check"}), 0);
}

TEST_F(EndToEndCompilationTest, SemanticError_UndefinedFunction) {
  auto source = create_test_file("undefined_fn.sv", R"(
function main() -> int {
    missing_function()
    return 0
}
)");

  EXPECT_NE(run_cli(source, {"--check"}), 0);
}

TEST_F(EndToEndCompilationTest, MemorySafety_UseAfterMoveFails) {
  auto source = create_test_file("use_after_move.sv", R"(
function main() -> int {
    let vec = vec![1, 2, 3]
    let vec2 = vec
    return 0
}
)");

  // Strict ownership checking makes the move-into-use a hard error. The
  // violation is reported in the ownership phase, before codegen runs.
  EXPECT_NE(run_cli(source, {"--strict-memory", "-o",
                             (test_dir / "use_after_move.out").string()}),
            0);
}

TEST_F(EndToEndCompilationTest, MemorySafety_CleanProgramPasses) {
  auto source = create_test_file("clean.sv", minimal_program());

  EXPECT_EQ(run_cli(source, {"--strict-memory", "--check"}), 0);
}

TEST_F(EndToEndCompilationTest, MissingInputFile_Fails) {
  std::vector<std::string> args = {"sivert"};
  std::vector<char*> argv;
  argv.reserve(args.size());
  for (auto& arg : args) {
    argv.push_back(arg.data());
  }

  cli::CLI cli;
  EXPECT_FALSE(cli.parse_arguments(static_cast<int>(argv.size()), argv.data()));
}

}  // namespace sivert::tests