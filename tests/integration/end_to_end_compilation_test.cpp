#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include "../../src/cli/cli.hpp"
#include "../../src/main.cpp"  // Include main compilation function

using namespace sivert;

class EndToEndCompilationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    test_dir = std::filesystem::temp_directory_path() / "sivert_test";
    std::filesystem::create_directories(test_dir);
  }

  void TearDown() override { std::filesystem::remove_all(test_dir); }

  void create_test_file(const std::string& filename,
                        const std::string& content) {
    std::ofstream file(test_dir / filename);
    file << content;
    file.close();
  }

  bool compile_file(const std::string& filename,
                    const std::vector<std::string>& args = {}) {
    std::vector<const char*> argv;
    argv.push_back("sivert");
    argv.push_back((test_dir / filename).c_str());

    for (const auto& arg : args) {
      argv.push_back(arg.c_str());
    }

    CLI cli;
    return cli.parse_and_execute(argv.size(), argv.data()) == 0;
  }

  std::filesystem::path test_dir;
};

// Test Basic Hello World Compilation
TEST_F(EndToEndCompilationTest, HelloWorld_BasicCompilation) {
  create_test_file("hello.sv", R"(
function main() -> int {
    println("Hello, Sivert!")
    return 0
}
)");

  EXPECT_TRUE(compile_file("hello.sv", {"-o", "hello.exe"}));
  EXPECT_TRUE(std::filesystem::exists(test_dir / "hello.exe"));
}

// Test Type System Integration
TEST_F(EndToEndCompilationTest, TypeSystem_GenericFunction) {
  create_test_file("generic.sv", R"(
function max<T>(a: T, b: T) -> T where T: Comparable {
    if a > b {
        return a
    } else {
        return b
    }
}

function main() -> int {
    let result = max(10, 20)
    println(result)
    return 0
}
)");

  EXPECT_TRUE(compile_file("generic.sv"));
}

// Test Trait System
TEST_F(EndToEndCompilationTest, TraitSystem_BasicTrait) {
    create_test_file("trait.sv", R"(
trait Display {
    function to_string(&self) -> String
}

struct Point {
    x: int,
    y: int
}

impl Display for Point {
    function to_string(&self) -> String {
        return "Point(" + self.x.to_string() + ", " + self.y.to_string() + ")"
    }
}

function main() -> int {
    let p = Point { x: 10, y: 20 }
    println(p.to_string())
    return 0
}
)");
    
    EXPECT_TRUE(compile_file("trait.sv"));
}

// Test Memory Safety
TEST_F(EndToEndCompilationTest, MemorySafety_OwnershipTransfer) {
  create_test_file("ownership.sv", R"(
function take_ownership(data: Vec<int>) {
    println("Took ownership of vector with {} elements", data.len())
}

function main() -> int {
    let vec = vec![1, 2, 3, 4, 5]
    take_ownership(vec)
    // vec is no longer accessible here
    return 0
}
)");

  EXPECT_TRUE(compile_file("ownership.sv"));
}

// Test Error Cases
TEST_F(EndToEndCompilationTest, ErrorHandling_UseAfterMove) {
  create_test_file("error.sv", R"(
function main() -> int {
    let vec = vec![1, 2, 3]
    let vec2 = vec  // Move
    println(vec.len())  // Error: use after move
    return 0
}
)");

  // Should fail compilation with specific error
  EXPECT_FALSE(compile_file("error.sv"));
}

// Test Standard Library Integration
TEST_F(EndToEndCompilationTest, StdLib_Collections) {
  create_test_file("collections.sv", R"(
use std::collections::HashMap

function main() -> int {
    let mut map = HashMap::new()
    map.insert("key1", 100)
    map.insert("key2", 200)
    
    for (key, value) in map.iter() {
        println("{}: {}", key, value)
    }
    
    return 0
}
)");

  EXPECT_TRUE(compile_file("collections.sv"));
}

// Test Async/Await
TEST_F(EndToEndCompilationTest, Async_BasicAsyncFunction) {
  create_test_file("async.sv", R"(
use std::async::Runtime

async function fetch_data() -> String {
    // Simulate async operation
    await std::time::sleep(100)
    return "Data fetched"
}

async function main() -> int {
    let data = await fetch_data()
    println(data)
    return 0
}
)");

  EXPECT_TRUE(compile_file("async.sv"));
}

// Test Pattern Matching
TEST_F(EndToEndCompilationTest, PatternMatching_EnumMatch) {
  create_test_file("pattern.sv", R"(
enum Result<T, E> {
    Ok(T),
    Err(E)
}

function divide(a: int, b: int) -> Result<int, String> {
    if b == 0 {
        return Result::Err("Division by zero")
    } else {
        return Result::Ok(a / b)
    }
}

function main() -> int {
    let result = divide(10, 2)
    
    match result {
        Result::Ok(value) => {
            println("Result: {}", value)
        },
        Result::Err(error) => {
            println("Error: {}", error)
        }
    }
    
    return 0
}
)");

  EXPECT_TRUE(compile_file("pattern.sv"));
}

// Test LLVM IR Generation
TEST_F(EndToEndCompilationTest, CodeGen_LLVMIROutput) {
  create_test_file("simple.sv", R"(
function add(a: int, b: int) -> int {
    return a + b
}

function main() -> int {
    let result = add(5, 3)
    return result
}
)");

  EXPECT_TRUE(compile_file("simple.sv", {"--emit-llvm-ir", "-o", "simple.ll"}));
  EXPECT_TRUE(std::filesystem::exists(test_dir / "simple.ll"));

  // Verify LLVM IR contains expected content
  std::ifstream ir_file(test_dir / "simple.ll");
  std::string ir_content((std::istreambuf_iterator<char>(ir_file)),
                         std::istreambuf_iterator<char>());

  EXPECT_TRUE(ir_content.find("define") != std::string::npos);
  EXPECT_TRUE(ir_content.find("add") != std::string::npos);
}

// Test Optimization Levels
TEST_F(EndToEndCompilationTest, Optimization_DifferentLevels) {
  create_test_file("opt.sv", R"(
function factorial(n: int) -> int {
    if n <= 1 {
        return 1
    } else {
        return n * factorial(n - 1)
    }
}

function main() -> int {
    let result = factorial(10)
    println(result)
    return 0
}
)");

  // Test different optimization levels
  EXPECT_TRUE(compile_file("opt.sv", {"-O0", "-o", "opt_O0.exe"}));
  EXPECT_TRUE(compile_file("opt.sv", {"-O1", "-o", "opt_O1.exe"}));
  EXPECT_TRUE(compile_file("opt.sv", {"-O2", "-o", "opt_O2.exe"}));
  EXPECT_TRUE(compile_file("opt.sv", {"-O3", "-o", "opt_O3.exe"}));

  // Verify all optimization levels produce executables
  EXPECT_TRUE(std::filesystem::exists(test_dir / "opt_O0.exe"));
  EXPECT_TRUE(std::filesystem::exists(test_dir / "opt_O1.exe"));
  EXPECT_TRUE(std::filesystem::exists(test_dir / "opt_O2.exe"));
  EXPECT_TRUE(std::filesystem::exists(test_dir / "opt_O3.exe"));
}

// Test Cross-Platform Compilation
TEST_F(EndToEndCompilationTest, CrossPlatform_TargetSpecific) {
  create_test_file("cross.sv", R"(
function main() -> int {
    println("Cross-platform test")
    return 0
}
)");

  // Test different target architectures
  EXPECT_TRUE(compile_file("cross.sv", {"--target", "x86_64-pc-windows-msvc"}));
  EXPECT_TRUE(
      compile_file("cross.sv", {"--target", "x86_64-unknown-linux-gnu"}));
}

// Test Large Program Compilation
TEST_F(EndToEndCompilationTest, Performance_LargeProgram) {
  // Generate a large program with many functions and types
  std::stringstream large_program;

  // Generate many struct definitions
  for (int i = 0; i < 100; ++i) {
    large_program << "struct Struct" << i << " {\n";
    large_program << "    field1: int,\n";
    large_program << "    field2: String,\n";
    large_program << "}\n\n";
  }

  // Generate many function definitions
  for (int i = 0; i < 100; ++i) {
    large_program << "function func" << i << "(x: int) -> int {\n";
    large_program << "    return x * " << i << "\n";
    large_program << "}\n\n";
  }

  // Main function that uses some of the generated code
  large_program << "function main() -> int {\n";
  large_program << "    let s = Struct0 { field1: 42, field2: \"test\" }\n";
  large_program << "    let result = func0(s.field1)\n";
  large_program << "    println(result)\n";
  large_program << "    return 0\n";
  large_program << "}\n";

  create_test_file("large.sv", large_program.str());

  // Measure compilation time
  auto start = std::chrono::high_resolution_clock::now();
  bool success = compile_file("large.sv");
  auto end = std::chrono::high_resolution_clock::now();

  EXPECT_TRUE(success);

  auto duration = std::chrono::duration_cast<std::chrono::seconds>(end - start);
  EXPECT_LT(duration.count(), 30);  // Should compile in less than 30 seconds
}

// Test Error Recovery
TEST_F(EndToEndCompilationTest, ErrorRecovery_MultipleErrors) {
  create_test_file("errors.sv", R"(
function main() -> int {
    let x = 10
    let y = "hello"
    let z = x + y  // Type error
    
    unknown_function()  // Undefined function error
    
    let w: int = "string"  // Type mismatch error
    
    return 0
}
)");

  // Should fail but report multiple errors
  EXPECT_FALSE(compile_file("errors.sv"));

  // TODO: Verify that multiple errors are reported
  // This would require capturing compiler output
}

// Test Module System
TEST_F(EndToEndCompilationTest, ModuleSystem_BasicModules) {
  // Create module file
  create_test_file("math_utils.sv", R"(
pub function add(a: int, b: int) -> int {
    return a + b
}

pub function multiply(a: int, b: int) -> int {
    return a * b
}
)");

  // Create main file that uses the module
  create_test_file("main_with_module.sv", R"(
use math_utils

function main() -> int {
    let sum = math_utils::add(5, 3)
    let product = math_utils::multiply(4, 6)
    
    println("Sum: {}, Product: {}", sum, product)
    return 0
}
)");

  EXPECT_TRUE(compile_file("main_with_module.sv"));
}
