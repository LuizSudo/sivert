#pragma once
#include <memory>
#include <vector>
#include "../parser/ast/ast.hpp"
#include "error_reporting.hpp"
#include "symbol_table/symbol_table.hpp"
#include "type_system/type_checker.hpp"
#include "type_system/type_registry.hpp"

namespace sivert::semantic {

/**
 * Main semantic analyzer that coordinates all semantic analysis phases
 */
// Variable tracking structures
struct VariableInfo {
  std::string name;
  Position declaration_pos;
  std::string scope_id;
  bool is_used;
  bool is_parameter;
  bool is_captured;  // For closures
  bool is_initialized;  // Whether a value has been assigned before first use
  std::vector<Position> usage_positions;
};

struct ScopeInfo {
  std::string scope_id;
  std::string parent_scope;
  std::unordered_map<std::string, VariableInfo> variables;
  Position scope_start;
  Position scope_end;
};

// Control flow analysis structures
enum class CFGNodeType {
  ENTRY,
  EXIT,
  STATEMENT,
  BRANCH,       // if/unless conditions
  LOOP_HEADER,  // for/while/loop headers
  LOOP_BODY,    // loop body
  JUMP,         // return/break/continue/throw
  MERGE         // merge point after branches
};

struct CFGNode {
  std::string id;
  CFGNodeType type;
  ast::ASTNode*
      statement;  // Associated AST node (can be null for synthetic nodes)
  Position position;
  std::vector<std::string> predecessors;
  std::vector<std::string> successors;
  bool is_reachable;

  CFGNode(std::string node_id, CFGNodeType node_type,
          ast::ASTNode* stmt = nullptr, Position pos = Position{})
      : id(std::move(node_id)),
        type(node_type),
        statement(stmt),
        position(pos),
        is_reachable(false) {}
};

struct ControlFlowGraph {
  std::unordered_map<std::string, CFGNode> nodes;
  std::string entry_node;
  std::string exit_node;
  std::vector<std::string> unreachable_nodes;
};

class SemanticAnalyzer {
 private:
  SymbolTable symbols_;
  types::TypeRegistry registry_;
  ErrorReporter reporter_;
  types::TypeChecker type_checker_;

  bool analysis_completed_ = false;

  ast::Program* last_analyzed_program_ = nullptr;

  // Variable tracking system
  std::unordered_map<std::string, ScopeInfo> scopes_;
  std::vector<std::string> scope_stack_;
  std::string current_scope_id_;
  int next_scope_id_ = 0;

  std::vector<std::string> lambda_scope_stack_;

  std::unordered_map<const ast::ASTNode*, std::string> scope_ids_by_node_;

  // Control flow analysis system
  std::unordered_map<std::string, ControlFlowGraph> function_cfgs_;
  int next_cfg_node_id_ = 0;

 public:
  SemanticAnalyzer() : type_checker_(symbols_, registry_, reporter_) {}

  /**
   * Perform complete semantic analysis on a program
   */
  void analyze(ast::Program& program) {
    reporter_.clear();
    analysis_completed_ = false;
    last_analyzed_program_ = &program;

    try {
      // Phase 1: Type checking and symbol resolution
      type_checker_.check_program(program);

      // Phase 2: Additional validations
      perform_additional_checks(program);

      analysis_completed_ = true;
    } catch (const std::exception& e) {
      reporter_.report_error(
          "Internal semantic analyzer error: " + std::string(e.what()),
          Position{1, 1, 0}, "SEM999");
    }
  }

  /**
   * Get all errors found during analysis
   */
  const std::vector<SemanticError>& get_errors() const {
    return reporter_.get_errors();
  }

  /**
   * Get all warnings found during analysis
   */
  const std::vector<SemanticError>& get_warnings() const {
    return reporter_.get_warnings();
  }

  /**
   * Check if analysis completed successfully (no errors)
   */
  bool has_errors() const { return reporter_.has_errors(); }

  /**
   * Check if there are warnings
   */
  bool has_warnings() const { return reporter_.has_warnings(); }

  /**
   * Get formatted error report
   */
  std::string get_error_report() const { return reporter_.format_all_errors(); }

  /**
   * Access the type registry for external use
   */
  const types::TypeRegistry& get_type_registry() const { return registry_; }

  /**
   * Access the symbol table for external use
   */
  const SymbolTable& get_symbol_table() const { return symbols_; }

  /**
   * Perform unused variable analysis with automatic method selection
   * This method provides backward compatibility while encouraging migration to AST-based analysis
   */
  void analyze_unused_variables(ast::Program* program = nullptr) {
    check_unused_variables_auto(program);
  }

  /**
   * Get the inferred type of an AST node (after analysis)
   */
  std::shared_ptr<types::Type> get_node_type(const ast::ASTNode* node) const {
    return type_checker_.get_type(node);
  }

  /**
   * Check if analysis was completed
   */
  bool is_analysis_complete() const { return analysis_completed_; }

 private:
  void predeclare_global_symbols(ast::Program& program);
  void perform_additional_checks(ast::Program& program);
  void check_unused_variables();
  void check_unused_variables(
      ast::Program& program);  // Overload with AST integration
  void check_unused_variables_auto(
      ast::Program* program = nullptr);  // Auto-migration helper
  void check_unreachable_code(
      ast::Program& program);  // AST-integrated implementation
  void validate_main_function(ast::Program& program);

  std::unique_ptr<ast::ASTVisitor> create_variable_declaration_collector();
  std::unique_ptr<ast::ASTVisitor> create_variable_usage_visitor();

  // Variable tracking methods
  std::string generate_scope_id();
  void enter_scope(Position start_pos);
  void exit_scope(Position end_pos);
  void declare_variable(const std::string& name, Position pos,
                        bool is_parameter = false);
  void use_variable(const std::string& name, Position pos);
  void mark_variable_initialized(const std::string& name,
                                 Position pos = Position{});
  bool is_variable_initialized(const std::string& name) const;
  void analyze_variable_usage(ast::ASTNode& node);
  void analyze_program_for_variable_usage();
  void analyze_program_for_variable_usage(
      ast::Program& program);            // Overload with AST
  void demonstrate_variable_tracking();  // Demo method for testing
  void integrate_with_analysis_pipeline(
      ast::Program& program);  // Pipeline integration
  VariableInfo* find_variable_in_scope_chain(const std::string& name);
  void report_unused_variables();

  // Unreachable code analysis helpers (AST-based, block/statement level)
  void analyze_block_for_unreachable(ast::BlockStmtNode& block);
  void analyze_stmt_for_unreachable(ast::Statement& stmt,
                                    bool& reachable_in_block);

  // Control flow analysis methods
  std::string generate_cfg_node_id();
  ControlFlowGraph build_control_flow_graph(ast::FunctionDeclNode& function);
  std::string build_cfg_for_statement(ast::Statement& stmt,
                                      ControlFlowGraph& cfg,
                                      const std::string& entry_node,
                                      const std::string& exit_node);
  std::string build_cfg_for_block(ast::BlockStmtNode& block,
                                  ControlFlowGraph& cfg,
                                  const std::string& entry_node,
                                  const std::string& exit_node);
  void perform_reachability_analysis(ControlFlowGraph& cfg);
  void report_unreachable_code(const ControlFlowGraph& cfg,
                               const std::string& function_name);

  // Forward declarations for visitors
  class VariableUsageVisitor;
  class VariableDeclarationCollector;
};

}  // namespace sivert::semantic
