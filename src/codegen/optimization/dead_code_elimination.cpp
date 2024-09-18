#include "dead_code_elimination.hpp"
#include <llvm/IR/Instructions.h>

namespace sivert::codegen {

DeadCodeEliminator::DeadCodeEliminator(llvm::Module* module)
    : module_(module) {}

size_t DeadCodeEliminator::eliminate() {
  size_t total = 0;
  total += eliminate_dead_instructions();
  total += eliminate_unreachable_blocks();
  total += eliminate_unused_functions();
  return total;
}

size_t DeadCodeEliminator::eliminate_dead_instructions() {
  size_t removed = 0;

  for (auto& func : *module_) {
    for (auto& bb : func) {
      std::vector<llvm::Instruction*> to_remove;

      for (auto& inst : bb) {
        if (is_instruction_dead(&inst)) {
          to_remove.push_back(&inst);
        }
      }

      for (auto* inst : to_remove) {
        inst->eraseFromParent();
        removed++;
      }
    }
  }

  return removed;
}

size_t DeadCodeEliminator::eliminate_unreachable_blocks() {
  size_t removed = 0;

  for (auto& func : *module_) {
    if (func.empty())
      continue;

    std::set<llvm::BasicBlock*> visited;
    is_block_reachable(&func.getEntryBlock(), visited);

    std::vector<llvm::BasicBlock*> to_remove;
    for (auto& bb : func) {
      if (visited.find(&bb) == visited.end()) {
        to_remove.push_back(&bb);
      }
    }

    for (auto* bb : to_remove) {
      bb->eraseFromParent();
      removed++;
    }
  }

  return removed;
}

size_t DeadCodeEliminator::eliminate_unused_functions() {
  size_t removed = 0;

  std::vector<llvm::Function*> to_remove;
  for (auto& func : *module_) {
    if (func.use_empty() && !func.isDeclaration() &&
        func.getLinkage() == llvm::GlobalValue::InternalLinkage) {
      to_remove.push_back(&func);
    }
  }

  for (auto* func : to_remove) {
    func->eraseFromParent();
    removed++;
  }

  return removed;
}

bool DeadCodeEliminator::is_instruction_dead(llvm::Instruction* inst) {
  return inst->use_empty() && !inst->mayHaveSideEffects() &&
         !inst->isTerminator();
}

bool DeadCodeEliminator::is_block_reachable(
    llvm::BasicBlock* bb, std::set<llvm::BasicBlock*>& visited) {
  if (visited.count(bb))
    return true;
  visited.insert(bb);

  for (auto* succ : llvm::successors(bb)) {
    is_block_reachable(succ, visited);
  }

  return true;
}

}  // namespace sivert::codegen
