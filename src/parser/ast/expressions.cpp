#include "expressions.hpp"
#include "statements.hpp"

namespace sivert::ast {

// ===== LAMBDA NODE CONSTRUCTOR & DESTRUCTOR =====
// Defined here to allow BlockStmtNode/ParameterNode to be incomplete in the header
LambdaNode::LambdaNode(Position pos)
    : Expression(NodeType::LAMBDA, pos), is_async(false), is_move(false) {}

LambdaNode::~LambdaNode() = default;

// ===== LAMBDA NODE CLONE IMPLEMENTATION =====

std::unique_ptr<ASTNode> LambdaNode::clone() const {
  auto cloned = std::make_unique<LambdaNode>(position);

  // Clone parameters
  for (const auto& param : parameters) {
    cloned->parameters.emplace_back(std::unique_ptr<ParameterNode>(
        static_cast<ParameterNode*>(param->clone().release())));
  }

  // Clone body
  if (body) {
    cloned->body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(body->clone().release()));
  }

  // Clone return type
  if (return_type) {
    cloned->return_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(return_type->clone().release()));
  }

  // Copy captures
  cloned->captures = captures;
  cloned->is_async = is_async;
  cloned->is_move = is_move;

  return cloned;
}

}  // namespace sivert::ast
