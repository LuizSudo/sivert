#include "statements.hpp"
#include "declarations.hpp"

namespace sivert::ast {

// ===== PROGRAM CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> Program::clone() const {
  auto cloned = std::make_unique<Program>(position);

  // Clone declarations
  for (const auto& decl : declarations) {
    cloned->declarations.emplace_back(std::unique_ptr<Declaration>(
        static_cast<Declaration*>(decl->clone().release())));
  }

  // Clone imports
  for (const auto& import : imports) {
    cloned->imports.emplace_back(std::unique_ptr<ImportDeclNode>(
        static_cast<ImportDeclNode*>(import->clone().release())));
  }

  // Clone exports
  for (const auto& export_decl : exports) {
    cloned->exports.emplace_back(std::unique_ptr<ExportDeclNode>(
        static_cast<ExportDeclNode*>(export_decl->clone().release())));
  }

  cloned->module_name = module_name;

  return cloned;
}

// ===== IF STATEMENT CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> IfStmtNode::clone() const {
  auto cloned = std::make_unique<IfStmtNode>(
      std::unique_ptr<Expression>(
          static_cast<Expression*>(condition->clone().release())),
      std::unique_ptr<BlockStmtNode>(
          static_cast<BlockStmtNode*>(then_body->clone().release())),
      position);

  cloned->is_unless = is_unless;

  // Clone else-if clauses
  for (const auto& elif : else_ifs) {
    cloned->else_ifs.emplace_back(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(elif.condition->clone().release())),
        std::unique_ptr<BlockStmtNode>(
            static_cast<BlockStmtNode*>(elif.body->clone().release())));
  }

  // Clone else body
  if (else_body) {
    cloned->else_body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(else_body->clone().release()));
  }

  return cloned;
}

// ===== FOR STATEMENT CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> ForStmtNode::clone() const {
  auto cloned = std::make_unique<ForStmtNode>(loop_type, position);

  // Clone traditional for loop components
  if (init) {
    cloned->init = std::unique_ptr<Statement>(
        static_cast<Statement*>(init->clone().release()));
  }

  if (condition) {
    cloned->condition = std::unique_ptr<Expression>(
        static_cast<Expression*>(condition->clone().release()));
  }

  if (update) {
    cloned->update = std::unique_ptr<Expression>(
        static_cast<Expression*>(update->clone().release()));
  }

  // Clone for-in/for-of components
  cloned->loop_variables = loop_variables;

  if (iterable) {
    cloned->iterable = std::unique_ptr<Expression>(
        static_cast<Expression*>(iterable->clone().release()));
  }

  // Clone body
  if (body) {
    cloned->body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(body->clone().release()));
  }

  // Clone else body
  if (else_body) {
    cloned->else_body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(else_body->clone().release()));
  }

  return cloned;
}

// ===== WHILE STATEMENT CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> WhileStmtNode::clone() const {
  auto cloned = std::make_unique<WhileStmtNode>(
      std::unique_ptr<Expression>(
          static_cast<Expression*>(condition->clone().release())),
      std::unique_ptr<BlockStmtNode>(
          static_cast<BlockStmtNode*>(body->clone().release())),
      position);

  cloned->is_do_while = is_do_while;

  if (else_body) {
    cloned->else_body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(else_body->clone().release()));
  }

  return cloned;
}

// ===== MATCH STATEMENT CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> MatchStmtNode::clone() const {
  auto cloned = std::make_unique<MatchStmtNode>(
      std::unique_ptr<Expression>(
          static_cast<Expression*>(expression->clone().release())),
      position);

  cloned->is_exhaustive = is_exhaustive;

  // Clone match arms
  for (const auto& arm : arms) {
    MatchArm cloned_arm(
        std::unique_ptr<Pattern>(
            static_cast<Pattern*>(arm.pattern->clone().release())),
        std::unique_ptr<BlockStmtNode>(
            static_cast<BlockStmtNode*>(arm.body->clone().release())));

    if (arm.guard) {
      cloned_arm.guard = std::unique_ptr<Expression>(
          static_cast<Expression*>(arm.guard.value()->clone().release()));
    }

    cloned->arms.push_back(std::move(cloned_arm));
  }

  return cloned;
}

// ===== TRY STATEMENT CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> TryStmtNode::clone() const {
  auto cloned = std::make_unique<TryStmtNode>(
      std::unique_ptr<BlockStmtNode>(
          static_cast<BlockStmtNode*>(try_body->clone().release())),
      position);

  // Clone catch clauses
  for (const auto& catch_clause : catch_clauses) {
    CatchClause cloned_catch(std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(catch_clause.body->clone().release())));

    // Clone exception types
    for (const auto& exc_type : catch_clause.exception_types) {
      cloned_catch.exception_types.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(exc_type->clone().release())));
    }

    cloned_catch.variable_name = catch_clause.variable_name;
    cloned->catch_clauses.push_back(std::move(cloned_catch));
  }

  // Clone else body
  if (else_body) {
    cloned->else_body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(else_body->clone().release()));
  }

  // Clone finally body
  if (finally_body) {
    cloned->finally_body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(finally_body->clone().release()));
  }

  return cloned;
}

// ===== PARAMETER NODE CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> ParameterNode::clone() const {
  auto cloned = std::make_unique<ParameterNode>(name, position);

  if (parameter_type) {
    cloned->parameter_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(parameter_type->clone().release()));
  }

  if (default_value) {
    cloned->default_value = std::unique_ptr<Expression>(
        static_cast<Expression*>(default_value->clone().release()));
  }

  cloned->is_variadic = is_variadic;
  cloned->is_keyword_only = is_keyword_only;
  cloned->is_move = is_move;

  return cloned;
}

}  // namespace sivert::ast
