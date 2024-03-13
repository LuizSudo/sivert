#include "ownership_analyzer.hpp"
#include "../parser/ast/expressions.hpp"
#include "../parser/ast/statements.hpp"
#include "../parser/ast/declarations.hpp"
#include <algorithm>
#include <iostream>
#include <set>

namespace sivert::memory {

OwnershipAnalyzer::OwnershipAnalyzer(semantic::SymbolTable& symbols)
    : symbols_(symbols) {
  // Create static lifetime
  static_lifetime_id_ = 0;
  lifetimes_.emplace(static_lifetime_id_,
                     Lifetime(static_lifetime_id_, "static", Position{}));
  lifetimes_[static_lifetime_id_].is_static = true;
  stats_.lifetimes_created++;
}

void OwnershipAnalyzer::analyze(ast::ASTNode* node) {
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

void OwnershipAnalyzer::analyze_program(ast::Program* program) {
  if (!program)
    return;

  enter_scope("global", Position{});

  for (auto& decl : program->declarations) {
    analyze_declaration(decl.get());
  }

  exit_scope(Position{});
}

void OwnershipAnalyzer::analyze_declaration(ast::Declaration* decl) {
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

void OwnershipAnalyzer::analyze_statement(ast::Statement* stmt) {
  if (!stmt)
    return;

  switch (stmt->type) {
    case ast::NodeType::RETURN_STMT:
      analyze_return(static_cast<ast::ReturnStmtNode*>(stmt));
      break;
    case ast::NodeType::BLOCK_STMT: {
      auto* block = static_cast<ast::BlockStmtNode*>(stmt);
      enter_scope("block", block->position);
      for (auto& s : block->statements)
        analyze_statement(s.get());
      exit_scope(block->position);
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

void OwnershipAnalyzer::analyze_expression(ast::Expression* expr) {
  if (!expr)
    return;

  switch (expr->type) {
    case ast::NodeType::ASSIGNMENT:
      analyze_assignment(static_cast<ast::AssignmentNode*>(expr));
      break;
    case ast::NodeType::BINARY_OP:
      analyze_binary_op(static_cast<ast::BinaryOpNode*>(expr));
      break;
    case ast::NodeType::CALL:
      analyze_call(static_cast<ast::CallNode*>(expr));
      break;
    case ast::NodeType::IDENTIFIER: {
      auto* ident = static_cast<ast::IdentifierNode*>(expr);
      can_use_variable(ident->name, ident->position);
      break;
    }
    default:
      break;
  }
}

void OwnershipAnalyzer::analyze_variable_decl(ast::VariableDeclNode* decl) {
  if (!decl)
    return;

  bool is_mutable = (decl->kind != ast::VariableKind::CONST);
  track_variable_declaration(decl->name, is_mutable, decl->position);

  if (decl->initializer) {
    analyze_expression(decl->initializer.get());
    track_variable_assignment(decl->name, decl->initializer.get(),
                              decl->position);
  }
}

void OwnershipAnalyzer::analyze_function_decl(ast::FunctionDeclNode* decl) {
  if (!decl)
    return;

  enter_scope("function:" + decl->name, decl->position);

  // Parameters have PARAMETER region
  for (auto& param : decl->parameters) {
    // Check parameter mutability
    // Parameters are mutable by default unless:
    // 1. They use move semantics (is_move = true) - ownership is transferred
    // 2. They have a const type annotation
    // 3. They are references (immutable by default)
    bool is_mutable = true;

    if (param->is_move) {
      // Move parameters transfer ownership, so they're considered mutable
      is_mutable = true;
    } else if (param->parameter_type) {
      // Check if type annotation indicates immutability
      auto symbol = symbols_.lookup(param->name);
      if (symbol && !symbol->type_name.empty()) {
        // Use helper method to determine if type is immutable by name
        is_mutable = (symbol->type_name.find("const") == std::string::npos);
      } else {
        // No type information available, assume mutable by default
        is_mutable = true;
      }
    }

    track_variable_declaration(param->name, is_mutable, param->position);
  }

  if (decl->body) {
    analyze_statement(decl->body.get());
  }

  exit_scope(decl->position);
}

void OwnershipAnalyzer::analyze_assignment(ast::AssignmentNode* assign) {
  if (!assign)
    return;

  // Check if target is an identifier
  if (auto* target_ident =
          dynamic_cast<ast::IdentifierNode*>(assign->left.get())) {
    analyze_expression(assign->right.get());
    track_variable_assignment(target_ident->name, assign->right.get(),
                              assign->position);
  }
}

void OwnershipAnalyzer::analyze_binary_op(ast::BinaryOpNode* binop) {
  if (!binop)
    return;

  if (binop->left)
    analyze_expression(binop->left.get());
  if (binop->right)
    analyze_expression(binop->right.get());
}

void OwnershipAnalyzer::analyze_call(ast::CallNode* call) {
  if (!call)
    return;

  if (call->callee)
    analyze_expression(call->callee.get());

  for (auto& arg : call->arguments) {
    analyze_expression(arg.value.get());
  }
}

void OwnershipAnalyzer::analyze_return(ast::ReturnStmtNode* ret) {
  if (!ret || !ret->value)
    return;

  analyze_expression(ret->value.get());

  // Check for returning reference to local variable
  if (auto* ident = dynamic_cast<ast::IdentifierNode*>(ret->value.get())) {
    auto ownership = get_ownership(ident->name);
    if (ownership.region_id != 0) {
      auto region_it = regions_.find(ownership.region_id);
      if (region_it != regions_.end() &&
          region_it->second.kind == MemoryRegionKind::STACK) {
        report_violation(
            MemoryViolationKind::RETURN_LOCAL_REFERENCE,
            "Returning reference to local variable '" + ident->name + "'",
            ret->position,
            "Consider returning an owned value or using 'static lifetime");
      }
    }
  }
}

void OwnershipAnalyzer::track_variable_declaration(const std::string& var_name,
                                                   bool is_mutable,
                                                   const Position& pos) {
  auto region_id =
      create_region(MemoryRegionKind::STACK, get_current_lifetime(), pos);
  establish_ownership(var_name, OwnershipKind::OWNED, is_mutable, pos);

  ownership_map_[var_name].region_id = region_id;
  current_scope_variables_.push_back(var_name);

  stats_.total_allocations++;
  stats_.active_allocations++;
}

void OwnershipAnalyzer::track_variable_assignment(const std::string& var_name,
                                                  ast::Expression* value,
                                                  const Position& pos) {
  if (!value)
    return;

  // Check if value is an identifier (potential move)
  if (auto* ident = dynamic_cast<ast::IdentifierNode*>(value)) {
    auto source_ownership = get_ownership(ident->name);

    // Check if source type is Copy
    auto symbol = symbols_.lookup(ident->name);
    if (symbol && !symbol->type_name.empty()) {
      // Simple check: primitive types are copy types
      static const std::set<std::string> copy_types = {"int", "float", "bool", "char", "i32", "f64"};
      if (copy_types.count(symbol->type_name) > 0) {
        // Copy instead of move
        return;
      }
    }

    // Move semantics
    if (!is_moved(ident->name)) {
      track_move(ident->name, var_name, pos);
    }
  }
}

void OwnershipAnalyzer::track_move(const std::string& from_var,
                                   const std::string& to_var,
                                   const Position& pos) {
  auto it = ownership_map_.find(from_var);
  if (it == ownership_map_.end())
    return;

  // Mark source as moved
  it->second.moved_at = pos;
  it->second.moved_to = to_var;
  it->second.kind = OwnershipKind::MOVED;

  // Record move
  move_history_.emplace_back(from_var, to_var, pos, it->second.lifetime_id,
                             get_current_lifetime());

  stats_.total_moves++;
}

OwnershipInfo OwnershipAnalyzer::get_ownership(
    const std::string& var_name) const {
  auto it = ownership_map_.find(var_name);
  if (it != ownership_map_.end())
    return it->second;
  return OwnershipInfo{};
}

bool OwnershipAnalyzer::is_owned(const std::string& var_name) const {
  auto ownership = get_ownership(var_name);
  return ownership.kind == OwnershipKind::OWNED;
}

bool OwnershipAnalyzer::is_moved(const std::string& var_name) const {
  auto ownership = get_ownership(var_name);
  return ownership.kind == OwnershipKind::MOVED;
}

bool OwnershipAnalyzer::can_use_variable(const std::string& var_name,
                                         const Position& pos) {
  auto ownership = get_ownership(var_name);

  if (ownership.kind == OwnershipKind::MOVED) {
    report_use_after_move(var_name, pos, ownership.moved_at.value());
    return false;
  }

  if (ownership.kind == OwnershipKind::UNKNOWN) {
    return true;  // Might be from outer scope
  }

  return ownership.is_valid();
}

bool OwnershipAnalyzer::is_heap_allocated(const std::string& var_name) const {
  // Check if variable is tracked in ownership map
  auto it = ownership_map_.find(var_name);
  if (it == ownership_map_.end()) {
    return false;  // Unknown variable, assume not heap-allocated
  }

  const OwnershipInfo& ownership = it->second;
  
  // Check the memory region associated with this variable
  auto region_it = regions_.find(ownership.region_id);
  if (region_it == regions_.end()) {
    return false;  // No region info, assume not heap-allocated
  }

  const MemoryRegion& region = region_it->second;
  
  // Variable is heap-allocated if its region is HEAP
  return region.kind == MemoryRegionKind::HEAP;
}

bool OwnershipAnalyzer::is_copy_type(
    const std::shared_ptr<semantic::types::Type>& type) const {
  if (!type)
    return false;

  auto traits = get_type_traits(type);
  return traits.is_copy;
}

bool OwnershipAnalyzer::is_drop_type(
    const std::shared_ptr<semantic::types::Type>& type) const {
  if (!type)
    return false;

  auto traits = get_type_traits(type);
  return traits.is_drop;
}

TypeMemoryTraits OwnershipAnalyzer::get_type_traits(
    const std::shared_ptr<semantic::types::Type>& type) const {
  TypeMemoryTraits traits;

  if (!type)
    return traits;

  compute_type_traits(type, traits);
  return traits;
}

void OwnershipAnalyzer::compute_type_traits(
    const std::shared_ptr<semantic::types::Type>& type,
    TypeMemoryTraits& traits) const {

  if (type->kind == semantic::types::TypeKind::PRIMITIVE) {
    // Primitives are Copy
    traits.is_copy = true;
    traits.is_sized = true;
    traits.is_send = true;
    traits.is_sync = true;

    if (type->name == "int" || type->name == "i32")
      traits.size_bytes = 4;
    else if (type->name == "i64")
      traits.size_bytes = 8;
    else if (type->name == "float" || type->name == "f32")
      traits.size_bytes = 4;
    else if (type->name == "double" || type->name == "f64")
      traits.size_bytes = 8;
    else if (type->name == "bool")
      traits.size_bytes = 1;
    else if (type->name == "char")
      traits.size_bytes = 4;  // UTF-32
  } else if (type->kind == semantic::types::TypeKind::ARRAY ||
             type->kind == semantic::types::TypeKind::CLASS) {
    // Complex types need Drop
    traits.is_copy = false;
    traits.is_drop = true;
    traits.is_sized = true;
  }
}

void OwnershipAnalyzer::enter_scope(const std::string& scope_name,
                                    const Position& pos) {
  scope_stack_.push_back(current_scope_variables_);
  current_scope_variables_.clear();
  current_lifetime_id_ = create_lifetime(scope_name, pos);
}

void OwnershipAnalyzer::exit_scope(const Position& pos) {
  // Drop all variables in current scope
  for (const auto& var_name : current_scope_variables_) {
    auto it = ownership_map_.find(var_name);
    if (it != ownership_map_.end()) {
      if (it->second.kind == OwnershipKind::OWNED) {
        stats_.active_allocations--;
      }
      ownership_map_.erase(it);
    }
  }

  if (!scope_stack_.empty()) {
    current_scope_variables_ = scope_stack_.back();
    scope_stack_.pop_back();
  }

  // Close current lifetime
  auto it = lifetimes_.find(current_lifetime_id_);
  if (it != lifetimes_.end()) {
    it->second.end_position = pos;
  }
}

void OwnershipAnalyzer::establish_ownership(const std::string& var_name,
                                            OwnershipKind kind, bool is_mutable,
                                            const Position& pos) {
  OwnershipInfo info(kind, var_name, get_current_lifetime(), is_mutable);
  info.position = pos;
  ownership_map_[var_name] = info;
}

void OwnershipAnalyzer::transfer_ownership(const std::string& from_var,
                                           const std::string& to_var,
                                           const Position& pos) {
  track_move(from_var, to_var, pos);
}

void OwnershipAnalyzer::invalidate_ownership(const std::string& var_name,
                                             const Position& pos) {
  auto it = ownership_map_.find(var_name);
  if (it != ownership_map_.end()) {
    it->second.kind = OwnershipKind::MOVED;
    it->second.moved_at = pos;
  }
}

Lifetime::ID OwnershipAnalyzer::create_lifetime(const std::string& name,
                                                const Position& pos) {
  Lifetime::ID id = ++current_lifetime_id_;
  lifetimes_.emplace(id, Lifetime(id, name, pos));
  stats_.lifetimes_created++;
  return id;
}

const Lifetime& OwnershipAnalyzer::get_lifetime(Lifetime::ID id) const {
  auto it = lifetimes_.find(id);
  if (it != lifetimes_.end())
    return it->second;
  return lifetimes_.at(static_lifetime_id_);
}

MemoryRegion::ID OwnershipAnalyzer::create_region(MemoryRegionKind kind,
                                                  Lifetime::ID lifetime,
                                                  const Position& pos) {
  MemoryRegion::ID id = next_region_id_++;
  regions_[id] = MemoryRegion(id, kind, lifetime, pos);
  stats_.regions_created++;
  return id;
}

void OwnershipAnalyzer::report_violation(MemoryViolationKind kind,
                                         const std::string& message,
                                         const Position& pos,
                                         const std::string& suggestion) {
  violations_.emplace_back(kind, message, pos, suggestion);
  stats_.violations_found++;
}

void OwnershipAnalyzer::report_use_after_move(const std::string& var_name,
                                              const Position& use_pos,
                                              const Position& move_pos) {
  std::string message = "Use of moved value '" + var_name + "'";
  auto violation =
      MemoryViolation(MemoryViolationKind::USE_AFTER_MOVE, message, use_pos,
                      "Value was moved, consider cloning or borrowing");
  violation.related_positions.push_back(move_pos);
  violations_.push_back(violation);
  stats_.violations_found++;
}

bool OwnershipAnalyzer::is_type_immutable(
    const std::shared_ptr<semantic::types::Type>& type) const {
  if (!type)
    return false;

  // Check for QualifiedType with const qualifier
  if (auto* qualified_type =
          dynamic_cast<semantic::types::QualifiedType*>(type.get())) {
    return qualified_type->is_const();
  }

  // Check for ReferenceType (immutable by default)
  if (auto* ref_type =
          dynamic_cast<semantic::types::ReferenceType*>(type.get())) {
    // Immutable reference (&T) returns true
    // Mutable reference (&mut T) returns false
    return !ref_type->is_mutable_ref;
  }

  // Fallback: Check type name for string-based detection
  // This handles cases where types haven't been converted to QualifiedType yet
  const std::string& type_name = type->name;

  // Check for explicit const qualifier in name
  if (type_name.find("const ") == 0 ||                  // "const T"
      type_name.find(" const") != std::string::npos) {  // "T const"
    return true;
  }

  // Check for immutable reference patterns in name
  // &T (immutable reference) vs &mut T (mutable reference)
  if (type_name.find('&') != std::string::npos) {
    // Check if it's NOT a mutable reference
    if (type_name.find("&mut") == std::string::npos &&
        type_name.find("& mut") == std::string::npos) {
      return true;  // Immutable reference
    }
  }

  // Check for specific immutable type patterns
  // In Rust-like syntax: &str, &[T], etc.
  if (type_name == "&str" || type_name.find("&[") == 0) {
    return true;
  }

  return false;  // Default to mutable
}

}  // namespace sivert::memory
