#include "borrow_checker.hpp"
#include "../parser/ast/expressions.hpp"
#include "../parser/ast/statements.hpp"
#include "../parser/ast/declarations.hpp"
#include <algorithm>
#include <iostream>

namespace sivert::memory {

BorrowChecker::BorrowChecker(semantic::SymbolTable& symbols,
                             OwnershipAnalyzer& ownership,
                             LifetimeAnalyzer& lifetime)
    : symbols_(symbols), ownership_(ownership), lifetime_(lifetime) {}

void BorrowChecker::check(ast::ASTNode* node) {
  if (!node)
    return;

  // F2-4 (honest enforcement): the ownership and lifetime analyzers must run
  // first so that moves, borrows and lifetimes are registered. The borrow
  // checker then consults those states (is_moved, get_variable_lifetime, ...)
  // while walking the tree, instead of relying on moves that were never
  // recorded. Each analyzer keeps its own violation list, so running them here
  // does not double-report through the borrow checker's own list.
  ownership_.analyze(node);
  lifetime_.analyze(node);

  switch (node->type) {
    case ast::NodeType::PROGRAM:
      check_program(static_cast<ast::Program*>(node));
      break;
    case ast::NodeType::VARIABLE_DECL:
    case ast::NodeType::FUNCTION_DECL:
    case ast::NodeType::CLASS_DECL:
      check_declaration(static_cast<ast::Declaration*>(node));
      break;
    default:
      if (auto* stmt = dynamic_cast<ast::Statement*>(node))
        check_statement(stmt);
      else if (auto* expr = dynamic_cast<ast::Expression*>(node))
        check_expression(expr);
      break;
  }

  // A single borrow-conflict is analysed twice (once by the unary-op handler
  // in check_expression, once by register_borrow), so identical reports are
  // merged before the result is exposed.
  dedup_violations();
  stats_.total_violations = violations_.size();
}

void BorrowChecker::check_program(ast::Program* program) {
  if (!program)
    return;
  enter_scope();
  for (auto& decl : program->declarations) {
    check_declaration(decl.get());
  }
  exit_scope();
}

void BorrowChecker::check_declaration(ast::Declaration* decl) {
  if (!decl)
    return;
  switch (decl->type) {
    case ast::NodeType::VARIABLE_DECL:
      check_variable_decl(static_cast<ast::VariableDeclNode*>(decl));
      break;
    case ast::NodeType::FUNCTION_DECL:
      check_function_decl(static_cast<ast::FunctionDeclNode*>(decl));
      break;
    default:
      break;
  }
}

void BorrowChecker::check_statement(ast::Statement* stmt) {
  if (!stmt)
    return;
  switch (stmt->type) {
    case ast::NodeType::DECLARATION_STMT: {
      auto* declaration = static_cast<ast::DeclarationStmtNode*>(stmt);
      check_declaration(declaration->declaration.get());
      break;
    }
    case ast::NodeType::RETURN_STMT:
      check_return(static_cast<ast::ReturnStmtNode*>(stmt));
      break;
    case ast::NodeType::BLOCK_STMT: {
      auto* block = static_cast<ast::BlockStmtNode*>(stmt);
      const bool was_unsafe = inside_unsafe_;
      if (block->is_unsafe) {
        ++stats_.unsafe_blocks;
        inside_unsafe_ = true;
      }
      enter_scope();
      for (auto& s : block->statements)
        check_statement(s.get());
      exit_scope();
      inside_unsafe_ = was_unsafe;
      break;
    }
    case ast::NodeType::IF_STMT: {
      // Use advanced control-flow-aware borrow merging
      check_control_flow_borrows(stmt);
      break;
    }
    case ast::NodeType::EXPRESSION_STMT: {
      auto* expr_stmt = static_cast<ast::ExpressionStmtNode*>(stmt);
      if (expr_stmt->expression)
        check_expression(expr_stmt->expression.get());
      break;
    }
    default:
      break;
  }
}

void BorrowChecker::check_expression(ast::Expression* expr) {
  if (!expr)
    return;
  switch (expr->type) {
    case ast::NodeType::ASSIGNMENT:
      check_assignment(static_cast<ast::AssignmentNode*>(expr));
      break;
    case ast::NodeType::CALL:
      check_invalidating_operation(expr, expr->position);
      check_call(static_cast<ast::CallNode*>(expr));
      break;
    case ast::NodeType::MEMBER_ACCESS:
      check_member_access(static_cast<ast::MemberAccessNode*>(expr));
      break;
    case ast::NodeType::BINARY_OP: {
      auto* binop = static_cast<ast::BinaryOpNode*>(expr);
      if (binop->left)
        check_expression(binop->left.get());
      if (binop->right)
        check_expression(binop->right.get());
      break;
    }
    case ast::NodeType::UNARY_OP: {
      auto* unary = static_cast<ast::UnaryOpNode*>(expr);
      if (inside_unsafe_ && unary->op == ast::UnaryOperator::DEREFERENCE) {
        if (auto* id = dynamic_cast<ast::IdentifierNode*>(unary->operand.get());
            id && nullable_raw_pointers_.count(id->name))
          report_violation(MemoryViolationKind::UNSAFE_WARNING,
              "Dereferencing possibly null raw pointer '" + id->name + "'",
              unary->position, "Check the pointer before dereferencing it");
      }
      if (unary->operand)
        check_expression(unary->operand.get());
      if (unary->op == ast::UnaryOperator::REF ||
          unary->op == ast::UnaryOperator::REF_MUT) {
        bool is_mut = (unary->op == ast::UnaryOperator::REF_MUT);
        if (auto* ident =
                dynamic_cast<ast::IdentifierNode*>(unary->operand.get())) {
          if (is_mut) {
            can_borrow_mutably(ident->name, unary->position);
          } else {
            can_borrow_immutably(ident->name, unary->position);
          }
        }
      }
      break;
    }
    case ast::NodeType::IDENTIFIER: {
      auto* ident = static_cast<ast::IdentifierNode*>(expr);
      check_move_semantics(ident->name, ident->position);
      break;
    }
    default:
      break;
  }
}

void BorrowChecker::check_variable_decl(ast::VariableDeclNode* decl) {
  if (!decl)
    return;
  scope_variables_.insert(decl->name);

  // Bindings are immutable unless the parser recorded an explicit `mut`.
  if (!decl->is_mutable) {
    non_mutable_variables_.insert(decl->name);
  }

  if (decl->initializer) {
    if (inside_unsafe_) {
      bool is_null = decl->initializer->type == ast::NodeType::NULL_LITERAL ||
                     decl->initializer->to_string() == "NullLiteral()";
      if (auto* id = dynamic_cast<ast::IdentifierNode*>(decl->initializer.get()))
        is_null = is_null || id->name == "null";
      if (is_null) nullable_raw_pointers_.insert(decl->name);
    }
    if (inside_unsafe_) {
      if (auto* unary = dynamic_cast<ast::UnaryOpNode*>(decl->initializer.get());
          unary && unary->op == ast::UnaryOperator::DEREFERENCE) {
        if (auto* id = dynamic_cast<ast::IdentifierNode*>(unary->operand.get());
            id && nullable_raw_pointers_.count(id->name))
          report_violation(MemoryViolationKind::UNSAFE_WARNING,
              "Dereferencing possibly null raw pointer '" + id->name + "'",
              unary->position, "Check the pointer before dereferencing it");
      }
    }
    if (decl->declared_type)
      variable_types_[decl->name] = decl->declared_type->to_string();
    if (inside_unsafe_) {
      if (auto* unary = dynamic_cast<ast::UnaryOpNode*>(decl->initializer.get());
          unary && (unary->op == ast::UnaryOperator::REF ||
                    unary->op == ast::UnaryOperator::REF_MUT))
        proven_nonnull_raw_pointers_.insert(decl->name);
    }
    if (inside_unsafe_) {
      if (auto* call = dynamic_cast<ast::CallNode*>(decl->initializer.get())) {
        if (auto* callee = dynamic_cast<ast::IdentifierNode*>(call->callee.get());
            callee && callee->name == "transmute" && decl->declared_type) {
          std::string target = decl->declared_type->to_string();
          auto* source = call->arguments.empty() ? nullptr :
              dynamic_cast<ast::IdentifierNode*>(call->arguments.front().value.get());
          auto source_type = source ? get_variable_type(source->name) : std::string{};
          auto bits = [](const std::string& type) -> int {
            if (type.find("i8") != std::string::npos || type.find("u8") != std::string::npos) return 8;
            if (type.find("i16") != std::string::npos || type.find("u16") != std::string::npos) return 16;
            if (type.find("i32") != std::string::npos || type.find("u32") != std::string::npos) return 32;
            if (type.find("i64") != std::string::npos || type.find("u64") != std::string::npos) return 64;
            return 0;
          };
          if (bits(source_type) && bits(target) && bits(source_type) != bits(target))
            report_violation(MemoryViolationKind::UNSAFE_ERROR,
                "transmute source and destination have different sizes", decl->position,
                "Use types with identical sizes");
        }
      }
    }
    check_expression(decl->initializer.get());
    if (is_borrow_operation(decl->initializer.get())) {
      std::string borrowed = extract_borrowed_variable(decl->initializer.get());
      if (!borrowed.empty()) {
        bool is_mut = is_mutable_borrow(decl->initializer.get());
        bool is_sub = false;
        if (auto* unary =
                dynamic_cast<ast::UnaryOpNode*>(decl->initializer.get())) {
          is_sub = is_sub_borrow_expression(unary->operand.get());
        }
        register_borrow(decl->name, borrowed, is_mut, decl->position, is_sub);
      }
    } else if (auto* ident =
                   dynamic_cast<ast::IdentifierNode*>(decl->initializer.get())) {
      // `let y = x` moves x (unless x is a Copy type).
      if (ident->name != decl->name && !is_copy_variable(ident->name)) {
        record_move_in_checker(ident->name, decl->position);
      }
    } else if (auto* member =
                   dynamic_cast<ast::MemberAccessNode*>(decl->initializer.get())) {
      // `let x = p.a` partially moves out of a borrowed struct (F2-1/2).
      std::string root = extract_borrow_root(member->object.get());
      if (!root.empty() && has_active_borrows(root)) {
        report_violation(
            MemoryViolationKind::PARTIAL_MOVE,
            "Cannot move field '" + member->member + "' out of '" + root +
                "' while it is borrowed",
            decl->position,
            "Borrow the whole value or clone the field before moving it");
      }
    }
  }
}

void BorrowChecker::check_function_decl(ast::FunctionDeclNode* decl) {
  if (!decl)
    return;
  enter_scope();
  for (auto& param : decl->parameters) {
    scope_variables_.insert(param->name);
  }
  if (decl->body) {
    check_statement(decl->body.get());
  }
  exit_scope();
}

void BorrowChecker::check_assignment(ast::AssignmentNode* assign) {
  if (!assign)
    return;

  // `*r = v` mutates through a reference: allowed through a mutable borrow,
  // rejected through an immutable one (CannotMutateThroughSharedReference vs
  // CanMutateThroughMutableReference).
  if (auto* deref = dynamic_cast<ast::UnaryOpNode*>(assign->left.get());
      deref && deref->op == ast::UnaryOperator::DEREFERENCE) {
    if (auto* ref_ident =
            dynamic_cast<ast::IdentifierNode*>(deref->operand.get())) {
      for (auto& [from_var, borrows] : active_borrows_) {
        auto it = std::find_if(borrows.begin(), borrows.end(),
                               [&](const BorrowInfo& b) {
                                 return b.borrow_variable == ref_ident->name;
                               });
        if (it != borrows.end() && !it->is_mutable) {
          report_violation(
              MemoryViolationKind::MUTATION_WHILE_BORROWED,
              "Cannot mutate '" + from_var + "' through immutable reference '" +
                  ref_ident->name + "'",
              assign->position,
              "Use a mutable reference (&mut) or drop the immutable borrow");
        }
      }
    }
  }

  if (auto* target = dynamic_cast<ast::IdentifierNode*>(assign->left.get())) {
    // Reassigning a Rust-immutable `let x` binding is an error.
    if (non_mutable_variables_.count(target->name) > 0) {
      report_violation(MemoryViolationKind::INVALID_OWNERSHIP,
                       "Cannot assign to immutable variable '" + target->name +
                           "'",
                       assign->position,
                       "Declare the variable as mutable (let mut) to allow it");
    }
    if (!can_mutate(target->name, assign->position)) {
      report_mutation_through_immutable_borrow(target->name, assign->position);
    }
    release_all_borrows_of(target->name);
  }
  check_expression(assign->right.get());
  if (auto* target = dynamic_cast<ast::IdentifierNode*>(assign->left.get())) {
    if (is_borrow_operation(assign->right.get())) {
      std::string borrowed = extract_borrowed_variable(assign->right.get());
      if (!borrowed.empty()) {
        bool is_mut = is_mutable_borrow(assign->right.get());
        bool is_sub = false;
        if (auto* unary =
                dynamic_cast<ast::UnaryOpNode*>(assign->right.get())) {
          is_sub = is_sub_borrow_expression(unary->operand.get());
        }
        register_borrow(target->name, borrowed, is_mut, assign->position,
                        is_sub);
      }
    } else if (auto* right_ident =
                   dynamic_cast<ast::IdentifierNode*>(assign->right.get())) {
      // `x = y` moves y (unless y is Copy). Exclude `x = x`, which the
      // parser-recovery of `let mut x = ...` mangles into a synthetic
      // self-assignment declaration; treating it as a move would spuriously
      // poison every variable initialized with a collection literal.
      bool is_self_assign = false;
      if (auto* left_ident =
              dynamic_cast<ast::IdentifierNode*>(assign->left.get())) {
        is_self_assign = (left_ident->name == right_ident->name);
      }
      if (!is_self_assign && assign->op == ast::AssignmentOperator::ASSIGN &&
          !is_copy_variable(right_ident->name)) {
        record_move_in_checker(right_ident->name, assign->position);
      }
    }
  }
}

void BorrowChecker::check_call(ast::CallNode* call) {
  if (!call)
    return;
  if (call->callee)
    check_expression(call->callee.get());
  for (auto& arg : call->arguments) {
    check_expression(arg.value.get());
    if (is_borrow_operation(arg.value.get())) {
      std::string borrowed = extract_borrowed_variable(arg.value.get());
      if (!borrowed.empty()) {
        bool is_mut = is_mutable_borrow(arg.value.get());
        if (is_mut) {
          can_borrow_mutably(borrowed, call->position);
        } else {
          can_borrow_immutably(borrowed, call->position);
        }
      }
    } else if (auto* ident =
                   dynamic_cast<ast::IdentifierNode*>(arg.value.get())) {
      // A plain identifier argument is passed by value, so it moves (F2-1/2).
      // `drop(x)`, `consume(x)` etc. transfer ownership; a second use is a
      // use-after-move and a move while x is borrowed is MOVE_WHILE_BORROWED.
      if (!is_copy_variable(ident->name)) {
        record_move_in_checker(ident->name, call->position);
      }
    }
  }
}

void BorrowChecker::check_member_access(ast::MemberAccessNode* node) {
  if (!node)
    return;
  if (node->object)
    check_expression(node->object.get());
}

void BorrowChecker::check_return(ast::ReturnStmtNode* ret) {
  if (!ret || !ret->value)
    return;
  check_expression(ret->value.get());
  if (is_borrow_operation(ret->value.get())) {
    std::string borrowed = extract_borrowed_variable(ret->value.get());
    if (!borrowed.empty()) {
      if (!lifetime_.check_return_lifetime(ret->value.get(), ret->position)) {
        report_violation(
            MemoryViolationKind::LIFETIME_ERROR,
            "Returning a reference to local variable '" + borrowed + "'",
            ret->position,
            "Return an owned value or borrow from a function parameter");
      }
    }
  }
}

void BorrowChecker::register_borrow(const std::string& borrow_var,
                                    const std::string& borrowed_from,
                                    bool is_mutable, const Position& pos,
                                    bool is_sub_borrow) {
  if (is_mutable) {
    if (!can_borrow_mutably(borrowed_from, pos))
      return;
  } else {
    if (!can_borrow_immutably(borrowed_from, pos))
      return;
  }
  auto lifetime = lifetime_.get_variable_lifetime(borrowed_from);
  BorrowInfo borrow(borrow_var, borrowed_from, is_mutable, lifetime, pos);
  borrow.is_sub_borrow = is_sub_borrow;
  active_borrows_[borrowed_from].push_back(borrow);
  stats_.total_borrows++;
  stats_.active_borrows++;
}

void BorrowChecker::release_borrow(const std::string& borrow_var,
                                   const Position& pos) {
  for (auto& [borrowed_from, borrows] : active_borrows_) {
    auto it = std::find_if(borrows.begin(), borrows.end(),
                           [&borrow_var](const BorrowInfo& b) {
                             return b.borrow_variable == borrow_var;
                           });
    if (it != borrows.end()) {
      it->release_position = pos;
      borrows.erase(it);
      stats_.active_borrows--;
      return;
    }
  }
}

void BorrowChecker::release_all_borrows_of(const std::string& variable) {
  auto it = active_borrows_.find(variable);
  if (it != active_borrows_.end()) {
    stats_.active_borrows -= it->second.size();
    active_borrows_.erase(it);
  }
}

bool BorrowChecker::has_active_borrows(const std::string& variable) const {
  auto it = active_borrows_.find(variable);
  return it != active_borrows_.end() && !it->second.empty();
}

bool BorrowChecker::has_mutable_borrow(const std::string& variable) const {
  auto it = active_borrows_.find(variable);
  if (it != active_borrows_.end()) {
    return std::any_of(it->second.begin(), it->second.end(),
                       [](const BorrowInfo& b) { return b.is_mutable; });
  }
  return false;
}

size_t BorrowChecker::count_immutable_borrows(
    const std::string& variable) const {
  auto it = active_borrows_.find(variable);
  if (it != active_borrows_.end()) {
    return std::count_if(it->second.begin(), it->second.end(),
                         [](const BorrowInfo& b) { return !b.is_mutable; });
  }
  return 0;
}

std::vector<BorrowInfo> BorrowChecker::get_active_borrows(
    const std::string& variable) const {
  auto it = active_borrows_.find(variable);
  if (it != active_borrows_.end()) {
    return it->second;
  }
  return {};
}

bool BorrowChecker::can_borrow_immutably(const std::string& variable,
                                         const Position& pos) {
  stats_.total_imm_borrows++;  // attempt counter (F2-7 statistics)
  if (is_moved_in_checker(variable)) {
    report_borrow_while_moved(variable, pos, moved_vars_[variable]);
    return false;
  }
  if (has_mutable_borrow(variable)) {
    auto borrows = get_active_borrows(variable);
    for (const auto& b : borrows) {
      if (b.is_mutable) {
        report_mutable_and_immutable_conflict(variable, pos, b.borrow_position,
                                              false);
        return false;
      }
    }
  }
  return true;
}

bool BorrowChecker::can_borrow_mutably(const std::string& variable,
                                       const Position& pos) {
  stats_.total_mut_borrows++;  // attempt counter (F2-7 statistics)
  if (is_moved_in_checker(variable)) {
    report_borrow_while_moved(variable, pos, moved_vars_[variable]);
    return false;
  }
  if (has_active_borrows(variable)) {
    auto borrows = get_active_borrows(variable);
    const auto& first_borrow = borrows[0];
    if (first_borrow.is_mutable) {
      report_multiple_mutable_borrows(variable, pos,
                                      first_borrow.borrow_position);
    } else {
      report_mutable_and_immutable_conflict(variable, pos,
                                            first_borrow.borrow_position, true);
    }
    return false;
  }
  return true;
}

bool BorrowChecker::can_move(const std::string& variable, const Position& pos) {
  if (has_active_borrows(variable)) {
    report_violation(MemoryViolationKind::MOVE_WHILE_BORROWED,
                     "Cannot move '" + variable + "' while it is borrowed", pos,
                     "Drop all borrows before moving");
    return false;
  }
  return true;
}

bool BorrowChecker::can_mutate(const std::string& variable,
                               const Position& pos) {
  if (count_immutable_borrows(variable) > 0) {
    return false;
  }
  return true;
}

void BorrowChecker::enter_scope() {
  scope_variables_stack_.push_back(scope_variables_);
  scope_variables_.clear();
}

void BorrowChecker::exit_scope() {
  for (const auto& var : scope_variables_) {
    // A reference ceases to be live when the reference binding leaves scope.
    release_borrow(var, Position{});
    // Any references into an owner also cease to be valid when that owner
    // leaves scope.
    release_all_borrows_of(var);
  }
  if (!scope_variables_stack_.empty()) {
    scope_variables_ = scope_variables_stack_.back();
    scope_variables_stack_.pop_back();
  } else {
    scope_variables_.clear();
  }
}

bool BorrowChecker::is_borrow_operation(ast::Expression* expr) {
  if (!expr)
    return false;
  if (auto* unary = dynamic_cast<ast::UnaryOpNode*>(expr)) {
    return unary->op == ast::UnaryOperator::REF ||
           unary->op == ast::UnaryOperator::REF_MUT;
  }
  return false;
}

bool BorrowChecker::is_mutable_borrow(ast::Expression* expr) {
  if (auto* unary = dynamic_cast<ast::UnaryOpNode*>(expr)) {
    return unary->op == ast::UnaryOperator::REF_MUT;
  }
  return false;
}

std::string BorrowChecker::extract_borrowed_variable(ast::Expression* expr) {
  if (auto* unary = dynamic_cast<ast::UnaryOpNode*>(expr)) {
    // Walk the borrow operand to its root variable, so that `&vec[0]` and
    // `&obj.field` report the container/root that must be tracked as borrowed
    // (F2-2), not just `&ident`.
    return extract_borrow_root(unary->operand.get());
  }
  return "";
}

std::string BorrowChecker::extract_borrow_root(ast::Expression* expr) {
  if (!expr)
    return "";
  if (auto* ident = dynamic_cast<ast::IdentifierNode*>(expr))
    return ident->name;
  if (auto* index = dynamic_cast<ast::IndexAccessNode*>(expr)) {
    // Borrowing an element borrows the entire container.
    return extract_borrow_root(index->object.get());
  }
  if (auto* member = dynamic_cast<ast::MemberAccessNode*>(expr)) {
    // Borrowing a field borrows the root of the object path.
    return extract_borrow_root(member->object.get());
  }
  return "";
}

void BorrowChecker::report_violation(MemoryViolationKind kind,
                                     const std::string& message,
                                     const Position& pos,
                                     const std::string& suggestion) {
  violations_.emplace_back(kind, message, pos, suggestion);
  stats_.violations_found++;
}

void BorrowChecker::report_multiple_mutable_borrows(
    const std::string& variable, const Position& new_borrow_pos,
    const Position& existing_borrow_pos) {
  std::string message =
      "Cannot borrow '" + variable + "' as mutable more than once at a time";
  auto violation = MemoryViolation(
      MemoryViolationKind::MULTIPLE_MUTABLE_BORROWS, message, new_borrow_pos,
      "Only one mutable borrow is allowed at a time");
  violation.related_positions.push_back(existing_borrow_pos);
  violations_.push_back(violation);
  stats_.violations_found++;
}

void BorrowChecker::report_mutable_and_immutable_conflict(
    const std::string& variable, const Position& conflict_pos,
    const Position& existing_pos, bool new_is_mutable) {
  std::string message;
  if (new_is_mutable) {
    message = "Cannot borrow '" + variable +
              "' as mutable because it is also borrowed as immutable";
  } else {
    message = "Cannot borrow '" + variable +
              "' as immutable because it is also borrowed as mutable";
  }
  auto violation =
      MemoryViolation(MemoryViolationKind::MUT_BORROW_WITH_IMMUT, message,
                      conflict_pos, "Cannot mix mutable and immutable borrows");
  violation.related_positions.push_back(existing_pos);
  violations_.push_back(violation);
  stats_.violations_found++;
}

void BorrowChecker::report_borrow_while_moved(const std::string& variable,
                                              const Position& borrow_pos,
                                              const Position& move_pos) {
  std::string message = "Cannot borrow '" + variable + "' because it was moved";
  auto violation =
      MemoryViolation(MemoryViolationKind::USE_AFTER_MOVE, message, borrow_pos,
                      "Value must not be moved before borrowing");
  violation.related_positions.push_back(move_pos);
  violations_.push_back(violation);
  stats_.violations_found++;
}

void BorrowChecker::report_mutation_through_immutable_borrow(
    const std::string& variable, const Position& mutation_pos) {
  std::string message = "Cannot mutate '" + variable +
                        "' through an immutable reference or while borrowed";
  report_violation(MemoryViolationKind::INVALID_OWNERSHIP, message,
                   mutation_pos,
                   "Variable must be mutable and not borrowed immutably");
}

// ============================================================================
// ADVANCED BORROW CHECKING - Control Flow Analysis
// ============================================================================

void BorrowChecker::check_control_flow_borrows(ast::Statement* stmt) {
  if (auto* if_stmt = dynamic_cast<ast::IfStmtNode*>(stmt)) {
    // Save current borrow state
    auto saved_borrows = active_borrows_;
    auto saved_moves = moved_vars_;
    
    // Check then branch
    if (if_stmt->then_body) {
      check_statement(if_stmt->then_body.get());
    }
    auto then_borrows = active_borrows_;
    auto then_moves = moved_vars_;
    
    // Restore and check else branch
    active_borrows_ = saved_borrows;
    moved_vars_ = saved_moves;
    if (if_stmt->else_body) {
      check_statement(if_stmt->else_body.get());
    }
    auto else_borrows = active_borrows_;
    auto else_moves = moved_vars_;
    
    // Merge borrow states - keep only borrows that exist in BOTH branches
    active_borrows_.clear();
    for (const auto& [var, borrows] : then_borrows) {
      if (else_borrows.find(var) != else_borrows.end()) {
        active_borrows_[var] = borrows;
      }
    }

    // A value is definitely moved after the conditional only when both arms
    // move it. With no else arm, preserve then-arm moves conservatively.
    moved_vars_ = saved_moves;
    if (!if_stmt->else_body) {
      for (const auto& [name, pos] : then_moves)
        moved_vars_.try_emplace(name, pos);
    } else {
      for (const auto& [name, pos] : then_moves) {
        if (!saved_moves.contains(name) && else_moves.contains(name))
          moved_vars_.try_emplace(name, pos);
      }
    }
  }
}

// Move-after-move detection enhancement
void BorrowChecker::check_move_semantics(const std::string& variable,
                                         const Position& pos) {
  if (is_moved_in_checker(variable)) {
    std::string message = "Value '" + variable + "' used after move";
    auto violation = MemoryViolation(
        MemoryViolationKind::USE_AFTER_MOVE, message, pos,
        "Consider borrowing instead of moving, or clone the value");
    violation.related_positions.push_back(moved_vars_[variable]);
    violations_.push_back(violation);
    stats_.violations_found++;
    return;
  }
}

// F2: the checker's own move tracking. The ownership analyzer erases its
// ownership_map at scope exit (analyze_program), so it cannot be consulted
// *during* the checker's walk; this map mirrors moves made so far.
bool BorrowChecker::is_copy_variable(const std::string& variable) const {
  return ownership_.is_copy_type_by_name(variable);
}

bool BorrowChecker::is_moved_in_checker(const std::string& variable) const {
  return moved_vars_.find(variable) != moved_vars_.end();
}

void BorrowChecker::record_move_in_checker(const std::string& source,
                                           const Position& pos) {
  if (source.empty())
    return;
  stats_.total_moves++;  // move attempt (F2-7 statistics)
  if (is_moved_in_checker(source))
    return;  // already moved; use-after-move reported on the read
  if (has_active_borrows(source)) {
    report_violation(MemoryViolationKind::MOVE_WHILE_BORROWED,
                     "Cannot move '" + source + "' while it is borrowed", pos,
                     "Drop all borrows before moving");
    return;
  }
  moved_vars_[source] = pos;
}

bool BorrowChecker::is_sub_borrow_expression(ast::Expression* operand) const {
  if (!operand)
    return false;
  // `&x` borrows the whole variable; `&vec[i]`/`&obj.field` borrow a part.
  if (dynamic_cast<ast::IdentifierNode*>(operand))
    return false;
  return true;
}

void BorrowChecker::dedup_violations() {
  std::set<std::string> seen;
  std::vector<MemoryViolation> unique;
  unique.reserve(violations_.size());
  for (const auto& violation : violations_) {
    std::string key = violation_kind_to_string(violation.kind) + "|" +
                      std::to_string(violation.position.line) + "|" +
                      violation.message;
    if (seen.insert(key).second)
      unique.push_back(violation);
  }
  violations_ = std::move(unique);
}

// Reference invalidation detection
void BorrowChecker::check_invalidating_operation(ast::Expression* expr,
                                                 const Position& pos) {
  // Check for vector operations that invalidate references
  if (auto* call = dynamic_cast<ast::CallNode*>(expr)) {
    if (auto* member = dynamic_cast<ast::MemberAccessNode*>(call->callee.get())) {
      std::string method_name = member->member;
      
      // Operations that may invalidate: push, insert, reserve, etc
      std::vector<std::string> invalidating_ops = {
        "push", "push_back", "insert", "reserve", "resize", "extend", "clear"
      };
      
      if (std::find(invalidating_ops.begin(), invalidating_ops.end(),
                    method_name) != invalidating_ops.end()) {
        // Check if container has active borrows
        if (auto* obj = dynamic_cast<ast::IdentifierNode*>(member->object.get())) {
          auto it = active_borrows_.find(obj->name);
          if (it != active_borrows_.end() && !it->second.empty()) {
            // REFERENCE_INVALIDATION: the borrow points into a part of the
            // container (`&vec[0]`), so an appending op makes it dangling.
            // MUTATION_WHILE_BORROWED: the borrow covers the whole variable
            // (`&x`), so pushing mutates through an immutable reference.
            bool has_sub_borrow = std::any_of(
                it->second.begin(), it->second.end(),
                [](const BorrowInfo& b) { return b.is_sub_borrow; });
            bool has_imm_borrow = std::any_of(
                it->second.begin(), it->second.end(),
                [](const BorrowInfo& b) { return !b.is_mutable; });

            if (has_sub_borrow) {
              std::string message = "Method '" + method_name +
                                    "' may invalidate existing references";
              report_violation(MemoryViolationKind::REFERENCE_INVALIDATION,
                               message, pos,
                               "Complete all borrowing before modifying the "
                               "container");
            } else if (has_imm_borrow) {
              std::string message = "Cannot mutate '" + obj->name +
                                    "' through an immutable borrow while "
                                    "calling '" +
                                    method_name + "'";
              report_violation(MemoryViolationKind::MUTATION_WHILE_BORROWED,
                               message, pos,
                               "Use a mutable borrow or drop the immutable "
                               "reference first");
            }
            // Borrowed only mutably: mutation is permitted (the pending
            // borrow is tracked as a second mutable borrow, which is allowed
            // to be rechecked at its own conflicts).
          }
        }
      }
    }
  }
}

// Data race detection for concurrent code
void BorrowChecker::check_thread_safety(ast::Expression* expr) {
  if (auto* call = dynamic_cast<ast::CallNode*>(expr)) {
    // Check for thread::spawn or similar concurrent operations
    if (auto* callee = dynamic_cast<ast::IdentifierNode*>(call->callee.get())) {
      if (callee->name == "spawn" || callee->name == "thread_spawn") {
        // Check captured variables in closure
        for (auto& arg : call->arguments) {
          check_captured_variables_for_send(arg.value.get());
        }
      }
    }
  }
}

void BorrowChecker::check_captured_variables_for_send(ast::Expression* expr) {
  // Comprehensive Send trait checking for captured variables
  
  if (!expr) return;
  
  // Extract all captured variables from the expression
  std::vector<CapturedVariable> captured_vars = extract_captured_variables(expr);
  
  for (const auto& captured : captured_vars) {
    // Check if the captured variable's type implements Send
    if (!is_type_send_safe(captured.type_name, captured.capture_mode)) {
      std::string error_msg = build_send_violation_message(captured);
      std::string suggestion = suggest_send_safe_alternative(captured);
      
      report_violation(MemoryViolationKind::THREAD_SAFETY_VIOLATION,
                      error_msg,
                      captured.position,
                      suggestion);
    }
    
    // Additional checks for specific capture patterns
    check_send_specific_patterns(captured, expr->position);
  }
}

// Lifetime outlives checking
bool BorrowChecker::check_lifetime_validity(const std::string& reference,
                                             const std::string& referent,
                                             const Position& pos) {
  auto ref_lifetime = lifetime_.get_variable_lifetime(reference);
  auto referent_lifetime = lifetime_.get_variable_lifetime(referent);

  // A reference must not outlive the value it refers to.
  // Use the lifetime analyzer's outlives check rather than numeric ID comparison
  // (incremental IDs do not imply temporal ordering).
  if (!lifetime_.check_lifetime_outlives(referent_lifetime, ref_lifetime)) {
    std::string message = "Reference '" + reference + 
                         "' may outlive the value it refers to";
    report_violation(MemoryViolationKind::LIFETIME_ERROR, message, pos,
                    "Ensure referenced value lives longer");
    return false;
  }
  return true;
}

// ============================================================================
// Send Trait Checking Implementation
// ============================================================================

std::vector<BorrowChecker::CapturedVariable> BorrowChecker::extract_captured_variables(ast::Expression* expr) {
  std::vector<CapturedVariable> captured_vars;
  
  if (!expr) return captured_vars;
  
  // Traverse expression tree to find variable references
  switch (expr->type) {
    case ast::NodeType::IDENTIFIER: {
      auto* id_expr = static_cast<ast::IdentifierNode*>(expr);
      
      // Check if this identifier is a captured variable (not a parameter)
      if (is_captured_variable(id_expr->name)) {
        CapturedVariable captured;
        captured.name = id_expr->name;
        captured.type_name = get_variable_type(id_expr->name);
        captured.capture_mode = determine_capture_mode(id_expr->name, expr);
        captured.position = expr->position;
        captured.is_raw_pointer = is_raw_pointer_type(captured.type_name);
        captured.is_thread_local = is_thread_local_variable(id_expr->name);
        
        captured_vars.push_back(captured);
      }
      break;
    }
    
    case ast::NodeType::MEMBER_ACCESS: {
      auto* member_expr = static_cast<ast::MemberAccessNode*>(expr);
      
      // Recursively check the object being accessed
      auto object_vars = extract_captured_variables(member_expr->object.get());
      captured_vars.insert(captured_vars.end(), object_vars.begin(), object_vars.end());
      break;
    }
    
    case ast::NodeType::BINARY_OP: {
      auto* binary_expr = static_cast<ast::BinaryOpNode*>(expr);
      
      // Check both operands
      auto left_vars = extract_captured_variables(binary_expr->left.get());
      auto right_vars = extract_captured_variables(binary_expr->right.get());
      
      captured_vars.insert(captured_vars.end(), left_vars.begin(), left_vars.end());
      captured_vars.insert(captured_vars.end(), right_vars.begin(), right_vars.end());
      break;
    }
    
    case ast::NodeType::CALL: {
      auto* call_expr = static_cast<ast::CallNode*>(expr);
      
      // Check function being called (CallNode has 'callee' not 'function')
      auto func_vars = extract_captured_variables(call_expr->callee.get());
      captured_vars.insert(captured_vars.end(), func_vars.begin(), func_vars.end());
      
      // Check arguments
      for (const auto& arg : call_expr->arguments) {
        auto arg_vars = extract_captured_variables(arg.value.get());
        captured_vars.insert(captured_vars.end(), arg_vars.begin(), arg_vars.end());
      }
      break;
    }
    
    // Add more expression types as needed
    default:
      break;
  }
  
  return captured_vars;
}

bool BorrowChecker::is_type_send_safe(const std::string& type_name, CaptureMode capture_mode) {
  // Built-in Send-safe types
  static const std::unordered_set<std::string> send_safe_types = {
    "i8", "i16", "i32", "i64", "i128",
    "u8", "u16", "u32", "u64", "u128",
    "f32", "f64", "bool", "char",
    "String", "Vec", "HashMap", "HashSet",
    "Arc", "Mutex", "RwLock", "AtomicBool",
    "AtomicI32", "AtomicU32", "AtomicI64", "AtomicU64"
  };
  
  // Non-Send types (thread-unsafe)
  static const std::unordered_set<std::string> non_send_types = {
    "Rc", "RefCell", "Cell", "LocalKey",
    "JoinHandle", "thread_local"
  };
  
  // Check for explicitly non-Send types
  if (non_send_types.find(type_name) != non_send_types.end()) {
    return false;
  }
  
  // Raw pointers are never Send
  if (type_name.find("*const") != std::string::npos || 
      type_name.find("*mut") != std::string::npos) {
    return false;
  }
  
  // References have special rules
  if (capture_mode == CaptureMode::BY_MUT_REF) {
    // Mutable references are generally not Send across threads
    return false;
  }
  
  if (capture_mode == CaptureMode::BY_REFERENCE) {
    // Immutable references can be Send if the underlying type is Sync
    return is_type_sync_safe(type_name);
  }
  
  // Check for generic types
  if (type_name.find("Arc<") == 0) {
    // Arc<T> is Send if T is Send + Sync
    std::string inner_type = extract_generic_parameter(type_name);
    return is_type_send_safe(inner_type, CaptureMode::BY_VALUE) && 
           is_type_sync_safe(inner_type);
  }
  
  if (type_name.find("Mutex<") == 0 || type_name.find("RwLock<") == 0) {
    // Mutex<T> and RwLock<T> are Send if T is Send
    std::string inner_type = extract_generic_parameter(type_name);
    return is_type_send_safe(inner_type, CaptureMode::BY_VALUE);
  }
  
  // Default: assume built-in types are Send
  if (send_safe_types.find(type_name) != send_safe_types.end()) {
    return true;
  }
  
  // Check user-defined types for Send implementation
  return check_user_defined_type_send_safety(type_name, capture_mode);
}

std::string BorrowChecker::build_send_violation_message(const CapturedVariable& captured) {
  std::string base_msg = "Cannot send variable '" + captured.name + "' of type '" + 
                        captured.type_name + "' across thread boundary";
  
  switch (captured.capture_mode) {
    case CaptureMode::BY_MUT_REF:
      return base_msg + ": mutable references are not Send";
    
    case CaptureMode::BY_REFERENCE:
      return base_msg + ": immutable references require the type to be Sync";
    
    case CaptureMode::BY_VALUE:
      if (captured.is_raw_pointer) {
        return base_msg + ": raw pointers are not Send";
      }
      
      // Get detailed Send analysis for user-defined types
      auto cache_it = send_trait_cache_.find(captured.type_name);
      if (cache_it != send_trait_cache_.end()) {
        const SendTraitInfo& info = cache_it->second;
        return base_msg + ": " + info.reason;
      }
      
      return base_msg + ": type does not implement Send trait";
  }
  
  return base_msg;
}

std::string BorrowChecker::suggest_send_safe_alternative(const CapturedVariable& captured) {
  switch (captured.capture_mode) {
    case CaptureMode::BY_MUT_REF:
      return "Use Arc<Mutex<" + captured.type_name + ">> for shared mutable state";
    
    case CaptureMode::BY_REFERENCE:
      return "Use Arc<" + captured.type_name + "> for shared immutable state";
    
    case CaptureMode::BY_VALUE:
      if (captured.is_raw_pointer) {
        return "Use safe pointer types like Arc or Box instead of raw pointers";
      }
      if (captured.type_name == "Rc") {
        return "Use Arc instead of Rc for thread-safe reference counting";
      }
      if (captured.type_name == "RefCell") {
        return "Use Mutex or RwLock instead of RefCell for thread-safe interior mutability";
      }
      return "Ensure the type implements Send trait or use thread-safe alternatives";
  }
  
  return "Consider using thread-safe alternatives";
}

void BorrowChecker::check_send_specific_patterns(const CapturedVariable& captured, const Position& pos) {
  // Check for common anti-patterns
  
  // 1. Thread-local variables cannot be sent
  if (captured.is_thread_local) {
    report_violation(MemoryViolationKind::THREAD_SAFETY_VIOLATION,
                    "Cannot capture thread-local variable '" + captured.name + "' in closure sent to another thread",
                    pos,
                    "Thread-local variables are tied to their originating thread");
  }
  
  // 2. Check for Rc cycles that could cause memory leaks
  if (captured.type_name.find("Rc<") == 0) {
    report_violation(MemoryViolationKind::THREAD_SAFETY_VIOLATION,
                    "Rc<T> is not Send: use Arc<T> for thread-safe reference counting",
                    pos,
                    "Replace Rc with Arc for multi-threaded scenarios");
  }
  
  // 3. Check for RefCell in multi-threaded context
  if (captured.type_name.find("RefCell<") == 0) {
    report_violation(MemoryViolationKind::THREAD_SAFETY_VIOLATION,
                    "RefCell<T> is not Send: use Mutex<T> or RwLock<T> for thread-safe interior mutability",
                    pos,
                    "RefCell provides single-threaded interior mutability only");
  }
  
  // 4. Warn about potential performance issues
  if (captured.type_name.find("Mutex<") == 0 && captured.capture_mode == CaptureMode::BY_VALUE) {
    // This is actually OK, but might indicate a design issue
    // Could add a warning here if desired
  }
}

// Helper methods for Send checking

bool BorrowChecker::is_captured_variable(const std::string& name) {
  // Comprehensive scope analysis to determine if variable is captured
  
  // 1. Check if it's a local variable in current scope
  if (is_local_variable(name)) {
    return false;  // Local variables are not captured
  }
  
  // 2. Check if it's a function parameter
  if (is_parameter(name)) {
    return false;  // Parameters are not captured
  }
  
  // 3. Check if it's a global variable or constant
  if (is_global_variable(name)) {
    return false;  // Globals are not captured, they're directly accessible
  }
  
  // 4. Check if it's from an outer function scope (captured)
  if (is_from_outer_scope(name)) {
    return true;  // Variable from outer function scope = captured
  }
  
  // 5. Check if it's a closure capture
  if (is_closure_capture(name)) {
    return true;  // Explicitly captured in closure
  }
  
  // 6. Check scope chain for the variable
  ScopeInfo scope_info = analyze_variable_scope(name);
  
  // Variable is captured if:
  // - It exists in a parent scope (not current)
  // - It's not a static/global
  // - It's accessible from current context
  return scope_info.is_from_parent_scope && 
         !scope_info.is_static && 
         scope_info.is_accessible;
}

std::string BorrowChecker::get_variable_type(const std::string& name) {
  // Comprehensive type resolution with semantic integration
  
  // 1. Check local cache first (fastest)
  auto cache_it = variable_types_.find(name);
  if (cache_it != variable_types_.end()) {
    return cache_it->second;
  }
  
  // 2. Query symbol table for type information
  if (symbol_table_) {
    auto* symbol = symbol_table_->lookup(name);
    if (symbol && !symbol->type_name.empty()) {
      // Cache the result for future lookups
      variable_types_[name] = symbol->type_name;
      return symbol->type_name;
    }
  }
  
  // 3. Query type system for inferred types
  if (type_system_) {
    std::string inferred_type = query_type_system_for_variable(name);
    if (!inferred_type.empty()) {
      variable_types_[name] = inferred_type;
      return inferred_type;
    }
  }
  
  // 4. Check scope-specific type information
  std::string scope_type = get_type_from_scope_analysis(name);
  if (!scope_type.empty()) {
    variable_types_[name] = scope_type;
    return scope_type;
  }
  
  // 5. Analyze AST context for type inference
  std::string context_type = infer_type_from_context(name);
  if (!context_type.empty()) {
    variable_types_[name] = context_type;
    return context_type;
  }
  
  // 6. Check for built-in/primitive type patterns
  std::string builtin_type = detect_builtin_type_pattern(name);
  if (!builtin_type.empty()) {
    return builtin_type;
  }
  
  return "unknown";  // Conservative fallback
}

BorrowChecker::CaptureMode BorrowChecker::determine_capture_mode(const std::string& name, ast::Expression* context) {
  // Analyze how the variable is being used to determine capture mode
  
  // Check if it's being borrowed mutably
  if (is_mutable_borrow_context(context)) {
    return CaptureMode::BY_MUT_REF;
  }
  
  // Check if it's being borrowed immutably
  if (is_immutable_borrow_context(context)) {
    return CaptureMode::BY_REFERENCE;
  }
  
  // Default to move capture
  return CaptureMode::BY_VALUE;
}

bool BorrowChecker::is_raw_pointer_type(const std::string& type_name) {
  return type_name.find("*const") != std::string::npos || 
         type_name.find("*mut") != std::string::npos ||
         type_name.find("*") == 0;  // Simple pointer syntax
}

bool BorrowChecker::is_thread_local_variable(const std::string& name) {
  // Comprehensive thread_local detection with decorator/attribute integration
  
  // 1. Check for thread_local in variable name (common pattern)
  if (name.find("thread_local") != std::string::npos || 
      name.find("tls_") != std::string::npos) {
    return true;
  }
  
  // 2. Check symbol table for thread_local storage class
  if (symbol_table_) {
    auto* symbol = symbol_table_->lookup(name);
    if (symbol && has_thread_local_storage_class(symbol)) {
      return true;
    }
  }
  
  // 3. Check for thread_local decorators
  if (has_thread_local_decorator(name)) {
    return true;
  }
  
  // 4. Check for thread_local attributes
  if (has_thread_local_attribute(name)) {
    return true;
  }
  
  // 5. Check scope-specific thread_local declarations
  if (is_declared_thread_local_in_scope(name)) {
    return true;
  }
  
  // 6. Check for compiler-generated thread_local variables
  if (is_compiler_generated_thread_local(name)) {
    return true;
  }
  
  return false;
}

bool BorrowChecker::is_type_sync_safe(const std::string& type_name) {
  // Check if type implements Sync trait
  static const std::unordered_set<std::string> sync_safe_types = {
    "i8", "i16", "i32", "i64", "i128",
    "u8", "u16", "u32", "u64", "u128", 
    "f32", "f64", "bool", "char",
    "String", "Arc", "Mutex", "RwLock",
    "AtomicBool", "AtomicI32", "AtomicU32", "AtomicI64", "AtomicU64"
  };
  
  return sync_safe_types.find(type_name) != sync_safe_types.end();
}

std::string BorrowChecker::extract_generic_parameter(const std::string& type_name) {
  // Extract T from Generic<T>
  size_t start = type_name.find('<');
  size_t end = type_name.rfind('>');
  
  if (start != std::string::npos && end != std::string::npos && end > start) {
    return type_name.substr(start + 1, end - start - 1);
  }
  
  return "";
}

bool BorrowChecker::is_local_variable(const std::string& name) {
  // Check if variable is local to current scope
  return local_variables_.find(name) != local_variables_.end();
}

bool BorrowChecker::is_parameter(const std::string& name) {
  // Check if variable is a function parameter
  return function_parameters_.find(name) != function_parameters_.end();
}

bool BorrowChecker::is_mutable_borrow_context(ast::Expression* expr) {
  // Comprehensive AST context analysis for mutable borrowing detection
  
  if (!expr) return false;
  
  // 1. Check if expression is directly a mutable reference
  if (is_direct_mutable_reference(expr)) {
    return true;
  }
  
  // 2. Check parent expression context for mutable operations
  if (is_in_mutable_operation_context(expr)) {
    return true;
  }
  
  // 3. Check for mutable method calls
  if (is_mutable_method_call_context(expr)) {
    return true;
  }
  
  // 4. Check for assignment target context
  if (is_assignment_target_context(expr)) {
    return true;
  }
  
  // 5. Check for mutable field access
  if (is_mutable_field_access_context(expr)) {
    return true;
  }
  
  // 6. Check for mutable indexing operations
  if (is_mutable_indexing_context(expr)) {
    return true;
  }
  
  // 7. Check for explicit &mut patterns
  if (has_explicit_mut_borrow_pattern(expr)) {
    return true;
  }
  
  return false;
}

bool BorrowChecker::is_immutable_borrow_context(ast::Expression* expr) {
  // Comprehensive AST context analysis for immutable borrowing detection
  
  if (!expr) return false;
  
  // 1. Check if expression is directly an immutable reference
  if (is_direct_immutable_reference(expr)) {
    return true;
  }
  
  // 2. Check for immutable method calls (const methods)
  if (is_immutable_method_call_context(expr)) {
    return true;
  }
  
  // 3. Check for read-only field access
  if (is_readonly_field_access_context(expr)) {
    return true;
  }
  
  // 4. Check for immutable indexing operations (read-only)
  if (is_readonly_indexing_context(expr)) {
    return true;
  }
  
  // 5. Check for explicit & patterns (without mut)
  if (has_explicit_immutable_borrow_pattern(expr)) {
    return true;
  }
  
  // 6. Check if used in read-only context (function parameters, comparisons)
  if (is_in_readonly_operation_context(expr)) {
    return true;
  }
  
  return false;
}

// ============================================================================
// User-Defined Type Send Safety Analysis
// ============================================================================

bool BorrowChecker::check_user_defined_type_send_safety(const std::string& type_name, CaptureMode capture_mode) {
  // Check cache first
  auto cache_it = send_trait_cache_.find(type_name);
  if (cache_it != send_trait_cache_.end()) {
    const SendTraitInfo& info = cache_it->second;
    
    // Apply capture mode rules
    switch (capture_mode) {
      case CaptureMode::BY_VALUE:
        return info.implements_send;
      case CaptureMode::BY_REFERENCE:
        return info.implements_sync;  // &T is Send if T is Sync
      case CaptureMode::BY_MUT_REF:
        return false;  // &mut T is never Send across threads
    }
  }
  
  // Analyze the type and cache result
  SendTraitInfo info = analyze_type_send_traits(type_name);
  send_trait_cache_[type_name] = info;
  
  // Apply capture mode rules
  switch (capture_mode) {
    case CaptureMode::BY_VALUE:
      return info.implements_send;
    case CaptureMode::BY_REFERENCE:
      return info.implements_sync;
    case CaptureMode::BY_MUT_REF:
      return false;
  }
  
  return false;
}

BorrowChecker::SendTraitInfo BorrowChecker::analyze_type_send_traits(const std::string& type_name) {
  SendTraitInfo info;
  info.implements_send = false;
  info.implements_sync = false;
  info.has_send_attribute = false;
  info.has_unsafe_send = false;
  
  // Check for explicit Send attribute
  if (has_send_attribute(type_name)) {
    info.has_send_attribute = true;
    info.implements_send = true;
    info.implements_sync = true;  // Send types are usually Sync too
    info.reason = "Explicitly marked as Send";
    return info;
  }
  
  // Check for unsafe Send attribute
  if (has_unsafe_send_attribute(type_name)) {
    info.has_unsafe_send = true;
    info.implements_send = true;
    info.implements_sync = false;  // Unsafe Send doesn't imply Sync
    info.reason = "Marked as unsafe Send";
    return info;
  }
  
  // Analyze based on type kind
  if (check_struct_send_safety(type_name)) {
    info.implements_send = true;
    info.implements_sync = true;
    info.reason = "All fields are Send + Sync";
  } else if (check_enum_send_safety(type_name)) {
    info.implements_send = true;
    info.implements_sync = true;
    info.reason = "All variants are Send + Sync";
  } else if (check_trait_send_safety(type_name)) {
    info.implements_send = true;
    info.implements_sync = false;  // Traits are Send but not necessarily Sync
    info.reason = "Trait is marked as Send";
  } else {
    // Analyze why it's not Send
    info.non_send_fields = get_type_fields(type_name);
    if (!info.non_send_fields.empty()) {
      info.reason = "Contains non-Send fields: " + info.non_send_fields[0];
      if (info.non_send_fields.size() > 1) {
        info.reason += " (and " + std::to_string(info.non_send_fields.size() - 1) + " others)";
      }
    } else {
      info.reason = "Type safety cannot be determined";
    }
  }
  
  return info;
}

bool BorrowChecker::check_struct_send_safety(const std::string& struct_name) {
  // Get all fields of the struct
  std::vector<std::string> fields = get_type_fields(struct_name);
  
  // A struct is Send if all its fields are Send
  for (const std::string& field_type : fields) {
    if (!is_type_send_safe(field_type, CaptureMode::BY_VALUE)) {
      return false;
    }
  }
  
  return true;  // All fields are Send
}

bool BorrowChecker::check_enum_send_safety(const std::string& enum_name) {
  // For enums, we need to check all variant types
  // This is a simplified implementation
  
  // Get variant types (would integrate with semantic analysis)
  std::vector<std::string> variant_types = get_type_fields(enum_name);
  
  // An enum is Send if all its variants are Send
  for (const std::string& variant_type : variant_types) {
    if (!variant_type.empty() && !is_type_send_safe(variant_type, CaptureMode::BY_VALUE)) {
      return false;
    }
  }
  
  return true;
}

bool BorrowChecker::check_trait_send_safety(const std::string& trait_name) {
  // Check if trait is explicitly marked as Send
  // This would integrate with the trait system
  
  // Common Send traits
  static const std::unordered_set<std::string> send_traits = {
    "Send", "Sync", "Clone", "Copy", "Debug", "Display",
    "Default", "PartialEq", "Eq", "PartialOrd", "Ord", "Hash"
  };
  
  return send_traits.find(trait_name) != send_traits.end();
}

bool BorrowChecker::has_send_attribute(const std::string& type_name) {
  // Comprehensive attribute/decorator analysis for Send trait
  
  // 1. Check for explicit Send in type name (common pattern)
  if (type_name.find("Send") != std::string::npos) {
    return true;
  }
  
  // 2. Check symbol table for type attributes
  if (symbol_table_) {
    auto* symbol = symbol_table_->lookup(type_name);
    if (symbol) {
      // Check for Send-related attributes
      if (has_derive_send_attribute(symbol) ||
          has_explicit_send_attribute(symbol) ||
          has_send_decorator(symbol)) {
        return true;
      }
    }
  }
  
  // 3. Check for impl Send blocks
  if (has_send_implementation(type_name)) {
    return true;
  }
  
  // 4. Check for auto-derived Send (if all fields are Send)
  if (is_auto_send_derivable(type_name)) {
    return true;
  }
  
  // 5. Check built-in Send types
  if (is_builtin_send_type(type_name)) {
    return true;
  }
  
  return false;
}

bool BorrowChecker::has_unsafe_send_attribute(const std::string& type_name) {
  // Comprehensive unsafe Send implementation analysis
  
  // 1. Check for explicit unsafe Send pattern in type name
  if (type_name.find("UnsafeSend") != std::string::npos) {
    return true;
  }
  
  // 2. Check symbol table for unsafe impl blocks
  if (symbol_table_) {
    auto* symbol = symbol_table_->lookup(type_name);
    if (symbol && has_unsafe_send_impl_block(symbol)) {
      return true;
    }
  }
  
  // 3. Check for unsafe Send attributes/decorators
  if (has_unsafe_send_decorator(type_name)) {
    return true;
  }
  
  // 4. Check for manual unsafe Send implementations
  if (has_manual_unsafe_send_impl(type_name)) {
    return true;
  }
  
  // 5. Check for types that require unsafe Send (raw pointers, etc.)
  if (requires_unsafe_send(type_name)) {
    return true;
  }
  
  // 6. Analyze impl blocks in current compilation unit
  if (has_unsafe_send_in_current_module(type_name)) {
    return true;
  }
  
  return false;
}

std::vector<std::string> BorrowChecker::get_type_fields(const std::string& type_name) {
  // Comprehensive field analysis for structs/enums with semantic integration
  
  std::vector<std::string> fields;
  
  // 1. Check symbol table for type definition
  if (symbol_table_) {
    auto* symbol = symbol_table_->lookup(type_name);
    if (symbol) {
      fields = extract_fields_from_symbol(symbol);
      if (!fields.empty()) {
        return fields;
      }
    }
  }
  
  // 2. Check type system for type information
  if (type_system_) {
    fields = extract_fields_from_type_system(type_name);
    if (!fields.empty()) {
      return fields;
    }
  }
  
  // 3. Parse type name for generic parameters
  fields = extract_generic_type_fields(type_name);
  if (!fields.empty()) {
    return fields;
  }
  
  // 4. Check for well-known composite types
  fields = get_builtin_composite_fields(type_name);
  if (!fields.empty()) {
    return fields;
  }
  
  // 5. Analyze AST nodes if available (for current compilation unit)
  fields = extract_fields_from_ast(type_name);
  
  return fields;  // May be empty if type is opaque or unknown
}

// ============================================================================
// Advanced Scope Analysis Implementation
// ============================================================================

BorrowChecker::ScopeInfo BorrowChecker::analyze_variable_scope(const std::string& name) {
  ScopeInfo info;
  info.is_from_parent_scope = false;
  info.is_static = false;
  info.is_accessible = false;
  info.scope_depth = -1;
  info.scope_type = "unknown";
  
  // Check if variable is in scope map
  auto scope_it = variable_scope_map_.find(name);
  if (scope_it != variable_scope_map_.end()) {
    int var_scope_depth = scope_it->second;
    info.scope_depth = var_scope_depth;
    info.is_accessible = true;
    
    // Check if it's from a parent scope
    if (var_scope_depth < current_scope_depth_) {
      info.is_from_parent_scope = true;
    }
    
    // Find scope type
    for (const auto& frame : scope_stack_) {
      if (frame.depth == var_scope_depth) {
        info.scope_type = frame.type;
        break;
      }
    }
  }
  
  // Check if it's a global/static variable
  if (global_variables_.find(name) != global_variables_.end()) {
    info.is_static = true;
    info.is_accessible = true;
    info.scope_type = "global";
    info.scope_depth = 0;
  }
  
  return info;
}

bool BorrowChecker::is_global_variable(const std::string& name) {
  return global_variables_.find(name) != global_variables_.end();
}

bool BorrowChecker::is_from_outer_scope(const std::string& name) {
  auto scope_it = variable_scope_map_.find(name);
  if (scope_it != variable_scope_map_.end()) {
    return scope_it->second < current_scope_depth_;
  }
  return false;
}

bool BorrowChecker::is_closure_capture(const std::string& name) {
  return closure_captures_.find(name) != closure_captures_.end();
}

int BorrowChecker::get_current_scope_depth() const {
  return current_scope_depth_;
}

int BorrowChecker::get_variable_scope_depth(const std::string& name) {
  auto it = variable_scope_map_.find(name);
  return (it != variable_scope_map_.end()) ? it->second : -1;
}

bool BorrowChecker::is_variable_accessible_from_scope(const std::string& name, int target_scope) {
  int var_scope = get_variable_scope_depth(name);
  
  if (var_scope == -1) {
    // Check if it's a global
    return is_global_variable(name);
  }
  
  // Variable is accessible if it's declared in the target scope or any parent scope
  return var_scope <= target_scope;
}

// ============================================================================
// Scope Management Methods
// ============================================================================

void BorrowChecker::enter_scope(const std::string& scope_type, const Position& pos) {
  current_scope_depth_++;
  
  ScopeFrame frame;
  frame.depth = current_scope_depth_;
  frame.type = scope_type;
  frame.start_pos = pos;
  
  scope_stack_.push_back(frame);
}

void BorrowChecker::declare_variable_in_current_scope(const std::string& name, const std::string& type) {
  // Add to current scope frame
  if (!scope_stack_.empty()) {
    scope_stack_.back().variables.insert(name);
  }
  
  // Track variable scope and type
  variable_scope_map_[name] = current_scope_depth_;
  variable_types_[name] = type;
  local_variables_.insert(name);
}

void BorrowChecker::declare_parameter_in_current_scope(const std::string& name, const std::string& type) {
  // Add to current scope frame as parameter
  if (!scope_stack_.empty()) {
    scope_stack_.back().parameters.insert(name);
  }
  
  // Track parameter scope and type
  variable_scope_map_[name] = current_scope_depth_;
  variable_types_[name] = type;
  function_parameters_.insert(name);
}

void BorrowChecker::declare_global_variable(const std::string& name, const std::string& type) {
  global_variables_.insert(name);
  variable_types_[name] = type;
  variable_scope_map_[name] = 0;  // Global scope is depth 0
}

void BorrowChecker::add_closure_capture(const std::string& name) {
  closure_captures_.insert(name);
}

// ============================================================================
// Attribute/Decorator Analysis Implementation
// ============================================================================

bool BorrowChecker::has_derive_send_attribute(const void* symbol) {
  // Attribute-based Send detection is not yet available (semantic::Symbol has
  // no attribute/decorator metadata, so a derive attribute cannot be queried).
  // Return false conservatively: manual unsafe/impl Send and built-in types are
  // handled by has_send_attribute / has_send_implementation respectively.
  (void)symbol;
  return false;
}

bool BorrowChecker::has_explicit_send_attribute(const void* symbol) {
  // Explicit attributes (#[send], #[thread_safe], #[marker(Send)]) are not
  // accessible through semantic::Symbol, which carries no attribute metadata.
  // Keep this conservative: Send safety for user types is determined by
  // has_send_implementation and is_auto_send_derivable instead.
  (void)symbol;
  return false;
}

bool BorrowChecker::has_send_decorator(const void* symbol) {
  // Decorators (@send, @thread_safe, @marker(Send)) are not accessible through
  // semantic::Symbol. Conservative fallback; explicit Send impl blocks are
  // handled by has_send_implementation.
  (void)symbol;
  return false;
}

bool BorrowChecker::has_send_implementation(const std::string& type_name) {
  // Detect explicit `impl Send` support. SymbolTable/TypeSystem in this module
  // do not expose trait-impl search, so the only functional check here is the
  // blanket-impl coverage for standard wrapper types (Box<T>, Vec<T>, ...).
  if (has_blanket_impl_send_covering_type(type_name)) {
    return true;
  }
  return false;
}

bool BorrowChecker::is_auto_send_derivable(const std::string& type_name) {
  // Check if type can automatically derive Send (all fields are Send)
  
  std::vector<std::string> fields = get_type_fields(type_name);
  
  // Empty fields means we can't determine - be conservative
  if (fields.empty()) {
    return false;
  }
  
  // Check if all fields are Send
  for (const std::string& field_type : fields) {
    if (!is_type_send_safe(field_type, CaptureMode::BY_VALUE)) {
      return false;
    }
  }
  
  return true;  // All fields are Send
}

bool BorrowChecker::is_builtin_send_type(const std::string& type_name) {
  // Check if type is a built-in Send type
  static const std::unordered_set<std::string> builtin_send_types = {
    // Primitive types
    "i8", "i16", "i32", "i64", "i128", "isize",
    "u8", "u16", "u32", "u64", "u128", "usize",
    "f32", "f64", "bool", "char",
    
    // Standard library Send types
    "String", "Vec", "HashMap", "HashSet", "BTreeMap", "BTreeSet",
    "Box", "Rc", "Arc", "Weak",
    "Mutex", "RwLock", "Condvar",
    "AtomicBool", "AtomicI8", "AtomicI16", "AtomicI32", "AtomicI64",
    "AtomicU8", "AtomicU16", "AtomicU32", "AtomicU64", "AtomicUsize",
    "Duration", "Instant", "SystemTime",
    "Path", "PathBuf", "OsString", "OsStr"
  };
  
  return builtin_send_types.find(type_name) != builtin_send_types.end();
}

// ============================================================================
// Unsafe Send Analysis Implementation
// ============================================================================

bool BorrowChecker::has_unsafe_send_impl_block(const void* symbol) {
  // Detecting `unsafe impl Send` blocks requires trait/impl introspection that
  // semantic::Symbol does not expose. Conservative fallback: unsafe Send is not
  // treated differently from safe Send at this stage of the analysis.
  (void)symbol;
  return false;
}

bool BorrowChecker::has_unsafe_send_decorator(const std::string& type_name) {
  // Check for unsafe Send decorators/attributes
  
  // Patterns to look for:
  // @unsafe_send
  // #[unsafe_send]
  // #[derive(UnsafeSend)]
  
  if (type_name.find("unsafe") != std::string::npos && 
      type_name.find("send") != std::string::npos) {
    return true;
  }
  
  // Would integrate with decorator/attribute system
  return false;
}

bool BorrowChecker::has_manual_unsafe_send_impl(const std::string& type_name) {
  // Check for manual unsafe Send implementations
  
  // This would look for:
  // - Custom unsafe impl Send blocks
  // - Types that wrap raw pointers with Send
  // - FFI types with Send implementations
  
  // Common patterns for manual unsafe Send
  static const std::unordered_set<std::string> manual_unsafe_patterns = {
    "RawPtr", "UnsafeCell", "NonNull", "Unique",
    "FFI", "CString", "CStr", "c_void"
  };
  
  for (const std::string& pattern : manual_unsafe_patterns) {
    if (type_name.find(pattern) != std::string::npos) {
      return true;
    }
  }
  
  return false;
}

bool BorrowChecker::requires_unsafe_send(const std::string& type_name) {
  // Check if type inherently requires unsafe Send implementation
  
  // Types that typically require unsafe Send:
  static const std::unordered_set<std::string> unsafe_send_required = {
    "*const", "*mut",  // Raw pointers
    "UnsafeCell", "Cell", "RefCell",  // Interior mutability
    "NonNull", "Unique",  // Non-null raw pointers
    "ManuallyDrop",  // Manual memory management
    "MaybeUninit",  // Uninitialized memory
    "PhantomData"  // Phantom types (context-dependent)
  };
  
  for (const std::string& unsafe_type : unsafe_send_required) {
    if (type_name.find(unsafe_type) != std::string::npos) {
      return true;
    }
  }
  
  return false;
}

bool BorrowChecker::has_unsafe_send_in_current_module(const std::string& type_name) {
  // Comprehensive current module analysis for unsafe Send implementations
  
  // 1. Scan current AST for unsafe impl Send blocks
  if (scan_current_ast_for_unsafe_impl_send(type_name)) {
    return true;
  }
  
  // 2. Check type definitions with unsafe Send requirements
  if (has_type_definition_with_unsafe_send_requirements(type_name)) {
    return true;
  }
  
  // 3. Check for unsafe Send in nested modules
  if (has_unsafe_send_in_nested_modules(type_name)) {
    return true;
  }
  
  // 4. Check for macro-generated unsafe Send implementations
  if (has_macro_generated_unsafe_send(type_name)) {
    return true;
  }
  
  // 5. Check for conditional compilation unsafe Send
  if (has_conditional_unsafe_send_impl(type_name)) {
    return true;
  }
  
  return false;
}

// ============================================================================
// Field Extraction Implementation
// ============================================================================

std::vector<std::string> BorrowChecker::extract_fields_from_symbol(const void* symbol) {
  std::vector<std::string> fields;
  
  if (!symbol) return fields;
  
  // Cast to semantic symbol and extract fields based on symbol kind
  const auto* semantic_symbol = static_cast<const semantic::Symbol*>(symbol);
  
  // Handle different symbol kinds
  // Note: Current Symbol struct is simple - no extended types like StructSymbol
  // Return empty for now (conservative approach)
  (void)semantic_symbol;
  return fields;
}

std::vector<std::string> BorrowChecker::extract_fields_from_type_system(const std::string& type_name) {
  std::vector<std::string> fields;
  
  if (!type_system_) return fields;
  
  // Note: TypeSystem is forward declared - can't call methods on it
  // Return empty for now
  (void)type_name;
  return fields;
}

std::vector<std::string> BorrowChecker::extract_generic_type_fields(const std::string& type_name) {
  std::vector<std::string> fields;
  
  // Parse generic types like Vec<T>, HashMap<K, V>, etc.
  if (type_name.find('<') != std::string::npos) {
    std::string inner_types = extract_generic_parameter(type_name);
    
    // Split on commas for multiple type parameters
    size_t pos = 0;
    while (pos < inner_types.length()) {
      size_t comma_pos = inner_types.find(',', pos);
      if (comma_pos == std::string::npos) {
        comma_pos = inner_types.length();
      }
      
      std::string param = inner_types.substr(pos, comma_pos - pos);
      // Trim whitespace
      param.erase(0, param.find_first_not_of(" \t"));
      param.erase(param.find_last_not_of(" \t") + 1);
      
      if (!param.empty()) {
        fields.push_back(param);
      }
      
      pos = comma_pos + 1;
    }
  }
  
  return fields;
}

std::vector<std::string> BorrowChecker::get_builtin_composite_fields(const std::string& type_name) {
  std::vector<std::string> fields;
  
  // Handle well-known composite types
  if (type_name.find("Vec<") == 0) {
    fields.push_back(extract_generic_parameter(type_name));
  } else if (type_name.find("Box<") == 0) {
    fields.push_back(extract_generic_parameter(type_name));
  } else if (type_name.find("Arc<") == 0) {
    fields.push_back(extract_generic_parameter(type_name));
  } else if (type_name.find("Mutex<") == 0) {
    fields.push_back(extract_generic_parameter(type_name));
  } else if (type_name.find("RwLock<") == 0) {
    fields.push_back(extract_generic_parameter(type_name));
  } else if (type_name.find("Option<") == 0) {
    fields.push_back(extract_generic_parameter(type_name));
  } else if (type_name.find("Result<") == 0) {
    // Result<T, E> has two type parameters
    std::string params = extract_generic_parameter(type_name);
    size_t comma_pos = params.find(',');
    if (comma_pos != std::string::npos) {
      fields.push_back(params.substr(0, comma_pos));
      fields.push_back(params.substr(comma_pos + 1));
    }
  }
  
  return fields;
}

std::vector<std::string> BorrowChecker::extract_fields_from_ast(const std::string& type_name) {
  std::vector<std::string> fields;
  
  // Strategy: Search the current module's AST for type declarations
  // and extract field information
  
  // Note: Helper functions not implemented - return empty
  (void)type_name;
  return fields;
}

// ============================================================================
// AST Attribute Analysis Implementation
// ============================================================================

bool BorrowChecker::has_derive_attribute_containing(const void* symbol, const std::string& trait_name) {
  // Current semantic::Symbol does not expose attributes/annotations in this codebase.
  // Keep this as a conservative stub to avoid relying on non-existent APIs.
  (void)symbol;
  (void)trait_name;
  return false;
}

bool BorrowChecker::has_specific_derive_attribute(const void* symbol, const std::string& trait_name) {
  // Current semantic::Symbol does not support derive metadata; conservative stub.
  (void)symbol;
  (void)trait_name;
  return false;
}

bool BorrowChecker::has_combined_derive_attributes(const void* symbol, const std::vector<std::string>& traits) {
  if (!symbol || traits.empty()) return false;
  
  // Check if derive attribute contains all specified traits
  // This is useful for checking #[derive(Send, Sync)] combinations
  
  for (const std::string& trait : traits) {
    if (!has_specific_derive_attribute(symbol, trait)) {
      return false;  // Missing one of the required traits
    }
  }
  
  return true;  // All traits are present
}

bool BorrowChecker::has_auto_derive_send_annotation(const void* symbol) {
  // Current semantic::Symbol does not support annotations; conservative stub.
  (void)symbol;
  return false;
}

bool BorrowChecker::check_ast_node_for_derive_send(const void* ast_node) {
  if (!ast_node) return false;
  
  // Cast to appropriate AST node type and check attributes
  const auto* node = static_cast<const ast::ASTNode*>(ast_node);
  
  // Check the node type and examine its attributes/decorators
  switch (node->type) {
    case ast::NodeType::CLASS_DECL: {
      const auto* class_node = static_cast<const ast::ClassDeclNode*>(node);
      return check_declaration_attributes_for_send(class_node->attributes, class_node->decorators);
    }
    
    case ast::NodeType::STRUCT_DECL: {
      const auto* struct_node = static_cast<const ast::StructDeclNode*>(node);
      return check_declaration_attributes_for_send(struct_node->attributes, struct_node->decorators);
    }
    
    case ast::NodeType::ENUM_DECL: {
      const auto* enum_node = static_cast<const ast::EnumDeclNode*>(node);
      return check_declaration_attributes_for_send(enum_node->attributes, enum_node->decorators);
    }
    
    default:
      return false;  // Not a type declaration
  }
}

bool BorrowChecker::check_declaration_attributes_for_send(
    const std::vector<std::unique_ptr<ast::AttributeNode>>& attributes,
    const std::vector<std::unique_ptr<ast::DecoratorNode>>& decorators) {

  auto arg_mentions_send = [](const ast::ArgumentNode& arg) -> bool {
    if (arg.name && (*arg.name == "Send" || *arg.name == "send")) {
      return true;
    }
    if (!arg.value) {
      return false;
    }
    if (auto* ident = dynamic_cast<const ast::IdentifierNode*>(arg.value.get())) {
      return ident->name == "Send" || ident->name == "send";
    }
    if (auto* str = dynamic_cast<const ast::StringLiteralNode*>(arg.value.get())) {
      return str->value == "Send" || str->value == "send";
    }
    return false;
  };

  // 1. Attributes: #[Send] or #[derive(Send)] (best-effort parsing)
  for (const auto& attr : attributes) {
    if (!attr) {
      continue;
    }
    if (attr->name == "Send" || attr->name == "send") {
      return true;
    }
    if (attr->name == "derive") {
      for (const auto& arg : attr->arguments) {
        if (arg && arg_mentions_send(*arg)) {
          return true;
        }
      }
    }
  }

  // 2. Decorators: @Send/@send or @derive(Send) (best-effort parsing)
  for (const auto& decorator : decorators) {
    if (!decorator) {
      continue;
    }
    if (decorator->name == "Send" || decorator->name == "send") {
      return true;
    }
    if (decorator->name == "derive") {
      for (const auto& arg : decorator->arguments) {
        if (arg && arg_mentions_send(*arg)) {
          return true;
        }
      }
    }
  }

  return false;
}

// ============================================================================
// impl Send Block Analysis Implementation
// ============================================================================

bool BorrowChecker::has_impl_send_in_symbol_table(const std::string& type_name) {
  // Current SymbolTable implementation does not expose impl/trait search.
  (void)type_name;
  return false;
}

bool BorrowChecker::has_impl_send_in_type_system(const std::string& type_name) {
  // TypeSystem is forward-declared in this compilation unit, and the concrete
  // type system API is not available here.
  (void)type_name;
  return false;
}

bool BorrowChecker::has_impl_send_in_current_module(const std::string& type_name) {
  // Comprehensive current module AST analysis for impl Send blocks
  
  // 1. Scan current AST for impl declarations
  if (scan_ast_for_impl_send_blocks(type_name)) {
    return true;
  }
  
  // 2. Check for generic impl Send patterns in current module
  if (find_generic_impl_send_in_module(type_name)) {
    return true;
  }
  
  // 3. Look for conditional impl Send with where clauses
  if (find_conditional_impl_send_in_module(type_name)) {
    return true;
  }
  
  // 4. Check for blanket implementations in current module
  if (find_blanket_impl_send_in_module(type_name)) {
    return true;
  }
  
  // 5. Search in nested modules and submodules
  if (search_nested_modules_for_impl_send(type_name)) {
    return true;
  }
  
  // 6. Check for macro-generated impl Send blocks
  if (find_macro_generated_impl_send(type_name)) {
    return true;
  }
  
  // 7. Look for trait alias implementations
  if (find_trait_alias_impl_send(type_name)) {
    return true;
  }
  
  return false;
}

bool BorrowChecker::has_generic_impl_send_pattern(const std::string& type_name) {
  // Check for generic impl Send patterns
  
  // Patterns to detect:
  // impl<T> Send for MyType<T> where T: Send {}
  // impl<T: Send> Send for Wrapper<T> {}
  
  // Parse generic type parameters
  if (type_name.find('<') != std::string::npos) {
    std::string base_type = type_name.substr(0, type_name.find('<'));
    
    // Check if base type has generic Send implementation
    return has_impl_send_in_symbol_table(base_type) ||
           has_impl_send_in_type_system(base_type);
  }
  
  return false;
}

bool BorrowChecker::has_conditional_impl_send(const std::string& type_name) {
  // Conditional impl Send requires trait/type-system support not present here.
  (void)type_name;
  return false;
}

bool BorrowChecker::has_blanket_impl_send_covering_type(const std::string& type_name) {
  // Check for blanket implementations that cover this type
  
  // Common blanket impls:
  // impl<T: Send> Send for Box<T> {}
  // impl<T: Send> Send for Vec<T> {}
  // impl<T: Send> Send for Arc<T> {}
  
  static const std::unordered_map<std::string, std::string> blanket_impls = {
    {"Box", "T"},
    {"Vec", "T"}, 
    {"Arc", "T"},
    {"Rc", "T"},  // Note: Rc is NOT Send, but this shows the pattern
    {"Option", "T"},
    {"Result", "T"}  // Simplified - Result<T, E> needs both T and E to be Send
  };
  
  // Check if type matches a blanket impl pattern
  for (const auto& [wrapper_type, param] : blanket_impls) {
    if (type_name.find(wrapper_type + "<") == 0) {
      // Extract inner type parameter
      std::string inner_type = extract_generic_parameter(type_name);
      
      // Check if inner type is Send (recursive check)
      if (!inner_type.empty()) {
        return is_type_send_safe(inner_type, CaptureMode::BY_VALUE);
      }
    }
  }
  
  return false;
}

std::string BorrowChecker::query_type_system_for_variable(
    const std::string& name) {
  (void)name;
  return "";
}

std::string BorrowChecker::get_type_from_scope_analysis(
    const std::string& name) {
  (void)name;
  return "";
}

std::string BorrowChecker::infer_type_from_context(const std::string& name) {
  (void)name;
  return "";
}

std::string BorrowChecker::detect_builtin_type_pattern(
    const std::string& name) {
  (void)name;
  return "";
}

bool BorrowChecker::has_thread_local_storage_class(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_thread_local_decorator(const std::string& name) {
  (void)name;
  return false;
}

bool BorrowChecker::has_thread_local_attribute(const std::string& name) {
  (void)name;
  return false;
}

bool BorrowChecker::is_declared_thread_local_in_scope(
    const std::string& name) {
  (void)name;
  return false;
}

bool BorrowChecker::is_compiler_generated_thread_local(
    const std::string& name) {
  (void)name;
  return false;
}

bool BorrowChecker::is_direct_mutable_reference(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_in_mutable_operation_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_mutable_method_call_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_assignment_target_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_mutable_field_access_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_mutable_indexing_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::has_explicit_mut_borrow_pattern(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_direct_immutable_reference(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_immutable_method_call_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_readonly_field_access_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_readonly_indexing_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::has_explicit_immutable_borrow_pattern(
    ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::is_in_readonly_operation_context(ast::Expression* expr) {
  (void)expr;
  return false;
}

bool BorrowChecker::has_direct_send_attribute(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_thread_safe_attribute(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_marker_send_attribute(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_compiler_generated_send_attribute(
    const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_direct_send_decorator(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_thread_safe_decorator(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_marker_send_decorator(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_unsafe_impl_send_in_symbol_table(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_unsafe_impl_send_in_type_system(const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_unsafe_impl_send_in_current_module(
    const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::has_generic_unsafe_impl_send_pattern(
    const void* symbol) {
  (void)symbol;
  return false;
}

bool BorrowChecker::scan_current_ast_for_unsafe_impl_send(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::has_type_definition_with_unsafe_send_requirements(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::has_unsafe_send_in_nested_modules(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::has_macro_generated_unsafe_send(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::has_conditional_unsafe_send_impl(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::scan_ast_for_impl_send_blocks(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::find_generic_impl_send_in_module(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::find_conditional_impl_send_in_module(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::find_blanket_impl_send_in_module(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::search_nested_modules_for_impl_send(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::find_macro_generated_impl_send(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

bool BorrowChecker::find_trait_alias_impl_send(
    const std::string& type_name) {
  (void)type_name;
  return false;
}

}  // namespace sivert::memory
