#include "hot_path_detector.hpp"
#include <algorithm>

namespace sivert::codegen {

HotPathDetector::HotPathDetector() = default;

void HotPathDetector::record_execution(llvm::Function* func) {
  function_counts_[func]++;
  total_executions_++;
}

void HotPathDetector::record_block_execution(llvm::BasicBlock* block) {
  block_counts_[block]++;
}

std::vector<HotPath> HotPathDetector::detect_hot_paths(double threshold) {
  std::vector<HotPath> hot_paths;

  for (const auto& [func, count] : function_counts_) {
    double hotness = calculate_hotness(count);

    if (hotness >= threshold) {
      HotPath path;
      path.function = func;
      path.execution_count = count;
      path.hotness_score = hotness;

      for (auto& bb : *func) {
        auto it = block_counts_.find(&bb);
        if (it != block_counts_.end() &&
            calculate_hotness(it->second) >= threshold) {
          path.blocks.push_back(&bb);
        }
      }

      hot_paths.push_back(path);
    }
  }

  return hot_paths;
}

std::vector<llvm::Function*> HotPathDetector::get_hot_functions(size_t top_n) {
  std::vector<std::pair<llvm::Function*, uint64_t>> sorted_funcs(
      function_counts_.begin(), function_counts_.end());

  std::sort(sorted_funcs.begin(), sorted_funcs.end(),
            [](const auto& a, const auto& b) { return a.second > b.second; });

  std::vector<llvm::Function*> result;
  for (size_t i = 0; i < std::min(top_n, sorted_funcs.size()); ++i) {
    result.push_back(sorted_funcs[i].first);
  }

  return result;
}

void HotPathDetector::reset_statistics() {
  function_counts_.clear();
  block_counts_.clear();
  total_executions_ = 0;
}

uint64_t HotPathDetector::get_execution_count(llvm::Function* func) const {
  auto it = function_counts_.find(func);
  return it != function_counts_.end() ? it->second : 0;
}

double HotPathDetector::get_hotness_score(llvm::Function* func) const {
  return calculate_hotness(get_execution_count(func));
}

double HotPathDetector::calculate_hotness(uint64_t count) const {
  return total_executions_ > 0 ? static_cast<double>(count) / total_executions_
                               : 0.0;
}

}  // namespace sivert::codegen
