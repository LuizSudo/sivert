#pragma once
#include <memory>
#include <stack>
#include <unordered_map>
#include <vector>
#include "../parser/ast/ast.hpp"
#include "../semantic/symbol_table/symbol_table.hpp"
#include "memory_model.hpp"
#include "ownership_analyzer.hpp"

namespace sivert::memory {

class LifetimeAnalyzer {
 public:
  explicit LifetimeAnalyzer(semantic::SymbolTable& symbols,
                            OwnershipAnalyzer& ownership);

  void analyze(ast::ASTNode* node);
  void analyze_program(ast::Program* program);

  Lifetime::ID create_lifetime(const std::string& name, const Position& pos);
  Lifetime::ID get_current_lifetime() const { return current_lifetime_; }
  Lifetime::ID get_static_lifetime() const { return static_lifetime_; }
  const Lifetime& get_lifetime(Lifetime::ID id) const;

  void add_lifetime_constraint(Lifetime::ID shorter, Lifetime::ID longer,
                               const Position& pos);
  bool check_lifetime_outlives(Lifetime::ID lifetime, Lifetime::ID other) const;
  void establish_parent_child(Lifetime::ID parent, Lifetime::ID child);

  void set_variable_lifetime(const std::string& var_name,
                             Lifetime::ID lifetime);
  Lifetime::ID get_variable_lifetime(const std::string& var_name) const;

  bool check_reference_validity(const std::string& reference,
                                const std::string& target, const Position& pos);
  bool check_return_lifetime(ast::Expression* return_value,
                             const Position& pos);

  void enter_lifetime_scope(const std::string& name, const Position& pos);
  void exit_lifetime_scope(const Position& pos);

  const std::vector<MemoryViolation>& get_violations() const {
    return violations_;
  }
  bool has_violations() const { return !violations_.empty(); }
  const MemoryStats& get_stats() const { return stats_; }

 private:
  semantic::SymbolTable& symbols_;
  OwnershipAnalyzer& ownership_;

  std::unordered_map<Lifetime::ID, Lifetime> lifetimes_;
  std::unordered_map<std::string, Lifetime::ID> variable_lifetimes_;
  Lifetime::ID current_lifetime_;
  Lifetime::ID static_lifetime_;
  Lifetime::ID next_lifetime_id_;
  std::stack<Lifetime::ID> lifetime_stack_;

  struct LifetimeConstraint {
    Lifetime::ID shorter;
    Lifetime::ID longer;
    Position position;
    std::string reason;
  };
  std::vector<LifetimeConstraint> constraints_;

  std::vector<MemoryViolation> violations_;
  MemoryStats stats_;

  void analyze_declaration(ast::Declaration* decl);
  void analyze_statement(ast::Statement* stmt);
  void analyze_expression(ast::Expression* expr);

  void analyze_variable_decl(ast::VariableDeclNode* decl);
  void analyze_function_decl(ast::FunctionDeclNode* decl);
  void analyze_assignment(ast::AssignmentNode* assign);
  void analyze_return(ast::ReturnStmtNode* ret);
  void analyze_call(ast::CallNode* call);

  Lifetime::ID infer_expression_lifetime(ast::Expression* expr);
  Lifetime::ID infer_member_access_lifetime(ast::MemberAccessNode* node);
  Lifetime::ID infer_index_access_lifetime(ast::IndexAccessNode* node);

  bool solve_constraints();
  bool check_constraint(const LifetimeConstraint& constraint);

  void report_violation(MemoryViolationKind kind, const std::string& message,
                        const Position& pos,
                        const std::string& suggestion = "");
  void report_dangling_reference(const std::string& reference,
                                 const std::string& target,
                                 const Position& ref_pos,
                                 const Position& target_pos);
  void report_lifetime_too_short(const std::string& var_name,
                                 Lifetime::ID required_lifetime,
                                 Lifetime::ID actual_lifetime,
                                 const Position& pos);
};

}  // namespace sivert::memory
