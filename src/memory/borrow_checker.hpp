#pragma once
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../parser/ast/ast.hpp"
#include "../semantic/symbol_table/symbol_table.hpp"
#include "lifetime_analyzer.hpp"
#include "memory_model.hpp"
#include "ownership_analyzer.hpp"

// Forward declarations
namespace sivert::semantic {
struct AttributeParameter;
struct Attribute;
namespace types {
class TypeSystem;
}
}

namespace sivert::memory {

class BorrowChecker {
 public:
  explicit BorrowChecker(semantic::SymbolTable& symbols,
                         OwnershipAnalyzer& ownership,
                         LifetimeAnalyzer& lifetime);

  void check(ast::ASTNode* node);
  void check_program(ast::Program* program);

  void register_borrow(const std::string& borrow_var,
                       const std::string& borrowed_from, bool is_mutable,
                       const Position& pos, bool is_sub_borrow = false);
  void release_borrow(const std::string& borrow_var, const Position& pos);
  void release_all_borrows_of(const std::string& variable);

  bool has_active_borrows(const std::string& variable) const;
  bool has_mutable_borrow(const std::string& variable) const;
  size_t count_immutable_borrows(const std::string& variable) const;
  std::vector<BorrowInfo> get_active_borrows(const std::string& variable) const;

  bool can_borrow_immutably(const std::string& variable, const Position& pos);
  bool can_borrow_mutably(const std::string& variable, const Position& pos);
  bool can_move(const std::string& variable, const Position& pos);
  bool can_mutate(const std::string& variable, const Position& pos);

  void enter_scope();
  void exit_scope();

  const std::vector<MemoryViolation>& get_violations() const {
    return violations_;
  }
  bool has_violations() const { return !violations_.empty(); }
  const MemoryStats& get_stats() const { return stats_; }

 private:
  semantic::SymbolTable& symbols_;
  OwnershipAnalyzer& ownership_;
  LifetimeAnalyzer& lifetime_;

  std::unordered_map<std::string, std::vector<BorrowInfo>> active_borrows_;
  std::set<std::string> scope_variables_;
  std::vector<std::set<std::string>> scope_variables_stack_;

  std::vector<MemoryViolation> violations_;
  MemoryStats stats_;

  // F2 move tracking + immutability (see methods above)
  std::unordered_map<std::string, Position> moved_vars_;
  std::unordered_set<std::string> non_mutable_variables_;
  bool inside_unsafe_ = false;
  std::unordered_set<std::string> nullable_raw_pointers_;
  std::unordered_set<std::string> proven_nonnull_raw_pointers_;

  void check_declaration(ast::Declaration* decl);
  void check_statement(ast::Statement* stmt);
  void check_expression(ast::Expression* expr);

  void check_variable_decl(ast::VariableDeclNode* decl);
  void check_function_decl(ast::FunctionDeclNode* decl);
  void check_assignment(ast::AssignmentNode* assign);
  void check_call(ast::CallNode* call);
  void check_member_access(ast::MemberAccessNode* node);
  void check_return(ast::ReturnStmtNode* ret);

  bool is_borrow_operation(ast::Expression* expr);
  bool is_mutable_borrow(ast::Expression* expr);
  std::string extract_borrowed_variable(ast::Expression* expr);
  std::string extract_borrow_root(ast::Expression* expr);

  void report_violation(MemoryViolationKind kind, const std::string& message,
                        const Position& pos,
                        const std::string& suggestion = "");
  void report_multiple_mutable_borrows(const std::string& variable,
                                       const Position& new_borrow_pos,
                                       const Position& existing_borrow_pos);
  void report_mutable_and_immutable_conflict(const std::string& variable,
                                             const Position& conflict_pos,
                                             const Position& existing_pos,
                                             bool new_is_mutable);
  void report_borrow_while_moved(const std::string& variable,
                                 const Position& borrow_pos,
                                 const Position& move_pos);
  void report_mutation_through_immutable_borrow(const std::string& variable,
                                                const Position& mutation_pos);
  
  // Advanced features
  void check_control_flow_borrows(ast::Statement* stmt);
  void check_move_semantics(const std::string& variable, const Position& pos);
  void check_invalidating_operation(ast::Expression* expr, const Position& pos);
  void check_thread_safety(ast::Expression* expr);
  void check_captured_variables_for_send(ast::Expression* expr);
  bool check_lifetime_validity(const std::string& reference,
                                const std::string& referent,
                                const Position& pos);

  // F2 move tracking: the checker keeps its own moved-variable map. The
  // ownership analyzer's map is erased at scope exit (analyze_program), so it
  // cannot be consulted while the checker walks the tree afterward.
  bool is_copy_variable(const std::string& variable) const;
  bool is_moved_in_checker(const std::string& variable) const;
  void record_move_in_checker(const std::string& source, const Position& pos);
  bool is_sub_borrow_expression(ast::Expression* operand) const;
  void dedup_violations();
  
  // Send trait checking structures and methods
  enum class CaptureMode {
    BY_VALUE,      // move capture
    BY_REFERENCE,  // immutable reference
    BY_MUT_REF     // mutable reference
  };
  
  struct CapturedVariable {
    std::string name;
    std::string type_name;
    CaptureMode capture_mode;
    Position position;
    bool is_raw_pointer;
    bool is_thread_local;
  };
  
  std::vector<CapturedVariable> extract_captured_variables(ast::Expression* expr);
  bool is_type_send_safe(const std::string& type_name, CaptureMode capture_mode);
  std::string build_send_violation_message(const CapturedVariable& captured);
  std::string suggest_send_safe_alternative(const CapturedVariable& captured);
  void check_send_specific_patterns(const CapturedVariable& captured, const Position& pos);
  
  // Helper methods for Send checking
  bool is_captured_variable(const std::string& name);
  std::string get_variable_type(const std::string& name);
  CaptureMode determine_capture_mode(const std::string& name, ast::Expression* context);
  bool is_raw_pointer_type(const std::string& type_name);
  bool is_thread_local_variable(const std::string& name);
  bool is_type_sync_safe(const std::string& type_name);
  std::string extract_generic_parameter(const std::string& type_name);
  bool is_local_variable(const std::string& name);
  bool is_parameter(const std::string& name);
  bool is_mutable_borrow_context(ast::Expression* expr);
  bool is_immutable_borrow_context(ast::Expression* expr);
  
  // Type resolution helpers
  std::string query_type_system_for_variable(const std::string& name);
  std::string get_type_from_scope_analysis(const std::string& name);
  std::string infer_type_from_context(const std::string& name);
  std::string detect_builtin_type_pattern(const std::string& name);
  
  // Thread-local detection helpers
  bool has_thread_local_storage_class(const void* symbol);
  bool has_thread_local_decorator(const std::string& name);
  bool has_thread_local_attribute(const std::string& name);
  bool is_declared_thread_local_in_scope(const std::string& name);
  bool is_compiler_generated_thread_local(const std::string& name);
  
  // AST context analysis for borrow detection
  bool is_direct_mutable_reference(ast::Expression* expr);
  bool is_in_mutable_operation_context(ast::Expression* expr);
  bool is_mutable_method_call_context(ast::Expression* expr);
  bool is_assignment_target_context(ast::Expression* expr);
  bool is_mutable_field_access_context(ast::Expression* expr);
  bool is_mutable_indexing_context(ast::Expression* expr);
  bool has_explicit_mut_borrow_pattern(ast::Expression* expr);
  
  bool is_direct_immutable_reference(ast::Expression* expr);
  bool is_immutable_method_call_context(ast::Expression* expr);
  bool is_readonly_field_access_context(ast::Expression* expr);
  bool is_readonly_indexing_context(ast::Expression* expr);
  bool has_explicit_immutable_borrow_pattern(ast::Expression* expr);
  bool is_in_readonly_operation_context(ast::Expression* expr);
  
  // Advanced scope analysis for capture detection
  struct ScopeInfo {
    bool is_from_parent_scope;
    bool is_static;
    bool is_accessible;
    int scope_depth;
    std::string scope_type;  // "function", "block", "closure", etc.
    Position declaration_pos;
  };
  
  ScopeInfo analyze_variable_scope(const std::string& name);
  bool is_global_variable(const std::string& name);
  bool is_from_outer_scope(const std::string& name);
  bool is_closure_capture(const std::string& name);
  int get_current_scope_depth() const;
  int get_variable_scope_depth(const std::string& name);
  bool is_variable_accessible_from_scope(const std::string& name, int target_scope);
  
  // Scope management methods (for integration with semantic analysis)
  void enter_scope(const std::string& scope_type, const Position& pos = Position{});
  void declare_variable_in_current_scope(const std::string& name, const std::string& type);
  void declare_parameter_in_current_scope(const std::string& name, const std::string& type);
  void declare_global_variable(const std::string& name, const std::string& type);
  void add_closure_capture(const std::string& name);
  bool check_user_defined_type_send_safety(const std::string& type_name, CaptureMode capture_mode);
  
  // Send trait analysis for user types
  struct SendTraitInfo {
    bool implements_send;
    bool implements_sync;
    bool has_send_attribute;
    bool has_unsafe_send;
    std::vector<std::string> non_send_fields;
    std::string reason;  // Why it's not Send
  };
  
  SendTraitInfo analyze_type_send_traits(const std::string& type_name);
  bool check_struct_send_safety(const std::string& struct_name);
  bool check_enum_send_safety(const std::string& enum_name);
  bool check_trait_send_safety(const std::string& trait_name);
  bool has_send_attribute(const std::string& type_name);
  bool has_unsafe_send_attribute(const std::string& type_name);
  std::vector<std::string> get_type_fields(const std::string& type_name);
  
  // Attribute/decorator analysis methods
  bool has_derive_send_attribute(const void* symbol);
  bool has_explicit_send_attribute(const void* symbol);
  bool has_send_decorator(const void* symbol);
  bool has_send_implementation(const std::string& type_name);
  bool is_auto_send_derivable(const std::string& type_name);
  bool is_builtin_send_type(const std::string& type_name);
  
  // AST attribute analysis helpers
  bool has_derive_attribute_containing(const void* symbol, const std::string& trait_name);
  bool has_specific_derive_attribute(const void* symbol, const std::string& trait_name);
  bool has_combined_derive_attributes(const void* symbol, const std::vector<std::string>& traits);
  bool has_auto_derive_send_annotation(const void* symbol);
  bool check_ast_node_for_derive_send(const void* ast_node);
  bool check_declaration_attributes_for_send(
      const std::vector<std::unique_ptr<ast::AttributeNode>>& attributes,
      const std::vector<std::unique_ptr<ast::DecoratorNode>>& decorators);
  
  // Derive attribute analysis helpers
  bool contains_trait_in_parameter_list(const std::string& param_value, const std::string& trait_name);
  
  // Specific derive attribute parsing helpers
  bool parse_derive_parameter_for_trait(const semantic::AttributeParameter& param, const std::string& trait_name);
  bool match_exact_derive_pattern(const semantic::Attribute& attr, const std::string& trait_name);
  bool validate_derive_pattern_match(const void* symbol, const std::string& trait_name);
  bool validate_ast_derive_attribute(const void* ast_node, const std::string& trait_name);
  
  // Explicit Send attribute/decorator helpers
  bool has_direct_send_attribute(const void* symbol);
  bool has_thread_safe_attribute(const void* symbol);
  bool has_marker_send_attribute(const void* symbol);
  bool has_compiler_generated_send_attribute(const void* symbol);
  bool check_ast_node_for_explicit_send(const void* ast_node);
  
  bool has_direct_send_decorator(const void* symbol);
  bool has_thread_safe_decorator(const void* symbol);
  bool has_marker_send_decorator(const void* symbol);
  bool check_ast_node_for_send_decorator(const void* ast_node);
  
  // impl Send block analysis helpers
  bool has_impl_send_in_symbol_table(const std::string& type_name);
  bool has_impl_send_in_type_system(const std::string& type_name);
  bool has_impl_send_in_current_module(const std::string& type_name);
  bool has_generic_impl_send_pattern(const std::string& type_name);
  bool has_conditional_impl_send(const std::string& type_name);
  bool has_blanket_impl_send_covering_type(const std::string& type_name);
  
  // Symbol table impl analysis helpers
  bool matches_generic_impl_pattern(const void* impl_symbol, const std::string& type_name, const std::string& trait_name);
  bool covers_generic_type(const void* trait_impl, const std::string& type_name);
  bool has_inherited_send_implementation(const std::string& type_name);
  bool has_blanket_send_impl_in_symbols(const std::string& type_name);
  bool has_conditional_send_impl_in_symbols(const std::string& type_name);
  
  // Type system trait resolution helpers
  bool validate_conditional_send_constraints(const void* type);
  bool check_generic_send_implementation(const std::string& type_name);
  bool check_type_hierarchy_for_send(const std::string& type_name);
  bool has_valid_send_constraints_in_type_system(const std::string& type_name);
  
  // Current module AST analysis helpers
  bool scan_ast_for_impl_send_blocks(const std::string& type_name);
  bool find_generic_impl_send_in_module(const std::string& type_name);
  bool find_conditional_impl_send_in_module(const std::string& type_name);
  bool find_blanket_impl_send_in_module(const std::string& type_name);
  bool search_nested_modules_for_impl_send(const std::string& type_name);
  bool find_macro_generated_impl_send(const std::string& type_name);
  bool find_trait_alias_impl_send(const std::string& type_name);
  
  // Conditional impl Send constraint analysis
  struct ConditionalImplInfo {
    std::string impl_type;
    std::vector<std::string> where_clauses;
    std::vector<std::string> type_parameters;
    std::string target_type;
  };
  
  std::vector<ConditionalImplInfo> find_conditional_send_implementations(const std::string& type_name);
  bool validate_where_clause_constraints(const ConditionalImplInfo& impl_info, const std::string& type_name);
  std::string extract_base_type_name(const std::string& type_name);
  std::vector<std::string> extract_generic_parameters_list(const std::string& type_name);
  bool check_generic_conditional_send(const std::string& base_type, const std::vector<std::string>& params);
  bool validate_self_constraints_for_send(const std::string& type_name);
  bool check_trait_bound_satisfaction(const std::string& type_name, const std::string& trait_name);
  bool analyze_complex_constraint_combinations(const std::string& type_name);
  
  // Unsafe Send analysis methods
  bool has_unsafe_send_impl_block(const void* symbol);
  bool has_unsafe_send_decorator(const std::string& type_name);
  bool has_manual_unsafe_send_impl(const std::string& type_name);
  bool requires_unsafe_send(const std::string& type_name);
  bool has_unsafe_send_in_current_module(const std::string& type_name);
  
  // Unsafe impl Send block analysis helpers
  bool has_unsafe_impl_send_in_symbol_table(const void* symbol);
  bool has_unsafe_impl_send_in_type_system(const void* symbol);
  bool has_unsafe_impl_send_in_current_module(const void* symbol);
  bool has_generic_unsafe_impl_send_pattern(const void* symbol);
  bool check_ast_node_for_unsafe_impl_send(const void* ast_node);
  
  // Current module unsafe Send analysis helpers
  bool scan_current_ast_for_unsafe_impl_send(const std::string& type_name);
  bool has_type_definition_with_unsafe_send_requirements(const std::string& type_name);
  bool has_unsafe_send_in_nested_modules(const std::string& type_name);
  bool has_macro_generated_unsafe_send(const std::string& type_name);
  bool has_conditional_unsafe_send_impl(const std::string& type_name);
  
  // Field extraction methods
  std::vector<std::string> extract_fields_from_symbol(const void* symbol);
  std::vector<std::string> extract_fields_from_type_system(const std::string& type_name);
  std::vector<std::string> extract_generic_type_fields(const std::string& type_name);
  std::vector<std::string> get_builtin_composite_fields(const std::string& type_name);
  std::vector<std::string> extract_fields_from_ast(const std::string& type_name);
  
  // Field extraction helpers
  bool is_complex_field_type(const std::string& type_name);
  std::vector<std::string> extract_nested_field_types(const std::string& type_name);
  std::vector<std::string> filter_and_deduplicate_field_types(const std::vector<std::string>& fields);
  std::vector<std::string> validate_and_normalize_type_names(const std::vector<std::string>& fields);
  
  // Additional data members for Send checking
  std::unordered_map<std::string, std::string> variable_types_;
  std::unordered_set<std::string> local_variables_;
  std::unordered_set<std::string> function_parameters_;
  
  // Scope tracking for capture analysis
  struct ScopeFrame {
    int depth;
    std::string type;  // "function", "block", "closure", "class"
    std::unordered_set<std::string> variables;
    std::unordered_set<std::string> parameters;
    Position start_pos;
  };
  
  std::vector<ScopeFrame> scope_stack_;
  std::unordered_map<std::string, int> variable_scope_map_;  // variable -> scope depth
  std::unordered_set<std::string> global_variables_;
  std::unordered_set<std::string> closure_captures_;
  int current_scope_depth_{0};
  
  // Cache for Send trait analysis
  mutable std::unordered_map<std::string, SendTraitInfo> send_trait_cache_;
  
  // Integration with semantic analysis
  const class semantic::SymbolTable* symbol_table_{nullptr};
  const class semantic::types::TypeSystem* type_system_{nullptr};
};

}  // namespace sivert::memory
