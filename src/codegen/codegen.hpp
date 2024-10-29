#pragma once
#include <memory>
#include <string>
#include <vector>
#include "../memory/lifetime_analyzer.hpp"
#include "../memory/ownership_analyzer.hpp"
#include "../parser/ast/ast.hpp"
#include "../semantic/symbol_table/symbol_table.hpp"
#include "../semantic/type_system/type_registry.hpp"

namespace sivert::codegen {

enum class OutputFormat {
  OBJECT_FILE,   // .o
  ASSEMBLY,      // .s
  LLVM_IR,       // .ll
  LLVM_BITCODE,  // .bc
  EXECUTABLE     // binary
};

enum class OptimizationLevel {
  O0,  // No optimization
  O1,  // Basic optimization
  O2,  // Moderate optimization
  O3,  // Aggressive optimization
  Os,  // Optimize for size
  Oz   // Optimize for size aggressively
};

struct CodeGenOptions {
  OutputFormat output_format{OutputFormat::OBJECT_FILE};
  OptimizationLevel opt_level{OptimizationLevel::O0};
  bool debug_info{false};
  bool emit_llvm{false};
  bool emit_asm{false};
  bool verify_module{true};
  bool enable_jit{false};
  bool strict_memory_checks{false};
  std::string target_triple;
  std::string cpu{"generic"};
  std::vector<std::string> features;
  std::string output_file;
};

struct CodeGenStats {
  size_t functions_generated{0};
  size_t classes_generated{0};
  size_t instructions_generated{0};
  size_t optimizations_applied{0};
  size_t moves_generated{0};
  size_t borrow_checks_generated{0};
  double codegen_time_ms{0.0};
  double optimization_time_ms{0.0};
  size_t module_size_bytes{0};

  void reset() {
    functions_generated = classes_generated = instructions_generated = 0;
    optimizations_applied = moves_generated = borrow_checks_generated = 0;
    codegen_time_ms = optimization_time_ms = 0.0;
    module_size_bytes = 0;
  }

  std::string to_string() const;
};

class CodeGenerator {
 public:
  explicit CodeGenerator(const CodeGenOptions& options);
  virtual ~CodeGenerator() = default;

  // Main code generation
  virtual bool generate(ast::Program* program, semantic::SymbolTable& symbols,
                        semantic::types::TypeRegistry& types,
                        memory::OwnershipAnalyzer& ownership,
                        memory::LifetimeAnalyzer& lifetime) = 0;

  // Optimization
  virtual bool optimize() = 0;

  // Output emission
  virtual bool emit_to_file(const std::string& filename) = 0;
  virtual bool emit_to_memory(std::vector<uint8_t>& buffer) = 0;

  // Verification
  virtual bool verify() = 0;

  // Statistics
  const CodeGenStats& get_stats() const { return stats_; }
  void reset_stats() { stats_.reset(); }

  // Error reporting
  const std::vector<std::string>& get_errors() const { return errors_; }
  bool has_errors() const { return !errors_.empty(); }

 protected:
  CodeGenOptions options_;
  CodeGenStats stats_;
  std::vector<std::string> errors_;

  void report_error(const std::string& message);
};

// Factory function
std::unique_ptr<CodeGenerator> create_code_generator(
    const CodeGenOptions& options);

}  // namespace sivert::codegen
