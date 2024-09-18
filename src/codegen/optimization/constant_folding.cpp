#include "constant_folding.hpp"
#include <llvm/Analysis/ConstantFolding.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/GetElementPtrTypeIterator.h>
#include <llvm/IR/IRBuilder.h>

namespace sivert::codegen {

ConstantFolder::ConstantFolder(llvm::Module* module) : module_(module) {}

size_t ConstantFolder::fold_constants() {
  size_t folded_count = 0;

  for (auto& func : *module_) {
    for (auto& bb : func) {
      std::vector<llvm::Instruction*> to_remove;

      for (auto& inst : bb) {
        if (fold_instruction(&inst)) {
          to_remove.push_back(&inst);
          folded_count++;
        }
      }

      for (auto* inst : to_remove) {
        inst->eraseFromParent();
      }
    }
  }

  return folded_count;
}

bool ConstantFolder::fold_instruction(llvm::Instruction* inst) {
  if (auto* binop = llvm::dyn_cast<llvm::BinaryOperator>(inst)) {
    return fold_binary_op(binop);
  }
  if (auto* cmp = llvm::dyn_cast<llvm::CmpInst>(inst)) {
    return fold_comparison(cmp);
  }
  if (auto* cast = llvm::dyn_cast<llvm::CastInst>(inst)) {
    return fold_cast(cast);
  }
  if (auto* select = llvm::dyn_cast<llvm::SelectInst>(inst)) {
    return fold_select(select);
  }
  if (auto* gep = llvm::dyn_cast<llvm::GetElementPtrInst>(inst)) {
    return fold_gep(gep);
  }
  return false;
}

bool ConstantFolder::fold_binary_op(llvm::BinaryOperator* binop) {
  auto* lhs = llvm::dyn_cast<llvm::Constant>(binop->getOperand(0));
  auto* rhs = llvm::dyn_cast<llvm::Constant>(binop->getOperand(1));

  if (!lhs || !rhs)
    return false;

  llvm::Constant* result = evaluate_binary_op(binop, lhs, rhs);
  if (result) {
    binop->replaceAllUsesWith(result);
    return true;
  }

  return false;
}

bool ConstantFolder::fold_comparison(llvm::CmpInst* cmp) {
  auto* lhs = llvm::dyn_cast<llvm::Constant>(cmp->getOperand(0));
  auto* rhs = llvm::dyn_cast<llvm::Constant>(cmp->getOperand(1));

  if (!lhs || !rhs)
    return false;

  // Use ConstantFoldCompareInstOperands for constant comparison folding
  const llvm::DataLayout& DL = module_->getDataLayout();

  llvm::Constant* result = nullptr;

  if (auto* icmp = llvm::dyn_cast<llvm::ICmpInst>(cmp)) {
    // Integer comparison
    result = llvm::ConstantFoldCompareInstOperands(icmp->getPredicate(), lhs,
                                                   rhs, DL);
  } else if (auto* fcmp = llvm::dyn_cast<llvm::FCmpInst>(cmp)) {
    // Floating-point comparison
    result = llvm::ConstantFoldCompareInstOperands(fcmp->getPredicate(), lhs,
                                                   rhs, DL);
  }

  if (result) {
    cmp->replaceAllUsesWith(result);
    return true;
  }

  return false;
}

bool ConstantFolder::fold_cast(llvm::CastInst* cast) {
  auto* operand = llvm::dyn_cast<llvm::Constant>(cast->getOperand(0));
  if (!operand)
    return false;

  llvm::Constant* result = llvm::ConstantExpr::getCast(
      cast->getOpcode(), operand, cast->getDestTy());

  if (result) {
    cast->replaceAllUsesWith(result);
    return true;
  }

  return false;
}

llvm::Constant* ConstantFolder::evaluate_binary_op(llvm::BinaryOperator* binop,
                                                   llvm::Constant* lhs,
                                                   llvm::Constant* rhs) {
  // Use ConstantFoldBinaryOpOperands for more comprehensive folding
  const llvm::DataLayout& DL = module_->getDataLayout();

  // Try advanced constant folding first (handles more cases than ConstantExpr)
  if (llvm::Constant* result = llvm::ConstantFoldBinaryOpOperands(
          binop->getOpcode(), lhs, rhs, DL)) {
    return result;
  }

  // Fallback to ConstantExpr for cases not handled by ConstantFolding
  // This is still valid in LLVM 21 and handles simple arithmetic
  return llvm::ConstantExpr::get(binop->getOpcode(), lhs, rhs);
}

bool ConstantFolder::fold_select(llvm::SelectInst* select) {
  auto* condition = llvm::dyn_cast<llvm::Constant>(select->getCondition());
  auto* true_val = llvm::dyn_cast<llvm::Constant>(select->getTrueValue());
  auto* false_val = llvm::dyn_cast<llvm::Constant>(select->getFalseValue());

  if (!condition || !true_val || !false_val)
    return false;

  // Use ConstantFoldSelectInstruction
  if (llvm::Constant* result =
          llvm::ConstantFoldSelectInstruction(condition, true_val, false_val)) {
    select->replaceAllUsesWith(result);
    return true;
  }

  return false;
}

bool ConstantFolder::fold_gep(llvm::GetElementPtrInst* gep) {
  // Check if base pointer is constant
  auto* base = llvm::dyn_cast<llvm::Constant>(gep->getPointerOperand());
  if (!base)
    return false;

  // Check if all indices are constant
  std::vector<llvm::Constant*> const_indices;
  std::vector<llvm::Value*> indices;
  for (auto& idx : gep->indices()) {
    if (auto* const_idx = llvm::dyn_cast<llvm::Constant>(idx.get())) {
      const_indices.push_back(const_idx);
      indices.push_back(const_idx);
    } else {
      return false;  // Non-constant index
    }
  }

  std::optional<llvm::ConstantRange> inbounds_range = std::nullopt;
  if (gep->isInBounds()) {
    // For inbounds GEPs, we pass nullopt to indicate unbounded range
    inbounds_range = std::nullopt;
  }

  // Convert to ArrayRef<Value*> for the API
  llvm::ArrayRef<llvm::Value*> indices_ref(indices);
  if (llvm::Constant* result = llvm::ConstantFoldGetElementPtr(
          gep->getSourceElementType(), base, inbounds_range, indices_ref)) {
    gep->replaceAllUsesWith(result);
    return true;
  }

  return false;
}

}  // namespace sivert::codegen
