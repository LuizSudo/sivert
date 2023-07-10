#pragma once

#include "ast.hpp"
#include "declarations.hpp"
#include "expressions.hpp"
#include "statements.hpp"
#include "types.hpp"

namespace sivert::ast {

// Utility functions for AST nodes

template <typename T, typename... Args>
std::unique_ptr<T> create_node(Args&&... args) {
  return std::make_unique<T>(std::forward<Args>(args)...);
}

// Check if a node is of a specific type
template <typename T>
bool is_node_of_type(const ASTNode* node) {
  return dynamic_cast<const T*>(node) != nullptr;
}

std::string node_type_to_string(NodeType type);
bool is_expression(NodeType type);
bool is_statement(NodeType type);
bool is_declaration(NodeType type);
bool is_type_node(NodeType type);
bool is_pattern(NodeType type);

}  // namespace sivert::ast
