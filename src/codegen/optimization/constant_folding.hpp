#pragma once
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Module.h>

namespace sivert::codegen {

class ConstantFolder {
 public:
  explicit ConstantFolder(llvm::Module* module);

  size_t fold_constants();

 private:
  llvm::Module* module_;

  bool fold_instruction(llvm::Instruction* inst);
  bool fold_binary_op(llvm::BinaryOperator* binop);
  bool fold_comparison(llvm::CmpInst* cmp);
  bool fold_cast(llvm::CastInst* cast);
  bool fold_select(llvm::SelectInst* select);
  bool fold_gep(llvm::GetElementPtrInst* gep);

  llvm::Constant* evaluate_binary_op(llvm::BinaryOperator* binop,
                                     llvm::Constant* lhs, llvm::Constant* rhs);
};

}  // namespace sivert::codegen
