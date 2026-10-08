#pragma once
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Type.h>
#include <llvm/IR/Value.h>
#include <memory>
#include <string>
#include "../../semantic/type_system/type_registry.hpp"

namespace sivert::codegen {

class LLVMTypeConverter {
 public:
  explicit LLVMTypeConverter(llvm::LLVMContext& context) : context_(context) {}

  llvm::Type* convert(const std::shared_ptr<semantic::types::Type>& type);
  llvm::Type* get_i1_type() { return llvm::Type::getInt1Ty(context_); }
  llvm::Type* get_i8_type() { return llvm::Type::getInt8Ty(context_); }
  llvm::Type* get_i32_type() { return llvm::Type::getInt32Ty(context_); }
  llvm::Type* get_i64_type() { return llvm::Type::getInt64Ty(context_); }
  llvm::Type* get_f32_type() { return llvm::Type::getFloatTy(context_); }
  llvm::Type* get_f64_type() { return llvm::Type::getDoubleTy(context_); }
  llvm::Type* get_bool_type() { return llvm::Type::getInt1Ty(context_); }
  llvm::Type* get_void_type() { return llvm::Type::getVoidTy(context_); }
  llvm::Type* get_ptr_type() { return llvm::PointerType::getUnqual(context_); }

 private:
  llvm::LLVMContext& context_;
  llvm::Type* convert_primitive(const semantic::types::Type& type);
  llvm::Type* convert_array(const semantic::types::ArrayType& type);
  llvm::Type* convert_function(const semantic::types::FunctionType& type);
};

class LLVMValueHelper {
 public:
  static llvm::Value* create_const_int(llvm::LLVMContext& ctx, int64_t value,
                                       unsigned bits = 32);
  static llvm::Value* create_const_float(llvm::LLVMContext& ctx, double value);
  static llvm::Value* create_const_bool(llvm::LLVMContext& ctx, bool value);
  static llvm::Value* create_const_string(llvm::IRBuilder<>& builder,
                                          const std::string& str);
  static llvm::Value* create_null_ptr(llvm::LLVMContext& ctx);

  static bool is_integer(llvm::Value* value);
  static bool is_float(llvm::Value* value);
  static bool is_pointer(llvm::Value* value);

  static llvm::Value* cast_to_type(llvm::IRBuilder<>& builder,
                                   llvm::Value* value, llvm::Type* target_type);
  static llvm::Value* promote_numeric(llvm::IRBuilder<>& builder,
                                      llvm::Value* lhs, llvm::Value* rhs);
};

class LLVMFunctionHelper {
 public:
  static llvm::Function* create_function(
      llvm::Module* module, const std::string& name,
      llvm::FunctionType* func_type,
      llvm::Function::LinkageTypes linkage = llvm::Function::ExternalLinkage);

  static llvm::AllocaInst* create_entry_block_alloca(llvm::Function* func,
                                                     llvm::Type* type,
                                                     const std::string& name);

  static void set_function_attributes(llvm::Function* func, bool is_inline,
                                      bool no_unwind);
};

class LLVMDebugHelper {
 public:
  static void print_value(llvm::Value* value, const std::string& label = "");
  static void print_type(llvm::Type* type, const std::string& label = "");
  static void print_function(llvm::Function* func);
  static void print_module(llvm::Module* module);
};

}  // namespace sivert::codegen
