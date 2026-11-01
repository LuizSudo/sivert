#include "../../parser/ast/declarations.hpp"
#include "../../parser/ast/expressions.hpp"
#include "../../parser/ast/statements.hpp"
 #include "../../parser/ast/types.hpp"

// Then LLVM headers
#include "llvm_codegen.hpp"
#include "../optimization/optimizer.hpp"
#include <llvm/Analysis/TargetTransformInfo.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Passes/StandardInstrumentations.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/Config/llvm-config.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Host.h>
#include <chrono>
#include <iostream>
#include <unordered_set>

namespace sivert::codegen {

// Bring LLVMCodeGenerator into scope for member definitions
using sivert::codegen::LLVMCodeGenerator;

// Anonymous namespace for internal helpers
namespace {
llvm::Type* builtin_type_by_name(llvm::LLVMContext& ctx,
                                 const std::string& name) {
  if (name == "int" || name == "i32" || name == "Int32")
    return llvm::Type::getInt32Ty(ctx);
  if (name == "i64" || name == "long" || name == "Long" || name == "Int64")
    return llvm::Type::getInt64Ty(ctx);
  if (name == "i16" || name == "short" || name == "Int16")
    return llvm::Type::getInt16Ty(ctx);
  if (name == "i8" || name == "byte" || name == "Int8")
    return llvm::Type::getInt8Ty(ctx);
  if (name == "i1" || name == "bool" || name == "boolean" || name == "Bool")
    return llvm::Type::getInt1Ty(ctx);
  if (name == "float" || name == "f32" || name == "Float")
    return llvm::Type::getFloatTy(ctx);
  if (name == "double" || name == "f64" || name == "Double")
    return llvm::Type::getDoubleTy(ctx);
  if (name == "void" || name == "Void")
    return llvm::Type::getVoidTy(ctx);
  return nullptr;
}
}  // namespace

LLVMCodeGenerator::LLVMCodeGenerator(const CodeGenOptions& options)
    : CodeGenerator(options) {
  builder_ = std::make_unique<llvm::IRBuilder<>>(context_);
  module_manager_ =
      std::make_unique<LLVMModuleManager>(context_, "sivert_module");
  type_converter_ = std::make_unique<LLVMTypeConverter>(context_);
}

llvm::Function* LLVMCodeGenerator::declare_function_prototype(
    ast::FunctionDeclNode* decl) {
  if (!decl) {
    return nullptr;
  }

  auto it = functions_.find(decl->name);
  if (it != functions_.end()) {
    return it->second;
  }

  std::vector<llvm::Type*> param_types;
  param_types.reserve(decl->parameters.size());
  for (const auto& param : decl->parameters) {
    llvm::Type* param_type = type_converter_->get_i32_type();
    if (param && param->parameter_type) {
      auto resolved = resolve_ast_type(param->parameter_type.get());
      if (resolved) {
        param_type = get_llvm_type(resolved);
      }
    }
    param_types.push_back(param_type);
  }

  llvm::Type* return_type = type_converter_->get_void_type();
  if (decl->return_type) {
    auto resolved = resolve_ast_type(decl->return_type.get());
    if (resolved) {
      return_type = get_llvm_type(resolved);
    } else {
      return_type = type_converter_->get_i32_type();
    }
  }

  llvm::FunctionType* func_type =
      llvm::FunctionType::get(return_type, param_types, false);
  llvm::Function* func = llvm::Function::Create(
      func_type, llvm::Function::ExternalLinkage, decl->name,
      module_manager_->get_module());

  unsigned idx = 0;
  for (auto& arg : func->args()) {
    if (idx < decl->parameters.size() && decl->parameters[idx]) {
      arg.setName(decl->parameters[idx]->name);
    }
    idx++;
  }

  functions_[decl->name] = func;
  return func;
}

bool LLVMCodeGenerator::generate(ast::Program* program,
                                 semantic::SymbolTable& symbols,
                                 semantic::types::TypeRegistry& types,
                                 memory::OwnershipAnalyzer& ownership,
                                 memory::LifetimeAnalyzer& lifetime) {
  if (!program) {
    report_error("Null program AST");
    return false;
  }

  auto start = std::chrono::high_resolution_clock::now();

  // Store analysis context
  symbols_ = &symbols;
  types_ = &types;
  ownership_ = &ownership;
  lifetime_ = &lifetime;

  // Configure target
  if (!module_manager_->configure_target(options_.target_triple, options_.cpu,
                                         options_.features)) {
    report_error("Failed to configure target");
    return false;
  }

  // Declare built-in functions
  declare_builtin_functions();

  // Generate code
  try {
    generate_program(program);
  } catch (const std::exception& e) {
    report_error(std::string("Code generation exception: ") + e.what());
    return false;
  }

  auto end = std::chrono::high_resolution_clock::now();
  stats_.codegen_time_ms =
      std::chrono::duration<double, std::milli>(end - start).count();

  return !has_errors();
}

bool LLVMCodeGenerator::optimize() {
  if (options_.opt_level == OptimizationLevel::O0) {
    return true;  // No optimization
  }

  auto start = std::chrono::high_resolution_clock::now();

  unsigned level = 0;
  switch (options_.opt_level) {
    case OptimizationLevel::O1:
      level = 1;
      break;
    case OptimizationLevel::O2:
      level = 2;
      break;
    case OptimizationLevel::O3:
      level = 3;
      break;
    case OptimizationLevel::Os:
      level = 2;
      break;
    case OptimizationLevel::Oz:
      level = 2;
      break;
    default:
      level = 0;
      break;
  }

  // Run the custom + standard optimization pipeline (optimization/ was dead code)
  Optimizer optimizer(module_manager_->get_module());
  optimizer.run_optimization_passes(level);

  auto end = std::chrono::high_resolution_clock::now();
  stats_.optimization_time_ms =
      std::chrono::duration<double, std::milli>(end - start).count();

  stats_.optimizations_applied += optimizer.get_stats().dead_code_removed +
                                  optimizer.get_stats().constants_folded;

  return true;
}

bool LLVMCodeGenerator::emit_to_file(const std::string& filename) {
  bool success = false;

  switch (options_.output_format) {
    case OutputFormat::OBJECT_FILE:
      success = module_manager_->emit_object_file(filename);
      break;
    case OutputFormat::ASSEMBLY:
      success = module_manager_->emit_assembly(filename);
      break;
    case OutputFormat::LLVM_IR:
      success = module_manager_->emit_llvm_ir(filename);
      break;
    case OutputFormat::LLVM_BITCODE:
      success = module_manager_->emit_llvm_bitcode(filename);
      break;
    default:
      report_error("Unsupported output format");
      return false;
  }

  if (!success) {
    report_error("Failed to emit output file: " + filename);
  }

  return success;
}

bool LLVMCodeGenerator::emit_to_memory(std::vector<uint8_t>& buffer) {
  auto* module = module_manager_->get_module();
  if (!module) {
    report_error("No module available for code emission");
    return false;
  }

  if (!verify()) {
    report_error("Refusing to emit invalid LLVM IR");
    return false;
  }

  auto* target_machine = module_manager_->get_target_machine();
  if (!target_machine) {
    report_error("No target machine configured");
    return false;
  }

  // Use New Pass Manager for optimization
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  // Create pass builder with target machine info
  llvm::PassBuilder PB(target_machine);

  // Register analysis managers
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Add target-specific analysis
  FAM.registerPass([&] { return target_machine->getTargetIRAnalysis(); });

  // Build optimization pipeline
  llvm::ModulePassManager MPM;

  // Apply optimization level-based passes
  llvm::OptimizationLevel opt_level;
  switch (options_.opt_level) {
    case OptimizationLevel::O0:
      opt_level = llvm::OptimizationLevel::O0;
      break;
    case OptimizationLevel::O1:
      opt_level = llvm::OptimizationLevel::O1;
      break;
    case OptimizationLevel::O2:
      opt_level = llvm::OptimizationLevel::O2;
      break;
    case OptimizationLevel::O3:
      opt_level = llvm::OptimizationLevel::O3;
      break;
    case OptimizationLevel::Os:
#if LLVM_VERSION_MAJOR >= 23
      // LLVM 23 removed OptimizationLevel::Os; fall back to O2.
      opt_level = llvm::OptimizationLevel::O2;
#else
      opt_level = llvm::OptimizationLevel::Os;
#endif
      break;
    case OptimizationLevel::Oz:
#if LLVM_VERSION_MAJOR >= 23
      // LLVM 23 removed OptimizationLevel::Oz; fall back to O2.
      opt_level = llvm::OptimizationLevel::O2;
#else
      opt_level = llvm::OptimizationLevel::Oz;
#endif
      break;
    default:
      opt_level = llvm::OptimizationLevel::O0;
      break;
  }

  if (opt_level != llvm::OptimizationLevel::O0) {
    MPM = PB.buildPerModuleDefaultPipeline(opt_level);
  }

  // Run optimization passes
  MPM.run(*module, MAM);

  // Emit object code to memory buffer
  // Use SmallVector with raw_svector_ostream for compatibility with addPassesToEmitFile
  llvm::SmallVector<char, 0> output_buffer;
  llvm::raw_svector_ostream output_stream(output_buffer);

  // addPassesToEmitFile still exists but works differently
  // We need to use a ModulePassManager for code generation
  llvm::legacy::PassManager codegen_pm;

  if (target_machine->addPassesToEmitFile(codegen_pm, output_stream, nullptr,
                                          llvm::CodeGenFileType::ObjectFile)) {
    report_error("Target machine cannot emit object file");
    return false;
  }

  // Run code generation
  codegen_pm.run(*module);
  // Note: raw_svector_ostream doesn't need explicit flush - it's automatically flushed

  // Copy to output buffer
  buffer.assign(output_buffer.begin(), output_buffer.end());

  stats_.module_size_bytes = buffer.size();
  return true;
}

bool LLVMCodeGenerator::verify() {
  if (!options_.verify_module) {
    return true;
  }

  std::string error_msg;
  if (!module_manager_->verify_module(error_msg)) {
    report_error("Module verification failed: " + error_msg);
    return false;
  }

  return true;
}

// ============================================================================
// Program Generation
// ============================================================================

void LLVMCodeGenerator::generate_program(ast::Program* program) {
  if (!program) {
    return;
  }

  for (auto& decl : program->declarations) {
    if (!decl) {
      continue;
    }
    switch (decl->type) {
      case ast::NodeType::STRUCT_DECL:
        generate_struct_decl(static_cast<ast::StructDeclNode*>(decl.get()));
        break;
      case ast::NodeType::CLASS_DECL:
        generate_class_decl(static_cast<ast::ClassDeclNode*>(decl.get()));
        break;
      default:
        break;
    }
  }

  for (auto& decl : program->declarations) {
    if (!decl) {
      continue;
    }
    if (decl->type == ast::NodeType::FUNCTION_DECL) {
      auto* fn = static_cast<ast::FunctionDeclNode*>(decl.get());
      if (functions_.find(fn->name) == functions_.end()) {
        // Forward declare to allow calls before definitions
        declare_function_prototype(fn);
      }
    }
  }

  for (auto& decl : program->declarations) {
    generate_declaration(decl.get());
  }
}

void LLVMCodeGenerator::generate_declaration(ast::Declaration* decl) {
  if (!decl)
    return;

  switch (decl->type) {
    case ast::NodeType::VARIABLE_DECL:
      generate_variable_decl(static_cast<ast::VariableDeclNode*>(decl));
      break;
    case ast::NodeType::FUNCTION_DECL:
      generate_function_decl(static_cast<ast::FunctionDeclNode*>(decl));
      break;
    case ast::NodeType::CLASS_DECL:
      generate_class_decl(static_cast<ast::ClassDeclNode*>(decl));
      break;
    case ast::NodeType::STRUCT_DECL:
      generate_struct_decl(static_cast<ast::StructDeclNode*>(decl));
      break;
    case ast::NodeType::ENUM_DECL:
      generate_enum_decl(static_cast<ast::EnumDeclNode*>(decl));
      break;
    case ast::NodeType::IMPORT_DECL:
      generate_import_decl(static_cast<ast::ImportDeclNode*>(decl));
      break;
    default:
      // Unsupported declarations must fail loudly instead of silently
      // producing partial/incomplete object code.
      codegen_error("Unsupported declaration type", decl->position);
      break;
  }
}

void LLVMCodeGenerator::generate_statement(ast::Statement* stmt) {
  if (!stmt)
    return;

  switch (stmt->type) {
    case ast::NodeType::EXPRESSION_STMT:
      generate_expression_stmt(static_cast<ast::ExpressionStmtNode*>(stmt));
      break;
    case ast::NodeType::BLOCK_STMT:
      generate_block_stmt(static_cast<ast::BlockStmtNode*>(stmt));
      break;
    case ast::NodeType::IF_STMT:
      generate_if_stmt(static_cast<ast::IfStmtNode*>(stmt));
      break;
    case ast::NodeType::FOR_STMT:
      generate_for_stmt(static_cast<ast::ForStmtNode*>(stmt));
      break;
    case ast::NodeType::WHILE_STMT:
      generate_while_stmt(static_cast<ast::WhileStmtNode*>(stmt));
      break;
    case ast::NodeType::RETURN_STMT:
      generate_return_stmt(static_cast<ast::ReturnStmtNode*>(stmt));
      break;
    case ast::NodeType::BREAK_STMT:
      generate_break_stmt(static_cast<ast::BreakStmtNode*>(stmt));
      break;
    case ast::NodeType::CONTINUE_STMT:
      generate_continue_stmt(static_cast<ast::ContinueStmtNode*>(stmt));
      break;
    case ast::NodeType::DECLARATION_STMT: {
      auto* ds = static_cast<ast::DeclarationStmtNode*>(stmt);
      if (ds && ds->declaration) {
        generate_declaration(ds->declaration.get());
      }
      break;
    }
    case ast::NodeType::LOOP_STMT:
      generate_loop_stmt(static_cast<ast::LoopStmtNode*>(stmt));
      break;
    case ast::NodeType::MATCH_STMT:
      generate_match_stmt(static_cast<ast::MatchStmtNode*>(stmt));
      break;
    case ast::NodeType::TRY_STMT:
      generate_try_stmt(static_cast<ast::TryStmtNode*>(stmt));
      break;
    case ast::NodeType::THROW_STMT:
      generate_throw_stmt(static_cast<ast::ThrowStmtNode*>(stmt));
      break;
    case ast::NodeType::ARRAY_DESTRUCTURING:
      generate_array_destructuring(
          static_cast<ast::ArrayDestructuringNode*>(stmt));
      break;
    case ast::NodeType::TUPLE_DESTRUCTURING:
      generate_tuple_destructuring(
          static_cast<ast::TupleDestructuringNode*>(stmt));
      break;
    case ast::NodeType::OBJECT_DESTRUCTURING:
      generate_object_destructuring(
          static_cast<ast::ObjectDestructuringNode*>(stmt));
      break;
    default:
      codegen_error("Unsupported statement type", stmt->position);
      break;
    }
  }

llvm::Value* LLVMCodeGenerator::generate_expression(ast::Expression* expr) {
  if (!expr)
    return nullptr;

  switch (expr->type) {
    case ast::NodeType::BINARY_OP:
      return generate_binary_op(static_cast<ast::BinaryOpNode*>(expr));
    case ast::NodeType::UNARY_OP:
      return generate_unary_op(static_cast<ast::UnaryOpNode*>(expr));
    case ast::NodeType::ASSIGNMENT:
      return generate_assignment(static_cast<ast::AssignmentNode*>(expr));
    case ast::NodeType::CALL:
      return generate_call(static_cast<ast::CallNode*>(expr));
    case ast::NodeType::MEMBER_ACCESS:
      return generate_member_access(static_cast<ast::MemberAccessNode*>(expr));
    case ast::NodeType::INDEX_ACCESS:
      return generate_index_access(static_cast<ast::IndexAccessNode*>(expr));
    case ast::NodeType::IDENTIFIER:
      return generate_identifier(static_cast<ast::IdentifierNode*>(expr));
    case ast::NodeType::INTEGER_LITERAL:
      return generate_integer_literal(
          static_cast<ast::IntegerLiteralNode*>(expr));
    case ast::NodeType::FLOAT_LITERAL:
      return generate_float_literal(static_cast<ast::FloatLiteralNode*>(expr));
    case ast::NodeType::STRING_LITERAL:
      return generate_string_literal(
          static_cast<ast::StringLiteralNode*>(expr));
    case ast::NodeType::BOOLEAN_LITERAL:
      return generate_boolean_literal(
          static_cast<ast::BooleanLiteralNode*>(expr));
    case ast::NodeType::ARRAY_LITERAL:
      return generate_array_literal(static_cast<ast::ArrayLiteralNode*>(expr));
    case ast::NodeType::TERNARY:
      return generate_ternary(static_cast<ast::TernaryNode*>(expr));
    case ast::NodeType::NULL_LITERAL:
      return generate_null_literal(static_cast<ast::NullLiteralNode*>(expr));
    case ast::NodeType::LAMBDA:
      codegen_error("Lambda/closure expressions are not yet supported",
                    expr->position);
      return nullptr;
    case ast::NodeType::REGEX_LITERAL:
      codegen_error("Regex literals are not yet supported", expr->position);
      return nullptr;
    case ast::NodeType::OBJECT_LITERAL:
      codegen_error("Object literals must be used as struct literals (Type { ... })",
                    expr->position);
      return nullptr;
    case ast::NodeType::SPREAD_ELEMENT:
      codegen_error("Spread elements must be used inside array literals",
                    expr->position);
      return nullptr;
    default:
      codegen_error("Unsupported expression type", expr->position);
      return nullptr;
  }
}

// ============================================================================
// Declaration Generation
// ============================================================================

void LLVMCodeGenerator::generate_variable_decl(ast::VariableDeclNode* decl) {
  if (!decl)
    return;

  // Resolve variable type
  llvm::Type* var_type = nullptr;

  if (decl->declared_type) {
    // Convert explicit type annotation to LLVM type
    if (types_) {
      // Try to resolve type from AST type node
      // TypeNode should have been analyzed and linked to a semantic type
      auto resolved_type = resolve_ast_type(decl->declared_type.get());
      if (resolved_type) {
        var_type = type_converter_->convert(resolved_type);
      }
    }

    // If type resolution failed, try to infer from type name string
    if (!var_type && types_) {
      std::string type_name =
          get_type_name_from_node(decl->declared_type.get());
      if (!type_name.empty()) {
        auto semantic_type = types_->get(type_name);
        if (semantic_type) {
          var_type = type_converter_->convert(semantic_type);
        }
      }
    }
  }

  // Try to infer type from initializer
  if (!var_type && decl->initializer) {
    llvm::Value* init_val = generate_expression(decl->initializer.get());
    if (init_val) {
      var_type = init_val->getType();
    }
  }

  // Fallback to i32 if type couldn't be determined
  if (!var_type) {
    var_type = type_converter_->get_i32_type();
  }

  llvm::Value* init_value = nullptr;
  if (decl->initializer) {
    init_value = generate_expression(decl->initializer.get());
  }

  if (current_function_) {
    // Local variable
    llvm::AllocaInst* alloca = create_entry_block_alloca(var_type, decl->name);
    if (init_value) {
      create_store(init_value, alloca);
    }
    named_values_[decl->name] = alloca;
    // LLVM 21: Track the pointee type for opaque pointers
    named_value_types_[decl->name] = var_type;
    track_value_type(alloca, var_type);

    // If this variable stores a pointer value, try to persist the pointee type
    // from the initializer (e.g. allocate_array returns ptr with tracked element type).
    if (init_value && init_value->getType()->isPointerTy()) {
      if (llvm::Type* pointee = get_pointee_type(init_value)) {
        named_pointer_pointee_types_[decl->name] = pointee;
      }
    }
  } else {
    // Global variable
    llvm::Constant* init_const =
        init_value ? llvm::dyn_cast<llvm::Constant>(init_value) : nullptr;
    if (!init_const) {
      init_const = llvm::Constant::getNullValue(var_type);
    }

    llvm::GlobalVariable* global = new llvm::GlobalVariable(
        *module_manager_->get_module(), var_type,
        decl->kind == ast::VariableKind::CONST,
        llvm::GlobalValue::ExternalLinkage, init_const, decl->name);

    named_values_[decl->name] = global;
    // Track the pointee type for opaque pointers
    named_value_types_[decl->name] = var_type;
    track_value_type(global, var_type);
  }
}

llvm::Function* LLVMCodeGenerator::generate_function_decl(
    ast::FunctionDeclNode* decl) {
  if (!decl)
    return nullptr;

  // Ensure prototype exists (for forward refs)
  llvm::Function* func = nullptr;
  auto it_existing = functions_.find(decl->name);
  if (it_existing != functions_.end()) {
    func = it_existing->second;
  } else {
    func = declare_function_prototype(decl);
  }

  if (!func) {
    return nullptr;
  }

  // Set parameter names
  unsigned idx = 0;
  for (auto& arg : func->args()) {
    arg.setName(decl->parameters[idx++]->name);
  }

  stats_.functions_generated++;

  // Generate function body if present and not already defined
  if (decl->body && func->empty()) {
    llvm::BasicBlock* entry = create_basic_block("entry", func);
    builder_->SetInsertPoint(entry);

    current_function_ = func;

    // Create allocas for parameters
    size_t param_idx = 0;
    for (auto& arg : func->args()) {
      const std::string param_name = arg.getName().str();
      llvm::AllocaInst* alloca =
          create_entry_block_alloca(arg.getType(), param_name);
      create_store(&arg, alloca);
      named_values_[param_name] = alloca;
      // Track pointee type for opaque pointers
      named_value_types_[param_name] = arg.getType();
      track_value_type(alloca, arg.getType());

      // If this is a reference/array parameter, remember what the loaded pointer points to.
      if (decl && param_idx < decl->parameters.size()) {
        auto& p = decl->parameters[param_idx];
        if (p && p->parameter_type) {
          auto sem_type = resolve_ast_type(p->parameter_type.get());
          if (sem_type) {
            if (sem_type->kind == semantic::types::TypeKind::REFERENCE) {
              auto* rt = static_cast<semantic::types::ReferenceType*>(sem_type.get());
              if (rt && rt->referenced_type) {
                if (llvm::Type* pointee = get_llvm_type(rt->referenced_type)) {
                  named_pointer_pointee_types_[param_name] = pointee;
                }
              }
            } else if (sem_type->kind == semantic::types::TypeKind::ARRAY) {
              auto* at = static_cast<semantic::types::ArrayType*>(sem_type.get());
              if (at && at->element) {
                if (llvm::Type* elem = get_llvm_type(at->element)) {
                  named_pointer_pointee_types_[param_name] = elem;
                }
              }
            }
          }
        }
      }

      param_idx++;
    }

    // Generate body
    generate_statement(decl->body.get());

    // Add return if missing
    if (!builder_->GetInsertBlock()->getTerminator()) {
      llvm::Type* return_type = func->getReturnType();
      if (return_type->isVoidTy()) {
        builder_->CreateRetVoid();
      } else {
        builder_->CreateRet(llvm::Constant::getNullValue(return_type));
      }
    }

    current_function_ = nullptr;
    named_values_.clear();
    named_value_types_.clear();
    named_pointer_pointee_types_.clear();
  }

  return func;
}

llvm::StructType* LLVMCodeGenerator::generate_class_decl(
    ast::ClassDeclNode* decl) {
  if (!decl)
    return nullptr;

  // Create (or reuse) struct type for class
  llvm::StructType* struct_type = nullptr;
  auto it = classes_.find(decl->name);
  if (it != classes_.end()) {
    struct_type = it->second;
  } else {
    struct_type = llvm::StructType::create(context_, "class." + decl->name);
    classes_[decl->name] = struct_type;
  }

  if (!struct_type || struct_type->isOpaque()) {
    std::vector<llvm::Type*> field_types;
    std::unordered_map<std::string, unsigned> member_indices;
    std::unordered_map<std::string, llvm::Type*> member_pointee_types;

    // Collect fields with their real types
    unsigned field_index = 0;
    for (auto& member : decl->members) {
      if (!member) {
        continue;
      }
      if (member->type == ast::NodeType::VARIABLE_DECL) {
        auto* field = static_cast<ast::VariableDeclNode*>(member.get());
        llvm::Type* field_type = type_converter_->get_i32_type();
        if (field->declared_type) {
          auto resolved = resolve_ast_type(field->declared_type.get());
          if (resolved) {
            field_type = get_llvm_type(resolved);
          }
        }
        field_types.push_back(field_type);
        member_indices[field->name] = field_index;
        member_pointee_types[field->name] = field_type;
        field_index++;
      }
    }

    struct_type->setBody(field_types);

    // Store member indices for later lookup
    class_member_indices_[decl->name] = member_indices;
    class_member_pointee_types_[decl->name] = member_pointee_types;
  }

  // Generate method bodies (reuse existing prototypes across passes)
  for (auto& member : decl->members) {
    if (member && member->type == ast::NodeType::FUNCTION_DECL) {
      auto* method = static_cast<ast::FunctionDeclNode*>(member.get());
      generate_method_function(method, decl->name, struct_type);
    }
  }

  stats_.classes_generated++;
  return struct_type;
}

llvm::Function* LLVMCodeGenerator::generate_method_function(
    ast::FunctionDeclNode* method, const std::string& class_name,
    llvm::StructType* struct_type) {
  if (!method)
    return nullptr;

  // Use a C-valid mangled symbol (never "::")
  std::string mangled =
      mangle_qualified_name(class_name + "::" + method->name);
  auto existing = functions_.find(mangled);
  if (existing != functions_.end()) {
    return existing->second;
  }

  std::vector<llvm::Type*> param_types;
  if (!method->is_static) {
    // this
    param_types.push_back(llvm::PointerType::get(context_, 0));
  }

  for (const auto& param : method->parameters) {
    llvm::Type* param_type = type_converter_->get_i32_type();
    if (param && param->parameter_type) {
      auto resolved = resolve_ast_type(param->parameter_type.get());
      if (resolved) {
        param_type = get_llvm_type(resolved);
      }
    }
    param_types.push_back(param_type);
  }

  llvm::Type* ret_type = type_converter_->get_void_type();
  if (method->return_type) {
    auto resolved = resolve_ast_type(method->return_type.get());
    if (resolved) {
      ret_type = get_llvm_type(resolved);
    }
  }

  llvm::FunctionType* method_type =
      llvm::FunctionType::get(ret_type, param_types, false);
  llvm::Function* method_func = llvm::Function::Create(
      method_type, llvm::Function::ExternalLinkage, mangled,
      module_manager_->get_module());
  functions_[mangled] = method_func;

  if (method->kind == ast::FunctionKind::DESTRUCTOR) {
    class_destructors_[class_name] = method_func;
  }

  // Generate body if present and not already defined
  if (method->body && method_func->empty()) {
    llvm::BasicBlock* entry = create_basic_block("entry", method_func);
    builder_->SetInsertPoint(entry);

    current_function_ = method_func;

    unsigned arg_idx = 0;
    for (auto& arg : method_func->args()) {
      std::string param_name;
      if (arg_idx == 0 && !method->is_static) {
        param_name = "this";
      } else {
        size_t decl_idx = method->is_static ? arg_idx : arg_idx - 1;
        if (decl_idx < method->parameters.size() &&
            method->parameters[decl_idx]) {
          param_name = method->parameters[decl_idx]->name;
        } else {
          param_name = "arg" + std::to_string(arg_idx);
        }
      }
      arg.setName(param_name);

      llvm::AllocaInst* alloca =
          create_entry_block_alloca(arg.getType(), param_name);
      create_store(&arg, alloca);
      named_values_[param_name] = alloca;
      named_value_types_[param_name] = arg.getType();
      track_value_type(alloca, arg.getType());
      arg_idx++;
    }

    generate_statement(method->body.get());

    // Add return if missing
    if (!builder_->GetInsertBlock()->getTerminator()) {
      if (ret_type->isVoidTy()) {
        builder_->CreateRetVoid();
      } else {
        builder_->CreateRet(llvm::Constant::getNullValue(ret_type));
      }
    }

    current_function_ = nullptr;
    named_values_.clear();
    named_value_types_.clear();
    named_pointer_pointee_types_.clear();
  }

  return method_func;
}

llvm::StructType* LLVMCodeGenerator::generate_struct_decl(
    ast::StructDeclNode* decl) {
  if (!decl) {
    return nullptr;
  }

  llvm::StructType* struct_type = nullptr;
  auto it = classes_.find(decl->name);
  if (it != classes_.end()) {
    struct_type = it->second;
  } else {
    struct_type = llvm::StructType::create(context_, "struct." + decl->name);
    classes_[decl->name] = struct_type;
  }

  if (!struct_type || !struct_type->isOpaque()) {
    return struct_type;
  }

  std::vector<llvm::Type*> field_types;
  std::unordered_map<std::string, unsigned> member_indices;
  std::unordered_map<std::string, llvm::Type*> member_pointee_types;

  unsigned field_index = 0;
  for (auto& member : decl->members) {
    if (!member) {
      continue;
    }
    if (member->type != ast::NodeType::VARIABLE_DECL) {
      continue;
    }

    auto* field = static_cast<ast::VariableDeclNode*>(member.get());
    llvm::Type* field_type = type_converter_->get_i32_type();
    if (field->declared_type) {
      auto resolved = resolve_ast_type(field->declared_type.get());
      if (resolved) {
        field_type = get_llvm_type(resolved);
      }
    }

    field_types.push_back(field_type);
    member_indices[field->name] = field_index++;
    member_pointee_types[field->name] = field_type;
  }

  struct_type->setBody(field_types, decl->is_packed);
  class_member_indices_[decl->name] = member_indices;
  class_member_pointee_types_[decl->name] = member_pointee_types;

  stats_.classes_generated++;
  return struct_type;
}

llvm::Type* LLVMCodeGenerator::generate_enum_decl(ast::EnumDeclNode* decl) {
  if (!decl)
    return nullptr;

  // Determine underlying type for the enum
  llvm::Type* underlying_type = nullptr;
  if (decl->underlying_type) {
    // Use explicitly specified underlying type
    auto resolved = resolve_ast_type(decl->underlying_type.get());
    if (resolved) {
      underlying_type = type_converter_->convert(resolved);
    }
  }

  // Default to i32 if no underlying type specified
  if (!underlying_type) {
    underlying_type = type_converter_->get_i32_type();
  }

  // Check if this is a Rust-style enum with associated data
  bool has_associated_data = false;
  for (const auto& variant : decl->variants) {
    if (!variant.associated_types.empty() || !variant.parameters.empty()) {
      has_associated_data = true;
      break;
    }
  }

  if (has_associated_data) {
    // Complex enum: Create tagged union structure
    // struct EnumName {
    //   i32 tag;         // discriminant
    //   union {          // largest variant data
    //     Variant1 v1;
    //     Variant2 v2;
    //     ...
    //   } data;
    // }

    std::vector<llvm::Type*> member_types;
    member_types.push_back(underlying_type);  // Tag/discriminant

    // Calculate largest variant size and create appropriately sized/aligned union
    // This ensures optimal memory layout while supporting all variants
    EnumLayout layout = calculate_enum_layout(decl->variants);

    // Create payload type with correct size and alignment
    // The payload will be a union-like storage that can hold any variant
    llvm::Type* payload_type = create_enum_payload_type(
        layout.max_variant_size, layout.max_variant_alignment);

    member_types.push_back(payload_type);

    // Create the tagged union struct
    // Memory layout: [discriminant (i32/i64)] [padding] [payload (union)]
    llvm::StructType* enum_struct =
        llvm::StructType::create(context_, member_types, "enum." + decl->name);

    // Store for later use in pattern matching and variant access
    classes_[decl->name] = enum_struct;

    // Optional: Log enum layout information for debugging
    if (options_.debug_info) {
      // Debug info: enum has X variants, max size Y bytes, alignment Z
      // Note: enum generation is tracked via classes_generated
      stats_.classes_generated++;
    }

    // Register variant constructors as functions (optional)
    for (size_t i = 0; i < decl->variants.size(); ++i) {
      const auto& variant = decl->variants[i];

      // Create constructor function for each variant
      // EnumName::VariantName(params...) -> EnumName
      std::vector<llvm::Type*> param_types;
      for (const auto& param : variant.parameters) {
        // Resolve parameter types
        llvm::Type* param_type = type_converter_->get_i32_type();  // Default
        if (param->parameter_type) {
          auto resolved = resolve_ast_type(param->parameter_type.get());
          if (resolved) {
            param_type = type_converter_->convert(resolved);
          }
        }
        param_types.push_back(param_type);
      }

      llvm::FunctionType* ctor_type =
          llvm::FunctionType::get(enum_struct, param_types, false);
      std::string ctor_mangled = mangle_qualified_name(
          decl->name + "::" + variant.name);
      llvm::Function* ctor_func = llvm::Function::Create(
          ctor_type, llvm::Function::ExternalLinkage, ctor_mangled,
          module_manager_->get_module());

      functions_[ctor_mangled] = ctor_func;
    }

    return enum_struct;
  } else {
    // Simple enum: Just use the underlying integer type
    // Define constants for each variant
    for (size_t i = 0; i < decl->variants.size(); ++i) {
      const auto& variant = decl->variants[i];

      llvm::Value* variant_value = nullptr;
      if (variant.value) {
        // Use explicit value if provided
        variant_value = generate_expression(variant.value.value().get());
      } else {
        // Use sequential index
        variant_value = llvm::ConstantInt::get(underlying_type, i);
      }

      // Create a global constant for the variant
      if (auto* const_val = llvm::dyn_cast<llvm::Constant>(variant_value)) {
        std::string variant_mangled =
            mangle_qualified_name(decl->name + "::" + variant.name);
        llvm::GlobalVariable* global = new llvm::GlobalVariable(
            *module_manager_->get_module(), underlying_type,
            true,  // is constant
            llvm::GlobalValue::ExternalLinkage, const_val,
            variant_mangled);

        named_values_[variant_mangled] = global;
        named_value_types_[variant_mangled] = underlying_type;
      }
    }

    // Register the enum type itself
    named_value_types_[decl->name] = underlying_type;

    return underlying_type;
  }
}

void LLVMCodeGenerator::generate_import_decl(ast::ImportDeclNode* decl) {
  if (!decl)
    return;

  // Imports in LLVM IR are handled by declaring external symbols
  // The actual linking happens at link time

  // For namespace imports (import * as name), we don't need to do anything
  // at codegen time - this is a semantic/type system concern
  if (decl->is_namespace_import) {
    return;
  }

  // For specific imports, declare them as external if we have symbol table info
  if (!symbols_) {
    return;  // Cannot resolve imports without symbol table
  }

  for (const auto& spec : decl->specifiers) {
    // Skip wildcard imports - they're resolved at semantic analysis
    if (spec.is_wildcard) {
      continue;
    }

    // Get the name that will be used locally
    std::string local_name = spec.local_name.value_or(spec.imported_name);
    std::string qualified_name = decl->module_path + "::" + spec.imported_name;
    // Use a C-valid mangled symbol for linkage (never "::")
    std::string mangled_qualified = mangle_qualified_name(qualified_name);

    // Try to look up the symbol in the symbol table
    auto* symbol = const_cast<semantic::SymbolTable*>(symbols_)->lookup(qualified_name);
    if (!symbol) {
      // Symbol not found - this indicates a semantic analysis issue
      // Report detailed error with context for debugging
      std::string error_msg =
          "Import symbol '" + qualified_name +
          "' not found in symbol table during codegen. " +
          "This suggests an issue in semantic analysis phase. " + "Module: '" +
          decl->module_path + "', " + "Symbol: '" + spec.imported_name + "'";

      if (spec.local_name) {
        error_msg += ", Local alias: '" + *spec.local_name + "'";
      }

      // Use codegen_error for proper error reporting with position info
      codegen_error(error_msg, decl->position);
      continue;  // Skip this symbol but continue processing others
    }

    // Declare external symbols based on kind
    switch (symbol->kind) {
      case semantic::SymbolKind::FUNCTION: {
        // Check if already declared
        if (functions_.find(local_name) != functions_.end()) {
          continue;  // Already declared
        }

        // Create external function declaration
        llvm::FunctionType* func_type = nullptr;

        if (types_ && !symbol->type_name.empty()) {
          // Try to resolve function type from type system
          auto type = const_cast<semantic::types::TypeRegistry*>(types_)->get(symbol->type_name);
          if (type && type->kind == semantic::types::TypeKind::FUNCTION) {
            // Convert semantic function type to LLVM type
            llvm::Type* llvm_type = type_converter_->convert(type);
            if (auto* ft = llvm::dyn_cast<llvm::FunctionType>(llvm_type)) {
              func_type = ft;
            }
          }
        }

        // Fallback: Default signature (void() -> void)
        if (!func_type) {
          // Log warning about missing type information
          if (options_.debug_info) {
            std::string warning_msg =
                "No type information available for imported function '" +
                qualified_name + "'. Using default signature void().";
            // Note: This could be enhanced with a warning system
          }

          func_type = llvm::FunctionType::get(type_converter_->get_void_type(),
                                              {}, false);
        }

        llvm::Function* func = llvm::Function::Create(
            func_type, llvm::Function::ExternalLinkage,
            mangled_qualified,  // Use mangled qualified name for linking
            module_manager_->get_module());

        functions_[local_name] = func;
        break;
      }

      case semantic::SymbolKind::VARIABLE: {
        // Check if already declared
        if (named_values_.find(local_name) != named_values_.end()) {
          continue;  // Already declared
        }

        // Declare external global variable
        llvm::Type* var_type = nullptr;

        if (types_ && !symbol->type_name.empty()) {
          // Resolve type from type system
          auto type = const_cast<semantic::types::TypeRegistry*>(types_)->get(symbol->type_name);
          if (type) {
            var_type = type_converter_->convert(type);
          }
        }

        // Fallback: Default to i32
        if (!var_type) {
          // Log warning about missing type information
          if (options_.debug_info) {
            std::string warning_msg =
                "No type information available for imported variable '" +
                qualified_name + "'. Using default type i32.";
            // Note: This could be enhanced with a warning system
          }

          var_type = type_converter_->get_i32_type();
        }

        llvm::GlobalVariable* global = new llvm::GlobalVariable(
            *module_manager_->get_module(), var_type,
            !symbol->is_mutable,  // Use mutability from symbol
            llvm::GlobalValue::ExternalLinkage,
            nullptr,  // No initializer for external
            mangled_qualified);

        named_values_[local_name] = global;
        named_value_types_[local_name] = var_type;
        track_value_type(global, var_type);
        break;
      }

      case semantic::SymbolKind::CLASS:
      case semantic::SymbolKind::STRUCT: {
        // Check if already declared
        if (classes_.find(local_name) != classes_.end()) {
          continue;  // Already declared
        }

        // Create opaque struct type for external class/struct
        llvm::StructType* struct_type =
            llvm::StructType::create(context_, mangled_qualified);

        classes_[local_name] = struct_type;
        break;
      }

      // TYPE_ALIAS and CONSTANT not in current SymbolKind enum

      case semantic::SymbolKind::INTERFACE:
      case semantic::SymbolKind::TRAIT:
        // Interfaces/Traits don't need LLVM declarations
        // They're compile-time constructs
        break;

      case semantic::SymbolKind::ENUM: {
        // Handle enum declarations
        if (classes_.find(local_name) != classes_.end()) {
          continue;  // Already declared
        }

        // Determine enum representation based on type information
        llvm::Type* enum_underlying_type = nullptr;

        if (types_ && !symbol->type_name.empty()) {
          // Try to get enum type info from type system
          auto enum_type = const_cast<semantic::types::TypeRegistry*>(types_)->get(symbol->type_name);
          if (enum_type) {
            // Check if it's a simple discriminant-only enum or data-carrying enum
            if (enum_type->kind == semantic::types::TypeKind::ENUM) {
              // Simple enum: use underlying integer type
              // Default to i32 for discriminant
              enum_underlying_type = type_converter_->get_i32_type();

              // For simple enums, we can use a typedef/alias to the integer type
              // rather than a struct
              // Register the enum name as a type alias
              named_value_types_[local_name] = enum_underlying_type;
            } else {
              // Create a tagged union structure:
              // struct EnumName {
              //   i32 tag;      // discriminant
              //   union data;   // payload (largest variant)
              // }
              llvm::StructType* enum_struct =
                  llvm::StructType::create(context_, mangled_qualified);
              classes_[local_name] = enum_struct;
            }
          }
        }

        // Fallback: create opaque struct for unknown enum structure
        if (!enum_underlying_type &&
            classes_.find(local_name) == classes_.end()) {
          llvm::StructType* enum_type =
              llvm::StructType::create(context_, mangled_qualified);
          classes_[local_name] = enum_type;
        }

        break;
      }

      // case semantic::SymbolKind::NAMESPACE:  // Not in current enum
      case semantic::SymbolKind::MODULE:
        // Modules are organizational, no LLVM declaration
        break;

      default:
        // Unknown or unsupported symbol kind
        break;
    }
  }
}

// ============================================================================
// Statement Generation
// ============================================================================

void LLVMCodeGenerator::generate_expression_stmt(
    ast::ExpressionStmtNode* stmt) {
  if (stmt && stmt->expression) {
    generate_expression(stmt->expression.get());
  }
}

void LLVMCodeGenerator::generate_block_stmt(ast::BlockStmtNode* stmt) {
  if (!stmt)
    return;

  if (!stmt->creates_scope) {
    for (auto& s : stmt->statements) {
      generate_statement(s.get());
    }
    return;
  }

  // Block creates a new scope: save the current symbol maps and restore them
  // afterwards so inner variables don't leak out or shadow outer ones.
  auto saved_values = named_values_;
  auto saved_value_types = named_value_types_;
  auto saved_pointee_types = named_pointer_pointee_types_;

  for (auto& s : stmt->statements) {
    generate_statement(s.get());
  }

  named_values_ = std::move(saved_values);
  named_value_types_ = std::move(saved_value_types);
  named_pointer_pointee_types_ = std::move(saved_pointee_types);
}

void LLVMCodeGenerator::generate_if_stmt(ast::IfStmtNode* stmt) {
  if (!stmt || !current_function_)
    return;

  llvm::Value* cond = generate_expression(stmt->condition.get());
  if (!cond)
    return;

  // Convert condition to bool
  if (!cond->getType()->isIntegerTy(1)) {
    cond = builder_->CreateICmpNE(
        cond, llvm::ConstantInt::get(cond->getType(), 0), "ifcond");
  }

  llvm::BasicBlock* then_bb = create_basic_block("then", current_function_);
  llvm::BasicBlock* else_bb =
      stmt->else_body ? create_basic_block("else", current_function_) : nullptr;
  llvm::BasicBlock* merge_bb = create_basic_block("ifcont", current_function_);

  if (else_bb) {
    builder_->CreateCondBr(cond, then_bb, else_bb);
  } else {
    builder_->CreateCondBr(cond, then_bb, merge_bb);
  }

  // Then block
  builder_->SetInsertPoint(then_bb);
  generate_statement(stmt->then_body.get());
  if (!builder_->GetInsertBlock()->getTerminator()) {
    builder_->CreateBr(merge_bb);
  }

  // Else block
  if (else_bb) {
    builder_->SetInsertPoint(else_bb);
    generate_statement(stmt->else_body.get());
    if (!builder_->GetInsertBlock()->getTerminator()) {
      builder_->CreateBr(merge_bb);
    }
  }

  // Merge block
  builder_->SetInsertPoint(merge_bb);
}

void LLVMCodeGenerator::generate_for_stmt(ast::ForStmtNode* stmt) {
  if (!stmt || !current_function_)
    return;

  ast::ForLoopType effective_loop_type = stmt->loop_type;
  if (effective_loop_type == ast::ForLoopType::FOR_IN && stmt->iterable) {
    if (auto* bin = dynamic_cast<ast::BinaryOpNode*>(stmt->iterable.get())) {
      if (bin->op == ast::BinaryOperator::RANGE_INCLUSIVE ||
          bin->op == ast::BinaryOperator::RANGE_EXCLUSIVE) {
        effective_loop_type = ast::ForLoopType::RANGE;
      }
    }
  }

  llvm::BasicBlock* init_bb = create_basic_block("for.init", current_function_);
  llvm::BasicBlock* cond_bb = create_basic_block("for.cond", current_function_);
  llvm::BasicBlock* body_bb = create_basic_block("for.body", current_function_);
  llvm::BasicBlock* inc_bb = create_basic_block("for.inc", current_function_);
  llvm::BasicBlock* end_bb = create_basic_block("for.end", current_function_);

  builder_->CreateBr(init_bb);
  builder_->SetInsertPoint(init_bb);

  // Handle different for loop types
  if (effective_loop_type == ast::ForLoopType::TRADITIONAL) {
    // Traditional C-style for loop: for (init; condition; update)
    if (stmt->init) {
      generate_statement(stmt->init.get());
    }
    builder_->CreateBr(cond_bb);
  } else if (effective_loop_type == ast::ForLoopType::RANGE) {
    // Range-based for loop: for i in 0..10 or for i in start..end:step
    if (!stmt->iterable || stmt->loop_variables.empty()) {
      codegen_error("Invalid range loop structure", stmt->position);
      return;
    }

    // Parse range expression: start..end or start..<end
    llvm::Value* start_val = nullptr;
    llvm::Value* end_val = nullptr;
    llvm::Value* step_val = nullptr;
    bool is_inclusive = true;

    // Parse range expression with optional step
    // Supported formats:
    //   start..end         -> inclusive range with step=1
    //   start..<end        -> exclusive range with step=1
    //   (start..end):step  -> inclusive range with custom step (if parsed as operation)
    //   range_expr         -> treat as end value with start=0, step=1

    if (auto* binary_op =
            dynamic_cast<ast::BinaryOpNode*>(stmt->iterable.get())) {
      // Check if outer operation might be step specification (colon or custom operator)
      // For example: (0..10) : 2
      if (binary_op->op == ast::BinaryOperator::RANGE_INCLUSIVE ||
          binary_op->op == ast::BinaryOperator::RANGE_EXCLUSIVE) {
        // Direct range expression: start..end or start..<end
        start_val = generate_expression(binary_op->left.get());
        end_val = generate_expression(binary_op->right.get());
        is_inclusive = (binary_op->op == ast::BinaryOperator::RANGE_INCLUSIVE);
        step_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 1);
      } else if (binary_op->op == ast::BinaryOperator::MODULO ||
                 binary_op->op == ast::BinaryOperator::DIVIDE) {
        // Check if left side is a range: (start..end) % step or (start..end) / step
        // Using modulo or division as step separator (alternative syntax)
        if (auto* left_range =
                dynamic_cast<ast::BinaryOpNode*>(binary_op->left.get())) {
          if (left_range->op == ast::BinaryOperator::RANGE_INCLUSIVE ||
              left_range->op == ast::BinaryOperator::RANGE_EXCLUSIVE) {
            start_val = generate_expression(left_range->left.get());
            end_val = generate_expression(left_range->right.get());
            step_val = generate_expression(binary_op->right.get());
            is_inclusive =
                (left_range->op == ast::BinaryOperator::RANGE_INCLUSIVE);
          } else {
            // Not a range pattern, fallback
            goto fallback_single_value;
          }
        } else {
        fallback_single_value:
          end_val = generate_expression(stmt->iterable.get());
          start_val =
              llvm::ConstantInt::get(type_converter_->get_i32_type(), 0);
          step_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 1);
        }
      } else {
        // Not a recognized range pattern, treat entire expression as end value
        end_val = generate_expression(stmt->iterable.get());
        start_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 0);
        step_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 1);
      }
    } else if (auto* call =
                   dynamic_cast<ast::CallNode*>(stmt->iterable.get())) {
      // Check if it's a range() function call: range(start, end, step)
      if (auto* callee_id =
              dynamic_cast<ast::IdentifierNode*>(call->callee.get())) {
        if (callee_id->name == "range") {
          // Parse range function arguments
          if (call->arguments.size() >= 1) {
            start_val = generate_expression(call->arguments[0].value.get());
          }
          if (call->arguments.size() >= 2) {
            end_val = generate_expression(call->arguments[1].value.get());
          } else if (start_val) {
            // range(N) -> 0..N
            end_val = start_val;
            start_val =
                llvm::ConstantInt::get(type_converter_->get_i32_type(), 0);
          }
          if (call->arguments.size() >= 3) {
            step_val = generate_expression(call->arguments[2].value.get());
          } else {
            step_val =
                llvm::ConstantInt::get(type_converter_->get_i32_type(), 1);
          }
          is_inclusive = false;  // range is exclusive by default
        } else {
          // Unknown function call, treat as end value
          goto fallback_call;
        }
      } else {
      fallback_call:
        end_val = generate_expression(stmt->iterable.get());
        start_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 0);
        step_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 1);
      }
    } else {
      // Not a binary op or call, treat as end value with default start=0, step=1
      end_val = generate_expression(stmt->iterable.get());
      start_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 0);
      step_val = llvm::ConstantInt::get(type_converter_->get_i32_type(), 1);
    }

    if (!start_val || !end_val || !step_val) {
      codegen_error("Failed to generate range bounds", stmt->position);
      return;
    }

    // Create loop counter variable
    std::string counter_name = stmt->loop_variables[0];
    llvm::Type* counter_type = start_val->getType();
    llvm::AllocaInst* counter =
        create_entry_block_alloca(counter_type, counter_name);

    // Initialize counter to start value
    create_store(start_val, counter);

    // Store end value and step for use in condition/increment
    std::string end_name =
        "__range_end_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    std::string step_name =
        "__range_step_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    std::string inclusive_name =
        "__range_inclusive_" +
        std::to_string(reinterpret_cast<uintptr_t>(stmt));

    llvm::AllocaInst* end_var =
        create_entry_block_alloca(counter_type, end_name);
    llvm::AllocaInst* step_var =
        create_entry_block_alloca(counter_type, step_name);
    create_store(end_val, end_var);
    create_store(step_val, step_var);

    // Store range metadata
    named_values_[counter_name] = counter;
    named_values_[end_name] = end_var;
    named_values_[step_name] = step_var;
    named_value_types_[counter_name] = counter_type;
    named_value_types_[end_name] = counter_type;
    named_value_types_[step_name] = counter_type;
    track_value_type(counter, counter_type);
    track_value_type(end_var, counter_type);
    track_value_type(step_var, counter_type);

    // Store inclusivity flag as metadata (use i1 for boolean)
    llvm::AllocaInst* inclusive_var = create_entry_block_alloca(
        type_converter_->get_i8_type(), inclusive_name);
    create_store(llvm::ConstantInt::get(type_converter_->get_i8_type(),
                                        is_inclusive ? 1 : 0),
                 inclusive_var);
    named_values_[inclusive_name] = inclusive_var;

    builder_->CreateBr(cond_bb);
  } else if (effective_loop_type == ast::ForLoopType::FOR_IN ||
             effective_loop_type == ast::ForLoopType::FOR_OF) {
    // Iterator-based for loops: for item in array / for item of iterable
    if (!stmt->iterable || stmt->loop_variables.empty()) {
      codegen_error("Invalid iterator loop structure", stmt->position);
      return;
    }

    // Generate the iterable/array
    llvm::Value* iterable = generate_expression(stmt->iterable.get());
    if (!iterable) {
      return;
    }

    // Create index counter
    std::string index_name =
        "__loop_idx_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    llvm::Type* index_type = type_converter_->get_i32_type();
    llvm::AllocaInst* index_var =
        create_entry_block_alloca(index_type, index_name);

    // Initialize index to 0
    create_store(llvm::ConstantInt::get(index_type, 0), index_var);

    // Store iterable for later access
    std::string iterable_name =
        "__loop_iterable_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    llvm::Type* iterable_type = iterable->getType();
    llvm::AllocaInst* iterable_var =
        create_entry_block_alloca(iterable_type, iterable_name);
    create_store(iterable, iterable_var);

    named_values_[iterable_name] = iterable_var;
    named_value_types_[iterable_name] = iterable_type;
    track_value_type(iterable_var, iterable_type);

    // Note: The loop variable will be initialized in the body
    // We'll store the index variable for increment
    named_values_[index_name] = index_var;
    named_value_types_[index_name] = index_type;
    track_value_type(index_var, index_type);

    builder_->CreateBr(cond_bb);
  } else {
    builder_->CreateBr(cond_bb);
  }

  builder_->SetInsertPoint(cond_bb);

  // Generate loop condition based on loop type
  llvm::Value* loop_cond = nullptr;

  if (effective_loop_type == ast::ForLoopType::TRADITIONAL) {
    // Traditional loop: use explicit condition
    if (stmt->condition) {
      loop_cond = generate_expression(stmt->condition.get());
      if (loop_cond && !loop_cond->getType()->isIntegerTy(1)) {
        loop_cond = builder_->CreateICmpNE(
            loop_cond, llvm::ConstantInt::get(loop_cond->getType(), 0),
            "forcond");
      }
    }
  } else if (effective_loop_type == ast::ForLoopType::RANGE) {
    // Range loop: counter < end (exclusive) or counter <= end (inclusive)
    if (!stmt->loop_variables.empty()) {
      std::string counter_name = stmt->loop_variables[0];
      std::string end_name =
          "__range_end_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
      std::string inclusive_name =
          "__range_inclusive_" +
          std::to_string(reinterpret_cast<uintptr_t>(stmt));

      auto counter_it = named_values_.find(counter_name);
      auto end_it = named_values_.find(end_name);
      auto inclusive_it = named_values_.find(inclusive_name);

      if (counter_it != named_values_.end() && end_it != named_values_.end()) {
        llvm::Value* counter = create_load(counter_it->second, counter_name);
        llvm::Value* end_val = create_load(end_it->second, "end");

        // Check if inclusive or exclusive
        if (inclusive_it != named_values_.end()) {
          llvm::Value* is_inclusive =
              create_load(inclusive_it->second, "is_inclusive");
          llvm::Value* is_inc_bool = builder_->CreateICmpNE(
              is_inclusive, llvm::ConstantInt::get(is_inclusive->getType(), 0),
              "is_inc_cmp");

          // Create both conditions
          llvm::Value* exclusive_cond =
              builder_->CreateICmpSLT(counter, end_val, "excl_cond");
          llvm::Value* inclusive_cond =
              builder_->CreateICmpSLE(counter, end_val, "incl_cond");

          // Select based on inclusivity flag
          loop_cond = builder_->CreateSelect(is_inc_bool, inclusive_cond,
                                             exclusive_cond, "range_cond");
        } else {
          // Default to exclusive (<)
          loop_cond = builder_->CreateICmpSLT(counter, end_val, "range_cond");
        }
      }
    }
  } else if (effective_loop_type == ast::ForLoopType::FOR_IN ||
             effective_loop_type == ast::ForLoopType::FOR_OF) {
    // Iterator loop: index < array.length
    std::string index_name =
        "__loop_idx_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    std::string iterable_name =
        "__loop_iterable_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));

    auto idx_it = named_values_.find(index_name);
    auto iter_it = named_values_.find(iterable_name);

    if (idx_it != named_values_.end()) {
      llvm::Value* idx = create_load(idx_it->second, "idx");
      llvm::Value* length = nullptr;

      // Try to get the length of the iterable
      if (iter_it != named_values_.end()) {
        llvm::Value* iterable = create_load(iter_it->second, "iterable");
        llvm::Type* iter_type = iterable->getType();

        // Check if it's an array type
        if (iter_type->isArrayTy()) {
          // Static array: get compile-time length
          uint64_t array_len = iter_type->getArrayNumElements();
          length = llvm::ConstantInt::get(idx->getType(), array_len);
        } else if (iter_type->isStructTy()) {
          // Struct type: might be a dynamic array/vector with length field
          // Try to access .length or .size member
          auto* struct_type = llvm::cast<llvm::StructType>(iter_type);
          std::string struct_name = struct_type->getName().str();

          // Check if we have member indices for this struct
          auto class_it = class_member_indices_.find(struct_name);
          if (class_it != class_member_indices_.end()) {
            // Look for "length" or "size" members
            auto length_it = class_it->second.find("length");
            auto size_it = class_it->second.find("size");

            unsigned member_idx = 0;
            bool found = false;

            if (length_it != class_it->second.end()) {
              member_idx = length_it->second;
              found = true;
            } else if (size_it != class_it->second.end()) {
              member_idx = size_it->second;
              found = true;
            }

            if (found) {
              // Access the length/size member
              std::vector<llvm::Value*> indices;
              indices.push_back(
                  llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
              indices.push_back(llvm::ConstantInt::get(
                  type_converter_->get_i32_type(), member_idx));

              llvm::Value* length_ptr = builder_->CreateGEP(
                  iter_type, iter_it->second, indices, "length_ptr");
              length = create_load(length_ptr, "length");
            }
          }
        } else if (iter_type->isPointerTy()) {
          // Pointer: might be to an array structure
          // Try to get the pointee type and check for length
          llvm::Type* pointee = get_pointee_type(iterable);
          if (pointee && pointee->isStructTy()) {
            // Similar logic as above for struct types
            auto* struct_type = llvm::cast<llvm::StructType>(pointee);
            std::string struct_name = struct_type->getName().str();

            auto class_it = class_member_indices_.find(struct_name);
            if (class_it != class_member_indices_.end()) {
              auto length_it = class_it->second.find("length");
              auto size_it = class_it->second.find("size");

              if (length_it != class_it->second.end() ||
                  size_it != class_it->second.end()) {
                unsigned member_idx = (length_it != class_it->second.end())
                                          ? length_it->second
                                          : size_it->second;

                std::vector<llvm::Value*> indices;
                indices.push_back(
                    llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
                indices.push_back(llvm::ConstantInt::get(
                    type_converter_->get_i32_type(), member_idx));

                llvm::Value* length_ptr = builder_->CreateGEP(
                    pointee, iterable, indices, "length_ptr");
                length = create_load(length_ptr, "length");
              }
            }
          }
        }
      }

      // Fallback strategies if length couldn't be determined
      if (!length) {
        if (stmt->condition) {
          // Use explicit condition if provided
          loop_cond = generate_expression(stmt->condition.get());
          if (loop_cond && !loop_cond->getType()->isIntegerTy(1)) {
            loop_cond = builder_->CreateICmpNE(
                loop_cond, llvm::ConstantInt::get(loop_cond->getType(), 0),
                "iter_cond");
          }
        } else {
          // Conservative safety limit
          length = llvm::ConstantInt::get(idx->getType(), 1000);
          report_error(
              "Warning: Iterator loop without length - using safety limit of "
              "1000");
        }
      }

      // Generate condition: index < length
      if (length && !loop_cond) {
        loop_cond = builder_->CreateICmpSLT(idx, length, "iter_bounds");
      }
    }
  }

  // Branch based on condition
  if (loop_cond) {
    builder_->CreateCondBr(loop_cond, body_bb, end_bb);
  } else {
    builder_->CreateBr(body_bb);
  }

  builder_->SetInsertPoint(body_bb);
  // Push loop context for break/continue
  loop_stack_.push_back({end_bb, inc_bb});

  std::unordered_set<llvm::BasicBlock*> blocks_before_body;
  for (auto& block : *current_function_) {
    blocks_before_body.insert(&block);
  }

  // FOR_IN / FOR_OF: bind the loop variable to iterable[index]
  if (effective_loop_type == ast::ForLoopType::FOR_IN ||
      effective_loop_type == ast::ForLoopType::FOR_OF) {
    std::string index_name =
        "__loop_idx_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    std::string iterable_name =
        "__loop_iterable_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    auto iter_it = named_values_.find(iterable_name);
    auto idx_it = named_values_.find(index_name);
    if (iter_it != named_values_.end() && idx_it != named_values_.end()) {
      llvm::Value* idx_val = create_load(idx_it->second, "loop_idx");
      if (idx_val) {
        llvm::Value* iterable_ptr = create_load(iter_it->second, "iterable");
        if (iterable_ptr && iterable_ptr->getType()->isPointerTy()) {
          llvm::Type* pointee = get_pointee_type(iterable_ptr);
          llvm::Value* elem_ptr = nullptr;
          llvm::Type* elem_type = nullptr;
          if (pointee && pointee->isArrayTy()) {
            elem_type = pointee->getArrayElementType();
            elem_ptr = builder_->CreateGEP(
                pointee, iterable_ptr,
                {llvm::ConstantInt::get(type_converter_->get_i32_type(), 0),
                 idx_val},
                "loop_elem_ptr");
          } else if (pointee) {
            elem_type = pointee;
            elem_ptr = builder_->CreateGEP(pointee, iterable_ptr, {idx_val},
                                           "loop_elem_ptr");
          }
          if (elem_ptr && elem_type) {
            std::string var_name = stmt->loop_variables[0];
            llvm::AllocaInst* loop_var =
                create_entry_block_alloca(elem_type, var_name);
            llvm::Value* elem_val = create_load(elem_ptr, var_name);
            if (elem_val) {
              create_store(elem_val, loop_var);
              named_values_[var_name] = loop_var;
              named_value_types_[var_name] = elem_type;
              track_value_type(loop_var, elem_type);
            }
          }
        }
      }
    }
  }

  if (stmt->body) {
    generate_statement(stmt->body.get());
  }
  loop_stack_.pop_back();

  // Nested if/match/loop lowering can leave a reachable continuation block as
  // the builder's insertion point. Close every newly created unterminated
  // block with the loop's increment edge so LLVM never receives an incomplete
  // CFG and all normal body paths continue the loop.
  for (auto& block : *current_function_) {
    if (!blocks_before_body.contains(&block) && !block.getTerminator()) {
      llvm::IRBuilder<> end_builder(&block);
      end_builder.CreateBr(inc_bb);
    }
  }
  if (!builder_->GetInsertBlock()->getTerminator())
    builder_->CreateBr(inc_bb);

  builder_->SetInsertPoint(inc_bb);

  // Handle update/increment for different loop types
  if (effective_loop_type == ast::ForLoopType::TRADITIONAL) {
    // Traditional loop: execute update expression
    if (stmt->update) {
      generate_expression(stmt->update.get());
    }
  } else if (effective_loop_type == ast::ForLoopType::RANGE) {
    // Range loop: increment counter by step (i += step)
    if (!stmt->loop_variables.empty()) {
      std::string counter_name = stmt->loop_variables[0];
      std::string step_name =
          "__range_step_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));

      auto counter_it = named_values_.find(counter_name);
      auto step_it = named_values_.find(step_name);

      if (counter_it != named_values_.end()) {
        llvm::Value* counter_ptr = counter_it->second;
        llvm::Value* current = create_load(counter_ptr, counter_name);

        llvm::Value* step = nullptr;
        if (step_it != named_values_.end()) {
          // Use stored step value
          step = create_load(step_it->second, "step");
        } else {
          // Fallback to step=1 if not found
          step = llvm::ConstantInt::get(current->getType(), 1);
        }

        llvm::Value* incremented = builder_->CreateAdd(current, step, "inc");
        create_store(incremented, counter_ptr);
      }
    }
  } else if (effective_loop_type == ast::ForLoopType::FOR_IN ||
             effective_loop_type == ast::ForLoopType::FOR_OF) {
    // Iterator loop: increment index
    std::string index_name =
        "__loop_idx_" + std::to_string(reinterpret_cast<uintptr_t>(stmt));
    auto it = named_values_.find(index_name);
    if (it != named_values_.end()) {
      llvm::Value* index_ptr = it->second;
      llvm::Value* current_idx = create_load(index_ptr, "current_idx");
      llvm::Value* next_idx = builder_->CreateAdd(
          current_idx, llvm::ConstantInt::get(current_idx->getType(), 1),
          "next_idx");
      create_store(next_idx, index_ptr);
    }
  }

  builder_->CreateBr(cond_bb);

  builder_->SetInsertPoint(end_bb);
}

void LLVMCodeGenerator::generate_while_stmt(ast::WhileStmtNode* stmt) {
  if (!stmt || !current_function_)
    return;

  llvm::BasicBlock* cond_bb =
      create_basic_block("while.cond", current_function_);
  llvm::BasicBlock* body_bb =
      create_basic_block("while.body", current_function_);
  llvm::BasicBlock* end_bb = create_basic_block("while.end", current_function_);

  builder_->CreateBr(cond_bb);

  // Condition block
  builder_->SetInsertPoint(cond_bb);
  llvm::Value* cond = generate_expression(stmt->condition.get());
  if (!cond)
    return;

  if (!cond->getType()->isIntegerTy(1)) {
    cond = builder_->CreateICmpNE(
        cond, llvm::ConstantInt::get(cond->getType(), 0), "whilecond");
  }

  builder_->CreateCondBr(cond, body_bb, end_bb);

  // Body block
  builder_->SetInsertPoint(body_bb);
  // Push loop context for break/continue (continue -> cond_bb, break -> end_bb)
  loop_stack_.push_back({end_bb, cond_bb});
  std::unordered_set<llvm::BasicBlock*> blocks_before_body;
  for (auto& block : *current_function_) {
    blocks_before_body.insert(&block);
  }
  generate_statement(stmt->body.get());
  loop_stack_.pop_back();
  for (auto& block : *current_function_) {
    if (!blocks_before_body.contains(&block) && !block.getTerminator()) {
      llvm::IRBuilder<> end_builder(&block);
      end_builder.CreateBr(cond_bb);
    }
  }
  if (!builder_->GetInsertBlock()->getTerminator()) {
    builder_->CreateBr(cond_bb);
  }

  // End block
  builder_->SetInsertPoint(end_bb);
}

void LLVMCodeGenerator::generate_return_stmt(ast::ReturnStmtNode* stmt) {
  if (!stmt)
    return;

  if (stmt->value) {
    llvm::Value* ret_val = generate_expression(stmt->value.get());
    if (ret_val) {
      builder_->CreateRet(ret_val);
    }
  } else {
    builder_->CreateRetVoid();
  }
}

void LLVMCodeGenerator::generate_break_stmt(ast::BreakStmtNode* stmt) {
  if (!stmt)
    return;
  if (loop_stack_.empty()) {
    codegen_error("Break statement outside of loop", stmt->position);
    return;
  }
  builder_->CreateBr(loop_stack_.back().break_target);
}

void LLVMCodeGenerator::generate_continue_stmt(ast::ContinueStmtNode* stmt) {
  if (!stmt)
    return;
  if (loop_stack_.empty()) {
    codegen_error("Continue statement outside of loop", stmt->position);
    return;
  }
  builder_->CreateBr(loop_stack_.back().continue_target);
}

void LLVMCodeGenerator::generate_loop_stmt(ast::LoopStmtNode* stmt) {
  if (!stmt || !current_function_)
    return;

  // Lower `loop { body }` to `while (true) { body }`
  llvm::BasicBlock* cond_bb =
      create_basic_block("loop.cond", current_function_);
  llvm::BasicBlock* body_bb =
      create_basic_block("loop.body", current_function_);
  llvm::BasicBlock* end_bb =
      create_basic_block("loop.end", current_function_);

  builder_->CreateBr(cond_bb);
  builder_->SetInsertPoint(cond_bb);
  builder_->CreateBr(body_bb);

  builder_->SetInsertPoint(body_bb);
  // continue -> cond_bb, break -> end_bb (matches while semantics)
  loop_stack_.push_back({end_bb, cond_bb});
  if (stmt->body) {
    generate_statement(stmt->body.get());
  }
  loop_stack_.pop_back();
  if (!builder_->GetInsertBlock()->getTerminator()) {
    builder_->CreateBr(cond_bb);
  }

  builder_->SetInsertPoint(end_bb);
}

void LLVMCodeGenerator::generate_match_stmt(ast::MatchStmtNode* stmt) {
  if (!stmt)
    return;
  // Pattern-matching requires a runtime discriminator scheme; reject loudly
  // instead of silently producing no code.
  codegen_error("Match statements are not yet supported by the LLVM codegen",
                stmt->position);
}

void LLVMCodeGenerator::generate_try_stmt(ast::TryStmtNode* stmt) {
  if (!stmt)
    return;
  codegen_error("Try/catch statements are not yet supported by the LLVM codegen",
                stmt->position);
}

void LLVMCodeGenerator::generate_throw_stmt(ast::ThrowStmtNode* stmt) {
  if (!stmt)
    return;
  codegen_error("Throw statements are not yet supported by the LLVM codegen",
                stmt->position);
}

void LLVMCodeGenerator::generate_array_destructuring(
    ast::ArrayDestructuringNode* stmt) {
  if (!stmt)
    return;

  if (stmt->has_rest) {
    codegen_error("Rest elements in array destructuring are not yet supported",
                  stmt->position);
    return;
  }
  if (!stmt->initializer) {
    codegen_error("Array destructuring requires an initializer",
                  stmt->position);
    return;
  }

  llvm::Value* array = generate_expression(stmt->initializer.get());
  if (!array)
    return;

  llvm::Value* base_ptr = nullptr;
  llvm::Type* elem_type = nullptr;
  llvm::ArrayType* array_type = nullptr;

  if (array->getType()->isArrayTy()) {
    // Array value: keep it in a temp alloca so we can GEP into it.
    array_type = llvm::cast<llvm::ArrayType>(array->getType());
    elem_type = array_type->getElementType();
    llvm::AllocaInst* alloca =
        create_entry_block_alloca(array_type, "destructure");
    create_store(array, alloca);
    base_ptr = alloca;
  } else if (array->getType()->isPointerTy()) {
    elem_type = get_pointee_type(array);
    if (!elem_type) {
      codegen_error(
          "Cannot determine element type for array destructuring (type not "
          "tracked)",
          stmt->position);
      return;
    }
    if (elem_type->isArrayTy()) {
      // Pointer to [N x T]: index as array-of-instance.
      array_type = llvm::cast<llvm::ArrayType>(elem_type);
      elem_type = array_type->getElementType();
    }
    base_ptr = array;
  } else {
    codegen_error("Cannot destructure this value as an array", stmt->position);
    return;
  }

  for (size_t i = 0; i < stmt->names.size(); ++i) {
    const std::string& name = stmt->names[i];
    llvm::Value* elem_ptr = nullptr;

    if (array_type) {
      std::vector<llvm::Value*> indices;
      indices.push_back(
          llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
      indices.push_back(
          llvm::ConstantInt::get(type_converter_->get_i32_type(), i));
      elem_ptr = builder_->CreateGEP(array_type, base_ptr, indices,
                                     "destructure_elem");
    } else {
      elem_ptr = builder_->CreateGEP(
          elem_type, base_ptr,
          llvm::ConstantInt::get(type_converter_->get_i32_type(), i),
          "destructure_elem");
    }
    track_value_type(elem_ptr, elem_type);

    llvm::Value* elem =
        create_load_with_type(elem_ptr, elem_type, name + "_bind");
    if (!elem)
      return;
    llvm::AllocaInst* alloca = create_entry_block_alloca(elem_type, name);
    create_store(elem, alloca);
    named_values_[name] = alloca;
    named_value_types_[name] = elem_type;
    track_value_type(alloca, elem_type);
  }
}

void LLVMCodeGenerator::generate_tuple_destructuring(
    ast::TupleDestructuringNode* stmt) {
  if (!stmt)
    return;

  if (stmt->has_rest) {
    codegen_error("Rest elements in tuple destructuring are not yet supported",
                  stmt->position);
    return;
  }
  if (!stmt->initializer) {
    codegen_error("Tuple destructuring requires an initializer",
                  stmt->position);
    return;
  }

  // Tuples are lowered through the same array/element machinery; if the
  // element type can't be tracked we reject loudly.
  llvm::Value* tuple = generate_expression(stmt->initializer.get());
  if (!tuple)
    return;

  llvm::Value* base_ptr = nullptr;
  llvm::Type* elem_type = nullptr;
  llvm::ArrayType* array_type = nullptr;

  if (tuple->getType()->isArrayTy()) {
    array_type = llvm::cast<llvm::ArrayType>(tuple->getType());
    elem_type = array_type->getElementType();
    llvm::AllocaInst* alloca =
        create_entry_block_alloca(array_type, "tuple_destructure");
    create_store(tuple, alloca);
    base_ptr = alloca;
  } else if (tuple->getType()->isPointerTy()) {
    elem_type = get_pointee_type(tuple);
    if (!elem_type) {
      codegen_error(
          "Cannot determine element type for tuple destructuring (type not "
          "tracked)",
          stmt->position);
      return;
    }
    if (elem_type->isArrayTy()) {
      array_type = llvm::cast<llvm::ArrayType>(elem_type);
      elem_type = array_type->getElementType();
    }
    base_ptr = tuple;
  } else {
    codegen_error("Cannot destructure this value as a tuple", stmt->position);
    return;
  }

  for (size_t i = 0; i < stmt->names.size(); ++i) {
    const std::string& name = stmt->names[i];
    llvm::Value* elem_ptr = nullptr;

    if (array_type) {
      std::vector<llvm::Value*> indices;
      indices.push_back(
          llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
      indices.push_back(
          llvm::ConstantInt::get(type_converter_->get_i32_type(), i));
      elem_ptr = builder_->CreateGEP(array_type, base_ptr, indices,
                                     "tuple_destructure_elem");
    } else {
      elem_ptr = builder_->CreateGEP(
          elem_type, base_ptr,
          llvm::ConstantInt::get(type_converter_->get_i32_type(), i),
          "tuple_destructure_elem");
    }
    track_value_type(elem_ptr, elem_type);

    llvm::Value* elem =
        create_load_with_type(elem_ptr, elem_type, name + "_bind");
    if (!elem)
      return;
    llvm::AllocaInst* alloca = create_entry_block_alloca(elem_type, name);
    create_store(elem, alloca);
    named_values_[name] = alloca;
    named_value_types_[name] = elem_type;
    track_value_type(alloca, elem_type);
  }
}

void LLVMCodeGenerator::generate_object_destructuring(
    ast::ObjectDestructuringNode* stmt) {
  if (!stmt)
    return;
  codegen_error(
      "Object destructuring is not yet supported by the LLVM codegen",
      stmt->position);
}

// ============================================================================
// Expression Generation
// ============================================================================

llvm::Value* LLVMCodeGenerator::generate_binary_op(ast::BinaryOpNode* expr) {
  if (!expr)
    return nullptr;

  // Cast operator: `value as Type` — the RHS names a type, not a runtime value.
  if (expr->op == ast::BinaryOperator::AS) {
    llvm::Value* value = generate_expression(expr->left.get());
    if (!value)
      return nullptr;

    std::string type_name;
    if (auto* type_id =
            dynamic_cast<ast::IdentifierNode*>(expr->right.get())) {
      type_name = type_id->name;
    }

    llvm::Type* target_type = nullptr;
    if (!type_name.empty()) {
      if (types_) {
        auto sem_type = const_cast<semantic::types::TypeRegistry*>(types_)
                            ->get(type_name);
        if (sem_type) {
          target_type = get_llvm_type(sem_type);
        }
      }
      if (!target_type) {
        target_type = builtin_type_by_name(context_, type_name);
      }
    }

    if (!target_type) {
      codegen_error("Invalid target type in 'as' cast", expr->position);
      return nullptr;
    }
    return generate_cast_op(value, target_type, expr->position);
  }

  llvm::Value* lhs = generate_expression(expr->left.get());
  llvm::Value* rhs = generate_expression(expr->right.get());

  if (!lhs || !rhs)
    return nullptr;

  return apply_binary_op(lhs, rhs, expr->op, expr->position);
}

llvm::Value* LLVMCodeGenerator::generate_arithmetic_op(llvm::Value* lhs,
                                                       llvm::Value* rhs,
                                                       ast::BinaryOperator op) {
  bool is_float = lhs->getType()->isFloatingPointTy();

  switch (op) {
    case ast::BinaryOperator::ADD:
      return is_float ? builder_->CreateFAdd(lhs, rhs, "fadd")
                      : builder_->CreateAdd(lhs, rhs, "add");
    case ast::BinaryOperator::SUBTRACT:
      return is_float ? builder_->CreateFSub(lhs, rhs, "fsub")
                      : builder_->CreateSub(lhs, rhs, "sub");
    case ast::BinaryOperator::MULTIPLY:
      return is_float ? builder_->CreateFMul(lhs, rhs, "fmul")
                      : builder_->CreateMul(lhs, rhs, "mul");
    case ast::BinaryOperator::DIVIDE:
      return is_float ? builder_->CreateFDiv(lhs, rhs, "fdiv")
                      : builder_->CreateSDiv(lhs, rhs, "div");
    case ast::BinaryOperator::MODULO:
      return is_float ? builder_->CreateFRem(lhs, rhs, "frem")
                      : builder_->CreateSRem(lhs, rhs, "rem");
    default:
      return nullptr;
  }
}

llvm::Value* LLVMCodeGenerator::generate_comparison_op(llvm::Value* lhs,
                                                       llvm::Value* rhs,
                                                       ast::BinaryOperator op) {
  bool is_float = lhs->getType()->isFloatingPointTy();

  if (is_float) {
    switch (op) {
      case ast::BinaryOperator::EQUAL:
        return builder_->CreateFCmpOEQ(lhs, rhs, "feq");
      case ast::BinaryOperator::NOT_EQUAL:
        return builder_->CreateFCmpONE(lhs, rhs, "fne");
      case ast::BinaryOperator::LESS:
        return builder_->CreateFCmpOLT(lhs, rhs, "flt");
      case ast::BinaryOperator::LESS_EQUAL:
        return builder_->CreateFCmpOLE(lhs, rhs, "fle");
      case ast::BinaryOperator::GREATER:
        return builder_->CreateFCmpOGT(lhs, rhs, "fgt");
      case ast::BinaryOperator::GREATER_EQUAL:
        return builder_->CreateFCmpOGE(lhs, rhs, "fge");
      default:
        return nullptr;
    }
  } else {
    switch (op) {
      case ast::BinaryOperator::EQUAL:
        return builder_->CreateICmpEQ(lhs, rhs, "eq");
      case ast::BinaryOperator::NOT_EQUAL:
        return builder_->CreateICmpNE(lhs, rhs, "ne");
      case ast::BinaryOperator::LESS:
        return builder_->CreateICmpSLT(lhs, rhs, "lt");
      case ast::BinaryOperator::LESS_EQUAL:
        return builder_->CreateICmpSLE(lhs, rhs, "le");
      case ast::BinaryOperator::GREATER:
        return builder_->CreateICmpSGT(lhs, rhs, "gt");
      case ast::BinaryOperator::GREATER_EQUAL:
        return builder_->CreateICmpSGE(lhs, rhs, "ge");
      default:
        return nullptr;
    }
  }
}

llvm::Value* LLVMCodeGenerator::generate_logical_op(llvm::Value* lhs,
                                                    llvm::Value* rhs,
                                                    ast::BinaryOperator op) {
  switch (op) {
    case ast::BinaryOperator::LOGICAL_AND:
      return builder_->CreateAnd(lhs, rhs, "and");
    case ast::BinaryOperator::LOGICAL_OR:
      return builder_->CreateOr(lhs, rhs, "or");
    default:
      return nullptr;
  }
}

llvm::Value* LLVMCodeGenerator::apply_binary_op(llvm::Value* lhs,
                                                llvm::Value* rhs,
                                                ast::BinaryOperator op,
                                                const Position& pos) {
  if (!lhs || !rhs)
    return nullptr;

  // Promote numeric operands to a common type (int/float widening).
  if (!lhs->getType()->isPointerTy() && !rhs->getType()->isPointerTy()) {
    if (lhs->getType() != rhs->getType()) {
      lhs = LLVMValueHelper::promote_numeric(*builder_, lhs, rhs);
      rhs = LLVMValueHelper::promote_numeric(*builder_, rhs, lhs);
    }
  }

  switch (op) {
    case ast::BinaryOperator::ADD:
    case ast::BinaryOperator::SUBTRACT:
    case ast::BinaryOperator::MULTIPLY:
    case ast::BinaryOperator::DIVIDE:
    case ast::BinaryOperator::MODULO:
      // String concatenation via runtime builtin for ADD on pointers
      if (op == ast::BinaryOperator::ADD && lhs->getType()->isPointerTy() &&
          rhs->getType()->isPointerTy()) {
        llvm::Function* concat = get_string_concat_function();
        if (!concat) {
          codegen_error("Missing runtime function for string concatenation",
                        pos);
          return nullptr;
        }
        return builder_->CreateCall(concat, {lhs, rhs}, "str_concat");
      }
      return generate_arithmetic_op(lhs, rhs, op);

    case ast::BinaryOperator::EQUAL:
    case ast::BinaryOperator::NOT_EQUAL:
    case ast::BinaryOperator::LESS:
    case ast::BinaryOperator::LESS_EQUAL:
    case ast::BinaryOperator::GREATER:
    case ast::BinaryOperator::GREATER_EQUAL:
      return generate_comparison_op(lhs, rhs, op);

    case ast::BinaryOperator::LOGICAL_AND:
    case ast::BinaryOperator::LOGICAL_OR:
      return generate_logical_op(lhs, rhs, op);

    case ast::BinaryOperator::BITWISE_AND:
      return builder_->CreateAnd(lhs, rhs, "band");
    case ast::BinaryOperator::BITWISE_OR:
      return builder_->CreateOr(lhs, rhs, "bor");
    case ast::BinaryOperator::BITWISE_XOR:
      return builder_->CreateXor(lhs, rhs, "bxor");
    case ast::BinaryOperator::LEFT_SHIFT:
      return builder_->CreateShl(lhs, rhs, "shl");
    case ast::BinaryOperator::RIGHT_SHIFT:
      // Signed right shift (matching the signed int semantics of the language)
      return builder_->CreateAShr(lhs, rhs, "ashr");

    case ast::BinaryOperator::POWER:
      return generate_power(lhs, rhs, pos);

    case ast::BinaryOperator::NULL_COALESCE: {
      // lhs ?? rhs : use lhs unless it is null (pointer) / zero (int)
      llvm::Value* is_empty = nullptr;
      if (lhs->getType()->isPointerTy()) {
        is_empty = builder_->CreateICmpEQ(
            lhs,
            llvm::ConstantPointerNull::get(
                llvm::cast<llvm::PointerType>(lhs->getType())),
            "coalesce_null");
      } else {
        is_empty = builder_->CreateICmpEQ(
            lhs, llvm::ConstantInt::get(lhs->getType(), 0), "coalesce_zero");
      }
      return builder_->CreateSelect(is_empty, rhs, lhs, "coalesce");
    }

    case ast::BinaryOperator::AS:
      // Handled in generate_binary_op (reaches here only on error paths)
      codegen_error("Invalid 'as' cast expression", pos);
      return nullptr;

    case ast::BinaryOperator::PIPELINE:
    case ast::BinaryOperator::RANGE_INCLUSIVE:
    case ast::BinaryOperator::RANGE_EXCLUSIVE:
    case ast::BinaryOperator::IN:
    case ast::BinaryOperator::INSTANCEOF:
    case ast::BinaryOperator::IS:
      codegen_error(
          "Binary operator is not supported as a value-producing expression by "
          "the LLVM codegen",
          pos);
      return nullptr;

    default:
      codegen_error("Unsupported binary operator", pos);
      return nullptr;
  }
}

llvm::Value* LLVMCodeGenerator::generate_power(llvm::Value* lhs,
                                               llvm::Value* rhs,
                                               const Position& pos) {
  if (!lhs || !rhs || !current_function_) {
    codegen_error("Invalid operands for power operator", pos);
    return nullptr;
  }

  llvm::Type* ty = lhs->getType();

  if (ty->isFloatingPointTy()) {
    llvm::Function* pow_fn = get_pow_function();
    if (!pow_fn) {
      codegen_error("Failed to declare llvm.pow.f64", pos);
      return nullptr;
    }
    llvm::Value* a = lhs;
    llvm::Value* b = rhs;
    if (a->getType()->isFloatTy()) {
      a = builder_->CreateFPExt(a, llvm::Type::getDoubleTy(context_),
                                "pow_ext_a");
    }
    if (b->getType()->isFloatTy()) {
      b = builder_->CreateFPExt(b, llvm::Type::getDoubleTy(context_),
                                "pow_ext_b");
    }
    llvm::Value* result = builder_->CreateCall(pow_fn, {a, b}, "pow");
    if (ty->isFloatTy()) {
      result = builder_->CreateFPTrunc(result, llvm::Type::getFloatTy(context_),
                                       "pow_trunc");
    }
    return result;
  }

  if (!ty->isIntegerTy()) {
    codegen_error("Power operator requires integer or float operands", pos);
    return nullptr;
  }

  // Integer exponentiation via an emitted loop. A negative exponent is an
  // runtime error (undefined for integer x^negative).
  llvm::Value* exp = rhs;
  if (exp->getType() != ty) {
    if (exp->getType()->isIntegerTy() &&
        exp->getType()->getIntegerBitWidth() < ty->getIntegerBitWidth()) {
      exp = builder_->CreateSExt(exp, ty, "pow_exp_sext");
    } else if (exp->getType()->isIntegerTy()) {
      exp = builder_->CreateTrunc(exp, ty, "pow_exp_trunc");
    } else {
      codegen_error("Power exponent must be an integer", pos);
      return nullptr;
    }
  }

  llvm::Value* zero = llvm::ConstantInt::get(ty, 0);
  llvm::Value* one = llvm::ConstantInt::get(ty, 1);

  llvm::AllocaInst* result = create_entry_block_alloca(ty, "pow_result");
  llvm::AllocaInst* idx = create_entry_block_alloca(ty, "pow_idx");
  create_store(one, result);
  create_store(zero, idx);

  llvm::Value* is_neg = builder_->CreateICmpSLT(exp, zero, "pow_neg");
  llvm::BasicBlock* neg_bb =
      create_basic_block("pow.neg", current_function_);
  llvm::BasicBlock* loop_bb =
      create_basic_block("pow.loop", current_function_);
  llvm::BasicBlock* body_bb =
      create_basic_block("pow.body", current_function_);
  llvm::BasicBlock* end_bb =
      create_basic_block("pow.end", current_function_);
  builder_->CreateCondBr(is_neg, neg_bb, loop_bb);

  builder_->SetInsertPoint(neg_bb);
  llvm::Constant* neg_msg = builder_->CreateGlobalString(
      "Integer power operator: negative exponent is undefined",
      "pow_neg_msg");
  builder_->CreateCall(get_or_declare_panic_function(), {neg_msg});
  builder_->CreateUnreachable();

  builder_->SetInsertPoint(loop_bb);
  llvm::Value* cur = create_load(idx, "pow_i");
  llvm::Value* done = builder_->CreateICmpSGE(cur, exp, "pow_done");
  builder_->CreateCondBr(done, end_bb, body_bb);

  builder_->SetInsertPoint(body_bb);
  llvm::Value* acc = create_load(result, "pow_acc");
  llvm::Value* next_acc = builder_->CreateMul(acc, lhs, "pow_acc_next");
  create_store(next_acc, result);
  llvm::Value* next = builder_->CreateAdd(cur, one, "pow_i_next");
  create_store(next, idx);
  builder_->CreateBr(loop_bb);

  builder_->SetInsertPoint(end_bb);
  llvm::Value* out = create_load(result, "pow_out");
  track_value_type(out, ty);
  return out;
}

llvm::Value* LLVMCodeGenerator::generate_cast_op(llvm::Value* value,
                                                 llvm::Type* target_type,
                                                 const Position& pos) {
  if (!value || !target_type) {
    codegen_error("Invalid cast", pos);
    return nullptr;
  }

  llvm::Type* src = value->getType();
  if (src == target_type) {
    return value;
  }

  if (src->isIntegerTy() && target_type->isIntegerTy()) {
    if (src->getIntegerBitWidth() < target_type->getIntegerBitWidth()) {
      return builder_->CreateSExt(value, target_type, "cast");
    }
    if (src->getIntegerBitWidth() > target_type->getIntegerBitWidth()) {
      return builder_->CreateTrunc(value, target_type, "cast");
    }
    return value;  // same width, different representation
  }
  if (src->isIntegerTy() && target_type->isFloatingPointTy()) {
    return builder_->CreateSIToFP(value, target_type, "cast");
  }
  if (src->isFloatingPointTy() && target_type->isIntegerTy()) {
    return builder_->CreateFPToSI(value, target_type, "cast");
  }
  if (src->isFloatingPointTy() && target_type->isFloatingPointTy()) {
    if (src->getPrimitiveSizeInBits() < target_type->getPrimitiveSizeInBits()) {
      return builder_->CreateFPExt(value, target_type, "cast");
    }
    return builder_->CreateFPTrunc(value, target_type, "cast");
  }
  if (src->isPointerTy() && target_type->isIntegerTy()) {
    return builder_->CreatePtrToInt(value, target_type, "cast");
  }
  if (src->isIntegerTy() && target_type->isPointerTy()) {
    return builder_->CreateIntToPtr(value, target_type, "cast");
  }
  if (src->isPointerTy() && target_type->isPointerTy()) {
    return builder_->CreateBitCast(value, target_type, "cast");
  }

  codegen_error("Unsupported cast between types", pos);
  return nullptr;
}

llvm::Value* LLVMCodeGenerator::generate_unary_op(ast::UnaryOpNode* expr) {
  if (!expr)
    return nullptr;

  switch (expr->op) {
    case ast::UnaryOperator::REF:
    case ast::UnaryOperator::REF_MUT:
    case ast::UnaryOperator::ADDRESS_OF:
    case ast::UnaryOperator::BORROW: {
      llvm::Value* ptr = generate_lvalue(expr->operand.get());
      if (!ptr) {
        codegen_error("Invalid reference operand", expr->position);
        return nullptr;
      }
      return ptr;
    }

    case ast::UnaryOperator::PRE_INCREMENT:
    case ast::UnaryOperator::POST_INCREMENT:
    case ast::UnaryOperator::PRE_DECREMENT:
    case ast::UnaryOperator::POST_DECREMENT: {
      llvm::Value* ptr = generate_lvalue(expr->operand.get());
      if (!ptr) {
        codegen_error(
            "Invalid increment/decrement operand (must be an lvalue)",
            expr->position);
        return nullptr;
      }
      llvm::Type* ty = get_pointee_type(ptr);
      if (!ty || !ty->isIntegerTy()) {
        codegen_error("Increment/decrement requires an integer lvalue",
                      expr->position);
        return nullptr;
      }
      llvm::Value* cur = create_load_with_type(ptr, ty, "inc_cur");
      llvm::Value* one = llvm::ConstantInt::get(ty, 1);
      bool is_inc = (expr->op == ast::UnaryOperator::PRE_INCREMENT ||
                     expr->op == ast::UnaryOperator::POST_INCREMENT);
      llvm::Value* next_val =
          is_inc ? builder_->CreateAdd(cur, one, "inc_next")
                 : builder_->CreateSub(cur, one, "dec_next");
      create_store(next_val, ptr);
      bool is_post = (expr->op == ast::UnaryOperator::POST_INCREMENT ||
                      expr->op == ast::UnaryOperator::POST_DECREMENT);
      return is_post ? cur : next_val;
    }

    case ast::UnaryOperator::DEREFERENCE: {
      llvm::Value* operand = generate_expression(expr->operand.get());
      if (!operand || !operand->getType()->isPointerTy()) {
        codegen_error("Dereference requires a pointer operand",
                      expr->position);
        return nullptr;
      }
      llvm::Type* elem = get_pointee_type(operand);
      if (!elem) {
        codegen_error(
            "Cannot determine pointee type for dereference (type not tracked)",
            expr->position);
        return nullptr;
      }
      return create_load_with_type(operand, elem, "deref");
    }

    case ast::UnaryOperator::SIZEOF: {
      // Do NOT evaluate the operand — compute its type statically.
      llvm::Type* target_type = nullptr;
      if (auto* id = dynamic_cast<ast::IdentifierNode*>(expr->operand.get())) {
        auto it = named_value_types_.find(id->name);
        if (it != named_value_types_.end()) {
          target_type = it->second;
        } else {
          auto vit = named_values_.find(id->name);
          if (vit != named_values_.end()) {
            target_type = get_pointee_type(vit->second);
          }
        }
      } else if (auto* il =
                     dynamic_cast<ast::IntegerLiteralNode*>(expr->operand.get())) {
        (void)il;
        target_type = type_converter_->get_i32_type();
      } else if (auto* fl =
                     dynamic_cast<ast::FloatLiteralNode*>(expr->operand.get())) {
        (void)fl;
        target_type = type_converter_->get_f64_type();
      } else if (auto* bl = dynamic_cast<ast::BooleanLiteralNode*>(
                     expr->operand.get())) {
        (void)bl;
        target_type = type_converter_->get_i1_type();
      } else if (auto* sl =
                     dynamic_cast<ast::StringLiteralNode*>(expr->operand.get())) {
        (void)sl;
        target_type = type_converter_->get_ptr_type();
      }

      if (!target_type) {
        codegen_error(
            "SIZEOF requires a named value or literal operand (operand is not "
            "evaluated)",
            expr->position);
        return nullptr;
      }

      uint64_t bytes = 0;
      const llvm::DataLayout& dl =
          module_manager_->get_module()->getDataLayout();
      if (!dl.isDefault()) {
        bytes = dl.getTypeAllocSize(target_type).getKnownMinValue();
      } else if (target_type->isIntegerTy()) {
        bytes = target_type->getIntegerBitWidth() / 8;
      } else if (target_type->isPointerTy()) {
        bytes = 8;
      } else if (target_type->isFloatTy()) {
        bytes = 4;
      } else if (target_type->isDoubleTy()) {
        bytes = 8;
      } else {
        codegen_error(
            "SIZEOF requires a data layout or a primitive type",
            expr->position);
        return nullptr;
      }
      return llvm::ConstantInt::get(type_converter_->get_i64_type(), bytes);
    }

    default:
      break;
  }

  llvm::Value* operand = generate_expression(expr->operand.get());
  if (!operand)
    return nullptr;

  switch (expr->op) {
    case ast::UnaryOperator::PLUS:
      return operand;
    case ast::UnaryOperator::MINUS:
      if (operand->getType()->isFloatingPointTy()) {
        return builder_->CreateFNeg(operand, "fneg");
      } else {
        return builder_->CreateNeg(operand, "neg");
      }
    case ast::UnaryOperator::LOGICAL_NOT:
      return builder_->CreateNot(operand, "not");
    case ast::UnaryOperator::BITWISE_NOT:
      return builder_->CreateNot(operand, "bnot");
    case ast::UnaryOperator::MOVE:
      return operand;
    case ast::UnaryOperator::TYPEOF:
      codegen_error(
          "typeof is a compile-time construct and is not supported by the "
          "LLVM codegen",
          expr->position);
      return nullptr;
    case ast::UnaryOperator::AWAIT:
      codegen_error("await is not supported by the LLVM codegen",
                    expr->position);
      return nullptr;
    default:
      codegen_error("Unsupported unary operator", expr->position);
      return nullptr;
  }
}

llvm::Value* LLVMCodeGenerator::generate_assignment(ast::AssignmentNode* expr) {
  if (!expr)
    return nullptr;

  llvm::Value* dst = generate_lvalue(expr->left.get());
  if (!dst) {
    codegen_error("Invalid assignment target", expr->position);
    return nullptr;
  }

  if (expr->op == ast::AssignmentOperator::ASSIGN) {
    llvm::Value* value = generate_expression(expr->right.get());
    if (!value)
      return nullptr;
    create_store(value, dst);
    return value;
  }

  // Compound assignment: a op= b  =>  a = a op b
  llvm::Value* lhs = create_load(dst, "assign_lhs");
  if (!lhs)
    return nullptr;

  llvm::Value* rhs = generate_expression(expr->right.get());
  if (!rhs)
    return nullptr;

  ast::BinaryOperator bop;
  switch (expr->op) {
    case ast::AssignmentOperator::PLUS_ASSIGN:
      bop = ast::BinaryOperator::ADD;
      break;
    case ast::AssignmentOperator::MINUS_ASSIGN:
      bop = ast::BinaryOperator::SUBTRACT;
      break;
    case ast::AssignmentOperator::MULTIPLY_ASSIGN:
      bop = ast::BinaryOperator::MULTIPLY;
      break;
    case ast::AssignmentOperator::DIVIDE_ASSIGN:
      bop = ast::BinaryOperator::DIVIDE;
      break;
    case ast::AssignmentOperator::MODULO_ASSIGN:
      bop = ast::BinaryOperator::MODULO;
      break;
    case ast::AssignmentOperator::BITWISE_AND_ASSIGN:
      bop = ast::BinaryOperator::BITWISE_AND;
      break;
    case ast::AssignmentOperator::BITWISE_OR_ASSIGN:
      bop = ast::BinaryOperator::BITWISE_OR;
      break;
    case ast::AssignmentOperator::BITWISE_XOR_ASSIGN:
      bop = ast::BinaryOperator::BITWISE_XOR;
      break;
    case ast::AssignmentOperator::LEFT_SHIFT_ASSIGN:
      bop = ast::BinaryOperator::LEFT_SHIFT;
      break;
    case ast::AssignmentOperator::RIGHT_SHIFT_ASSIGN:
      bop = ast::BinaryOperator::RIGHT_SHIFT;
      break;
    case ast::AssignmentOperator::NULL_COALESCE_ASSIGN:
      bop = ast::BinaryOperator::NULL_COALESCE;
      break;
    default:
      codegen_error("Unsupported assignment operator", expr->position);
      return nullptr;
  }

  llvm::Value* result = apply_binary_op(lhs, rhs, bop, expr->position);
  if (!result)
    return nullptr;

  create_store(result, dst);
  return result;
}

llvm::Value* LLVMCodeGenerator::generate_lvalue(ast::Expression* expr) {
  if (!expr) {
    return nullptr;
  }

  if (auto* ident = dynamic_cast<ast::IdentifierNode*>(expr)) {
    auto it = named_values_.find(ident->name);
    if (it == named_values_.end() && ident->name.find("::") != std::string::npos) {
      std::string mangled = mangle_qualified_name(ident->name);
      if (mangled != ident->name) {
        it = named_values_.find(mangled);
      }
    }
    if (it == named_values_.end()) {
      codegen_error("Undefined variable: " + ident->name, ident->position);
      return nullptr;
    }
    return it->second;
  }

  if (auto* mem = dynamic_cast<ast::MemberAccessNode*>(expr)) {
    llvm::Value* obj_ptr = generate_lvalue(mem->object.get());
    if (!obj_ptr) {
      // If object expression is not an lvalue, we still might have a pointer value
      obj_ptr = generate_expression(mem->object.get());
    }
    if (!obj_ptr) {
      return nullptr;
    }

    llvm::Type* obj_type = obj_ptr->getType();
    if (obj_type->isPointerTy()) {
      obj_type = get_pointee_type(obj_ptr);
    }

     // If the lvalue is storage for a pointer (e.g., &Buffer param), load once to
     // get the actual base pointer.
     if (obj_type && obj_type->isPointerTy()) {
       llvm::Value* loaded_ptr = create_load_with_type(obj_ptr, obj_type, "deref_ptr");
       if (loaded_ptr && loaded_ptr->getType()->isPointerTy()) {
         if (auto* id = dynamic_cast<ast::IdentifierNode*>(mem->object.get())) {
           auto itp = named_pointer_pointee_types_.find(id->name);
           if (itp != named_pointer_pointee_types_.end() && itp->second) {
             track_value_type(loaded_ptr, itp->second);
           }
         }
         obj_ptr = loaded_ptr;
         obj_type = get_pointee_type(obj_ptr);
       }
     }

    if (!obj_type || !obj_type->isStructTy()) {
      codegen_error("Member access on non-struct type", mem->position);
      return nullptr;
    }

    auto* struct_type = llvm::cast<llvm::StructType>(obj_type);
    std::string struct_name = struct_type->getName().str();
    if (struct_name.find("struct.") == 0) {
      struct_name = struct_name.substr(7);
    }
    if (struct_name.find("class.") == 0) {
      struct_name = struct_name.substr(6);
    }

    auto class_it = class_member_indices_.find(struct_name);
    if (class_it == class_member_indices_.end()) {
      codegen_error("Unknown struct type for member access", mem->position);
      return nullptr;
    }
    auto member_it = class_it->second.find(mem->member);
    if (member_it == class_it->second.end()) {
      codegen_error("Unknown member '" + mem->member + "' in struct '" +
                        struct_name + "'",
                    mem->position);
      return nullptr;
    }
    unsigned member_index = member_it->second;

    std::vector<llvm::Value*> indices;
    indices.push_back(llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
    indices.push_back(
        llvm::ConstantInt::get(type_converter_->get_i32_type(), member_index));

    llvm::Value* gep =
        builder_->CreateGEP(struct_type, obj_ptr, indices, "member_ptr");

    auto pointee_it = class_member_pointee_types_.find(struct_name);
    if (pointee_it != class_member_pointee_types_.end()) {
      auto ft_it = pointee_it->second.find(mem->member);
      if (ft_it != pointee_it->second.end()) {
        track_value_type(gep, ft_it->second);
      }
    }
    return gep;
  }

  if (auto* idx = dynamic_cast<ast::IndexAccessNode*>(expr)) {
    llvm::Value* array = generate_expression(idx->object.get());
    llvm::Value* index = generate_expression(idx->index.get());
    if (!array || !index) {
      return nullptr;
    }

    llvm::Type* array_type = array->getType();
    llvm::Type* element_type = nullptr;

    if (array_type->isPointerTy()) {
      element_type = get_pointee_type(array);
    }

    if (element_type) {
      llvm::Value* element_ptr =
          builder_->CreateGEP(element_type, array, index, "ptr_elem");
      track_value_type(element_ptr, element_type);
      return element_ptr;
    }

    // Fallback to original index_access logic if needed
    return nullptr;
  }

  return nullptr;
}

llvm::Value* LLVMCodeGenerator::generate_call(ast::CallNode* expr) {
  if (!expr)
    return nullptr;

  // Handle member-method style calls like buffer.size.to_string()
  if (auto* member = dynamic_cast<ast::MemberAccessNode*>(expr->callee.get())) {
    if (member->member == "to_string") {
      // Treat as pseudo-method: only support int.to_string() for now
      llvm::Value* receiver = generate_expression(member->object.get());
      if (!receiver) {
        return nullptr;
      }

      if (!receiver->getType()->isIntegerTy()) {
        codegen_error("to_string() is only supported for integer values",
                      expr->position);
        return nullptr;
      }

      llvm::Function* itos = get_int_to_string_function();
      llvm::Value* as_i64 = receiver;
      if (receiver->getType()->getIntegerBitWidth() != 64) {
        as_i64 = builder_->CreateSExt(receiver, type_converter_->get_i64_type(),
                                      "sext_i64");
      }
      return builder_->CreateCall(itos, {as_i64}, "int_to_string");
    }

    // Generic user-class method dispatch: obj.method(args)
    llvm::Value* obj_ptr = generate_lvalue(member->object.get());
    if (!obj_ptr) {
      llvm::Value* obj_val = generate_expression(member->object.get());
      if (!obj_val) {
        return nullptr;
      }
      llvm::AllocaInst* temp =
          create_entry_block_alloca(obj_val->getType(), "method_receiver");
      create_store(obj_val, temp);
      track_value_type(temp, obj_val->getType());
      obj_ptr = temp;
    }

    llvm::Type* struct_type = get_pointee_type(obj_ptr);
    if (struct_type && struct_type->isStructTy()) {
      std::string struct_name = llvm::cast<llvm::StructType>(struct_type)->getName().str();
      if (struct_name.find("class.") == 0) {
        struct_name = struct_name.substr(6);
      }
      if (class_member_indices_.find(struct_name) != class_member_indices_.end()) {
        std::string method_mangled =
            mangle_qualified_name(struct_name + "::" + member->member);
        auto m_it = functions_.find(method_mangled);
        if (m_it == functions_.end()) {
          codegen_error("Undefined method '" + member->member + "' on '" +
                            struct_name + "'",
                        expr->position);
          return nullptr;
        }
        llvm::Function* method = m_it->second;

        std::vector<llvm::Value*> args;
        const bool passes_this =
            (!method->isDeclaration() || method->arg_size() > 0) &&
            method->arg_size() == expr->arguments.size() + 1;
        if (passes_this) {
          args.push_back(obj_ptr);
        }
        for (auto& arg : expr->arguments) {
          llvm::Value* arg_val = generate_expression(arg.value.get());
          if (!arg_val)
            return nullptr;
          args.push_back(arg_val);
        }
        if (method->arg_size() != args.size()) {
          codegen_error("Method '" + member->member + "' expects " +
                            std::to_string(method->arg_size()) +
                            " argument(s) but got " +
                            std::to_string(args.size()),
                        expr->position);
          return nullptr;
        }
        return builder_->CreateCall(method, args,
                                    method->getReturnType()->isVoidTy() ? ""
                                                                        : "call");
      }
    }

    codegen_error("Method call is only supported on class/struct values",
                  expr->position);
    return nullptr;
  }

  auto* callee_ident = dynamic_cast<ast::IdentifierNode*>(expr->callee.get());
  if (!callee_ident) {
    codegen_error("Invalid function call", expr->position);
    return nullptr;
  }

  // Struct literal: TypeName { ... } is parsed as Call(TypeName, [ObjectLiteral])
  if (expr->arguments.size() == 1) {
    if (auto* obj_lit = dynamic_cast<ast::ObjectLiteralNode*>(expr->arguments[0].value.get())) {
      auto class_it = classes_.find(callee_ident->name);
      if (class_it != classes_.end()) {
        llvm::StructType* st = class_it->second;
        if (!st || st->isOpaque()) {
          // Ensure definition exists
          if (symbols_) {
            auto* sym = const_cast<semantic::SymbolTable*>(symbols_)->lookup(callee_ident->name);
            (void)sym;
          }
        }

        llvm::AllocaInst* alloca = create_entry_block_alloca(st, "lit." + callee_ident->name);
        track_value_type(alloca, st);

        // Initialize fields from object literal
        std::string struct_name = callee_ident->name;
        auto idx_it = class_member_indices_.find(struct_name);
        if (idx_it == class_member_indices_.end()) {
          codegen_error("Unknown struct type for literal: " + struct_name, expr->position);
          return nullptr;
        }

        for (const auto& prop : obj_lit->properties) {
          auto mi = idx_it->second.find(prop.key);
          if (mi == idx_it->second.end()) {
            codegen_error("Unknown field '" + prop.key + "' in struct '" + struct_name + "'",
                          expr->position);
            return nullptr;
          }
          unsigned field_index = mi->second;

          llvm::Value* field_val = generate_expression(prop.value.get());
          if (!field_val) {
            return nullptr;
          }

          std::vector<llvm::Value*> indices;
          indices.push_back(llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
          indices.push_back(llvm::ConstantInt::get(type_converter_->get_i32_type(), field_index));
          llvm::Value* field_ptr = builder_->CreateGEP(st, alloca, indices, "field_ptr");

          auto pt_it = class_member_pointee_types_.find(struct_name);
          if (pt_it != class_member_pointee_types_.end()) {
            auto ft_it = pt_it->second.find(prop.key);
            if (ft_it != pt_it->second.end()) {
              track_value_type(field_ptr, ft_it->second);
            }
          }
          create_store(field_val, field_ptr);
        }

        // Load aggregate value
        return create_load_with_type(alloca, st, "struct_lit");
      }
    }
  }

  // allocate_array(size) builtin -> sivert_array_new(sizeof(int), count)
  if (callee_ident->name == "allocate_array") {
    if (expr->arguments.size() != 1) {
      codegen_error("allocate_array expects 1 argument", expr->position);
      return nullptr;
    }
    llvm::Value* count = generate_expression(expr->arguments[0].value.get());
    if (!count) {
      return nullptr;
    }
    if (!count->getType()->isIntegerTy(64)) {
      count = builder_->CreateSExt(count, type_converter_->get_i64_type(), "count_i64");
    }

    llvm::Function* array_new = get_array_new_function();
    llvm::Value* elem_size = llvm::ConstantInt::get(type_converter_->get_i64_type(), 4);
    llvm::Value* ptr = builder_->CreateCall(array_new, {elem_size, count}, "array_new");
    track_value_type(ptr, type_converter_->get_i32_type());
    return ptr;
  }

  auto it = functions_.find(callee_ident->name);
  if (it == functions_.end()) {
    codegen_error("Undefined function: " + callee_ident->name, expr->position);
    return nullptr;
  }

  llvm::Function* callee = it->second;

  // Get the callee's function type to perform argument type conversion
  llvm::FunctionType* callee_type = callee->getFunctionType();
  unsigned num_params = callee_type->getNumParams();

  std::vector<llvm::Value*> args;
  for (size_t i = 0; i < expr->arguments.size(); ++i) {
    llvm::Value* arg_val = generate_expression(expr->arguments[i].value.get());
    if (!arg_val)
      return nullptr;

    // Perform type conversion if needed
    if (i < num_params) {
      llvm::Type* expected_type = callee_type->getParamType(i);
      llvm::Type* actual_type = arg_val->getType();

      if (actual_type != expected_type) {
        // Insert implicit type conversion
        arg_val = convert_type(arg_val, actual_type, expected_type, expr->position);
        if (!arg_val)
          return nullptr;
      }
    }

    args.push_back(arg_val);
  }

  return builder_->CreateCall(callee, args,
                              callee->getReturnType()->isVoidTy() ? ""
                                                                  : "call");
}

llvm::Value* LLVMCodeGenerator::generate_member_access(
    ast::MemberAccessNode* expr) {
  if (!expr)
    return nullptr;

  // Prefer an lvalue pointer for member access (needed for GEP).
  llvm::Value* object_ptr = generate_lvalue(expr->object.get());
  if (!object_ptr) {
    object_ptr = generate_expression(expr->object.get());
  }
  if (!object_ptr) {
    return nullptr;
  }

  llvm::Type* obj_type = nullptr;
  if (object_ptr->getType()->isPointerTy()) {
    obj_type = get_pointee_type(object_ptr);
  }

  // If the object is a reference stored in an alloca, load once.
  if (obj_type && obj_type->isPointerTy()) {
    llvm::Value* loaded_ptr = create_load_with_type(object_ptr, obj_type, "deref_ptr");
    if (loaded_ptr && loaded_ptr->getType()->isPointerTy()) {
      if (auto* id = dynamic_cast<ast::IdentifierNode*>(expr->object.get())) {
        auto itp = named_pointer_pointee_types_.find(id->name);
        if (itp != named_pointer_pointee_types_.end() && itp->second) {
          track_value_type(loaded_ptr, itp->second);
        } else if (symbols_ && types_) {
          // Fallback for globals
          auto* sym = const_cast<semantic::SymbolTable*>(symbols_)->lookup(id->name);
          if (sym && !sym->type_name.empty()) {
            auto sem_type = const_cast<semantic::types::TypeRegistry*>(types_)->get(sym->type_name);
            if (sem_type && sem_type->kind == semantic::types::TypeKind::REFERENCE) {
              auto* rt = static_cast<semantic::types::ReferenceType*>(sem_type.get());
              if (rt && rt->referenced_type) {
                llvm::Type* pointee = get_llvm_type(rt->referenced_type);
                if (pointee) {
                  track_value_type(loaded_ptr, pointee);
                }
              }
            }
          }
        }
      }

      object_ptr = loaded_ptr;
      obj_type = get_pointee_type(object_ptr);
    }
  }

  if (!obj_type || !obj_type->isStructTy()) {
    codegen_error("Member access on non-struct type", expr->position);
    return nullptr;
  }

  auto* struct_type = llvm::cast<llvm::StructType>(obj_type);

  // Look up actual member index
  unsigned member_index = 0;
  std::string struct_name = struct_type->getName().str();

  // Remove "class." prefix if present
  if (struct_name.find("class.") == 0) {
    struct_name = struct_name.substr(6);
  }

  // Remove "struct." prefix if present
  if (struct_name.find("struct.") == 0) {
    struct_name = struct_name.substr(7);
  }

  // Find member index in our mapping
  auto class_it = class_member_indices_.find(struct_name);
  if (class_it != class_member_indices_.end()) {
    auto member_it = class_it->second.find(expr->member);
    if (member_it != class_it->second.end()) {
      member_index = member_it->second;
    } else {
      codegen_error("Unknown member '" + expr->member + "' in struct '" +
                        struct_name + "'",
                    expr->position);
      return nullptr;
    }
  } else {
    // Fallback: struct not in our mapping
    // This can happen for external structs or forward declarations
    member_index = 0;

    // Emit warning in debug mode
    if (options_.debug_info) {
      std::cerr << "Warning: Could not determine member index for '"
                << expr->member << "' in struct '" << struct_name
                << "' (not in class mapping), using index 0 as fallback\n";
    }
  }

  std::vector<llvm::Value*> indices;
  indices.push_back(llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
  indices.push_back(
      llvm::ConstantInt::get(type_converter_->get_i32_type(), member_index));

  llvm::Value* member_ptr =
      builder_->CreateGEP(struct_type, object_ptr, indices, "member_ptr");
  // Track member pointee type when known
  {
    auto pointee_it = class_member_pointee_types_.find(struct_name);
    if (pointee_it != class_member_pointee_types_.end()) {
      auto ft_it = pointee_it->second.find(expr->member);
      if (ft_it != pointee_it->second.end()) {
        track_value_type(member_ptr, ft_it->second);
      }
    }
  }

  llvm::Value* loaded_member = create_load(member_ptr, expr->member);
  if (!loaded_member) {
    return nullptr;
  }

  // If this member is a pointer (e.g., int[] field), track its element pointee type
  // using semantic class/struct field info.
  if (loaded_member->getType()->isPointerTy() && types_) {
    auto sem_cls = const_cast<semantic::types::TypeRegistry*>(types_)->get(struct_name);
    if (sem_cls && sem_cls->kind == semantic::types::TypeKind::CLASS) {
      auto* cls = static_cast<semantic::types::ClassType*>(sem_cls.get());
      if (cls) {
        auto* mem = cls->find_member(expr->member);
        if (mem && mem->type) {
          if (mem->type->kind == semantic::types::TypeKind::ARRAY) {
            auto* at = static_cast<semantic::types::ArrayType*>(mem->type.get());
            if (at && at->element) {
              llvm::Type* elem = get_llvm_type(at->element);
              if (elem) {
                track_value_type(loaded_member, elem);
              }
            }
          } else if (mem->type->kind == semantic::types::TypeKind::REFERENCE) {
            auto* rt = static_cast<semantic::types::ReferenceType*>(mem->type.get());
            if (rt && rt->referenced_type) {
              llvm::Type* pointee = get_llvm_type(rt->referenced_type);
              if (pointee) {
                track_value_type(loaded_member, pointee);
              }
            }
          }
        }
      }
    }
  }

  return loaded_member;
}

llvm::Value* LLVMCodeGenerator::generate_index_access(
    ast::IndexAccessNode* expr) {
  if (!expr)
    return nullptr;

  llvm::Value* array = generate_expression(expr->object.get());
  llvm::Value* index = generate_expression(expr->index.get());
  if (!array || !index)
    return nullptr;

  llvm::Type* t = array->getType();
  llvm::Value* element_ptr = nullptr;
  llvm::Type* element_type = nullptr;

  if (t->isPointerTy()) {
    // Pointer-to-element indexing (e.g., int[])
    element_type = get_pointee_type(array);
    if (!element_type) {
      codegen_error(
          "Cannot determine element type for pointer indexing (type not tracked)",
          expr->position);
      return nullptr;
    }
    element_ptr = builder_->CreateGEP(element_type, array, index, "ptr_elem");
    track_value_type(element_ptr, element_type);
    return create_load_with_type(element_ptr, element_type, "array_elem");
  }

  if (t->isArrayTy()) {
    element_type = t->getArrayElementType();
    std::vector<llvm::Value*> indices;
    indices.push_back(llvm::ConstantInt::get(type_converter_->get_i32_type(), 0));
    indices.push_back(index);
    element_ptr = builder_->CreateGEP(t, array, indices, "array_elem_ptr");
    track_value_type(element_ptr, element_type);
    return create_load_with_type(element_ptr, element_type, "array_elem");
  }

  codegen_error("Index access on non-array/non-pointer type", expr->position);
  return nullptr;
}

llvm::Value* LLVMCodeGenerator::generate_identifier(ast::IdentifierNode* expr) {
  if (!expr)
    return nullptr;

  auto it = named_values_.find(expr->name);
  if (it == named_values_.end() && expr->name.find("::") != std::string::npos) {
    std::string mangled = mangle_qualified_name(expr->name);
    if (mangled != expr->name) {
      it = named_values_.find(mangled);
    }
  }
  if (it == named_values_.end()) {
    codegen_error("Undefined variable: " + expr->name, expr->position);
    return nullptr;
  }

  llvm::Value* loaded = create_load(it->second, expr->name);
  if (!loaded) {
    return nullptr;
  }

  // If we loaded a pointer value, try to track what it points to using semantic type info.
  if (loaded->getType()->isPointerTy()) {
    auto itp = named_pointer_pointee_types_.find(expr->name);
    if (itp != named_pointer_pointee_types_.end() && itp->second) {
      track_value_type(loaded, itp->second);
    } else if (symbols_ && types_) {
      // Best-effort fallback for globals
      auto* sym = const_cast<semantic::SymbolTable*>(symbols_)->lookup(expr->name);
      if (sym && !sym->type_name.empty()) {
        auto sem_type = const_cast<semantic::types::TypeRegistry*>(types_)->get(sym->type_name);
        if (sem_type) {
          if (sem_type->kind == semantic::types::TypeKind::REFERENCE) {
            auto* rt = static_cast<semantic::types::ReferenceType*>(sem_type.get());
            if (rt && rt->referenced_type) {
              llvm::Type* pointee = get_llvm_type(rt->referenced_type);
              if (pointee) {
                track_value_type(loaded, pointee);
              }
            }
          } else if (sem_type->kind == semantic::types::TypeKind::ARRAY) {
            auto* at = static_cast<semantic::types::ArrayType*>(sem_type.get());
            if (at && at->element) {
              llvm::Type* elem = get_llvm_type(at->element);
              if (elem) {
                track_value_type(loaded, elem);
              }
            }
          }
        }
      }
    }
  }

  return loaded;
}

llvm::Value* LLVMCodeGenerator::generate_integer_literal(
    ast::IntegerLiteralNode* expr) {
  if (!expr)
    return nullptr;
  return LLVMValueHelper::create_const_int(context_, expr->value);
}

llvm::Value* LLVMCodeGenerator::generate_float_literal(
    ast::FloatLiteralNode* expr) {
  if (!expr)
    return nullptr;
  return LLVMValueHelper::create_const_float(context_, expr->value);
}

llvm::Value* LLVMCodeGenerator::generate_string_literal(
    ast::StringLiteralNode* expr) {
  if (!expr)
    return nullptr;
  return LLVMValueHelper::create_const_string(*builder_, expr->value);
}

llvm::Value* LLVMCodeGenerator::generate_boolean_literal(
    ast::BooleanLiteralNode* expr) {
  if (!expr)
    return nullptr;
  return LLVMValueHelper::create_const_bool(context_, expr->value);
}

llvm::Value* LLVMCodeGenerator::generate_null_literal(
    ast::NullLiteralNode* expr) {
  if (!expr)
    return nullptr;
  return llvm::ConstantPointerNull::get(llvm::PointerType::get(context_, 0));
}

llvm::Value* LLVMCodeGenerator::generate_ternary(ast::TernaryNode* expr) {
  if (!expr || !expr->condition || !expr->true_expr || !expr->false_expr) {
    codegen_error("Invalid ternary expression", expr ? expr->position
                                                     : Position());
    return nullptr;
  }

  llvm::Value* cond = generate_expression(expr->condition.get());
  if (!cond)
    return nullptr;
  if (!cond->getType()->isIntegerTy(1)) {
    cond = builder_->CreateICmpNE(
        cond, llvm::ConstantInt::get(cond->getType(), 0), "ternary_cond");
  }

  llvm::Function* fn = current_function_;
  llvm::BasicBlock* then_bb = create_basic_block("ternary.true", fn);
  llvm::BasicBlock* else_bb = create_basic_block("ternary.false", fn);
  llvm::BasicBlock* merge_bb = create_basic_block("ternary.end", fn);

  builder_->CreateCondBr(cond, then_bb, else_bb);

  builder_->SetInsertPoint(then_bb);
  llvm::Value* true_val = generate_expression(expr->true_expr.get());
  if (!true_val)
    return nullptr;
  builder_->CreateBr(merge_bb);

  builder_->SetInsertPoint(else_bb);
  llvm::Value* false_val = generate_expression(expr->false_expr.get());
  if (!false_val)
    return nullptr;
  builder_->CreateBr(merge_bb);

  // Promote both results to a common numeric type before the PHI.
  if (true_val->getType() != false_val->getType()) {
    if (true_val->getType()->isPointerTy() ||
        false_val->getType()->isPointerTy()) {
      codegen_error(
          "Ternary branches must have the same type (no pointer/int mixing)",
          expr->position);
      return nullptr;
    }
    true_val = LLVMValueHelper::promote_numeric(*builder_, true_val, false_val);
    false_val = LLVMValueHelper::promote_numeric(*builder_, false_val,
                                                 true_val);
  }

  builder_->SetInsertPoint(merge_bb);
  llvm::PHINode* phi = builder_->CreatePHI(true_val->getType(), 2, "ternary");
  phi->addIncoming(true_val, then_bb);
  phi->addIncoming(false_val, else_bb);
  return phi;
}

llvm::Value* LLVMCodeGenerator::generate_array_literal(
    ast::ArrayLiteralNode* expr) {
  if (!expr || expr->elements.empty())
    return nullptr;

  // Single pass: build all elements once, promote them to a common type, and
  // emit into a freshly allocated array. All-constants still fold into a
  // constant global/store without evaluating elements twice.
  size_t n = expr->elements.size();
  std::vector<llvm::Value*> values;
  values.reserve(n);
  for (auto& elem : expr->elements) {
    llvm::Value* v = generate_expression(elem.get());
    if (!v)
      return nullptr;
    values.push_back(v);
  }

  llvm::Type* element_type = values[0]->getType();
  for (size_t i = 1; i < n; ++i) {
    llvm::Type* t = values[i]->getType();
    if (t == element_type)
      continue;
    if (t->isFloatingPointTy() || element_type->isFloatingPointTy()) {
      element_type = llvm::Type::getDoubleTy(context_);
      break;
    }
    if (t->isIntegerTy() && element_type->isIntegerTy()) {
      if (t->getIntegerBitWidth() >
          element_type->getIntegerBitWidth()) {
        element_type = t;
      }
      continue;
    }
    codegen_error("Array literal elements must share a common type",
                  expr->position);
    return nullptr;
  }
  if (values[0]->getType() != element_type) {
    llvm::Value* rhs_zero = nullptr;
    if (element_type->isIntegerTy()) {
      rhs_zero = llvm::ConstantInt::get(element_type, 0);
    } else {
      rhs_zero = llvm::ConstantFP::get(
          element_type, llvm::APFloat(0.0));
    }
    for (auto& v : values) {
      if (v->getType() == element_type)
        continue;
      v = LLVMValueHelper::promote_numeric(*builder_, v, rhs_zero);
    }
  }

  bool all_const = true;
  for (auto& v : values) {
    if (!llvm::dyn_cast<llvm::Constant>(v)) {
      all_const = false;
      break;
    }
  }

  llvm::ArrayType* array_type = llvm::ArrayType::get(element_type, n);
  llvm::AllocaInst* array_alloca =
      create_entry_block_alloca(array_type, "array_lit");

  if (all_const) {
    std::vector<llvm::Constant*> const_values;
    const_values.reserve(n);
    for (auto& v : values) {
      const_values.push_back(llvm::cast<llvm::Constant>(v));
    }
    llvm::Constant* const_array =
        llvm::ConstantArray::get(array_type, const_values);
    create_store(const_array, array_alloca);
  } else {
    for (size_t i = 0; i < n; ++i) {
      llvm::Value* elem_ptr = builder_->CreateGEP(
          array_type, array_alloca,
          {llvm::ConstantInt::get(type_converter_->get_i32_type(), 0),
           llvm::ConstantInt::get(type_converter_->get_i32_type(), i)},
          "array_elem_ptr");
      create_store(values[i], elem_ptr);
    }
  }

  return array_alloca;
}

// ============================================================================
// Memory Management
// ============================================================================

void LLVMCodeGenerator::generate_memory_management(ast::ASTNode* node) {
  if (!node || !ownership_)
    return;
  // Memory management based on ownership analysis
  // Destructor calls are generated at scope exit
  // Move semantics handled in assignments
}

void LLVMCodeGenerator::generate_destructor_call(const std::string& var_name) {
  auto it = named_values_.find(var_name);
  if (it == named_values_.end())
    return;

  llvm::Value* var_ptr = it->second;
  llvm::Type* var_type = var_ptr->getType();

  if (var_type->isPointerTy()) {
    // Retrieve pointee type from tracking system
    var_type = get_pointee_type(var_ptr);
    if (!var_type) {
      report_error(
          "Cannot determine type for destructor call (type not tracked)");
      return;
    }
  }

  if (var_type->isStructTy()) {
    auto* struct_type = llvm::cast<llvm::StructType>(var_type);
    std::string struct_name = struct_type->getName().str();
    if (struct_name.find("class.") == 0) {
      struct_name = struct_name.substr(6);
    } else if (struct_name.find("struct.") == 0) {
      struct_name = struct_name.substr(7);
    } else if (struct_name.find("enum.") == 0) {
      struct_name = struct_name.substr(5);
    }
    auto dtor_it = class_destructors_.find(struct_name);
    if (dtor_it != class_destructors_.end() && dtor_it->second) {
      builder_->CreateCall(dtor_it->second, {var_ptr});
    }
  }

  // Free heap-allocated memory
  if (ownership_ && ownership_->is_heap_allocated(var_name)) {
    llvm::Function* free_func = get_free_function();
    llvm::Value* void_ptr =
        builder_->CreateBitCast(var_ptr, type_converter_->get_ptr_type());
    builder_->CreateCall(free_func, {void_ptr});
    stats_.optimizations_applied++;
  }
}

void LLVMCodeGenerator::generate_move_semantics(const std::string& from,
                                                const std::string& to) {
  auto from_it = named_values_.find(from);
  auto to_it = named_values_.find(to);
  if (from_it == named_values_.end() || to_it == named_values_.end())
    return;

  llvm::Value* from_ptr = from_it->second;
  llvm::Value* to_ptr = to_it->second;
  llvm::Value* value = create_load(from_ptr, from + "_moved");
  create_store(value, to_ptr);

  llvm::Value* null_value = llvm::Constant::getNullValue(value->getType());
  create_store(null_value, from_ptr);
  stats_.moves_generated++;
}

void LLVMCodeGenerator::generate_borrow_check(const std::string& var_name) {
  if (!ownership_ || !options_.debug_info)
    return;
  auto it = named_values_.find(var_name);
  if (it == named_values_.end())
    return;

  llvm::Value* var_ptr = it->second;
  llvm::Value* loaded = create_load(var_ptr, var_name + "_check");

  if (loaded->getType()->isPointerTy()) {
    // Check if pointer is null (for borrow checking)
    llvm::Value* is_null = builder_->CreateICmpEQ(
        loaded,
        llvm::ConstantPointerNull::get(
            llvm::cast<llvm::PointerType>(loaded->getType())),
        "is_null_check");

    // Insert runtime assertion for borrow checking
    if (options_.strict_memory_checks || options_.debug_info) {
      insert_borrow_check_assertion(loaded, is_null, var_name);
    }
    
    stats_.borrow_checks_generated++;
  }
}

void LLVMCodeGenerator::insert_borrow_check_assertion(
    llvm::Value* ptr, llvm::Value* is_null_check, const std::string& var_name) {
  // Create basic blocks for assertion logic
  llvm::BasicBlock* fail_block = create_basic_block("borrow_check_fail");
  llvm::BasicBlock* continue_block =
      create_basic_block("borrow_check_continue");

  // Branch based on null check
  builder_->CreateCondBr(is_null_check, fail_block, continue_block);

  // Fail block: Call panic with detailed error message
  builder_->SetInsertPoint(fail_block);

  // Create error message string
  std::string error_msg =
      "Borrow check failed: attempted to use moved or invalid variable '" +
      var_name + "'";

  // Create global string constant for error message (LLVM 21: use CreateGlobalString)
  llvm::Constant* error_str =
      builder_->CreateGlobalString(error_msg, "borrow_error_msg");

  // Get or declare sivert_panic function
  llvm::Function* panic_func = get_or_declare_panic_function();

  // Call panic function
  builder_->CreateCall(panic_func, {error_str});

  // Unreachable after panic
  builder_->CreateUnreachable();

  // Continue block: Normal execution
  builder_->SetInsertPoint(continue_block);

  // Optional: Insert additional runtime checks
  if (options_.strict_memory_checks) {
    insert_additional_memory_checks(ptr, var_name);
  }
}

llvm::Function* LLVMCodeGenerator::get_or_declare_panic_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* panic_func = module->getFunction("sivert_panic");

  if (!panic_func) {
    // Declare sivert_panic function: void sivert_panic(const char* message)
    llvm::FunctionType* panic_type = llvm::FunctionType::get(
        type_converter_->get_void_type(),
        {type_converter_->get_ptr_type()},  // const char*
        false);

    panic_func = llvm::Function::Create(
        panic_type, llvm::Function::ExternalLinkage, "sivert_panic", module);

    // Mark as noreturn
    panic_func->addFnAttr(llvm::Attribute::NoReturn);
  }

  return panic_func;
}

void LLVMCodeGenerator::insert_additional_memory_checks(
    llvm::Value* ptr, const std::string& var_name) {
  // Additional memory safety checks for strict mode

  // 1. Check if pointer is in valid memory range (basic bounds check)
  if (ptr->getType()->isPointerTy()) {
    // Create a simple alignment check
    llvm::Value* ptr_int =
        builder_->CreatePtrToInt(ptr, type_converter_->get_i64_type());
    llvm::Value* alignment_mask = llvm::ConstantInt::get(
        type_converter_->get_i64_type(), 7);  // 8-byte alignment
    llvm::Value* alignment_check = builder_->CreateAnd(ptr_int, alignment_mask);
    llvm::Value* is_aligned = builder_->CreateICmpEQ(
        alignment_check,
        llvm::ConstantInt::get(type_converter_->get_i64_type(), 0));

    // Create assertion for alignment
    llvm::BasicBlock* align_fail = create_basic_block("alignment_fail");
    llvm::BasicBlock* align_ok = create_basic_block("alignment_ok");

    builder_->CreateCondBr(is_aligned, align_ok, align_fail);

    // Alignment failure
    builder_->SetInsertPoint(align_fail);
    std::string align_error =
        "Memory alignment error for variable '" + var_name + "'";
    llvm::Constant* align_str =
        builder_->CreateGlobalString(align_error, "align_error_msg");
    builder_->CreateCall(get_or_declare_panic_function(), {align_str});
    builder_->CreateUnreachable();

    // Continue with aligned pointer
    builder_->SetInsertPoint(align_ok);
  }

  // 2. Optional: Add use-after-free detection (would require runtime metadata)
  // This could be enhanced with shadow memory or similar techniques

  stats_.borrow_checks_generated++;
}

// ============================================================================
// Helper Methods
// ============================================================================

llvm::AllocaInst* LLVMCodeGenerator::create_entry_block_alloca(
    llvm::Type* type, const std::string& name) {
  if (!current_function_)
    return nullptr;
  return LLVMFunctionHelper::create_entry_block_alloca(current_function_, type,
                                                       name);
}

llvm::Value* LLVMCodeGenerator::create_load(llvm::Value* ptr,
                                            const std::string& name) {
  // Opaque pointers - retrieve tracked type
  llvm::Type* element_type = get_pointee_type(ptr);
  if (!element_type) {
    // Last resort for allocas: the allocated type IS the type being stored.
    if (auto* alloca = llvm::dyn_cast<llvm::AllocaInst>(ptr)) {
      element_type = alloca->getAllocatedType();
    }
  }
  if (!element_type) {
    // Never guess i32: a wrong-typed load silently corrupts data with opaque
    // pointers. Reject loudly instead.
    codegen_error(
        "Cannot determine pointee type for load (type not tracked)",
        Position());
    return nullptr;
  }
  return builder_->CreateLoad(element_type, ptr, name);
}

llvm::Value* LLVMCodeGenerator::create_load_with_type(llvm::Value* ptr,
                                                      llvm::Type* element_type,
                                                      const std::string& name) {
  return builder_->CreateLoad(element_type, ptr, name);
}

void LLVMCodeGenerator::create_store(llvm::Value* value, llvm::Value* ptr) {
  builder_->CreateStore(value, ptr);
}

llvm::BasicBlock* LLVMCodeGenerator::create_basic_block(const std::string& name,
                                                        llvm::Function* func) {
  if (!func)
    func = current_function_;
  return llvm::BasicBlock::Create(context_, name, func);
}

// ============================================================================
// LLVM 21: Opaque Pointer Type Tracking
// ============================================================================

void LLVMCodeGenerator::track_value_type(llvm::Value* value, llvm::Type* type) {
  if (value && type) {
    value_types_[value] = type;
  }
}

llvm::Type* LLVMCodeGenerator::get_pointee_type(llvm::Value* ptr) {
  if (!ptr || !ptr->getType()->isPointerTy()) {
    return nullptr;
  }

  // Check runtime tracking first
  auto it = value_types_.find(ptr);
  if (it != value_types_.end()) {
    return it->second;
  }

  // Check named values
  for (const auto& [name, value] : named_values_) {
    if (value == ptr) {
      auto type_it = named_value_types_.find(name);
      if (type_it != named_value_types_.end()) {
        return type_it->second;
      }
      break;
    }
  }

  // Last resort: try to infer from allocation
  if (auto* alloca = llvm::dyn_cast<llvm::AllocaInst>(ptr)) {
    return alloca->getAllocatedType();
  }

  return nullptr;  // Type not tracked
}

llvm::Type* LLVMCodeGenerator::get_llvm_type(
    const std::shared_ptr<semantic::types::Type>& type) {
  if (!type) {
    return type_converter_->get_void_type();
  }

  // Map semantic class/struct types to concrete LLVM struct types when available.
  if (type->kind == semantic::types::TypeKind::CLASS) {
    auto it = classes_.find(type->name);
    if (it != classes_.end() && it->second) {
      return it->second;
    }
  }

  return type_converter_->convert(type);
}

std::shared_ptr<semantic::types::Type> LLVMCodeGenerator::resolve_ast_type(
    ast::TypeNode* type_node) {
  if (!type_node || !types_) {
    return nullptr;
  }

  // Try to get type name and look it up in the type registry
  std::string type_name = get_type_name_from_node(type_node);
  if (type_name.empty()) {
    return nullptr;
  }

  return const_cast<semantic::types::TypeRegistry*>(types_)->get(type_name);
}

std::string LLVMCodeGenerator::get_type_name_from_node(
    ast::TypeNode* type_node) {
  if (!type_node) {
    return "";
  }

  // Prefer concrete type node data
  if (auto* simple = dynamic_cast<ast::SimpleTypeNode*>(type_node)) {
    return simple->name;
  }
  if (auto* tref = dynamic_cast<ast::TypeReferenceNode*>(type_node)) {
    return tref->name;
  }
  if (auto* arr = dynamic_cast<ast::ArrayTypeNode*>(type_node)) {
    std::string elem = arr->element_type ? get_type_name_from_node(arr->element_type.get()) : "";
    if (!elem.empty()) {
      return elem + "[]";
    }
    return "int[]";
  }
  if (auto* opt = dynamic_cast<ast::OptionalTypeNode*>(type_node)) {
    std::string base = opt->base_type ? get_type_name_from_node(opt->base_type.get()) : "";
    if (!base.empty()) {
      return base + "?";
    }
    return "void?";
  }
  if (auto* ref = dynamic_cast<ast::ReferenceTypeNode*>(type_node)) {
    std::string base = ref->referenced_type ? get_type_name_from_node(ref->referenced_type.get()) : "";
    if (!base.empty()) {
      return std::string(ref->is_mutable ? "&mut " : "&") + base;
    }
    return ref->is_mutable ? "&mut void" : "&void";
  }

  // Fallback: try to extract from to_string()
  std::string str = type_node->to_string();
  if (str.find("Type(") == 0) {
    size_t start = str.find('(');
    size_t end = str.find(')');
    if (start != std::string::npos && end != std::string::npos && end > start) {
      return str.substr(start + 1, end - start - 1);
    }
  }

  return "";
}

llvm::Value* LLVMCodeGenerator::convert_type(llvm::Value* value, llvm::Type* from_type, llvm::Type* to_type, const Position& pos) {
  if (!value || from_type == to_type) {
    return value;
  }

  // Integer to integer conversions
  if (from_type->isIntegerTy() && to_type->isIntegerTy()) {
    unsigned from_width = from_type->getIntegerBitWidth();
    unsigned to_width = to_type->getIntegerBitWidth();

    if (from_width < to_width) {
      // Sign extend
      return builder_->CreateSExt(value, to_type, "sext");
    } else if (from_width > to_width) {
      // Truncate
      return builder_->CreateTrunc(value, to_type, "trunc");
    }
    return value;
  }

  // Float to float conversions
  if (from_type->isFloatingPointTy() && to_type->isFloatingPointTy()) {
    if (from_type->isDoubleTy() && to_type->isFloatTy()) {
      return builder_->CreateFPTrunc(value, to_type, "fptrunc");
    } else if (from_type->isFloatTy() && to_type->isDoubleTy()) {
      return builder_->CreateFPExt(value, to_type, "fpext");
    }
    return value;
  }

  // Integer to float
  if (from_type->isIntegerTy() && to_type->isFloatingPointTy()) {
    if (to_type->isFloatTy()) {
      return builder_->CreateSIToFP(value, to_type, "sitofp");
    } else {
      return builder_->CreateSIToFP(value, to_type, "sitofp");
    }
  }

  // Float to integer
  if (from_type->isFloatingPointTy() && to_type->isIntegerTy()) {
    if (from_type->isFloatTy()) {
      return builder_->CreateFPToSI(value, to_type, "fptosi");
    } else {
      return builder_->CreateFPToSI(value, to_type, "fptosi");
    }
  }

  // Pointer to pointer (bitcast)
  if (from_type->isPointerTy() && to_type->isPointerTy()) {
    return builder_->CreateBitCast(value, to_type, "bitcast");
  }

  // Integer to pointer
  if (from_type->isIntegerTy() && to_type->isPointerTy()) {
    return builder_->CreateIntToPtr(value, to_type, "inttoptr");
  }

  // Pointer to integer
  if (from_type->isPointerTy() && to_type->isIntegerTy()) {
    return builder_->CreatePtrToInt(value, to_type, "ptrtoint");
  }

  // Boolean to integer
  if (from_type->isIntegerTy(1) && to_type->isIntegerTy()) {
    return builder_->CreateZExt(value, to_type, "zext");
  }

  // Unsupported conversion
  std::string from_desc;
  llvm::raw_string_ostream from_stream(from_desc);
  from_type->print(from_stream);
  from_stream.flush();

  std::string to_desc;
  llvm::raw_string_ostream to_stream(to_desc);
  to_type->print(to_stream);
  to_stream.flush();

  codegen_error("Cannot convert from " + from_desc + " to " + to_desc, pos);
  return nullptr;
}

// ============================================================================
// Built-in Functions
// ============================================================================

void LLVMCodeGenerator::declare_builtin_functions() {
  get_printf_function();
  get_malloc_function();
  get_free_function();

  {
    auto* module = module_manager_->get_module();
    if (module) {
      if (functions_.find("tcp_listen") == functions_.end()) {
        llvm::FunctionType* ft = llvm::FunctionType::get(
            type_converter_->get_i64_type(), {type_converter_->get_i32_type()},
            false);
        llvm::Function* f = module->getFunction("sivert_tcp_listen");
        if (!f) {
          f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                                     "sivert_tcp_listen", module);
        }
        functions_["tcp_listen"] = f;
      }

      if (functions_.find("tcp_accept") == functions_.end()) {
        llvm::FunctionType* ft = llvm::FunctionType::get(
            type_converter_->get_i64_type(), {type_converter_->get_i64_type()},
            false);
        llvm::Function* f = module->getFunction("sivert_tcp_accept");
        if (!f) {
          f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                                     "sivert_tcp_accept", module);
        }
        functions_["tcp_accept"] = f;
      }

      if (functions_.find("tcp_write_string") == functions_.end()) {
        llvm::FunctionType* ft = llvm::FunctionType::get(
            type_converter_->get_i32_type(),
            {type_converter_->get_i64_type(), type_converter_->get_ptr_type()},
            false);
        llvm::Function* f = module->getFunction("sivert_tcp_write_string");
        if (!f) {
          f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                                     "sivert_tcp_write_string", module);
        }
        functions_["tcp_write_string"] = f;
      }

      if (functions_.find("tcp_close") == functions_.end()) {
        llvm::FunctionType* ft = llvm::FunctionType::get(
            type_converter_->get_void_type(), {type_converter_->get_i64_type()},
            false);
        llvm::Function* f = module->getFunction("sivert_tcp_close");
        if (!f) {
          f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                                     "sivert_tcp_close", module);
        }
        functions_["tcp_close"] = f;
      }
    }
  }

  // Language-level builtins
  {
    auto* module = module_manager_->get_module();
    if (module && functions_.find("println") == functions_.end()) {
      llvm::FunctionType* println_type = llvm::FunctionType::get(
          type_converter_->get_void_type(), {type_converter_->get_ptr_type()},
          false);

      llvm::Function* println_func = module->getFunction("println");
      if (!println_func) {
        println_func = llvm::Function::Create(
            println_type, llvm::Function::ExternalLinkage, "println", module);
      }

      functions_["println"] = println_func;

      if (println_func->empty()) {
        auto* entry = llvm::BasicBlock::Create(context_, "entry", println_func);
        llvm::IRBuilder<> b(entry);

        llvm::Function* printf_func = get_printf_function();
        llvm::Value* fmt = b.CreateGlobalString("%s\n", "println_fmt");

        llvm::Value* str_arg = nullptr;
        if (println_func->arg_size() >= 1) {
          str_arg = println_func->getArg(0);
        }
        if (!str_arg) {
          str_arg = llvm::ConstantPointerNull::get(
              llvm::cast<llvm::PointerType>(type_converter_->get_ptr_type()));
        }

        b.CreateCall(printf_func, {fmt, str_arg});
        b.CreateRetVoid();
      }
    }
  }
}

llvm::Function* LLVMCodeGenerator::get_printf_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* printf_func = module->getFunction("printf");

  if (!printf_func) {
    llvm::FunctionType* printf_type =
        llvm::FunctionType::get(type_converter_->get_i32_type(),
                                {type_converter_->get_ptr_type()}, true);

    printf_func = llvm::Function::Create(
        printf_type, llvm::Function::ExternalLinkage, "printf", module);
  }

  return printf_func;
}

llvm::Function* LLVMCodeGenerator::get_malloc_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* malloc_func = module->getFunction("malloc");

  if (!malloc_func) {
    llvm::FunctionType* malloc_type =
        llvm::FunctionType::get(type_converter_->get_ptr_type(),
                                {type_converter_->get_i64_type()}, false);

    malloc_func = llvm::Function::Create(
        malloc_type, llvm::Function::ExternalLinkage, "malloc", module);
  }

  return malloc_func;
}

llvm::Function* LLVMCodeGenerator::get_free_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* free_func = module->getFunction("free");

  if (!free_func) {
    llvm::FunctionType* free_type =
        llvm::FunctionType::get(type_converter_->get_void_type(),
                                {type_converter_->get_ptr_type()}, false);

    free_func = llvm::Function::Create(
        free_type, llvm::Function::ExternalLinkage, "free", module);
  }

  return free_func;
}

llvm::Function* LLVMCodeGenerator::get_string_concat_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* f = module->getFunction("sivert_string_concat");
  if (!f) {
    llvm::FunctionType* ft = llvm::FunctionType::get(
        type_converter_->get_ptr_type(),
        {type_converter_->get_ptr_type(), type_converter_->get_ptr_type()},
        false);
    f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                               "sivert_string_concat", module);
  }
  functions_["sivert_string_concat"] = f;
  return f;
}

llvm::Function* LLVMCodeGenerator::get_array_new_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* f = module->getFunction("sivert_array_new");
  if (!f) {
    llvm::FunctionType* ft = llvm::FunctionType::get(
        type_converter_->get_ptr_type(),
        {type_converter_->get_i64_type(), type_converter_->get_i64_type()},
        false);
    f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                               "sivert_array_new", module);
  }
  functions_["sivert_array_new"] = f;
  return f;
}

llvm::Function* LLVMCodeGenerator::get_int_to_string_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* f = module->getFunction("sivert_int_to_string");
  if (!f) {
    llvm::FunctionType* ft = llvm::FunctionType::get(
        type_converter_->get_ptr_type(), {type_converter_->get_i64_type()},
        false);
    f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                               "sivert_int_to_string", module);
  }
  functions_["sivert_int_to_string"] = f;
  return f;
}

llvm::Function* LLVMCodeGenerator::get_pow_function() {
  auto* module = module_manager_->get_module();
  llvm::Function* f = module->getFunction("llvm.pow.f64");
  if (f) {
    return f;
  }
  llvm::Type* d = llvm::Type::getDoubleTy(context_);
  llvm::FunctionType* ft =
      llvm::FunctionType::get(d, {d, d}, false);
  f = llvm::Function::Create(ft, llvm::Function::ExternalLinkage,
                             "llvm.pow.f64", module);
  f->addFnAttr(llvm::Attribute::ReadNone);
  return f;
}

std::string LLVMCodeGenerator::mangle_qualified_name(
    const std::string& qualified_name) const {
  // "Foo::bar" -> "3Foo3bar", "a::b::c" -> "1a1b1c", plain "main" -> "main"
  if (qualified_name.find("::") == std::string::npos) {
    return qualified_name;
  }
  std::string result;
  size_t start = 0;
  while (start <= qualified_name.size()) {
    size_t sep = qualified_name.find("::", start);
    std::string component =
        (sep == std::string::npos)
            ? qualified_name.substr(start)
            : qualified_name.substr(start, sep - start);
    if (!component.empty()) {
      result += std::to_string(component.size());
      result += component;
    }
    if (sep == std::string::npos) {
      break;
    }
    start = sep + 2;
  }
  return result;
}

void LLVMCodeGenerator::codegen_error(const std::string& message,
                                      const Position& pos) {
  std::string full_msg = message + " at line " + std::to_string(pos.line) +
                         ", column " + std::to_string(pos.column);
  report_error(full_msg);
}

// ============================================================================
// Enum Layout Calculation
// ============================================================================

LLVMCodeGenerator::EnumLayout LLVMCodeGenerator::calculate_enum_layout(
    const std::vector<ast::EnumVariant>& variants) {
  EnumLayout layout;
  layout.max_variant_size = 8;  // Default to pointer size
  layout.max_variant_alignment = 8;  // Default to pointer alignment

  // Calculate layout for each variant
  for (const auto& variant : variants) {
    VariantLayout var_layout;
    
    // If variant has associated types, calculate their total size
    if (!variant.associated_types.empty() || !variant.parameters.empty()) {
      // For variants with data, we need to calculate the size of all associated types
      uint64_t total_size = 0;
      uint64_t max_alignment = 1;
      
      // Calculate size from associated types
      for (const auto& assoc_type : variant.associated_types) {
        if (assoc_type) {
          auto resolved_type = resolve_ast_type(assoc_type.get());
          if (resolved_type) {
            auto llvm_type = get_llvm_type(resolved_type);
            if (llvm_type) {
              auto* module = module_manager_->get_module();
              if (module) {
                auto data_layout = module->getDataLayout();
                total_size += data_layout.getTypeAllocSize(llvm_type);
                auto align = data_layout.getABITypeAlign(llvm_type);
                max_alignment = std::max(max_alignment, 
                                        static_cast<uint64_t>(align.value()));
              }
            }
          }
        }
      }
      
      // Calculate size from parameters
      for (const auto& param : variant.parameters) {
        if (param && param->parameter_type) {
          auto resolved_type = resolve_ast_type(param->parameter_type.get());
          if (resolved_type) {
            auto llvm_type = get_llvm_type(resolved_type);
            if (llvm_type) {
              auto* module = module_manager_->get_module();
              if (module) {
                auto data_layout = module->getDataLayout();
                total_size += data_layout.getTypeAllocSize(llvm_type);
                auto align = data_layout.getABITypeAlign(llvm_type);
                max_alignment = std::max(max_alignment, 
                                        static_cast<uint64_t>(align.value()));
              }
            }
          }
        }
      }
      
      var_layout.size = total_size > 0 ? total_size : 8;
      var_layout.alignment = max_alignment > 1 ? max_alignment : 8;
    } else {
      // Unit variant (no data)
      var_layout.llvm_type = type_converter_->get_void_type();
      var_layout.size = 0;
      var_layout.alignment = 1;
    }
    
    var_layout.llvm_type = type_converter_->get_i32_type();  // Default type
    layout.variant_layouts.push_back(var_layout);
    
    // Update max size and alignment
    layout.max_variant_size = std::max(layout.max_variant_size, var_layout.size);
    layout.max_variant_alignment = std::max(layout.max_variant_alignment, var_layout.alignment);
  }

  // Ensure minimum size for alignment
  if (layout.max_variant_size == 0) {
    layout.max_variant_size = 8;
  }
  if (layout.max_variant_alignment == 0) {
    layout.max_variant_alignment = 8;
  }

  return layout;
}

llvm::Type* LLVMCodeGenerator::create_enum_payload_type(uint64_t size,
                                                        uint64_t alignment) {

  // Strategy: Create an appropriately aligned type that matches the size
  // We use arrays of primitive types to achieve the correct size and alignment

  if (size == 0) {
    // Zero-sized payload - use empty struct
    return llvm::StructType::get(context_, {});
  }

  // Choose base type based on alignment requirement
  llvm::Type* base_type = nullptr;

  if (alignment >= 16) {
    // Use <16 x i8> vector for 16-byte alignment (SIMD alignment)
    base_type =
        llvm::VectorType::get(type_converter_->get_i8_type(), 16, false);
  } else if (alignment >= 8) {
    // Use i64 for 8-byte alignment
    base_type = type_converter_->get_i64_type();
  } else if (alignment >= 4) {
    // Use i32 for 4-byte alignment
    base_type = type_converter_->get_i32_type();
  } else if (alignment >= 2) {
    // Use array of i8 for 2-byte alignment (i16 equivalent)
    base_type = llvm::ArrayType::get(type_converter_->get_i8_type(), 2);
  } else {
    // Use i8 for 1-byte alignment
    base_type = type_converter_->get_i8_type();
  }

  const llvm::DataLayout& DL = module_manager_->get_module()->getDataLayout();
  uint64_t base_size = DL.getTypeAllocSize(base_type);

  // Calculate number of base_type elements needed
  uint64_t num_elements = (size + base_size - 1) / base_size;

  llvm::Type* payload_type;

  if (num_elements == 1) {
    // Single element - use base type directly
    payload_type = base_type;
  } else {
    // Multiple elements - use array
    payload_type = llvm::ArrayType::get(base_type, num_elements);
  }

  // Verify the alignment is correct
  uint64_t actual_align = DL.getABITypeAlign(payload_type).value();
  if (actual_align < alignment) {
    // Wrap in a struct with explicit alignment if needed
    // This ensures proper alignment even if the array doesn't provide it
    std::vector<llvm::Type*> wrapper_fields = {payload_type};
    llvm::StructType* wrapper = llvm::StructType::get(context_, wrapper_fields);

    // Note: In LLVM 21, you may need to set alignment through attributes
    // or rely on the DataLayout for natural alignment
    payload_type = wrapper;
  }

  return payload_type;
}

}  // namespace sivert::codegen
