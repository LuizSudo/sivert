#include "llvm_helper.hpp"
#include <llvm/IR/Constants.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Module.h>
#include <llvm/Support/raw_ostream.h>
#include <iostream>

namespace sivert::codegen {

// ============================================================================
// LLVMTypeConverter Implementation
// ============================================================================

llvm::Type* LLVMTypeConverter::convert(
    const std::shared_ptr<semantic::types::Type>& type) {
  if (!type)
    return get_void_type();

  switch (type->kind) {
    case semantic::types::TypeKind::PRIMITIVE:
      return convert_primitive(*type);
    case semantic::types::TypeKind::ARRAY:
      return convert_array(
          *dynamic_cast<semantic::types::ArrayType*>(type.get()));
    case semantic::types::TypeKind::FUNCTION:
      return convert_function(
          *dynamic_cast<semantic::types::FunctionType*>(type.get()));
    case semantic::types::TypeKind::OPTIONAL:
      // Optional types are represented as pointers (nullable)
      return get_ptr_type();
    case semantic::types::TypeKind::REFERENCE:
      // References are represented as pointers
      return get_ptr_type();
    default:
      return get_ptr_type();  // Default to pointer for complex types
  }
}

llvm::Type* LLVMTypeConverter::convert_primitive(
    const semantic::types::Type& type) {
  const std::string& name = type.name;

  if (name == "int" || name == "i32")
    return get_i32_type();
  if (name == "i64" || name == "long")
    return get_i64_type();
  if (name == "i8" || name == "byte")
    return get_i8_type();
  if (name == "float" || name == "f32")
    return get_f32_type();
  if (name == "double" || name == "f64")
    return get_f64_type();
  if (name == "bool")
    return get_bool_type();
  if (name == "void")
    return get_void_type();
  if (name == "string")
    return get_ptr_type();  // String as i8*

  return get_i32_type();  // Default
}

llvm::Type* LLVMTypeConverter::convert_array(
    const semantic::types::ArrayType& type) {
  llvm::Type* elem_type = convert(type.element);
  if (type.size.has_value()) {
    // Fixed-size array
    return llvm::ArrayType::get(elem_type, type.size.value());
  } else {
    // Dynamic array (pointer to element)
    return llvm::PointerType::getUnqual(elem_type);
  }
}

llvm::Type* LLVMTypeConverter::convert_function(
    const semantic::types::FunctionType& type) {
  std::vector<llvm::Type*> param_types;
  for (const auto& param : type.parameters) {
    param_types.push_back(convert(param));
  }

  llvm::Type* return_type = convert(type.return_type);
  return llvm::FunctionType::get(return_type, param_types, type.is_variadic);
}

// ============================================================================
// LLVMValueHelper Implementation
// ============================================================================

llvm::Value* LLVMValueHelper::create_const_int(llvm::LLVMContext& ctx,
                                               int64_t value, unsigned bits) {
  return llvm::ConstantInt::get(llvm::Type::getIntNTy(ctx, bits), value, true);
}

llvm::Value* LLVMValueHelper::create_const_float(llvm::LLVMContext& ctx,
                                                 double value) {
  return llvm::ConstantFP::get(llvm::Type::getDoubleTy(ctx), value);
}

llvm::Value* LLVMValueHelper::create_const_bool(llvm::LLVMContext& ctx,
                                                bool value) {
  return llvm::ConstantInt::get(llvm::Type::getInt1Ty(ctx), value ? 1 : 0);
}

llvm::Value* LLVMValueHelper::create_const_string(llvm::IRBuilder<>& builder,
                                                  const std::string& str) {
  // LLVM 23 removed CreateGlobalStringPtr; CreateGlobalString returns the
  // GlobalVariable directly, which is already an opaque pointer.
  return builder.CreateGlobalString(str);
}

llvm::Value* LLVMValueHelper::create_null_ptr(llvm::LLVMContext& ctx) {
  return llvm::ConstantPointerNull::get(llvm::PointerType::getUnqual(ctx));
}

bool LLVMValueHelper::is_integer(llvm::Value* value) {
  return value && value->getType()->isIntegerTy();
}

bool LLVMValueHelper::is_float(llvm::Value* value) {
  return value && value->getType()->isFloatingPointTy();
}

bool LLVMValueHelper::is_pointer(llvm::Value* value) {
  return value && value->getType()->isPointerTy();
}

llvm::Value* LLVMValueHelper::cast_to_type(llvm::IRBuilder<>& builder,
                                           llvm::Value* value,
                                           llvm::Type* target_type) {
  if (!value || !target_type)
    return nullptr;

  llvm::Type* source_type = value->getType();
  if (source_type == target_type)
    return value;

  // Integer to integer
  if (source_type->isIntegerTy() && target_type->isIntegerTy()) {
    unsigned src_bits = source_type->getIntegerBitWidth();
    unsigned tgt_bits = target_type->getIntegerBitWidth();
    if (src_bits < tgt_bits) {
      return builder.CreateSExt(value, target_type, "sext");
    } else if (src_bits > tgt_bits) {
      return builder.CreateTrunc(value, target_type, "trunc");
    }
  }

  // Integer to float
  if (source_type->isIntegerTy() && target_type->isFloatingPointTy()) {
    return builder.CreateSIToFP(value, target_type, "sitofp");
  }

  // Float to integer
  if (source_type->isFloatingPointTy() && target_type->isIntegerTy()) {
    return builder.CreateFPToSI(value, target_type, "fptosi");
  }

  // Float to float
  if (source_type->isFloatingPointTy() && target_type->isFloatingPointTy()) {
    return builder.CreateFPCast(value, target_type, "fpcast");
  }

  // Pointer casts
  if (source_type->isPointerTy() && target_type->isPointerTy()) {
    return builder.CreateBitCast(value, target_type, "ptrcast");
  }

  return value;
}

llvm::Value* LLVMValueHelper::promote_numeric(llvm::IRBuilder<>& builder,
                                              llvm::Value* lhs,
                                              llvm::Value* rhs) {
  if (!lhs || !rhs)
    return nullptr;

  llvm::Type* lhs_type = lhs->getType();
  llvm::Type* rhs_type = rhs->getType();

  // If types match, no promotion needed
  if (lhs_type == rhs_type)
    return lhs;

  // Promote to double if either is float
  if (lhs_type->isFloatingPointTy() || rhs_type->isFloatingPointTy()) {
    llvm::Type* double_ty = llvm::Type::getDoubleTy(builder.getContext());
    return cast_to_type(builder, lhs, double_ty);
  }

  // Promote to larger integer type
  if (lhs_type->isIntegerTy() && rhs_type->isIntegerTy()) {
    unsigned lhs_bits = lhs_type->getIntegerBitWidth();
    unsigned rhs_bits = rhs_type->getIntegerBitWidth();
    if (lhs_bits < rhs_bits) {
      return cast_to_type(builder, lhs, rhs_type);
    }
  }

  return lhs;
}

// ============================================================================
// LLVMFunctionHelper Implementation
// ============================================================================

llvm::Function* LLVMFunctionHelper::create_function(
    llvm::Module* module, const std::string& name,
    llvm::FunctionType* func_type, llvm::Function::LinkageTypes linkage) {

  llvm::Function* func =
      llvm::Function::Create(func_type, linkage, name, module);

  return func;
}

llvm::AllocaInst* LLVMFunctionHelper::create_entry_block_alloca(
    llvm::Function* func, llvm::Type* type, const std::string& name) {

  llvm::IRBuilder<> tmp_builder(&func->getEntryBlock(),
                                func->getEntryBlock().begin());
  return tmp_builder.CreateAlloca(type, nullptr, name);
}

void LLVMFunctionHelper::set_function_attributes(llvm::Function* func,
                                                 bool is_inline,
                                                 bool no_unwind) {
  if (is_inline) {
    func->addFnAttr(llvm::Attribute::AlwaysInline);
  }
  if (no_unwind) {
    func->addFnAttr(llvm::Attribute::NoUnwind);
  }
}

// ============================================================================
// LLVMDebugHelper Implementation
// ============================================================================

void LLVMDebugHelper::print_value(llvm::Value* value,
                                  const std::string& label) {
  if (!label.empty()) {
    std::cout << label << ": ";
  }
  if (value) {
    value->print(llvm::outs());
    std::cout << "\n";
  } else {
    std::cout << "<null>\n";
  }
}

void LLVMDebugHelper::print_type(llvm::Type* type, const std::string& label) {
  if (!label.empty()) {
    std::cout << label << ": ";
  }
  if (type) {
    type->print(llvm::outs());
    std::cout << "\n";
  } else {
    std::cout << "<null>\n";
  }
}

void LLVMDebugHelper::print_function(llvm::Function* func) {
  if (func) {
    func->print(llvm::outs());
  }
}

void LLVMDebugHelper::print_module(llvm::Module* module) {
  if (module) {
    module->print(llvm::outs(), nullptr);
  }
}

}  // namespace sivert::codegen
