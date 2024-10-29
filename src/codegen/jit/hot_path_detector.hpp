#pragma once
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Function.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace sivert::codegen {

struct HotPath {
  llvm::Function* function;
  std::vector<llvm::BasicBlock*> blocks;
  uint64_t execution_count;
  double hotness_score;
};

class HotPathDetector {
 public:
  HotPathDetector();

  void record_execution(llvm::Function* func);
  void record_block_execution(llvm::BasicBlock* block);

  std::vector<HotPath> detect_hot_paths(double threshold = 0.8);
  std::vector<llvm::Function*> get_hot_functions(size_t top_n = 10);

  void reset_statistics();

  uint64_t get_execution_count(llvm::Function* func) const;
  double get_hotness_score(llvm::Function* func) const;

 private:
  std::unordered_map<llvm::Function*, uint64_t> function_counts_;
  std::unordered_map<llvm::BasicBlock*, uint64_t> block_counts_;
  uint64_t total_executions_{0};

  double calculate_hotness(uint64_t count) const;
};

}  // namespace sivert::codegen
