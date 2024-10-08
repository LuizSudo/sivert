#pragma once
#include <llvm/IR/Module.h>
#include <llvm/IR/PassManager.h>
#include <string>
#include <vector>

namespace sivert::codegen {

enum class OptimizationPass {
  CONSTANT_FOLDING,
  DEAD_CODE_ELIMINATION,
  INLINE_FUNCTIONS,
  LOOP_UNROLLING,
  TAIL_CALL_OPTIMIZATION,
  MEMORY_TO_REGISTER,
  GLOBAL_VALUE_NUMBERING,
  SCALAR_REPLACEMENT,
  INSTRUCTION_COMBINING,
  REASSOCIATE
};

struct OptimizationStats {
  size_t constants_folded{0};
  size_t dead_code_removed{0};
  size_t functions_inlined{0};
  size_t loops_unrolled{0};
  size_t tail_calls_optimized{0};

  void reset() {
    constants_folded = dead_code_removed = functions_inlined = 0;
    loops_unrolled = tail_calls_optimized = 0;
  }

  std::string to_string() const;
};

class Optimizer {
 public:
  explicit Optimizer(llvm::Module* module);

  void run_optimization_passes(unsigned opt_level);
  void run_custom_passes(const std::vector<OptimizationPass>& passes);

  void enable_pass(OptimizationPass pass);
  void disable_pass(OptimizationPass pass);

  const OptimizationStats& get_stats() const { return stats_; }
  void reset_stats() { stats_.reset(); }

 private:
  llvm::Module* module_;
  OptimizationStats stats_;
  std::vector<OptimizationPass> enabled_passes_;

  void run_pass(OptimizationPass pass);
  void run_constant_folding();
  void run_dead_code_elimination();
  void run_function_inlining();
  void run_loop_unrolling();
  void run_tail_call_optimization();
  void run_mem2reg();
  void run_gvn();
  void run_scalarrepl();
  void run_instcombine();
  void run_reassociate();
};

}  // namespace sivert::codegen
