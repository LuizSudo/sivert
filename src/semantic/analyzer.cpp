#include "analyzer.hpp"
#include "../parser/ast/declarations.hpp"
#include "../parser/ast/types.hpp"
#include <climits>
#include <cstddef>

namespace sivert::semantic {

using namespace sivert::ast;

void SemanticAnalyzer::predeclare_global_symbols(ast::Program& program) {
  // First pass: declare all top-level symbols without analyzing bodies
  for (auto& decl : program.declarations) {
    if (auto* var = dynamic_cast<VariableDeclNode*>(decl.get())) {
      Symbol sym{var->name,
                 SymbolKind::VARIABLE,
                 var->position,
                 "",  // Type will be determined later
                 var->kind != VariableKind::CONST,
                 var->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of variable '" + var->name + "'",
                               var->position, "SEM101",
                               "Consider using a different name");
      }
    } else if (auto* func = dynamic_cast<FunctionDeclNode*>(decl.get())) {
      Symbol sym{func->name,
                 SymbolKind::FUNCTION,
                 func->position,
                 "",     // Function type will be constructed later
                 false,  // Functions are not mutable
                 func->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of function '" + func->name + "'",
                               func->position, "SEM102",
                               "Function overloading is not yet supported");
      }
    } else if (auto* cls = dynamic_cast<ClassDeclNode*>(decl.get())) {
      Symbol sym{cls->name, SymbolKind::CLASS, cls->position,
                 cls->name,  // Class type is itself
                 false,     cls->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of class '" + cls->name + "'",
                               cls->position, "SEM103");
      }
    } else if (auto* strct = dynamic_cast<StructDeclNode*>(decl.get())) {
      Symbol sym{strct->name, SymbolKind::STRUCT, strct->position, strct->name,
                 false,       strct->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of struct '" + strct->name + "'",
                               strct->position, "SEM104");
      }
    } else if (auto* iface = dynamic_cast<InterfaceDeclNode*>(decl.get())) {
      Symbol sym{iface->name,     SymbolKind::INTERFACE,
                 iface->position, iface->name,
                 false,           iface->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error(
            "Redeclaration of interface '" + iface->name + "'", iface->position,
            "SEM105");
      }
    } else if (auto* enm = dynamic_cast<EnumDeclNode*>(decl.get())) {
      Symbol sym{enm->name, SymbolKind::ENUM, enm->position, enm->name,
                 false,     enm->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of enum '" + enm->name + "'",
                               enm->position, "SEM106");
      }
    } else if (auto* trait = dynamic_cast<TraitDeclNode*>(decl.get())) {
      Symbol sym{trait->name, SymbolKind::TRAIT, trait->position, trait->name,
                 false,       trait->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of trait '" + trait->name + "'",
                               trait->position, "SEM107");
      }
    } else if (auto* mod = dynamic_cast<ModuleDeclNode*>(decl.get())) {
      Symbol sym{mod->name, SymbolKind::MODULE, mod->position, "module",
                 false,     mod->is_exported};
      if (!symbols_.define(sym)) {
        reporter_.report_error("Redeclaration of module '" + mod->name + "'",
                               mod->position, "SEM108");
      }
    }
  }
}

void SemanticAnalyzer::perform_additional_checks(ast::Program& program) {
  // Additional semantic validations with full AST integration

  // Validate main function signature and presence
  validate_main_function(program);

  // Perform comprehensive unused variable analysis with real AST
  check_unused_variables(program);

  // Perform unreachable code analysis using AST
  check_unreachable_code(program);
}

void SemanticAnalyzer::validate_main_function(ast::Program& program) {
  // Look for a main function and validate its signature
  bool found_main = false;

  for (auto& decl : program.declarations) {
    if (auto* func = dynamic_cast<FunctionDeclNode*>(decl.get())) {
      if (func->name == "main") {
        found_main = true;

        // Validate main function signature
        if (!func->parameters.empty()) {
          // Allow main() or main(args: string[])
          if (func->parameters.size() == 1) {
            // Check if parameter is string[] (simplified check)
            auto* param_type = func->parameters[0]->parameter_type.get();
            if (!param_type || param_type->to_string() != "string[]") {
              reporter_.report_warning(
                  "Main function parameter should be 'string[]' for command "
                  "line arguments",
                  func->parameters[0]->position, "SEMW301",
                  "Use 'main(args: string[])' for command line arguments");
            }
          } else {
            reporter_.report_error("Main function should have 0 or 1 parameter",
                                   func->position, "SEM301",
                                   "Use 'main()' or 'main(args: string[])'");
          }
        }

        // Check return type (should be void or int)
        if (func->return_type) {
          std::string ret_str = func->return_type->to_string();
          if (const auto* simple =
                  dynamic_cast<const ast::SimpleTypeNode*>(
                      func->return_type.get())) {
            ret_str = simple->name;
          }
          if (ret_str != "void" && ret_str != "int") {
            reporter_.report_warning(
                "Main function should return 'void' or 'int'", func->position,
                "SEMW302", "Use 'main() -> void' or 'main() -> int'");
          }
        }

        break;
      }
    }
  }

  // Warning if no main function found in executable programs
  if (!found_main) {
    reporter_.report_warning(
        "No main function found", Position{1, 1, 0}, "SEMW303",
        "Add a 'main()' function as the program entry point");
  }
}

void SemanticAnalyzer::check_unused_variables() {
// Legacy fallback for unused-variable analysis.
// Prefer check_unused_variables(ast::Program& program) for full, AST-integrated tracking.
// This variant exists only for older call sites that do not provide a Program node.

// Optional deprecation warning in debug builds
#ifdef DEBUG
  reporter_.report_warning(
      "Using legacy unused variable analysis; prefer AST-integrated version.",
      Position{1, 1, 0}, "SEMW999",
      "Call check_unused_variables(ast::Program&) to enable full analysis");
#endif

  // If the analyzer has recently analyzed a Program, reuse it to provide
  // full, AST-driven unused-variable tracking.
  if (last_analyzed_program_ != nullptr) {
    check_unused_variables(*last_analyzed_program_);
    return;
  }

  // Clear previous tracking data
  scopes_.clear();
  scope_stack_.clear();
  current_scope_id_.clear();
  next_scope_id_ = 0;

  // Start with global scope
  enter_scope(Position{1, 1, 0});

  // No AST available; the legacy API cannot reliably compute unused-variable
  // information without fabricating results.
  reporter_.report_warning(
      "AST not available for unused variable analysis; skipping.",
      Position{1, 1, 0}, "SEMW998",
      "Call check_unused_variables(ast::Program&) to enable full analysis");

  // Report unused variables from collected data
  report_unused_variables();

  // Exit global scope
  exit_scope(Position{SIZE_MAX, SIZE_MAX, SIZE_MAX});
}

void SemanticAnalyzer::check_unused_variables(ast::Program& program) {
  // Complete implementation with real AST integration
  // This is the production-ready version that should be used in the main analysis pipeline

  // Clear previous tracking data
  scopes_.clear();
  scope_stack_.clear();
  current_scope_id_.clear();
  lambda_scope_stack_.clear();
  scope_ids_by_node_.clear();
  next_scope_id_ = 0;

  // Start with global scope
  enter_scope(Position{1, 1, 0});

  // Collect declarations first (to avoid false positives from use-before-declare
  // ordering during traversal)
  auto decl_collector = create_variable_declaration_collector();
  for (auto& decl : program.declarations) {
    if (decl) {
      decl->accept(*decl_collector);
    }
  }

  // Then analyze usage
  auto usage_visitor = create_variable_usage_visitor();
  for (auto& decl : program.declarations) {
    if (decl) {
      decl->accept(*usage_visitor);
    }
  }

  // Report unused variables from collected data
  report_unused_variables();

  // Exit global scope
  exit_scope(Position{SIZE_MAX, SIZE_MAX, SIZE_MAX});
}

void SemanticAnalyzer::check_unused_variables_auto(ast::Program* program) {
  // Smart migration helper that automatically chooses the best implementation
  // This method provides a smooth transition path for existing code

  if (program != nullptr) {
    // AST is available - use the complete implementation
    reporter_.report_info(
        "Using AST-integrated unused variable analysis for comprehensive "
        "tracking.",
        Position{1, 1, 0}, "SEMI001");

    check_unused_variables(*program);
  } else {
    // No AST available - fall back to legacy implementation
    reporter_.report_warning(
        "AST not available, using legacy unused variable analysis with limited "
        "functionality.",
        Position{1, 1, 0}, "SEMW998",
        "Provide AST parameter for complete variable tracking");

    check_unused_variables();
  }
}

void SemanticAnalyzer::check_unreachable_code(ast::Program& program) {
  // AST-integrated unreachable code analysis.
  // Current implementation is a structured, block-based analysis that detects
  // statements that follow an unconditional terminator (return/throw/break/continue)
  // within the same block. More advanced CFG-based analysis can be layered on later.

  // Reset any previous CFG or analysis state (reserved for future use).
  function_cfgs_.clear();
  next_cfg_node_id_ = 0;

  // Analyze each top-level function. In the future, this could be extended to
  // methods inside classes/traits/impls as needed.
  for (auto& decl : program.declarations) {
    if (auto* func = dynamic_cast<FunctionDeclNode*>(decl.get())) {
      if (func->body) {
        analyze_block_for_unreachable(*func->body);
      }
    }
  }
}

void SemanticAnalyzer::analyze_block_for_unreachable(
    ast::BlockStmtNode& block) {
  bool reachable_in_block = true;

  for (auto& stmt_ptr : block.statements) {
    if (!stmt_ptr) {
      continue;
    }

    ast::Statement& stmt = *stmt_ptr;

    if (!reachable_in_block) {
      // This statement is unreachable because a previous statement in the
      // same block unconditionally terminated control flow.
      reporter_.report_warning(
          "Unreachable code", stmt.position, "SEMW410",
          "This statement can never be executed because control flow "
          "always terminates earlier in this block.");
      // We still descend into the statement to allow nested analyses if needed,
      // but we do not change reachable_in_block anymore.
      continue;
    }

    analyze_stmt_for_unreachable(stmt, reachable_in_block);
  }
}

void SemanticAnalyzer::analyze_stmt_for_unreachable(ast::Statement& stmt,
                                                    bool& reachable_in_block) {
  using namespace ast;

  // Hard terminators: after these, no further statements in the same block
  // can be executed.
  if (dynamic_cast<ReturnStmtNode*>(&stmt) != nullptr ||
      dynamic_cast<ThrowStmtNode*>(&stmt) != nullptr ||
      dynamic_cast<BreakStmtNode*>(&stmt) != nullptr ||
      dynamic_cast<ContinueStmtNode*>(&stmt) != nullptr) {
    reachable_in_block = false;
    return;
  }

  // Structured control-flow constructs: analyze their bodies for internal
  // unreachable code, but conservatively assume that control flow may still
  // continue after the construct.
  if (auto* block = dynamic_cast<BlockStmtNode*>(&stmt)) {
    analyze_block_for_unreachable(*block);
    return;
  }

  if (auto* if_stmt = dynamic_cast<IfStmtNode*>(&stmt)) {
    if (if_stmt->then_body) {
      analyze_block_for_unreachable(*if_stmt->then_body);
    }
    for (auto& elif : if_stmt->else_ifs) {
      if (elif.body) {
        analyze_block_for_unreachable(*elif.body);
      }
    }
    if (if_stmt->else_body) {
      analyze_block_for_unreachable(*if_stmt->else_body);
    }
    return;
  }

  if (auto* while_stmt = dynamic_cast<WhileStmtNode*>(&stmt)) {
    if (while_stmt->body) {
      analyze_block_for_unreachable(*while_stmt->body);
    }
    if (while_stmt->else_body) {
      analyze_block_for_unreachable(*while_stmt->else_body);
    }
    return;
  }

  if (auto* for_stmt = dynamic_cast<ForStmtNode*>(&stmt)) {
    if (for_stmt->body) {
      analyze_block_for_unreachable(*for_stmt->body);
    }
    if (for_stmt->else_body) {
      analyze_block_for_unreachable(*for_stmt->else_body);
    }
    return;
  }

  if (auto* loop_stmt = dynamic_cast<LoopStmtNode*>(&stmt)) {
    if (loop_stmt->body) {
      analyze_block_for_unreachable(*loop_stmt->body);
    }
    return;
  }

  if (auto* match_stmt = dynamic_cast<MatchStmtNode*>(&stmt)) {
    for (auto& arm : match_stmt->arms) {
      if (arm.body) {
        analyze_block_for_unreachable(*arm.body);
      }
    }
    return;
  }

  if (auto* try_stmt = dynamic_cast<TryStmtNode*>(&stmt)) {
    if (try_stmt->try_body) {
      analyze_block_for_unreachable(*try_stmt->try_body);
    }
    for (auto& catch_clause : try_stmt->catch_clauses) {
      if (catch_clause.body) {
        analyze_block_for_unreachable(*catch_clause.body);
      }
    }
    if (try_stmt->finally_body) {
      analyze_block_for_unreachable(*try_stmt->finally_body);
    }
    return;
  }

  // Other kinds of statements (expression statements, declarations, etc.) do
  // not, by themselves, change reachability for subsequent statements in the
  // same block, so we leave reachable_in_block unchanged.
}

// ============================================================================
// Variable Tracking Implementation
// ============================================================================

std::string SemanticAnalyzer::generate_scope_id() {
  return "scope_" + std::to_string(next_scope_id_++);
}

void SemanticAnalyzer::enter_scope(Position start_pos) {
  std::string new_scope_id = generate_scope_id();

  ScopeInfo scope_info;
  scope_info.scope_id = new_scope_id;
  scope_info.parent_scope = current_scope_id_;
  scope_info.scope_start = start_pos;

  scopes_[new_scope_id] = std::move(scope_info);
  scope_stack_.push_back(new_scope_id);
  current_scope_id_ = new_scope_id;
}

void SemanticAnalyzer::exit_scope(Position end_pos) {
  if (!scope_stack_.empty()) {
    // Update scope end position
    scopes_[current_scope_id_].scope_end = end_pos;

    scope_stack_.pop_back();
    current_scope_id_ = scope_stack_.empty() ? "" : scope_stack_.back();
  }
}

void SemanticAnalyzer::declare_variable(const std::string& name, Position pos,
                                        bool is_parameter) {
  if (current_scope_id_.empty()) {
    return;  // No active scope
  }

  VariableInfo var_info;
  var_info.name = name;
  var_info.declaration_pos = pos;
  var_info.scope_id = current_scope_id_;
  var_info.is_used = false;
  var_info.is_parameter = is_parameter;
  var_info.is_captured = false;
  var_info.is_initialized = is_parameter;

  // Check for variable shadowing
  auto* existing_var = find_variable_in_scope_chain(name);
  if (existing_var && existing_var->scope_id != current_scope_id_) {
    reporter_.report_warning(
        "Variable '" + name + "' shadows variable declared at line " +
            std::to_string(existing_var->declaration_pos.line),
        pos, "SEMW401", "Consider using a different variable name");
  }

  scopes_[current_scope_id_].variables[name] = std::move(var_info);
}

void SemanticAnalyzer::use_variable(const std::string& name, Position pos) {
  auto* var_info = find_variable_in_scope_chain(name);
  if (var_info) {
    var_info->is_used = true;
    var_info->usage_positions.push_back(pos);

    // Detect use-before-initialization: a variable declared without an
    // initializer (and not yet assigned) must not be read.
    if (!var_info->is_initialized) {
      reporter_.report_error(
          "Variable '" + name + "' is used before it is initialized",
          pos, "SEM110");
    }

    // Check for closure capture
    if (!lambda_scope_stack_.empty()) {
      const std::string& lambda_root = lambda_scope_stack_.back();
      bool declared_inside_lambda = false;
      std::string s = var_info->scope_id;
      while (!s.empty()) {
        if (s == lambda_root) {
          declared_inside_lambda = true;
          break;
        }
        auto it = scopes_.find(s);
        if (it == scopes_.end()) {
          break;
        }
        s = it->second.parent_scope;
      }
      if (!declared_inside_lambda) {
        var_info->is_captured = true;
      }
    }
  }
}

void SemanticAnalyzer::mark_variable_initialized(const std::string& name,
                                                 Position pos) {
  auto* var_info = find_variable_in_scope_chain(name);
  if (var_info) {
    var_info->is_initialized = true;
  }
}

bool SemanticAnalyzer::is_variable_initialized(const std::string& name) const {
  // find_variable_in_scope_chain is non-const, so we replicate the lookup here
  std::string search_scope = current_scope_id_;
  while (!search_scope.empty()) {
    auto scope_it = scopes_.find(search_scope);
    if (scope_it != scopes_.end()) {
      auto var_it = scope_it->second.variables.find(name);
      if (var_it != scope_it->second.variables.end()) {
        return var_it->second.is_initialized;
      }
      search_scope = scope_it->second.parent_scope;
    } else {
      break;
    }
  }
  return true;  // Unknown variables are assumed initialized (checked elsewhere)
}

VariableInfo* SemanticAnalyzer::find_variable_in_scope_chain(
    const std::string& name) {
  // Search from current scope up to global scope
  std::string search_scope = current_scope_id_;

  while (!search_scope.empty()) {
    auto scope_it = scopes_.find(search_scope);
    if (scope_it != scopes_.end()) {
      auto var_it = scope_it->second.variables.find(name);
      if (var_it != scope_it->second.variables.end()) {
        return &var_it->second;
      }
      search_scope = scope_it->second.parent_scope;
    } else {
      break;
    }
  }

  return nullptr;
}

void SemanticAnalyzer::analyze_variable_usage(ast::ASTNode& node) {
  // Comprehensive AST traversal for variable usage analysis
  // This implements the visitor pattern for complete variable tracking

  // Use the dedicated VariableUsageVisitor for comprehensive analysis
  auto visitor = create_variable_usage_visitor();
  node.accept(*visitor);
}

void SemanticAnalyzer::report_unused_variables() {
  for (const auto& scope_pair : scopes_) {
    const ScopeInfo& scope = scope_pair.second;

    for (const auto& var_pair : scope.variables) {
      const VariableInfo& var = var_pair.second;

      if (!var.is_used && !var.is_parameter) {
        // Report unused variable
        reporter_.report_warning(
            "Variable '" + var.name + "' is declared but never used",
            var.declaration_pos, "SEMW402",
            "Remove the variable or use it in your code");
      } else if (!var.is_used && var.is_parameter) {
        // Report unused parameter (less severe)
        reporter_.report_warning(
            "Parameter '" + var.name + "' is never used", var.declaration_pos,
            "SEMW403",
            "Consider prefixing with underscore: '_" + var.name + "'");
      }
    }
  }
}

void SemanticAnalyzer::analyze_program_for_variable_usage() {
  // Fallback method for when no AST is provided.
  // In production, we reuse the last analyzed Program when available.
  if (last_analyzed_program_ != nullptr) {
    analyze_program_for_variable_usage(*last_analyzed_program_);
    return;
  }
}

void SemanticAnalyzer::analyze_program_for_variable_usage(
    ast::Program& program) {
  // Complete implementation with real AST integration
  // This performs comprehensive variable usage analysis on the entire program

  auto visitor = create_variable_usage_visitor();

  // Analyze all top-level declarations
  for (auto& decl : program.declarations) {
    if (decl) {
      decl->accept(*visitor);
    }
  }

  // Analyze any top-level statements (if the AST supports them)
  // Note: This depends on the actual Program AST structure
  // Some languages have top-level statements, others don't

  // If Program has a main block or statements field:
  /*
  if (program.main_block) {
    program.main_block->accept(visitor);
  }
  
  for (auto& stmt : program.statements) {
    if (stmt) {
      stmt->accept(visitor);
    }
  }
  */
}

void SemanticAnalyzer::demonstrate_variable_tracking() {
  // Simulate some variable declarations and usages for demonstration

  // Example: function with unused variable
  enter_scope(Position{10, 1, 100});  // Function scope

  // Declare parameters
  declare_variable("param1", Position{10, 15, 115}, true);  // Used parameter
  declare_variable("param2", Position{10, 23, 123}, true);  // Unused parameter

  // Declare local variables
  declare_variable("used_var", Position{11, 5, 130});    // Will be used
  declare_variable("unused_var", Position{12, 5, 145});  // Will not be used
  declare_variable("temp", Position{13, 5, 160});        // Temporary variable

  // Simulate variable usage
  use_variable("param1", Position{14, 10, 175});    // Use parameter
  use_variable("used_var", Position{15, 8, 190});   // Use local variable
  use_variable("used_var", Position{16, 12, 205});  // Use again

  // Variable 'param2', 'unused_var', and 'temp' are never used

  exit_scope(Position{20, 1, 250});  // End function scope

  // Example: nested scopes with shadowing
  enter_scope(Position{25, 1, 300});  // Another function

  declare_variable("x", Position{26, 5, 310});  // Outer x
  use_variable("x", Position{27, 8, 325});      // Use outer x

  enter_scope(Position{28, 3, 340});            // Inner block
  declare_variable("x", Position{29, 7, 355});  // Shadow outer x
  declare_variable("y", Position{30, 7, 370});  // Local to inner block
  use_variable("x", Position{31, 10, 385});     // Use inner x
  // 'y' is unused in inner scope
  exit_scope(Position{32, 3, 400});  // End inner block

  exit_scope(Position{35, 1, 450});  // End function
}

void SemanticAnalyzer::integrate_with_analysis_pipeline(ast::Program& program) {
  // This method demonstrates how to integrate variable tracking
  // with different phases of the semantic analysis pipeline

  // Phase 1: Early variable declaration collection
  // This can be done during symbol table construction
  scopes_.clear();
  scope_stack_.clear();
  current_scope_id_.clear();
  next_scope_id_ = 0;

  enter_scope(Position{1, 1, 0});  // Global scope

  // Collect all variable declarations first (without usage analysis)
  auto decl_collector = create_variable_declaration_collector();
  for (auto& decl : program.declarations) {
    if (decl) {
      decl->accept(*decl_collector);
    }
  }

  // Phase 2: Variable usage analysis
  // This is done after type checking to have full context
  auto usage_visitor = create_variable_usage_visitor();
  for (auto& decl : program.declarations) {
    if (decl) {
      decl->accept(*usage_visitor);
    }
  }

  // Phase 3: Report findings
  report_unused_variables();

  exit_scope(Position{SIZE_MAX, SIZE_MAX, SIZE_MAX});
}

// ============================================================================
// Variable Declaration Collector Implementation
// ============================================================================

class NoOpASTVisitor : public ast::ASTVisitor {
 public:
  void visit(ast::Program& /*node*/) override {}
  void visit(const ast::Program& /*node*/) override {}

  void visit(ast::BinaryOpNode& /*node*/) override {}
  void visit(const ast::BinaryOpNode& /*node*/) override {}
  void visit(ast::UnaryOpNode& /*node*/) override {}
  void visit(const ast::UnaryOpNode& /*node*/) override {}
  void visit(ast::AssignmentNode& /*node*/) override {}
  void visit(const ast::AssignmentNode& /*node*/) override {}
  void visit(ast::TernaryNode& /*node*/) override {}
  void visit(const ast::TernaryNode& /*node*/) override {}
  void visit(ast::CallNode& /*node*/) override {}
  void visit(const ast::CallNode& /*node*/) override {}
  void visit(ast::MemberAccessNode& /*node*/) override {}
  void visit(const ast::MemberAccessNode& /*node*/) override {}
  void visit(ast::IndexAccessNode& /*node*/) override {}
  void visit(const ast::IndexAccessNode& /*node*/) override {}
  void visit(ast::LambdaNode& /*node*/) override {}
  void visit(const ast::LambdaNode& /*node*/) override {}
  void visit(ast::SpreadElementNode& /*node*/) override {}
  void visit(const ast::SpreadElementNode& /*node*/) override {}

  void visit(ast::IntegerLiteralNode& /*node*/) override {}
  void visit(const ast::IntegerLiteralNode& /*node*/) override {}
  void visit(ast::FloatLiteralNode& /*node*/) override {}
  void visit(const ast::FloatLiteralNode& /*node*/) override {}
  void visit(ast::StringLiteralNode& /*node*/) override {}
  void visit(const ast::StringLiteralNode& /*node*/) override {}
  void visit(ast::BooleanLiteralNode& /*node*/) override {}
  void visit(const ast::BooleanLiteralNode& /*node*/) override {}
  void visit(ast::ArrayLiteralNode& /*node*/) override {}
  void visit(const ast::ArrayLiteralNode& /*node*/) override {}
  void visit(ast::ObjectLiteralNode& /*node*/) override {}
  void visit(const ast::ObjectLiteralNode& /*node*/) override {}
  void visit(ast::RegexLiteralNode& /*node*/) override {}
  void visit(const ast::RegexLiteralNode& /*node*/) override {}
  void visit(ast::NullLiteralNode& /*node*/) override {}
  void visit(const ast::NullLiteralNode& /*node*/) override {}

  void visit(ast::IdentifierNode& /*node*/) override {}
  void visit(const ast::IdentifierNode& /*node*/) override {}

  void visit(ast::ExpressionStmtNode& /*node*/) override {}
  void visit(const ast::ExpressionStmtNode& /*node*/) override {}
  void visit(ast::BlockStmtNode& /*node*/) override {}
  void visit(const ast::BlockStmtNode& /*node*/) override {}
  void visit(ast::IfStmtNode& /*node*/) override {}
  void visit(const ast::IfStmtNode& /*node*/) override {}
  void visit(ast::ForStmtNode& /*node*/) override {}
  void visit(const ast::ForStmtNode& /*node*/) override {}
  void visit(ast::WhileStmtNode& /*node*/) override {}
  void visit(const ast::WhileStmtNode& /*node*/) override {}
  void visit(ast::LoopStmtNode& /*node*/) override {}
  void visit(const ast::LoopStmtNode& /*node*/) override {}
  void visit(ast::MatchStmtNode& /*node*/) override {}
  void visit(const ast::MatchStmtNode& /*node*/) override {}
  void visit(ast::TryStmtNode& /*node*/) override {}
  void visit(const ast::TryStmtNode& /*node*/) override {}
  void visit(ast::ReturnStmtNode& /*node*/) override {}
  void visit(const ast::ReturnStmtNode& /*node*/) override {}
  void visit(ast::BreakStmtNode& /*node*/) override {}
  void visit(const ast::BreakStmtNode& /*node*/) override {}
  void visit(ast::ContinueStmtNode& /*node*/) override {}
  void visit(const ast::ContinueStmtNode& /*node*/) override {}
  void visit(ast::ThrowStmtNode& /*node*/) override {}
  void visit(const ast::ThrowStmtNode& /*node*/) override {}
  void visit(const ast::DeclarationStmtNode& /*node*/) override {}

  void visit(ast::VariableDeclNode& /*node*/) override {}
  void visit(const ast::VariableDeclNode& /*node*/) override {}
  void visit(ast::FunctionDeclNode& /*node*/) override {}
  void visit(const ast::FunctionDeclNode& /*node*/) override {}
  void visit(ast::ClassDeclNode& /*node*/) override {}
  void visit(const ast::ClassDeclNode& /*node*/) override {}
  void visit(ast::StructDeclNode& /*node*/) override {}
  void visit(const ast::StructDeclNode& /*node*/) override {}
  void visit(ast::InterfaceDeclNode& /*node*/) override {}
  void visit(const ast::InterfaceDeclNode& /*node*/) override {}
  void visit(ast::EnumDeclNode& /*node*/) override {}
  void visit(const ast::EnumDeclNode& /*node*/) override {}
  void visit(ast::TraitDeclNode& /*node*/) override {}
  void visit(const ast::TraitDeclNode& /*node*/) override {}
  void visit(ast::ImplDeclNode& /*node*/) override {}
  void visit(const ast::ImplDeclNode& /*node*/) override {}
  void visit(ast::ImportDeclNode& /*node*/) override {}
  void visit(const ast::ImportDeclNode& /*node*/) override {}
  void visit(ast::ExportDeclNode& /*node*/) override {}
  void visit(const ast::ExportDeclNode& /*node*/) override {}
  void visit(ast::ModuleDeclNode& /*node*/) override {}
  void visit(const ast::ModuleDeclNode& /*node*/) override {}

  void visit(ast::TypeReferenceNode& /*node*/) override {}
  void visit(const ast::TypeReferenceNode& /*node*/) override {}
  void visit(ast::SimpleTypeNode& /*node*/) override {}
  void visit(const ast::SimpleTypeNode& /*node*/) override {}
  void visit(ast::ArrayTypeNode& /*node*/) override {}
  void visit(const ast::ArrayTypeNode& /*node*/) override {}
  void visit(ast::TupleTypeNode& /*node*/) override {}
  void visit(const ast::TupleTypeNode& /*node*/) override {}
  void visit(ast::UnionTypeNode& /*node*/) override {}
  void visit(const ast::UnionTypeNode& /*node*/) override {}
  void visit(ast::FunctionTypeNode& /*node*/) override {}
  void visit(const ast::FunctionTypeNode& /*node*/) override {}
  void visit(ast::GenericTypeNode& /*node*/) override {}
  void visit(const ast::GenericTypeNode& /*node*/) override {}
  void visit(ast::OptionalTypeNode& /*node*/) override {}
  void visit(const ast::OptionalTypeNode& /*node*/) override {}
  void visit(ast::ReferenceTypeNode& /*node*/) override {}
  void visit(const ast::ReferenceTypeNode& /*node*/) override {}
  void visit(ast::ResultTypeNode& /*node*/) override {}
  void visit(const ast::ResultTypeNode& /*node*/) override {}

  void visit(ast::LiteralPatternNode& /*node*/) override {}
  void visit(const ast::LiteralPatternNode& /*node*/) override {}
  void visit(ast::IdentifierPatternNode& /*node*/) override {}
  void visit(const ast::IdentifierPatternNode& /*node*/) override {}
  void visit(ast::ArrayPatternNode& /*node*/) override {}
  void visit(const ast::ArrayPatternNode& /*node*/) override {}
  void visit(ast::ObjectPatternNode& /*node*/) override {}
  void visit(const ast::ObjectPatternNode& /*node*/) override {}
  void visit(ast::WildcardPatternNode& /*node*/) override {}
  void visit(const ast::WildcardPatternNode& /*node*/) override {}
  void visit(ast::GuardPatternNode& /*node*/) override {}
  void visit(const ast::GuardPatternNode& /*node*/) override {}
  void visit(ast::RangePatternNode& /*node*/) override {}
  void visit(const ast::RangePatternNode& /*node*/) override {}
  void visit(ast::OrPatternNode& /*node*/) override {}
  void visit(const ast::OrPatternNode& /*node*/) override {}
  void visit(ast::SpreadPatternNode& /*node*/) override {}
  void visit(const ast::SpreadPatternNode& /*node*/) override {}
  void visit(ast::TuplePatternNode& /*node*/) override {}
  void visit(const ast::TuplePatternNode& /*node*/) override {}
  void visit(ast::VariantPatternNode& /*node*/) override {}
  void visit(const ast::VariantPatternNode& /*node*/) override {}

  void visit(ast::TupleDestructuringNode& /*node*/) override {}
  void visit(const ast::TupleDestructuringNode& /*node*/) override {}
  void visit(ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(const ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(ast::ArrayDestructuringNode& /*node*/) override {}
  void visit(const ast::ArrayDestructuringNode& /*node*/) override {}

  void visit(ast::ParameterNode& /*node*/) override {}
  void visit(const ast::ParameterNode& /*node*/) override {}
  void visit(ast::ArgumentNode& /*node*/) override {}
  void visit(const ast::ArgumentNode& /*node*/) override {}
  void visit(ast::TypeParameterNode& /*node*/) override {}
  void visit(const ast::TypeParameterNode& /*node*/) override {}
  void visit(ast::ConstraintNode& /*node*/) override {}
  void visit(const ast::ConstraintNode& /*node*/) override {}
  void visit(ast::AttributeNode& /*node*/) override {}
  void visit(const ast::AttributeNode& /*node*/) override {}
  void visit(ast::DecoratorNode& /*node*/) override {}
  void visit(const ast::DecoratorNode& /*node*/) override {}
  void visit(ast::EnumVariantNode& /*node*/) override {}
  void visit(const ast::EnumVariantNode& /*node*/) override {}
};

class SemanticAnalyzer::VariableDeclarationCollector : public NoOpASTVisitor {
 private:
  SemanticAnalyzer& analyzer_;

 public:
  using ast::ASTVisitor::visit;

  void enter_scope_for(ast::ASTNode& node, Position start_pos) {
    analyzer_.enter_scope(start_pos);
    analyzer_.scope_ids_by_node_[&node] = analyzer_.current_scope_id_;
  }

  explicit VariableDeclarationCollector(SemanticAnalyzer& analyzer)
      : analyzer_(analyzer) {}

  // Only collect declarations, don't analyze usage yet
  void visit(ast::VariableDeclNode& node) override {
    analyzer_.declare_variable(node.name, node.position);
    if (node.initializer) {
      // A variable with an initializer is initialized at its declaration site.
      analyzer_.mark_variable_initialized(node.name, node.position);
      node.initializer->accept(*this);
    }
  }

  void visit(ast::FunctionDeclNode& node) override {
    enter_scope_for(node, node.position);

    // Declare parameters
    for (auto& param : node.parameters) {
      analyzer_.declare_variable(param->name, param->position, true);
    }

    // Visit function body for nested declarations
    if (node.body) {
      node.body->accept(*this);
    }

    analyzer_.exit_scope(node.position);
  }

  void visit(ast::DeclarationStmtNode& node) override {
    if (node.declaration) {
      node.declaration->accept(*this);
    }
  }

  void visit(ast::BlockStmtNode& node) override {
    if (node.creates_scope) {
      enter_scope_for(node, node.position);
    }

    for (auto& stmt : node.statements) {
      stmt->accept(*this);
    }

    if (node.creates_scope) {
      analyzer_.exit_scope(node.position);
    }
  }

  // Pattern matching - variable declarations in patterns
  void visit(ast::IdentifierPatternNode& node) override {
    analyzer_.declare_variable(node.name, node.position);
  }

  void visit(ast::LiteralPatternNode& node) override {
    if (node.literal) {
      node.literal->accept(*this);
    }
  }

  void visit(ast::ArrayPatternNode& node) override {
    for (auto& elem : node.elements) {
      if (elem.pattern) {
        elem.pattern->accept(*this);
      }
    }
  }

  void visit(ast::ObjectPatternNode& node) override {
    for (auto& prop : node.properties) {
      if (prop.pattern) {
        prop.pattern->accept(*this);
      }
    }
    if (node.rest_name && !node.rest_name->empty()) {
      analyzer_.declare_variable(*node.rest_name, node.position);
    }
  }

  void visit(ast::GuardPatternNode& node) override {
    if (node.pattern) {
      node.pattern->accept(*this);
    }
    if (node.guard_condition) {
      node.guard_condition->accept(*this);
    }
  }

  void visit(ast::RangePatternNode& node) override {
    if (node.start) {
      node.start->accept(*this);
    }
    if (node.end) {
      node.end->accept(*this);
    }
  }

  void visit(ast::OrPatternNode& node) override {
    for (auto& alt : node.alternatives) {
      if (alt) {
        alt->accept(*this);
      }
    }
  }

  void visit(ast::SpreadPatternNode& node) override {
    if (node.inner_pattern) {
      node.inner_pattern->accept(*this);
    }
  }

  void visit(ast::TuplePatternNode& node) override {
    for (auto& elem : node.elements) {
      if (elem) {
        elem->accept(*this);
      }
    }
  }

  void visit(ast::VariantPatternNode& node) override {
    for (auto& elem : node.tuple_elements) {
      if (elem) {
        elem->accept(*this);
      }
    }
    for (auto& field : node.struct_fields) {
      if (field.pattern) {
        field.pattern->accept(*this);
      }
    }
    if (node.has_rest && node.rest_name && !node.rest_name->empty()) {
      analyzer_.declare_variable(*node.rest_name, node.position);
    }
  }

  // For loops with variable declarations
  void visit(ast::ForStmtNode& node) override {
    enter_scope_for(node, node.position);

    for (const auto& v : node.loop_variables) {
      analyzer_.declare_variable(v, node.position);
      analyzer_.mark_variable_initialized(v, node.position);
    }

    // Only analyze initializer for declarations
    if (node.init) {
      node.init->accept(*this);
    }

    if (node.iterable) {
      node.iterable->accept(*this);
    }

    // Visit body for nested declarations
    if (node.body) {
      node.body->accept(*this);
    }

    if (node.else_body) {
      node.else_body->accept(*this);
    }
    analyzer_.exit_scope(node.position);
  }

  void visit(ast::ExpressionStmtNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
  }

  void visit(ast::ReturnStmtNode& node) override {
    if (node.value) {
      node.value->accept(*this);
    }
  }

  void visit(ast::ThrowStmtNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
  }

  void visit(ast::IfStmtNode& node) override {
    if (node.condition) {
      node.condition->accept(*this);
    }
    if (node.then_body) {
      node.then_body->accept(*this);
    }
    for (auto& elif : node.else_ifs) {
      if (elif.condition) {
        elif.condition->accept(*this);
      }
      if (elif.body) {
        elif.body->accept(*this);
      }
    }
    if (node.else_body) {
      node.else_body->accept(*this);
    }
  }

  void visit(ast::WhileStmtNode& node) override {
    if (node.condition) {
      node.condition->accept(*this);
    }
    if (node.body) {
      node.body->accept(*this);
    }
    if (node.else_body) {
      node.else_body->accept(*this);
    }
  }

  // Match statements - collect pattern variables
  void visit(ast::MatchStmtNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
    for (auto& arm : node.arms) {
      if (!arm.body) {
        continue;
      }

      if (arm.body->creates_scope) {
        enter_scope_for(*arm.body, arm.body->position);
      }

      if (arm.pattern) {
        arm.pattern->accept(*this);
      }

      if (arm.guard && arm.guard.value()) {
        arm.guard.value()->accept(*this);
      }

      for (auto& stmt : arm.body->statements) {
        if (stmt) {
          stmt->accept(*this);
        }
      }

      if (arm.body->creates_scope) {
        analyzer_.exit_scope(arm.body->position);
      }
    }
  }

  // Try-catch statements - collect exception variables
  void visit(ast::TryStmtNode& node) override {
    // Visit try block
    if (node.try_body) {
      node.try_body->accept(*this);
    }

    // Catch clauses
    for (auto& catch_clause : node.catch_clauses) {
      if (!catch_clause.body) {
        continue;
      }

      if (catch_clause.body->creates_scope) {
        enter_scope_for(*catch_clause.body, catch_clause.body->position);
      }

      // Exception variable declaration
      if (catch_clause.variable_name && !catch_clause.variable_name->empty()) {
        analyzer_.declare_variable(*catch_clause.variable_name,
                                  catch_clause.body->position);
      }

      for (auto& stmt : catch_clause.body->statements) {
        if (stmt) {
          stmt->accept(*this);
        }
      }

      if (catch_clause.body->creates_scope) {
        analyzer_.exit_scope(catch_clause.body->position);
      }
    }

    // Finally block
    if (node.finally_body) {
      node.finally_body->accept(*this);
    }
  }

  void visit(ast::TupleDestructuringNode& node) override {
    for (const auto& name : node.names) {
      if (!name.empty()) {
        analyzer_.declare_variable(name, node.position);
      }
    }
    if (node.has_rest && !node.rest_name.empty()) {
      analyzer_.declare_variable(node.rest_name, node.position);
    }
    if (node.initializer) {
      node.initializer->accept(*this);
    }
  }

  void visit(ast::ObjectDestructuringNode& node) override {
    for (const auto& prop : node.properties) {
      if (!prop.second.empty()) {
        analyzer_.declare_variable(prop.second, node.position);
      }
    }
    if (node.initializer) {
      node.initializer->accept(*this);
    }
  }

  void visit(ast::ArrayDestructuringNode& node) override {
    for (const auto& name : node.names) {
      if (!name.empty()) {
        analyzer_.declare_variable(name, node.position);
      }
    }
    if (node.has_rest && !node.rest_name.empty()) {
      analyzer_.declare_variable(node.rest_name, node.position);
    }
    if (node.initializer) {
      node.initializer->accept(*this);
    }
  }

  void visit(ast::AssignmentNode& node) override {
    if (node.left) {
      node.left->accept(*this);
    }
    if (node.right) {
      node.right->accept(*this);
    }
  }

  void visit(ast::BinaryOpNode& node) override {
    if (node.left) {
      node.left->accept(*this);
    }
    if (node.right) {
      node.right->accept(*this);
    }
  }

  void visit(ast::UnaryOpNode& node) override {
    if (node.operand) {
      node.operand->accept(*this);
    }
  }

  void visit(ast::TernaryNode& node) override {
    if (node.condition) {
      node.condition->accept(*this);
    }
    if (node.true_expr) {
      node.true_expr->accept(*this);
    }
    if (node.false_expr) {
      node.false_expr->accept(*this);
    }
  }

  void visit(ast::CallNode& node) override {
    if (node.callee) {
      node.callee->accept(*this);
    }
    for (auto& arg : node.arguments) {
      if (arg.value) {
        arg.value->accept(*this);
      }
    }
  }

  void visit(ast::MemberAccessNode& node) override {
    if (node.object) {
      node.object->accept(*this);
    }
  }

  void visit(ast::IndexAccessNode& node) override {
    if (node.object) {
      node.object->accept(*this);
    }
    if (node.index) {
      node.index->accept(*this);
    }
  }

  void visit(ast::ArrayLiteralNode& node) override {
    for (auto& elem : node.elements) {
      if (elem) {
        elem->accept(*this);
      }
    }
  }

  void visit(ast::ObjectLiteralNode& node) override {
    for (auto& prop : node.properties) {
      if (prop.value) {
        prop.value->accept(*this);
      }
    }
  }

  void visit(ast::SpreadElementNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
  }

  void visit(ast::StringLiteralNode& node) override {
    for (auto& interp : node.interpolations) {
      if (interp) {
        interp->accept(*this);
      }
    }
  }

  // Lambda expressions
  void visit(ast::LambdaNode& node) override {
    enter_scope_for(node, node.position);

    analyzer_.lambda_scope_stack_.push_back(analyzer_.current_scope_id_);

    // Declare parameters
    for (auto& param : node.parameters) {
      analyzer_.declare_variable(param->name, param->position, true);
    }

    // Visit body for nested declarations
    if (node.body) {
      node.body->accept(*this);
    }

    if (!analyzer_.lambda_scope_stack_.empty()) {
      analyzer_.lambda_scope_stack_.pop_back();
    }
    analyzer_.exit_scope(node.position);
  }

  void visit(const ast::SpreadElementNode& /*node*/) override {}
  void visit(ast::RegexLiteralNode& /*node*/) override {}
  void visit(const ast::RegexLiteralNode& /*node*/) override {}
  void visit(const ast::DeclarationStmtNode& /*node*/) override {}
  void visit(ast::TypeReferenceNode& /*node*/) override {}
  void visit(const ast::TypeReferenceNode& /*node*/) override {}
  void visit(ast::SimpleTypeNode& /*node*/) override {}
  void visit(const ast::SimpleTypeNode& /*node*/) override {}
  void visit(ast::ArrayTypeNode& /*node*/) override {}
  void visit(const ast::ArrayTypeNode& /*node*/) override {}
  void visit(ast::TupleTypeNode& /*node*/) override {}
  void visit(const ast::TupleTypeNode& /*node*/) override {}
  void visit(ast::UnionTypeNode& /*node*/) override {}
  void visit(const ast::UnionTypeNode& /*node*/) override {}
  void visit(ast::FunctionTypeNode& /*node*/) override {}
  void visit(const ast::FunctionTypeNode& /*node*/) override {}
  void visit(ast::GenericTypeNode& /*node*/) override {}
  void visit(const ast::GenericTypeNode& /*node*/) override {}
  void visit(ast::OptionalTypeNode& /*node*/) override {}
  void visit(const ast::OptionalTypeNode& /*node*/) override {}
  void visit(ast::ResultTypeNode& /*node*/) override {}
  void visit(const ast::ResultTypeNode& /*node*/) override {}
  void visit(const ast::LiteralPatternNode& /*node*/) override {}
  void visit(const ast::ArrayPatternNode& /*node*/) override {}
  void visit(const ast::ObjectPatternNode& /*node*/) override {}
  void visit(ast::WildcardPatternNode& /*node*/) override {}
  void visit(const ast::WildcardPatternNode& /*node*/) override {}
  void visit(const ast::GuardPatternNode& /*node*/) override {}
  void visit(const ast::RangePatternNode& /*node*/) override {}
  void visit(const ast::OrPatternNode& /*node*/) override {}
  void visit(const ast::SpreadPatternNode& /*node*/) override {}
  void visit(const ast::TuplePatternNode& /*node*/) override {}
  void visit(const ast::VariantPatternNode& /*node*/) override {}
  void visit(const ast::TupleDestructuringNode& /*node*/) override {}
  void visit(const ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(const ast::ArrayDestructuringNode& /*node*/) override {}
  void visit(ast::ParameterNode& /*node*/) override {}
  void visit(const ast::ParameterNode& /*node*/) override {}
  void visit(ast::ArgumentNode& /*node*/) override {}
  void visit(const ast::ArgumentNode& /*node*/) override {}
  void visit(ast::TypeParameterNode& /*node*/) override {}
  void visit(const ast::TypeParameterNode& /*node*/) override {}
  void visit(ast::ConstraintNode& /*node*/) override {}
  void visit(const ast::ConstraintNode& /*node*/) override {}
  void visit(ast::AttributeNode& /*node*/) override {}
  void visit(const ast::AttributeNode& /*node*/) override {}
  void visit(ast::DecoratorNode& /*node*/) override {}
  void visit(const ast::DecoratorNode& /*node*/) override {}
  void visit(ast::EnumVariantNode& /*node*/) override {}
  void visit(const ast::EnumVariantNode& /*node*/) override {}
};

// ============================================================================
// Variable Usage Visitor Implementation
// ============================================================================

class SemanticAnalyzer::VariableUsageVisitor : public NoOpASTVisitor {
 private:
  SemanticAnalyzer& analyzer_;

  void enter_existing_scope_for(ast::ASTNode& node, Position pos) {
    auto it = analyzer_.scope_ids_by_node_.find(&node);
    if (it != analyzer_.scope_ids_by_node_.end()) {
      const std::string& id = it->second;
      if (!id.empty() && analyzer_.scopes_.find(id) != analyzer_.scopes_.end()) {
        analyzer_.scope_stack_.push_back(id);
        analyzer_.current_scope_id_ = id;
        return;
      }
    }
    analyzer_.enter_scope(pos);
  }

 public:
  using ast::ASTVisitor::visit;

  explicit VariableUsageVisitor(SemanticAnalyzer& analyzer)
      : analyzer_(analyzer) {}

  // Variable declarations
  void visit(ast::VariableDeclNode& node) override {
    if (node.initializer) {
      node.initializer->accept(*this);
    }
  }

  // Function declarations
  void visit(ast::FunctionDeclNode& node) override {
    enter_existing_scope_for(node, node.position);

    for (auto& param : node.parameters) {
      if (param && param->default_value) {
        param->default_value->accept(*this);
      }
    }

    // Analyze function body
    if (node.body) {
      node.body->accept(*this);
    }

    analyzer_.exit_scope(node.position);
  }

  // Block statements (create new scope)
  void visit(ast::BlockStmtNode& node) override {
    if (node.creates_scope) {
      enter_existing_scope_for(node, node.position);
    }

    for (auto& stmt : node.statements) {
      stmt->accept(*this);
    }

    if (node.creates_scope) {
      analyzer_.exit_scope(node.position);
    }
  }

  // Variable usage in expressions
  void visit(ast::IdentifierNode& node) override {
    analyzer_.use_variable(node.name, node.position);
  }

  // Pattern matching - variable declarations in patterns
  void visit(ast::IdentifierPatternNode& node) override {
    analyzer_.declare_variable(node.name, node.position);
  }

  // For loops with variable declarations
  void visit(ast::ForStmtNode& node) override {
    enter_existing_scope_for(node, node.position);

    // Analyze initializer (may declare variables)
    if (node.init) {
      node.init->accept(*this);
    }

    if (node.iterable) {
      node.iterable->accept(*this);
    }

    // Analyze condition
    if (node.condition) {
      node.condition->accept(*this);
    }

    // Analyze update expression
    if (node.update) {
      node.update->accept(*this);
    }

    // Analyze body
    if (node.body) {
      node.body->accept(*this);
    }
    analyzer_.exit_scope(node.position);
  }

  void visit(ast::ExpressionStmtNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
  }

  void visit(ast::ReturnStmtNode& node) override {
    if (node.value) {
      node.value->accept(*this);
    }
  }

  void visit(ast::ThrowStmtNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
  }

  void visit(ast::BinaryOpNode& node) override {
    if (node.left) {
      node.left->accept(*this);
    }
    if (node.right) {
      node.right->accept(*this);
    }
  }

  void visit(ast::UnaryOpNode& node) override {
    if (node.operand) {
      node.operand->accept(*this);
    }
  }

  void visit(ast::TernaryNode& node) override {
    if (node.condition) {
      node.condition->accept(*this);
    }
    if (node.true_expr) {
      node.true_expr->accept(*this);
    }
    if (node.false_expr) {
      node.false_expr->accept(*this);
    }
  }

  void visit(ast::CallNode& node) override {
    if (node.callee) {
      node.callee->accept(*this);
    }
    for (auto& arg : node.arguments) {
      if (arg.value) {
        arg.value->accept(*this);
      }
    }
  }

  void visit(ast::MemberAccessNode& node) override {
    if (node.object) {
      node.object->accept(*this);
    }
  }

  void visit(ast::IndexAccessNode& node) override {
    if (node.object) {
      node.object->accept(*this);
    }
    if (node.index) {
      node.index->accept(*this);
    }
  }

  void visit(ast::ArrayLiteralNode& node) override {
    for (auto& elem : node.elements) {
      if (elem) {
        elem->accept(*this);
      }
    }
  }

  void visit(ast::ObjectLiteralNode& node) override {
    for (auto& prop : node.properties) {
      if (prop.value) {
        prop.value->accept(*this);
      }
    }
  }

  void visit(ast::SpreadElementNode& node) override {
    if (node.expression) {
      node.expression->accept(*this);
    }
  }

  void visit(ast::StringLiteralNode& node) override {
    for (auto& interp : node.interpolations) {
      if (interp) {
        interp->accept(*this);
      }
    }
  }

  void visit(ast::DeclarationStmtNode& node) override {
    if (node.declaration) {
      node.declaration->accept(*this);
    }
  }

  // While loops
  void visit(ast::WhileStmtNode& node) override {
    // Condition is evaluated in outer scope
    if (node.condition) {
      node.condition->accept(*this);
    }

    // Body creates new scope
    if (node.body) {
      node.body->accept(*this);
    }
  }

  // If statements
  void visit(ast::IfStmtNode& node) override {
    // Condition in current scope
    if (node.condition) {
      node.condition->accept(*this);
    }

    if (node.then_body) {
      node.then_body->accept(*this);
    }
    for (auto& elif : node.else_ifs) {
      if (elif.condition) {
        elif.condition->accept(*this);
      }
      if (elif.body) {
        elif.body->accept(*this);
      }
    }
    if (node.else_body) {
      node.else_body->accept(*this);
    }
  }

  // Match statements
  void visit(ast::MatchStmtNode& node) override {
    // Analyze match expression
    if (node.expression) {
      node.expression->accept(*this);
    }

    for (auto& arm : node.arms) {
      if (!arm.body) {
        continue;
      }

      if (arm.body->creates_scope) {
        enter_existing_scope_for(*arm.body, arm.body->position);
      }

      if (arm.pattern) {
        arm.pattern->accept(*this);
      }

      if (arm.guard && arm.guard.value()) {
        arm.guard.value()->accept(*this);
      }

      for (auto& stmt : arm.body->statements) {
        if (stmt) {
          stmt->accept(*this);
        }
      }

      if (arm.body->creates_scope) {
        analyzer_.exit_scope(arm.body->position);
      }
    }
  }

  // Try-catch statements
  void visit(ast::TryStmtNode& node) override {
    // Try block
    if (node.try_body) {
      node.try_body->accept(*this);
    }

    for (auto& catch_clause : node.catch_clauses) {
      if (!catch_clause.body) {
        continue;
      }

      if (catch_clause.body->creates_scope) {
        enter_existing_scope_for(*catch_clause.body, catch_clause.body->position);
      }

      for (auto& stmt : catch_clause.body->statements) {
        if (stmt) {
          stmt->accept(*this);
        }
      }

      if (catch_clause.body->creates_scope) {
        analyzer_.exit_scope(catch_clause.body->position);
      }
    }

    // Finally block
    if (node.finally_body) {
      node.finally_body->accept(*this);
    }
  }

  // Assignment expressions (LHS might be declaration)
  void visit(ast::AssignmentNode& node) override {
    // Analyze RHS first
    if (node.right) {
      node.right->accept(*this);
    }

    // The LHS is a write target, so a plain assignment initializes the
    // variable rather than reading it. Mark it as initialized before visiting.
    if (auto* ident =
            dynamic_cast<ast::IdentifierNode*>(node.left.get())) {
      analyzer_.mark_variable_initialized(ident->name, node.position);
    }

    // Then LHS (which might be a variable usage)
    if (node.left) {
      node.left->accept(*this);
    }
  }

  // Lambda expressions (create new scope)
  void visit(ast::LambdaNode& node) override {
    enter_existing_scope_for(node, node.position);

    analyzer_.lambda_scope_stack_.push_back(analyzer_.current_scope_id_);

    for (auto& param : node.parameters) {
      if (param && param->default_value) {
        param->default_value->accept(*this);
      }
    }

    // Analyze body
    if (node.body) {
      node.body->accept(*this);
    }

    if (!analyzer_.lambda_scope_stack_.empty()) {
      analyzer_.lambda_scope_stack_.pop_back();
    }
    analyzer_.exit_scope(node.position);
  }

  void visit(const ast::SpreadElementNode& /*node*/) override {}
  void visit(ast::RegexLiteralNode& /*node*/) override {}
  void visit(const ast::RegexLiteralNode& /*node*/) override {}
  void visit(const ast::DeclarationStmtNode& /*node*/) override {}
  void visit(ast::TypeReferenceNode& /*node*/) override {}
  void visit(const ast::TypeReferenceNode& /*node*/) override {}
  void visit(ast::SimpleTypeNode& /*node*/) override {}
  void visit(const ast::SimpleTypeNode& /*node*/) override {}
  void visit(ast::ArrayTypeNode& /*node*/) override {}
  void visit(const ast::ArrayTypeNode& /*node*/) override {}
  void visit(ast::TupleTypeNode& /*node*/) override {}
  void visit(const ast::TupleTypeNode& /*node*/) override {}
  void visit(ast::UnionTypeNode& /*node*/) override {}
  void visit(const ast::UnionTypeNode& /*node*/) override {}
  void visit(ast::FunctionTypeNode& /*node*/) override {}
  void visit(const ast::FunctionTypeNode& /*node*/) override {}
  void visit(ast::GenericTypeNode& /*node*/) override {}
  void visit(const ast::GenericTypeNode& /*node*/) override {}
  void visit(ast::OptionalTypeNode& /*node*/) override {}
  void visit(const ast::OptionalTypeNode& /*node*/) override {}
  void visit(ast::ResultTypeNode& /*node*/) override {}
  void visit(const ast::ResultTypeNode& /*node*/) override {}
  void visit(ast::LiteralPatternNode& /*node*/) override {}
  void visit(const ast::LiteralPatternNode& /*node*/) override {}
  void visit(ast::ArrayPatternNode& /*node*/) override {}
  void visit(const ast::ArrayPatternNode& /*node*/) override {}
  void visit(ast::ObjectPatternNode& /*node*/) override {}
  void visit(const ast::ObjectPatternNode& /*node*/) override {}
  void visit(ast::WildcardPatternNode& /*node*/) override {}
  void visit(const ast::WildcardPatternNode& /*node*/) override {}
  void visit(ast::GuardPatternNode& /*node*/) override {}
  void visit(const ast::GuardPatternNode& /*node*/) override {}
  void visit(ast::RangePatternNode& /*node*/) override {}
  void visit(const ast::RangePatternNode& /*node*/) override {}
  void visit(ast::OrPatternNode& /*node*/) override {}
  void visit(const ast::OrPatternNode& /*node*/) override {}
  void visit(ast::SpreadPatternNode& /*node*/) override {}
  void visit(const ast::SpreadPatternNode& /*node*/) override {}
  void visit(ast::TuplePatternNode& /*node*/) override {}
  void visit(const ast::TuplePatternNode& /*node*/) override {}
  void visit(ast::VariantPatternNode& /*node*/) override {}
  void visit(const ast::VariantPatternNode& /*node*/) override {}
  void visit(ast::TupleDestructuringNode& /*node*/) override {}
  void visit(const ast::TupleDestructuringNode& /*node*/) override {}
  void visit(ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(const ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(ast::ArrayDestructuringNode& /*node*/) override {}
  void visit(const ast::ArrayDestructuringNode& /*node*/) override {}
  void visit(ast::ParameterNode& /*node*/) override {}
  void visit(const ast::ParameterNode& /*node*/) override {}
  void visit(ast::ArgumentNode& /*node*/) override {}
  void visit(const ast::ArgumentNode& /*node*/) override {}
  void visit(ast::TypeParameterNode& /*node*/) override {}
  void visit(const ast::TypeParameterNode& /*node*/) override {}
  void visit(ast::ConstraintNode& /*node*/) override {}
  void visit(const ast::ConstraintNode& /*node*/) override {}
  void visit(ast::AttributeNode& /*node*/) override {}
  void visit(const ast::AttributeNode& /*node*/) override {}
  void visit(ast::DecoratorNode& /*node*/) override {}
  void visit(const ast::DecoratorNode& /*node*/) override {}
  void visit(ast::EnumVariantNode& /*node*/) override {}
  void visit(const ast::EnumVariantNode& /*node*/) override {}
};

std::unique_ptr<ast::ASTVisitor>
SemanticAnalyzer::create_variable_declaration_collector() {
  return std::make_unique<VariableDeclarationCollector>(*this);
}

std::unique_ptr<ast::ASTVisitor> SemanticAnalyzer::create_variable_usage_visitor() {
  return std::make_unique<VariableUsageVisitor>(*this);
}

}  // namespace sivert::semantic
