#pragma once
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/Module.h>
#include <set>

namespace sivert::codegen {

class DeadCodeEliminator {
 public:
  explicit DeadCodeEliminator(llvm::Module* module);

  size_t eliminate();

 private:
  llvm::Module* module_;

  size_t eliminate_dead_instructions();
  size_t eliminate_unreachable_blocks();
  size_t eliminate_unused_functions();

  bool is_instruction_dead(llvm::Instruction* inst);
  bool is_block_reachable(llvm::BasicBlock* bb,
                          std::set<llvm::BasicBlock*>& visited);
};

}  // namespace sivert::codegen
