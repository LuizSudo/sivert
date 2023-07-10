#pragma once
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include "../../lexer/token.hpp"

namespace sivert::ast {

// Forward declarations
class ASTVisitor;
class Expression;
class Statement;
class Declaration;

// Node types for runtime type identification
enum class NodeType {
  // Program
  PROGRAM,

  // Expressions
  BINARY_OP,
  UNARY_OP,
  ASSIGNMENT,
  TERNARY,
  CALL,
  MEMBER_ACCESS,
  INDEX_ACCESS,
  LAMBDA,
  SPREAD_ELEMENT,

  // Literals
  INTEGER_LITERAL,
  FLOAT_LITERAL,
  STRING_LITERAL,
  BOOLEAN_LITERAL,
  ARRAY_LITERAL,
  OBJECT_LITERAL,
  REGEX_LITERAL,
  NULL_LITERAL,

  // Identifiers
  IDENTIFIER,

  // Statements
  EXPRESSION_STMT,
  BLOCK_STMT,
  IF_STMT,
  FOR_STMT,
  WHILE_STMT,
  LOOP_STMT,
  MATCH_STMT,
  TRY_STMT,
  RETURN_STMT,
  BREAK_STMT,
  CONTINUE_STMT,
  THROW_STMT,
  DECLARATION_STMT,

  // Declarations
  VARIABLE_DECL,
  FUNCTION_DECL,
  CLASS_DECL,
  STRUCT_DECL,
  INTERFACE_DECL,
  ENUM_DECL,
  TRAIT_DECL,
  IMPL_DECL,
  IMPORT_DECL,
  EXPORT_DECL,
  MODULE_DECL,

  // Types
  TYPE_REFERENCE,
  SIMPLE_TYPE,
  ARRAY_TYPE,
  TUPLE_TYPE,
  UNION_TYPE,
  FUNCTION_TYPE,
  GENERIC_TYPE,
  OPTIONAL_TYPE,
  REFERENCE_TYPE,
  RESULT_TYPE,

  // Pattern matching
  PATTERN,
  WILDCARD_PATTERN,
  LITERAL_PATTERN,
  IDENTIFIER_PATTERN,
  ARRAY_PATTERN,
  OBJECT_PATTERN,
  GUARD_PATTERN,
  RANGE_PATTERN,
  OR_PATTERN,
  SPREAD_PATTERN,
  TUPLE_PATTERN,
  VARIANT_PATTERN,

  // Destructuring
  TUPLE_DESTRUCTURING,
  OBJECT_DESTRUCTURING,
  ARRAY_DESTRUCTURING,

  // Special
  PARAMETER,
  ARGUMENT,
  TYPE_PARAMETER,
  CONSTRAINT,
  ATTRIBUTE,
  DECORATOR,
  ENUM_VARIANT
};

// Base AST node class
class ASTNode {
 public:
  NodeType type;
  Position position;
  mutable std::unordered_map<std::string, std::string> annotations;

  explicit ASTNode(NodeType t, Position pos = Position{})
      : type(t), position(pos) {}

  virtual ~ASTNode() = default;

  // Visitor pattern
  virtual void accept(ASTVisitor& visitor) = 0;
  virtual void accept(ASTVisitor& visitor) const = 0;

  // Utility methods
  virtual std::string to_string() const = 0;
  virtual std::unique_ptr<ASTNode> clone() const = 0;

  // Annotation helpers
  void set_annotation(const std::string& key, const std::string& value) const {
    annotations[key] = value;
  }

  std::optional<std::string> get_annotation(const std::string& key) const {
    auto it = annotations.find(key);
    return it != annotations.end() ? std::make_optional(it->second)
                                   : std::nullopt;
  }

  bool has_annotation(const std::string& key) const {
    return annotations.find(key) != annotations.end();
  }
};

using ASTNodePtr = std::unique_ptr<ASTNode>;
using ASTNodePtrVec = std::vector<ASTNodePtr>;

// Smart pointer helpers
template <typename T, typename... Args>
std::unique_ptr<T> make_ast(Args&&... args) {
  return std::make_unique<T>(std::forward<Args>(args)...);
}

// Base classes for different AST categories
class Expression : public ASTNode {
 public:
  explicit Expression(NodeType t, Position pos = Position{})
      : ASTNode(t, pos) {}

  virtual ~Expression() = default;
};

class Statement : public ASTNode {
 public:
  explicit Statement(NodeType t, Position pos = Position{}) : ASTNode(t, pos) {}

  virtual ~Statement() = default;
};

class Declaration : public ASTNode {
 public:
  explicit Declaration(NodeType t, Position pos = Position{})
      : ASTNode(t, pos) {}

  virtual ~Declaration() = default;
};

class TypeNode : public ASTNode {
 public:
  explicit TypeNode(NodeType t, Position pos = Position{}) : ASTNode(t, pos) {}

  virtual ~TypeNode() = default;
};

class Pattern : public ASTNode {
 public:
  explicit Pattern(NodeType t, Position pos = Position{}) : ASTNode(t, pos) {}

  virtual ~Pattern() = default;
};

// Visitor interface
class ASTVisitor {
 public:
  virtual ~ASTVisitor() = default;

  // Program
  virtual void visit(class Program& node) = 0;
  virtual void visit(const class Program& node) = 0;

  // Expressions
  virtual void visit(class BinaryOpNode& node) = 0;
  virtual void visit(const class BinaryOpNode& node) = 0;
  virtual void visit(class UnaryOpNode& node) = 0;
  virtual void visit(const class UnaryOpNode& node) = 0;
  virtual void visit(class AssignmentNode& node) = 0;
  virtual void visit(const class AssignmentNode& node) = 0;
  virtual void visit(class TernaryNode& node) = 0;
  virtual void visit(const class TernaryNode& node) = 0;
  virtual void visit(class CallNode& node) = 0;
  virtual void visit(const class CallNode& node) = 0;
  virtual void visit(class MemberAccessNode& node) = 0;
  virtual void visit(const class MemberAccessNode& node) = 0;
  virtual void visit(class IndexAccessNode& node) = 0;
  virtual void visit(const class IndexAccessNode& node) = 0;
  virtual void visit(class LambdaNode& node) = 0;
  virtual void visit(const class LambdaNode& node) = 0;
  virtual void visit(class SpreadElementNode& node) = 0;
  virtual void visit(const class SpreadElementNode& node) = 0;

  // Literals
  virtual void visit(class IntegerLiteralNode& node) = 0;
  virtual void visit(const class IntegerLiteralNode& node) = 0;
  virtual void visit(class FloatLiteralNode& node) = 0;
  virtual void visit(const class FloatLiteralNode& node) = 0;
  virtual void visit(class StringLiteralNode& node) = 0;
  virtual void visit(const class StringLiteralNode& node) = 0;
  virtual void visit(class BooleanLiteralNode& node) = 0;
  virtual void visit(const class BooleanLiteralNode& node) = 0;
  virtual void visit(class ArrayLiteralNode& node) = 0;
  virtual void visit(const class ArrayLiteralNode& node) = 0;
  virtual void visit(class ObjectLiteralNode& node) = 0;
  virtual void visit(const class ObjectLiteralNode& node) = 0;
  virtual void visit(class RegexLiteralNode& node) = 0;
  virtual void visit(const class RegexLiteralNode& node) = 0;
  virtual void visit(class NullLiteralNode& node) = 0;
  virtual void visit(const class NullLiteralNode& node) = 0;

  // Identifiers
  virtual void visit(class IdentifierNode& node) = 0;
  virtual void visit(const class IdentifierNode& node) = 0;

  // Statements
  virtual void visit(class ExpressionStmtNode& node) = 0;
  virtual void visit(const class ExpressionStmtNode& node) = 0;
  virtual void visit(class BlockStmtNode& node) = 0;
  virtual void visit(const class BlockStmtNode& node) = 0;
  virtual void visit(class IfStmtNode& node) = 0;
  virtual void visit(const class IfStmtNode& node) = 0;
  virtual void visit(class ForStmtNode& node) = 0;
  virtual void visit(const class ForStmtNode& node) = 0;
  virtual void visit(class WhileStmtNode& node) = 0;
  virtual void visit(const class WhileStmtNode& node) = 0;
  virtual void visit(class LoopStmtNode& node) = 0;
  virtual void visit(const class LoopStmtNode& node) = 0;
  virtual void visit(class MatchStmtNode& node) = 0;
  virtual void visit(const class MatchStmtNode& node) = 0;
  virtual void visit(class TryStmtNode& node) = 0;
  virtual void visit(const class TryStmtNode& node) = 0;
  virtual void visit(class ReturnStmtNode& node) = 0;
  virtual void visit(const class ReturnStmtNode& node) = 0;
  virtual void visit(class BreakStmtNode& node) = 0;
  virtual void visit(const class BreakStmtNode& node) = 0;
  virtual void visit(class ContinueStmtNode& node) = 0;
  virtual void visit(const class ContinueStmtNode& node) = 0;
  virtual void visit(class ThrowStmtNode& node) = 0;
  virtual void visit(const class ThrowStmtNode& node) = 0;
  virtual void visit(class DeclarationStmtNode& node) = 0;
  virtual void visit(const class DeclarationStmtNode& node) = 0;

  // Declarations
  virtual void visit(class VariableDeclNode& node) = 0;
  virtual void visit(const class VariableDeclNode& node) = 0;
  virtual void visit(class FunctionDeclNode& node) = 0;
  virtual void visit(const class FunctionDeclNode& node) = 0;
  virtual void visit(class ClassDeclNode& node) = 0;
  virtual void visit(const class ClassDeclNode& node) = 0;
  virtual void visit(class StructDeclNode& node) = 0;
  virtual void visit(const class StructDeclNode& node) = 0;
  virtual void visit(class InterfaceDeclNode& node) = 0;
  virtual void visit(const class InterfaceDeclNode& node) = 0;
  virtual void visit(class EnumDeclNode& node) = 0;
  virtual void visit(const class EnumDeclNode& node) = 0;
  virtual void visit(class TraitDeclNode& node) = 0;
  virtual void visit(const class TraitDeclNode& node) = 0;
  virtual void visit(class ImplDeclNode& node) = 0;
  virtual void visit(const class ImplDeclNode& node) = 0;
  virtual void visit(class ImportDeclNode& node) = 0;
  virtual void visit(const class ImportDeclNode& node) = 0;
  virtual void visit(class ExportDeclNode& node) = 0;
  virtual void visit(const class ExportDeclNode& node) = 0;
  virtual void visit(class ModuleDeclNode& node) = 0;
  virtual void visit(const class ModuleDeclNode& node) = 0;

  // Types
  virtual void visit(class TypeReferenceNode& node) = 0;
  virtual void visit(const class TypeReferenceNode& node) = 0;
  virtual void visit(class SimpleTypeNode& node) = 0;
  virtual void visit(const class SimpleTypeNode& node) = 0;
  virtual void visit(class ArrayTypeNode& node) = 0;
  virtual void visit(const class ArrayTypeNode& node) = 0;
  virtual void visit(class TupleTypeNode& node) = 0;
  virtual void visit(const class TupleTypeNode& node) = 0;
  virtual void visit(class UnionTypeNode& node) = 0;
  virtual void visit(const class UnionTypeNode& node) = 0;
  virtual void visit(class FunctionTypeNode& node) = 0;
  virtual void visit(const class FunctionTypeNode& node) = 0;
  virtual void visit(class GenericTypeNode& node) = 0;
  virtual void visit(const class GenericTypeNode& node) = 0;
  virtual void visit(class OptionalTypeNode& node) = 0;
  virtual void visit(const class OptionalTypeNode& node) = 0;
  virtual void visit(class ReferenceTypeNode& node) = 0;
  virtual void visit(const class ReferenceTypeNode& node) = 0;
  virtual void visit(class ResultTypeNode& node) = 0;
  virtual void visit(const class ResultTypeNode& node) = 0;

  // Patterns
  virtual void visit(class LiteralPatternNode& node) = 0;
  virtual void visit(const class LiteralPatternNode& node) = 0;
  virtual void visit(class IdentifierPatternNode& node) = 0;
  virtual void visit(const class IdentifierPatternNode& node) = 0;
  virtual void visit(class ArrayPatternNode& node) = 0;
  virtual void visit(const class ArrayPatternNode& node) = 0;
  virtual void visit(class ObjectPatternNode& node) = 0;
  virtual void visit(const class ObjectPatternNode& node) = 0;
  virtual void visit(class WildcardPatternNode& node) = 0;
  virtual void visit(const class WildcardPatternNode& node) = 0;
  virtual void visit(class GuardPatternNode& node) = 0;
  virtual void visit(const class GuardPatternNode& node) = 0;
  virtual void visit(class RangePatternNode& node) = 0;
  virtual void visit(const class RangePatternNode& node) = 0;
  virtual void visit(class OrPatternNode& node) = 0;
  virtual void visit(const class OrPatternNode& node) = 0;
  virtual void visit(class SpreadPatternNode& node) = 0;
  virtual void visit(const class SpreadPatternNode& node) = 0;
  virtual void visit(class TuplePatternNode& node) = 0;
  virtual void visit(const class TuplePatternNode& node) = 0;
  virtual void visit(class VariantPatternNode& node) = 0;
  virtual void visit(const class VariantPatternNode& node) = 0;

  // Destructuring
  virtual void visit(class TupleDestructuringNode& node) = 0;
  virtual void visit(const class TupleDestructuringNode& node) = 0;
  virtual void visit(class ObjectDestructuringNode& node) = 0;
  virtual void visit(const class ObjectDestructuringNode& node) = 0;
  virtual void visit(class ArrayDestructuringNode& node) = 0;
  virtual void visit(const class ArrayDestructuringNode& node) = 0;

  // Special nodes
  virtual void visit(class ParameterNode& node) = 0;
  virtual void visit(const class ParameterNode& node) = 0;
  virtual void visit(class ArgumentNode& node) = 0;
  virtual void visit(const class ArgumentNode& node) = 0;
  virtual void visit(class TypeParameterNode& node) = 0;
  virtual void visit(const class TypeParameterNode& node) = 0;
  virtual void visit(class ConstraintNode& node) = 0;
  virtual void visit(const class ConstraintNode& node) = 0;
  virtual void visit(class AttributeNode& node) = 0;
  virtual void visit(const class AttributeNode& node) = 0;
  virtual void visit(class DecoratorNode& node) = 0;
  virtual void visit(const class DecoratorNode& node) = 0;
  virtual void visit(class EnumVariantNode& node) = 0;
  virtual void visit(const class EnumVariantNode& node) = 0;
};

// Helper types
using ExpressionPtr = std::unique_ptr<Expression>;
using StatementPtr = std::unique_ptr<Statement>;
using DeclarationPtr = std::unique_ptr<Declaration>;
using TypeNodePtr = std::unique_ptr<TypeNode>;
using PatternPtr = std::unique_ptr<Pattern>;

using ExpressionPtrVec = std::vector<ExpressionPtr>;
using StatementPtrVec = std::vector<StatementPtr>;
using DeclarationPtrVec = std::vector<DeclarationPtr>;

}  // namespace sivert::ast
