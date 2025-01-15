#pragma once
#include <optional>
#include <string>
#include <vector>

namespace sivert::cli {

// Optimization levels
enum class OptimizationLevel {
  O0,  // No optimization
  O1,  // Basic optimization
  O2,  // Moderate optimization
  O3,  // Aggressive optimization
  Os,  // Optimize for size
  Oz   // Optimize aggressively for size
};

// Output formats
enum class OutputFormat {
  EXECUTABLE,  // Executable binary
  OBJECT,      // Object file (.o)
  ASSEMBLY,    // Assembly (.s)
  LLVM_IR,     // LLVM IR (.ll)
  LLVM_BC,     // LLVM Bitcode (.bc)
  AST          // AST dump (for debugging)
};

// Target architectures
enum class TargetArch {
  X86_64,
  AARCH64,
  RISCV64,
  WASM32,
  NATIVE  // Use host architecture
};

// Compiler options
struct CompilerOptions {
  // Input/Output
  std::vector<std::string> input_files;
  std::string output_file;
  OutputFormat output_format{OutputFormat::EXECUTABLE};

  // Optimization
  OptimizationLevel optimization_level{OptimizationLevel::O0};
  bool enable_lto{false};  // Link-time optimization

  // Target
  TargetArch target_arch{TargetArch::NATIVE};
  std::string target_triple;                 // e.g., "x86_64-unknown-linux-gnu"
  std::string target_cpu;                    // e.g., "native", "haswell"
  std::vector<std::string> target_features;  // e.g., "+avx2", "+sse4.2"

  // Debug
  bool generate_debug_info{false};
  bool emit_llvm_ir{false};
  bool emit_assembly{false};
  bool dump_ast{false};
  bool dump_tokens{false};
  bool verbose{false};

  // Analysis
  bool check_only{false};  // Only run semantic analysis
  bool warnings_as_errors{false};
  bool no_warnings{false};

  // Memory
  bool enable_ownership_analysis{true};
  bool enable_lifetime_analysis{true};
  bool enable_borrow_checking{true};
  bool strict_memory_safety{false};

  // JIT
  bool enable_jit{false};
  bool jit_optimize{true};
  std::string jit_entry_point{"main"};

  // Linking
  std::vector<std::string> library_paths;
  std::vector<std::string> libraries;
  std::vector<std::string> link_args;
  bool static_link{false};

  // Include paths
  std::vector<std::string> include_paths;
  std::string stdlib_path;

  // Timing
  bool show_timings{false};
  bool show_statistics{false};

  // Color output
  bool color_output{true};

  // Helper methods
  bool is_debug_build() const { return generate_debug_info; }
  bool is_release_build() const {
    return optimization_level >= OptimizationLevel::O2;
  }
  std::string get_output_extension() const;
};

// Helper functions
std::string optimization_level_to_string(OptimizationLevel level);
OptimizationLevel string_to_optimization_level(const std::string& str);

std::string output_format_to_string(OutputFormat format);
OutputFormat string_to_output_format(const std::string& str);

std::string target_arch_to_string(TargetArch arch);
TargetArch string_to_target_arch(const std::string& str);

}  // namespace sivert::cli
