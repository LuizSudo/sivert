#pragma once
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Value.h>
#include <memory>
#include <unordered_map>
#include "../../parser/ast/declarations.hpp"
#include "../../parser/ast/expressions.hpp"
#include "../codegen.hpp"
#include "llvm_helper.hpp"
#include "llvm_module.hpp"

namespace sivert::codegen {

// Bring sivert namespaces into scope for unqualified references within this namespace
using namespace sivert::ast;
using namespace sivert::semantic;
using namespace sivert::memory;
using namespace sivert::semantic::types;

class LLVMCodeGenerator : public CodeGenerator {
 public:
  explicit LLVMCodeGenerator(const CodeGenOptions& options);
  ~LLVMCodeGenerator() override = default;

  llvm::Module* get_llvm_module() { return module_manager_->get_module(); }

  bool generate(ast::Program* program, semantic::SymbolTable& symbols,
                semantic::types::TypeRegistry& types,
                memory::OwnershipAnalyzer& ownership,
                memory::LifetimeAnalyzer& lifetime) override;

  bool optimize() override;
  bool emit_to_file(const std::string& filename) override;
  bool emit_to_memory(std::vector<uint8_t>& buffer) override;
  bool verify() override;

 private:
  // LLVM infrastructure
  llvm::LLVMContext context_;
  std::unique_ptr<llvm::IRBuilder<>> builder_;
  std::unique_ptr<LLVMModuleManager> module_manager_;
  std::unique_ptr<LLVMTypeConverter> type_converter_;

  // Analysis context
  semantic::SymbolTable* symbols_{nullptr};
  semantic::types::TypeRegistry* types_{nullptr};
  memory::OwnershipAnalyzer* ownership_{nullptr};
  memory::LifetimeAnalyzer* lifetime_{nullptr};

  // Code generation state
  std::unordered_map<std::string, llvm::Value*> named_values_;
  std::unordered_map<std::string, llvm::Type*>
      named_value_types_;  // LLVM 21: Track types for opaque pointers
  std::unordered_map<std::string, llvm::Type*> named_pointer_pointee_types_;
  std::unordered_map<std::string, llvm::Function*> functions_;
  std::unordered_map<std::string, llvm::Function*> class_destructors_;
  std::unordered_map<std::string, llvm::StructType*> classes_;
  std::unordered_map<std::string, std::unordered_map<std::string, unsigned>>
      class_member_indices_;
  std::unordered_map<std::string, std::unordered_map<std::string, llvm::Type*>>
      class_member_pointee_types_;
  std::unordered_map<llvm::Value*, llvm::Type*>
      value_types_;  // LLVM 21: Runtime type tracking
  llvm::Function* current_function_{nullptr};

  // Loop context stack for break/continue support
  struct LoopContext {
    llvm::BasicBlock* break_target;     // where 'break' jumps to (loop end)
    llvm::BasicBlock* continue_target;  // where 'continue' jumps to (loop increment)
  };
  std::vector<LoopContext> loop_stack_;

  // Main generation methods
  void generate_program(ast::Program* program);
  void generate_declaration(ast::Declaration* decl);
  void generate_statement(ast::Statement* stmt);
  llvm::Value* generate_expression(ast::Expression* expr);

  // Declaration generation
  void generate_variable_decl(ast::VariableDeclNode* decl);
  llvm::Function* generate_function_decl(ast::FunctionDeclNode* decl);
  llvm::Function* declare_function_prototype(ast::FunctionDeclNode* decl);
  llvm::StructType* generate_class_decl(ast::ClassDeclNode* decl);
  llvm::Function* generate_method_function(ast::FunctionDeclNode* method,
                                           const std::string& class_name,
                                           llvm::StructType* struct_type);
  llvm::StructType* generate_struct_decl(ast::StructDeclNode* decl);
  llvm::Type* generate_enum_decl(ast::EnumDeclNode* decl);
  void generate_import_decl(ast::ImportDeclNode* decl);

  // Statement generation
  void generate_expression_stmt(ast::ExpressionStmtNode* stmt);
  void generate_block_stmt(ast::BlockStmtNode* stmt);
  void generate_if_stmt(ast::IfStmtNode* stmt);
  void generate_for_stmt(ast::ForStmtNode* stmt);
  void generate_while_stmt(ast::WhileStmtNode* stmt);
  void generate_return_stmt(ast::ReturnStmtNode* stmt);
  void generate_break_stmt(ast::BreakStmtNode* stmt);
  void generate_continue_stmt(ast::ContinueStmtNode* stmt);
  void generate_loop_stmt(ast::LoopStmtNode* stmt);
  void generate_match_stmt(ast::MatchStmtNode* stmt);
  void generate_try_stmt(ast::TryStmtNode* stmt);
  void generate_throw_stmt(ast::ThrowStmtNode* stmt);
  void generate_array_destructuring(ast::ArrayDestructuringNode* stmt);
  void generate_tuple_destructuring(ast::TupleDestructuringNode* stmt);
  void generate_object_destructuring(ast::ObjectDestructuringNode* stmt);

  // Expression generation
  llvm::Value* generate_binary_op(ast::BinaryOpNode* expr);
  llvm::Value* generate_unary_op(ast::UnaryOpNode* expr);
  llvm::Value* generate_assignment(ast::AssignmentNode* expr);
  llvm::Value* generate_call(ast::CallNode* expr);
  llvm::Value* generate_member_access(ast::MemberAccessNode* expr);
  llvm::Value* generate_index_access(ast::IndexAccessNode* expr);
  llvm::Value* generate_identifier(ast::IdentifierNode* expr);
  llvm::Value* generate_integer_literal(ast::IntegerLiteralNode* expr);
  llvm::Value* generate_float_literal(ast::FloatLiteralNode* expr);
  llvm::Value* generate_string_literal(ast::StringLiteralNode* expr);
  llvm::Value* generate_boolean_literal(ast::BooleanLiteralNode* expr);
  llvm::Value* generate_array_literal(ast::ArrayLiteralNode* expr);
  llvm::Value* generate_ternary(ast::TernaryNode* expr);
  llvm::Value* generate_null_literal(ast::NullLiteralNode* expr);

  llvm::Value* generate_lvalue(ast::Expression* expr);

  // Binary operators
  llvm::Value* generate_arithmetic_op(llvm::Value* lhs, llvm::Value* rhs,
                                      ast::BinaryOperator op);
  llvm::Value* generate_comparison_op(llvm::Value* lhs, llvm::Value* rhs,
                                      ast::BinaryOperator op);
  llvm::Value* generate_logical_op(llvm::Value* lhs, llvm::Value* rhs,
                                   ast::BinaryOperator op);
  llvm::Value* apply_binary_op(llvm::Value* lhs, llvm::Value* rhs,
                               ast::BinaryOperator op, const Position& pos);
  llvm::Value* generate_power(llvm::Value* lhs, llvm::Value* rhs,
                              const Position& pos);
  llvm::Value* generate_cast_op(llvm::Value* value, llvm::Type* target_type,
                                const Position& pos);

  // Memory management code generation
  void generate_memory_management(ast::ASTNode* node);
  void generate_destructor_call(const std::string& var_name);
  void generate_move_semantics(const std::string& from, const std::string& to);
  void generate_borrow_check(const std::string& var_name);
  void insert_borrow_check_assertion(llvm::Value* ptr,
                                     llvm::Value* is_null_check,
                                     const std::string& var_name);

  // Helper methods
  llvm::AllocaInst* create_entry_block_alloca(llvm::Type* type,
                                              const std::string& name);
  llvm::Value* create_load(llvm::Value* ptr, const std::string& name = "");
  llvm::Value* create_load_with_type(llvm::Value* ptr, llvm::Type* element_type,
                                     const std::string& name = "");
  void create_store(llvm::Value* value, llvm::Value* ptr);
  llvm::BasicBlock* create_basic_block(const std::string& name,
                                       llvm::Function* func = nullptr);
  std::string mangle_qualified_name(const std::string& qualified_name) const;

  // Opaque pointer type tracking
  void track_value_type(llvm::Value* value, llvm::Type* type);
  llvm::Type* get_pointee_type(llvm::Value* ptr);

  // Type conversion
  llvm::Value* convert_type(llvm::Value* value, llvm::Type* from_type, llvm::Type* to_type, const Position& pos);
  llvm::Type* get_llvm_type(const std::shared_ptr<semantic::types::Type>& type);
  std::shared_ptr<semantic::types::Type> resolve_ast_type(
      ast::TypeNode* type_node);
  std::string get_type_name_from_node(ast::TypeNode* type_node);

  // Enum variant layout calculation
  struct VariantLayout {
    llvm::Type* llvm_type;
    uint64_t size;       // Size in bytes
    uint64_t alignment;  // Alignment in bytes
  };

  struct EnumLayout {
    uint64_t max_variant_size;
    uint64_t max_variant_alignment;
    std::vector<VariantLayout> variant_layouts;
  };

  EnumLayout calculate_enum_layout(const std::vector<ast::EnumVariant>& variants);
  llvm::Type* create_enum_payload_type(uint64_t size, uint64_t alignment);

  // Built-in functions
  void declare_builtin_functions();
  llvm::Function* get_printf_function();
  llvm::Function* get_print_function();
  llvm::Function* get_println_function();
  llvm::Function* get_malloc_function();
  llvm::Function* get_free_function();
  llvm::Function* get_string_concat_function();
  llvm::Function* get_pow_function();
  llvm::Function* get_array_new_function();
  llvm::Function* get_int_to_string_function();
  llvm::Function* get_or_declare_panic_function();

  // Memory safety helpers
  void insert_additional_memory_checks(llvm::Value* ptr,
                                       const std::string& var_name);

  // Error handling
  void codegen_error(const std::string& message, const Position& pos);
};

}  // namespace sivert::codegen
