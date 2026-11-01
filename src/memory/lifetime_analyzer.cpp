#include "lifetime_analyzer.hpp"
#include "../parser/ast/expressions.hpp"
#include "../parser/ast/statements.hpp"
#include "../parser/ast/declarations.hpp"
#include <algorithm>
#include <iostream>

namespace sivert::memory {

LifetimeAnalyzer::LifetimeAnalyzer(semantic::SymbolTable& symbols,
                                   OwnershipAnalyzer& ownership)
    : symbols_(symbols), ownership_(ownership), next_lifetime_id_(1) {
  // Create static lifetime
  static_lifetime_ = 0;
  lifetimes_.emplace(static_lifetime_,
                     Lifetime(static_lifetime_, "static", Position{}));
  lifetimes_[static_lifetime_].is_static = true;
  stats_.lifetimes_created++;

  // Set initial current lifetime to static
  current_lifetime_ = static_lifetime_;
}

void LifetimeAnalyzer::analyze(ast::ASTNode* node) {
  if (!node)
    return;

  switch (node->type) {
    case ast::NodeType::PROGRAM:
      analyze_program(static_cast<ast::Program*>(node));
      break;
    case ast::NodeType::VARIABLE_DECL:
    case ast::NodeType::FUNCTION_DECL:
    case ast::NodeType::CLASS_DECL:
      analyze_declaration(static_cast<ast::Declaration*>(node));
      break;
    default:
      if (auto* stmt = dynamic_cast<ast::Statement*>(node))
        analyze_statement(stmt);
      else if (auto* expr = dynamic_cast<ast::Expression*>(node))
        analyze_expression(expr);
      break;
  }
}

void LifetimeAnalyzer::analyze_program(ast::Program* program) {
  if (!program)
    return;

  enter_lifetime_scope("global", Position{});

  for (auto& decl : program->declarations) {
    analyze_declaration(decl.get());
  }

  // Solve all lifetime constraints
  solve_constraints();

  exit_lifetime_scope(Position{});
}

void LifetimeAnalyzer::analyze_declaration(ast::Declaration* decl) {
  if (!decl)
    return;

  switch (decl->type) {
    case ast::NodeType::VARIABLE_DECL:
      analyze_variable_decl(static_cast<ast::VariableDeclNode*>(decl));
      break;
    case ast::NodeType::FUNCTION_DECL:
      analyze_function_decl(static_cast<ast::FunctionDeclNode*>(decl));
      break;
    default:
      break;
  }
}

void LifetimeAnalyzer::analyze_statement(ast::Statement* stmt) {
  if (!stmt)
    return;

  switch (stmt->type) {
    case ast::NodeType::DECLARATION_STMT: {
      auto* declaration = static_cast<ast::DeclarationStmtNode*>(stmt);
      analyze_declaration(declaration->declaration.get());
      break;
    }
    case ast::NodeType::RETURN_STMT:
      analyze_return(static_cast<ast::ReturnStmtNode*>(stmt));
      break;
    case ast::NodeType::BLOCK_STMT: {
      auto* block = static_cast<ast::BlockStmtNode*>(stmt);
      enter_lifetime_scope("block", block->position);
      for (auto& s : block->statements)
        analyze_statement(s.get());
      exit_lifetime_scope(block->position);
      break;
    }
    case ast::NodeType::IF_STMT: {
      auto* if_stmt = static_cast<ast::IfStmtNode*>(stmt);
      if (if_stmt->condition)
        analyze_expression(if_stmt->condition.get());
      if (if_stmt->then_body)
        analyze_statement(if_stmt->then_body.get());
      if (if_stmt->else_body)
        analyze_statement(if_stmt->else_body.get());
      break;
    }
    case ast::NodeType::EXPRESSION_STMT: {
      auto* expr_stmt = static_cast<ast::ExpressionStmtNode*>(stmt);
      if (expr_stmt->expression)
        analyze_expression(expr_stmt->expression.get());
      break;
    }
    default:
      break;
  }
}

void LifetimeAnalyzer::analyze_expression(ast::Expression* expr) {
  if (!expr)
    return;

  switch (expr->type) {
    case ast::NodeType::ASSIGNMENT:
      analyze_assignment(static_cast<ast::AssignmentNode*>(expr));
      break;
    case ast::NodeType::CALL:
      analyze_call(static_cast<ast::CallNode*>(expr));
      break;
    case ast::NodeType::MEMBER_ACCESS:
      infer_member_access_lifetime(static_cast<ast::MemberAccessNode*>(expr));
      break;
    case ast::NodeType::INDEX_ACCESS:
      infer_index_access_lifetime(static_cast<ast::IndexAccessNode*>(expr));
      break;
    case ast::NodeType::IDENTIFIER: {
      auto* ident = static_cast<ast::IdentifierNode*>(expr);
      auto lifetime = get_variable_lifetime(ident->name);
      if (lifetime == 0 && !ident->name.empty()) {
        ownership_.can_use_variable(ident->name, ident->position);
      }
      break;
    }
    default:
      break;
  }
}

void LifetimeAnalyzer::analyze_variable_decl(ast::VariableDeclNode* decl) {
  if (!decl)
    return;

  set_variable_lifetime(decl->name, current_lifetime_);

  if (decl->initializer) {
    analyze_expression(decl->initializer.get());
    auto init_lifetime = infer_expression_lifetime(decl->initializer.get());

    if (init_lifetime != 0 && init_lifetime != current_lifetime_) {
      add_lifetime_constraint(current_lifetime_, init_lifetime, decl->position);
    }
  }
}

void LifetimeAnalyzer::analyze_function_decl(ast::FunctionDeclNode* decl) {
  if (!decl)
    return;

  enter_lifetime_scope("function:" + decl->name, decl->position);

  for (auto& param : decl->parameters) {
    set_variable_lifetime(param->name, current_lifetime_);
  }

  if (decl->body) {
    analyze_statement(decl->body.get());
  }

  exit_lifetime_scope(decl->position);
}

void LifetimeAnalyzer::analyze_assignment(ast::AssignmentNode* assign) {
  if (!assign)
    return;

  if (auto* target = dynamic_cast<ast::IdentifierNode*>(assign->left.get())) {
    analyze_expression(assign->right.get());

    auto target_lifetime = get_variable_lifetime(target->name);
    auto value_lifetime = infer_expression_lifetime(assign->right.get());

    if (auto* value_ident =
            dynamic_cast<ast::IdentifierNode*>(assign->right.get())) {
      check_reference_validity(target->name, value_ident->name,
                               assign->position);
    }

    if (value_lifetime != 0 && target_lifetime != 0 &&
        value_lifetime != target_lifetime) {
      add_lifetime_constraint(target_lifetime, value_lifetime,
                              assign->position);
    }
  }
}

void LifetimeAnalyzer::analyze_return(ast::ReturnStmtNode* ret) {
  if (!ret || !ret->value)
    return;

  analyze_expression(ret->value.get());
  check_return_lifetime(ret->value.get(), ret->position);
}

void LifetimeAnalyzer::analyze_call(ast::CallNode* call) {
  if (!call)
    return;

  if (call->callee)
    analyze_expression(call->callee.get());

  for (auto& arg : call->arguments) {
    analyze_expression(arg.value.get());
  }
}

Lifetime::ID LifetimeAnalyzer::create_lifetime(const std::string& name,
                                               const Position& pos) {
  Lifetime::ID id = next_lifetime_id_++;
  lifetimes_.emplace(id, Lifetime(id, name, pos));
  stats_.lifetimes_created++;
  return id;
}

const Lifetime& LifetimeAnalyzer::get_lifetime(Lifetime::ID id) const {
  auto it = lifetimes_.find(id);
  if (it != lifetimes_.end())
    return it->second;
  return lifetimes_.at(static_lifetime_);
}

void LifetimeAnalyzer::add_lifetime_constraint(Lifetime::ID shorter,
                                               Lifetime::ID longer,
                                               const Position& pos) {
  LifetimeConstraint constraint;
  constraint.shorter = shorter;
  constraint.longer = longer;
  constraint.position = pos;
  constraint.reason = "lifetime requirement";
  constraints_.push_back(constraint);
}

bool LifetimeAnalyzer::check_lifetime_outlives(Lifetime::ID lifetime,
                                               Lifetime::ID other) const {
  if (lifetime == other)
    return true;
  if (lifetime == static_lifetime_)
    return true;
  if (other == static_lifetime_)
    return false;

  auto it = lifetimes_.find(lifetime);
  if (it != lifetimes_.end()) {
    return it->second.outlives(get_lifetime(other));
  }
  return false;
}

void LifetimeAnalyzer::establish_parent_child(Lifetime::ID parent,
                                              Lifetime::ID child) {
  auto parent_it = lifetimes_.find(parent);
  auto child_it = lifetimes_.find(child);

  if (parent_it != lifetimes_.end() && child_it != lifetimes_.end()) {
    parent_it->second.child_lifetimes.insert(child);
    child_it->second.parent_lifetimes.insert(parent);
  }
}

void LifetimeAnalyzer::set_variable_lifetime(const std::string& var_name,
                                             Lifetime::ID lifetime) {
  variable_lifetimes_[var_name] = lifetime;
}

Lifetime::ID LifetimeAnalyzer::get_variable_lifetime(
    const std::string& var_name) const {
  auto it = variable_lifetimes_.find(var_name);
  if (it != variable_lifetimes_.end())
    return it->second;
  return 0;
}

bool LifetimeAnalyzer::check_reference_validity(const std::string& reference,
                                                const std::string& target,
                                                const Position& pos) {
  auto ref_lifetime = get_variable_lifetime(reference);
  auto target_lifetime = get_variable_lifetime(target);

  if (ref_lifetime == 0 || target_lifetime == 0)
    return true;

  if (!check_lifetime_outlives(target_lifetime, ref_lifetime)) {
    report_dangling_reference(reference, target, pos, pos);
    return false;
  }

  return true;
}

bool LifetimeAnalyzer::check_return_lifetime(ast::Expression* return_value,
                                             const Position& pos) {
  if (!return_value)
    return true;

  auto* ident = dynamic_cast<ast::IdentifierNode*>(return_value);
  if (!ident) {
    if (auto* unary = dynamic_cast<ast::UnaryOpNode*>(return_value))
      ident = dynamic_cast<ast::IdentifierNode*>(unary->operand.get());
  }
  if (ident) {
    auto var_lifetime = get_variable_lifetime(ident->name);
    if (var_lifetime != 0 && var_lifetime != static_lifetime_ &&
        get_lifetime(var_lifetime).name == "block") {
      report_violation(
          MemoryViolationKind::RETURN_LOCAL_REFERENCE,
          "Returning reference to local variable '" + ident->name + "'", pos,
          "Consider returning an owned value or using 'static lifetime");
      return false;
    }
  }

  return true;
}

void LifetimeAnalyzer::enter_lifetime_scope(const std::string& name,
                                            const Position& pos) {
  lifetime_stack_.push(current_lifetime_);
  current_lifetime_ = create_lifetime(name, pos);

  if (!lifetime_stack_.empty()) {
    establish_parent_child(lifetime_stack_.top(), current_lifetime_);
  }
}

void LifetimeAnalyzer::exit_lifetime_scope(const Position& pos) {
  auto it = lifetimes_.find(current_lifetime_);
  if (it != lifetimes_.end()) {
    it->second.end_position = pos;
  }

  if (!lifetime_stack_.empty()) {
    current_lifetime_ = lifetime_stack_.top();
    lifetime_stack_.pop();
  } else {
    current_lifetime_ = static_lifetime_;
  }
}

Lifetime::ID LifetimeAnalyzer::infer_expression_lifetime(
    ast::Expression* expr) {
  if (!expr)
    return 0;

  switch (expr->type) {
    case ast::NodeType::IDENTIFIER: {
      auto* ident = static_cast<ast::IdentifierNode*>(expr);
      return get_variable_lifetime(ident->name);
    }
    case ast::NodeType::MEMBER_ACCESS:
      return infer_member_access_lifetime(
          static_cast<ast::MemberAccessNode*>(expr));
    case ast::NodeType::INDEX_ACCESS:
      return infer_index_access_lifetime(
          static_cast<ast::IndexAccessNode*>(expr));
    case ast::NodeType::STRING_LITERAL:
      return static_lifetime_;
    case ast::NodeType::INTEGER_LITERAL:
    case ast::NodeType::FLOAT_LITERAL:
    case ast::NodeType::BOOLEAN_LITERAL:
      return current_lifetime_;
    default:
      return current_lifetime_;
  }
}

Lifetime::ID LifetimeAnalyzer::infer_member_access_lifetime(
    ast::MemberAccessNode* node) {
  if (!node)
    return 0;
  return infer_expression_lifetime(node->object.get());
}

Lifetime::ID LifetimeAnalyzer::infer_index_access_lifetime(
    ast::IndexAccessNode* node) {
  if (!node)
    return 0;
  return infer_expression_lifetime(node->object.get());
}

bool LifetimeAnalyzer::solve_constraints() {
  bool all_satisfied = true;

  for (const auto& constraint : constraints_) {
    if (!check_constraint(constraint)) {
      all_satisfied = false;
    }
  }

  return all_satisfied;
}

bool LifetimeAnalyzer::check_constraint(const LifetimeConstraint& constraint) {
  if (!check_lifetime_outlives(constraint.longer, constraint.shorter)) {
    report_lifetime_too_short("<expression>", constraint.longer,
                              constraint.shorter, constraint.position);
    return false;
  }
  return true;
}

void LifetimeAnalyzer::report_violation(MemoryViolationKind kind,
                                        const std::string& message,
                                        const Position& pos,
                                        const std::string& suggestion) {
  violations_.emplace_back(kind, message, pos, suggestion);
  stats_.violations_found++;
}

void LifetimeAnalyzer::report_dangling_reference(const std::string& reference,
                                                 const std::string& target,
                                                 const Position& ref_pos,
                                                 const Position& target_pos) {
  std::string message = "Dangling reference: '" + reference +
                        "' may outlive '" + target + "' it borrows from";
  auto violation =
      MemoryViolation(MemoryViolationKind::BORROW_OUTLIVES_OWNER, message,
                      ref_pos, "Ensure borrowed data outlives the borrow");
  violation.related_positions.push_back(target_pos);
  violations_.push_back(violation);
  stats_.violations_found++;
}

void LifetimeAnalyzer::report_lifetime_too_short(const std::string& var_name,
                                                 Lifetime::ID required_lifetime,
                                                 Lifetime::ID actual_lifetime,
                                                 const Position& pos) {
  std::string message = "Lifetime constraint violated";
  if (!var_name.empty()) {
    message = "Variable '" + var_name + "' lifetime is too short";
  }

  auto req_lt = get_lifetime(required_lifetime);
  auto act_lt = get_lifetime(actual_lifetime);
  message += " (required: " + req_lt.to_string() +
             ", actual: " + act_lt.to_string() + ")";

  report_violation(MemoryViolationKind::USE_AFTER_FREE, message, pos,
                   "Extend the lifetime of the borrowed value");
}

}  // namespace sivert::memory
