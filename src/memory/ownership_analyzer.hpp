#pragma once
#include <memory>
#include <unordered_map>
#include <vector>
#include "../parser/ast/ast.hpp"
#include "../semantic/symbol_table/symbol_table.hpp"
#include "memory_model.hpp"

namespace sivert::memory {

/**
 * Ownership Analyzer - Tracks ownership of values through the program
 */
class OwnershipAnalyzer {
 public:
  explicit OwnershipAnalyzer(semantic::SymbolTable& symbols);

  // Main analysis entry point
  void analyze(ast::ASTNode* node);
  void analyze_program(ast::Program* program);

  // Variable ownership tracking
  void track_variable_declaration(const std::string& var_name, bool is_mutable,
                                  const Position& pos);
  void track_variable_assignment(const std::string& var_name,
                                 ast::Expression* value, const Position& pos);
  void track_move(const std::string& from_var, const std::string& to_var,
                  const Position& pos);

  // Ownership queries
  OwnershipInfo get_ownership(const std::string& var_name) const;
  bool is_owned(const std::string& var_name) const;
  bool is_moved(const std::string& var_name) const;
  bool can_use_variable(const std::string& var_name, const Position& pos);
  bool is_heap_allocated(const std::string& var_name) const;

  // Type trait queries
  bool is_copy_type(const std::shared_ptr<semantic::types::Type>& type) const;
  bool is_drop_type(const std::shared_ptr<semantic::types::Type>& type) const;
  bool is_copy_type_by_name(const std::string& var_name) const;
  TypeMemoryTraits get_type_traits(
      const std::shared_ptr<semantic::types::Type>& type) const;

  // Scope management
  void enter_scope(const std::string& scope_name, const Position& pos);
  void exit_scope(const Position& pos);

  // Error reporting
  const std::vector<MemoryViolation>& get_violations() const {
    return violations_;
  }
  bool has_violations() const { return !violations_.empty(); }

  // Statistics
  const MemoryStats& get_stats() const { return stats_; }
  void reset_stats() { stats_.reset(); }

 private:
  semantic::SymbolTable& symbols_;

  // Ownership tracking
  std::unordered_map<std::string, OwnershipInfo> ownership_map_;
  std::vector<std::string> current_scope_variables_;
  std::vector<std::vector<std::string>> scope_stack_;

  // Lifetime management
  Lifetime::ID current_lifetime_id_{1};
  Lifetime::ID static_lifetime_id_{0};
  std::unordered_map<Lifetime::ID, Lifetime> lifetimes_;

  // Memory regions
  // Region zero is reserved for the static region in ownership checks.
  MemoryRegion::ID next_region_id_{1};
  std::unordered_map<MemoryRegion::ID, MemoryRegion> regions_;

  // Move tracking
  std::vector<MoveInfo> move_history_;

  // F2-5: light-weight per-variable type inference. Without a populated
  // symbol table / type system the analyzer cannot know whether a variable is
  // a Copy type (e.g. a primitive) or a moved type (e.g. a Vec). We keep the
  // type name inferred from the initializer so copy-vs-move decisions (and the
  // frozen checker's borrow suite) work on parse trees that lack type info.
  std::unordered_map<std::string, std::string> inferred_type_names_;
  std::string infer_type_name_from_initializer(ast::Expression* expr) const;

  // Error collection
  std::vector<MemoryViolation> violations_;
  MemoryStats stats_;

  // Analysis helpers
  void analyze_declaration(ast::Declaration* decl);
  void analyze_statement(ast::Statement* stmt);
  void analyze_expression(ast::Expression* expr);

  void analyze_variable_decl(ast::VariableDeclNode* decl);
  void analyze_function_decl(ast::FunctionDeclNode* decl);
  void analyze_assignment(ast::AssignmentNode* assign);
  void analyze_binary_op(ast::BinaryOpNode* binop);
  void analyze_call(ast::CallNode* call);
  void analyze_return(ast::ReturnStmtNode* ret);

  // Ownership operations
  void establish_ownership(const std::string& var_name, OwnershipKind kind,
                           bool is_mutable, const Position& pos);
  void transfer_ownership(const std::string& from_var,
                          const std::string& to_var, const Position& pos);
  void invalidate_ownership(const std::string& var_name, const Position& pos);

  // Lifetime management
  Lifetime::ID create_lifetime(const std::string& name, const Position& pos);
  Lifetime::ID get_current_lifetime() const { return current_lifetime_id_; }
  const Lifetime& get_lifetime(Lifetime::ID id) const;

  // Memory region management
  MemoryRegion::ID create_region(MemoryRegionKind kind, Lifetime::ID lifetime,
                                 const Position& pos);

  // Type trait detection
  void compute_type_traits(const std::shared_ptr<semantic::types::Type>& type,
                           TypeMemoryTraits& traits) const;
  bool is_type_immutable(
      const std::shared_ptr<semantic::types::Type>& type) const;

  // Error reporting
  void report_violation(MemoryViolationKind kind, const std::string& message,
                        const Position& pos,
                        const std::string& suggestion = "");
  void report_use_after_move(const std::string& var_name,
                             const Position& use_pos, const Position& move_pos);
};

}  // namespace sivert::memory
