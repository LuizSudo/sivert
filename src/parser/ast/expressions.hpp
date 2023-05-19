#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "ast.hpp"

// Forward declarations for complete types needed by LambdaNode
namespace sivert::ast {
class BlockStmtNode;
class ParameterNode;
}

namespace sivert::ast {

// ===== LITERALS =====

class IntegerLiteralNode : public Expression {
 public:
  int64_t value;

  IntegerLiteralNode(int64_t val, Position pos = Position{})
      : Expression(NodeType::INTEGER_LITERAL, pos), value(val) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "IntegerLiteral(" + std::to_string(value) + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<IntegerLiteralNode>(value, position);
  }
};

class FloatLiteralNode : public Expression {
 public:
  double value;

  FloatLiteralNode(double val, Position pos = Position{})
      : Expression(NodeType::FLOAT_LITERAL, pos), value(val) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "FloatLiteral(" + std::to_string(value) + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<FloatLiteralNode>(value, position);
  }
};

class StringLiteralNode : public Expression {
 public:
  std::string value;
  bool is_interpolated;
  std::vector<ExpressionPtr> interpolations;

  StringLiteralNode(std::string val, Position pos = Position{},
                    bool interpolated = false)
      : Expression(NodeType::STRING_LITERAL, pos),
        value(std::move(val)),
        is_interpolated(interpolated) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "StringLiteral(\"" + value + "\")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned =
        std::make_unique<StringLiteralNode>(value, position, is_interpolated);
    for (const auto& interp : interpolations) {
      cloned->interpolations.emplace_back(std::unique_ptr<Expression>(
          static_cast<Expression*>(interp->clone().release())));
    }
    return cloned;
  }
};

class BooleanLiteralNode : public Expression {
 public:
  bool value;

  BooleanLiteralNode(bool val, Position pos = Position{})
      : Expression(NodeType::BOOLEAN_LITERAL, pos), value(val) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "BooleanLiteral(" + std::string(value ? "true" : "false") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<BooleanLiteralNode>(value, position);
  }
};

class NullLiteralNode : public Expression {
 public:
  NullLiteralNode(Position pos = Position{})
      : Expression(NodeType::NULL_LITERAL, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override { return "NullLiteral()"; }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<NullLiteralNode>(position);
  }
};

class ArrayLiteralNode : public Expression {
 public:
  ExpressionPtrVec elements;
  bool has_spread;

  ArrayLiteralNode(Position pos = Position{})
      : Expression(NodeType::ARRAY_LITERAL, pos), has_spread(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ArrayLiteral(" + std::to_string(elements.size()) + " elements)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ArrayLiteralNode>(position);
    cloned->has_spread = has_spread;
    for (const auto& elem : elements) {
      cloned->elements.emplace_back(std::unique_ptr<Expression>(
          static_cast<Expression*>(elem->clone().release())));
    }
    return cloned;
  }
};

struct ObjectProperty {
  std::string key;
  ExpressionPtr value;
  bool is_computed;
  bool is_method;
  bool is_getter;
  bool is_setter;
  bool is_spread;  // For spread syntax: {...obj}

  ObjectProperty(std::string k, ExpressionPtr v, bool computed = false)
      : key(std::move(k)),
        value(std::move(v)),
        is_computed(computed),
        is_method(false),
        is_getter(false),
        is_setter(false),
        is_spread(false) {}
};

class ObjectLiteralNode : public Expression {
 public:
  std::vector<ObjectProperty> properties;
  bool has_spread;  // True if any property uses spread syntax

  ObjectLiteralNode(Position pos = Position{})
      : Expression(NodeType::OBJECT_LITERAL, pos), has_spread(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ObjectLiteral(" + std::to_string(properties.size()) +
           " properties)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ObjectLiteralNode>(position);
    for (const auto& prop : properties) {
      cloned->properties.emplace_back(
          prop.key,
          std::unique_ptr<Expression>(
              static_cast<Expression*>(prop.value->clone().release())),
          prop.is_computed);
      auto& new_prop = cloned->properties.back();
      new_prop.is_method = prop.is_method;
      new_prop.is_getter = prop.is_getter;
      new_prop.is_setter = prop.is_setter;
    }
    return cloned;
  }
};

class RegexLiteralNode : public Expression {
 public:
  std::string pattern;
  std::string flags;

  RegexLiteralNode(std::string pat, std::string fl, Position pos = Position{})
      : Expression(NodeType::REGEX_LITERAL, pos),
        pattern(std::move(pat)),
        flags(std::move(fl)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "RegexLiteral(/" + pattern + "/" + flags + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<RegexLiteralNode>(pattern, flags, position);
  }
};

// ===== IDENTIFIERS =====

class IdentifierNode : public Expression {
 public:
  std::string name;
  bool is_qualified;
  std::vector<std::string> qualifiers;

  IdentifierNode(std::string n, Position pos = Position{})
      : Expression(NodeType::IDENTIFIER, pos),
        name(std::move(n)),
        is_qualified(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string result = "Identifier(" + name;
    if (is_qualified) {
      result += ", qualified: ";
      for (size_t i = 0; i < qualifiers.size(); ++i) {
        if (i > 0)
          result += "::";
        result += qualifiers[i];
      }
    }
    result += ")";
    return result;
  }

  std::string get_qualified_name() const {
    if (!is_qualified)
      return name;
    std::string result;
    for (size_t i = 0; i < qualifiers.size(); ++i) {
      if (i > 0)
        result += "::";
      result += qualifiers[i];
    }
    result += "::" + name;
    return result;
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<IdentifierNode>(name, position);
    cloned->is_qualified = is_qualified;
    cloned->qualifiers = qualifiers;
    return cloned;
  }
};

// ===== BINARY OPERATIONS =====

enum class BinaryOperator {
  // Arithmetic
  ADD,
  SUBTRACT,
  MULTIPLY,
  DIVIDE,
  POWER,
  MODULO,

  // Comparison
  EQUAL,
  NOT_EQUAL,
  LESS,
  GREATER,
  LESS_EQUAL,
  GREATER_EQUAL,

  // Logical
  LOGICAL_AND,
  LOGICAL_OR,

  // Bitwise
  BITWISE_AND,
  BITWISE_OR,
  BITWISE_XOR,
  LEFT_SHIFT,
  RIGHT_SHIFT,

  // Special
  NULL_COALESCE,
  PIPELINE,
  RANGE_INCLUSIVE,
  RANGE_EXCLUSIVE,
  IN,
  INSTANCEOF,
  IS,
  AS
};

class BinaryOpNode : public Expression {
 public:
  BinaryOperator op;
  ExpressionPtr left;
  ExpressionPtr right;

  BinaryOpNode(BinaryOperator operator_, ExpressionPtr l, ExpressionPtr r,
               Position pos = Position{})
      : Expression(NodeType::BINARY_OP, pos),
        op(operator_),
        left(std::move(l)),
        right(std::move(r)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "BinaryOp(" + binary_op_to_string(op) + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<BinaryOpNode>(
        op,
        std::unique_ptr<Expression>(
            static_cast<Expression*>(left->clone().release())),
        std::unique_ptr<Expression>(
            static_cast<Expression*>(right->clone().release())),
        position);
  }

  static std::string binary_op_to_string(BinaryOperator op) {
    switch (op) {
      case BinaryOperator::ADD:
        return "+";
      case BinaryOperator::SUBTRACT:
        return "-";
      case BinaryOperator::MULTIPLY:
        return "*";
      case BinaryOperator::DIVIDE:
        return "/";
      case BinaryOperator::POWER:
        return "**";
      case BinaryOperator::MODULO:
        return "%";
      case BinaryOperator::EQUAL:
        return "==";
      case BinaryOperator::NOT_EQUAL:
        return "!=";
      case BinaryOperator::LESS:
        return "<";
      case BinaryOperator::GREATER:
        return ">";
      case BinaryOperator::LESS_EQUAL:
        return "<=";
      case BinaryOperator::GREATER_EQUAL:
        return ">=";
      case BinaryOperator::LOGICAL_AND:
        return "&&";
      case BinaryOperator::LOGICAL_OR:
        return "||";
      case BinaryOperator::BITWISE_AND:
        return "&";
      case BinaryOperator::BITWISE_OR:
        return "|";
      case BinaryOperator::BITWISE_XOR:
        return "^";
      case BinaryOperator::LEFT_SHIFT:
        return "<<";
      case BinaryOperator::RIGHT_SHIFT:
        return ">>";
      case BinaryOperator::NULL_COALESCE:
        return "??";
      case BinaryOperator::PIPELINE:
        return "|>";
      case BinaryOperator::RANGE_INCLUSIVE:
        return "..";
      case BinaryOperator::RANGE_EXCLUSIVE:
        return "..<";
      case BinaryOperator::IN:
        return "in";
      case BinaryOperator::INSTANCEOF:
        return "instanceof";
      case BinaryOperator::IS:
        return "is";
      case BinaryOperator::AS:
        return "as";
      default:
        return "unknown";
    }
  }
};

// Stream insertion operator for BinaryOperator using BinaryOpNode helper
inline std::ostream& operator<<(std::ostream& os, BinaryOperator op) {
  os << BinaryOpNode::binary_op_to_string(op);
  return os;
}

// ===== UNARY OPERATIONS =====

enum class UnaryOperator {
  PLUS,
  MINUS,
  LOGICAL_NOT,
  BITWISE_NOT,
  PRE_INCREMENT,
  POST_INCREMENT,
  PRE_DECREMENT,
  POST_DECREMENT,
  TYPEOF,
  SIZEOF,
  AWAIT,
  MOVE,
  BORROW,
  DEREFERENCE,
  ADDRESS_OF,
  REF,        // Immutable reference (&)
  REF_MUT     // Mutable reference (&mut)
};

// Forward declaration for the operator<<
class UnaryOpNode;
std::ostream& operator<<(std::ostream& os, UnaryOperator op);

class UnaryOpNode : public Expression {
 public:
  UnaryOperator op;
  ExpressionPtr operand;
  bool is_postfix;

  UnaryOpNode(UnaryOperator operator_, ExpressionPtr operand_,
              bool postfix = false, Position pos = Position{})
      : Expression(NodeType::UNARY_OP, pos),
        op(operator_),
        operand(std::move(operand_)),
        is_postfix(postfix) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "UnaryOp(" + unary_op_to_string(op) +
           (is_postfix ? " postfix" : " prefix") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<UnaryOpNode>(
        op,
        std::unique_ptr<Expression>(
            static_cast<Expression*>(operand->clone().release())),
        is_postfix, position);
  }

  static std::string unary_op_to_string(UnaryOperator op) {
    switch (op) {
      case UnaryOperator::PLUS:
        return "+";
      case UnaryOperator::MINUS:
        return "-";
      case UnaryOperator::LOGICAL_NOT:
        return "!";
      case UnaryOperator::BITWISE_NOT:
        return "~";
      case UnaryOperator::PRE_INCREMENT:
        return "++";
      case UnaryOperator::POST_INCREMENT:
        return "++";
      case UnaryOperator::PRE_DECREMENT:
        return "--";
      case UnaryOperator::POST_DECREMENT:
        return "--";
      case UnaryOperator::TYPEOF:
        return "typeof";
      case UnaryOperator::SIZEOF:
        return "sizeof";
      case UnaryOperator::AWAIT:
        return "await";
      case UnaryOperator::MOVE:
        return "move";
      case UnaryOperator::BORROW:
        return "&";
      case UnaryOperator::DEREFERENCE:
        return "*";
      case UnaryOperator::ADDRESS_OF:
        return "&";
      case UnaryOperator::REF:
        return "&";
      case UnaryOperator::REF_MUT:
        return "&mut";
      default:
        return "unknown";
    }
  }
};

// Implementação do operador de inserção para UnaryOperator após a definição completa de UnaryOpNode
inline std::ostream& operator<<(std::ostream& os, UnaryOperator op) {
  os << UnaryOpNode::unary_op_to_string(op);
  return os;
}

// ===== ASSIGNMENT =====

enum class AssignmentOperator {
  ASSIGN,
  PLUS_ASSIGN,
  MINUS_ASSIGN,
  MULTIPLY_ASSIGN,
  DIVIDE_ASSIGN,
  MODULO_ASSIGN,
  BITWISE_AND_ASSIGN,
  BITWISE_OR_ASSIGN,
  BITWISE_XOR_ASSIGN,
  LEFT_SHIFT_ASSIGN,
  RIGHT_SHIFT_ASSIGN,
  NULL_COALESCE_ASSIGN
};

class AssignmentNode : public Expression {
 public:
  AssignmentOperator op;
  ExpressionPtr left;
  ExpressionPtr right;

  AssignmentNode(AssignmentOperator operator_, ExpressionPtr l, ExpressionPtr r,
                 Position pos = Position{})
      : Expression(NodeType::ASSIGNMENT, pos),
        op(operator_),
        left(std::move(l)),
        right(std::move(r)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Assignment(" + assignment_op_to_string(op) + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<AssignmentNode>(
        op,
        std::unique_ptr<Expression>(
            static_cast<Expression*>(left->clone().release())),
        std::unique_ptr<Expression>(
            static_cast<Expression*>(right->clone().release())),
        position);
  }

  static std::string assignment_op_to_string(AssignmentOperator op) {
    switch (op) {
      case AssignmentOperator::ASSIGN:
        return "=";
      case AssignmentOperator::PLUS_ASSIGN:
        return "+=";
      case AssignmentOperator::MINUS_ASSIGN:
        return "-=";
      case AssignmentOperator::MULTIPLY_ASSIGN:
        return "*=";
      case AssignmentOperator::DIVIDE_ASSIGN:
        return "/=";
      case AssignmentOperator::MODULO_ASSIGN:
        return "%=";
      case AssignmentOperator::BITWISE_AND_ASSIGN:
        return "&=";
      case AssignmentOperator::BITWISE_OR_ASSIGN:
        return "|=";
      case AssignmentOperator::BITWISE_XOR_ASSIGN:
        return "^=";
      case AssignmentOperator::LEFT_SHIFT_ASSIGN:
        return "<<=";
      case AssignmentOperator::RIGHT_SHIFT_ASSIGN:
        return ">>=";
      case AssignmentOperator::NULL_COALESCE_ASSIGN:
        return "?\?=";
      default:
        return "unknown";
    }
  }
};

// ===== TERNARY CONDITIONAL =====

class TernaryNode : public Expression {
 public:
  ExpressionPtr condition;
  ExpressionPtr true_expr;
  ExpressionPtr false_expr;

  TernaryNode(ExpressionPtr cond, ExpressionPtr true_e, ExpressionPtr false_e,
              Position pos = Position{})
      : Expression(NodeType::TERNARY, pos),
        condition(std::move(cond)),
        true_expr(std::move(true_e)),
        false_expr(std::move(false_e)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Ternary(condition ? true : false)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<TernaryNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(condition->clone().release())),
        std::unique_ptr<Expression>(
            static_cast<Expression*>(true_expr->clone().release())),
        std::unique_ptr<Expression>(
            static_cast<Expression*>(false_expr->clone().release())),
        position);
  }
};

// ===== FUNCTION CALL =====

struct Argument {
  ExpressionPtr value;
  std::optional<std::string> name;  // for named arguments
  bool is_spread;

  Argument(ExpressionPtr val, std::optional<std::string> n = std::nullopt,
           bool spread = false)
      : value(std::move(val)), name(n), is_spread(spread) {}
};

class CallNode : public Expression {
 public:
  ExpressionPtr callee;
  std::vector<Argument> arguments;
  bool is_async;

  CallNode(ExpressionPtr callee_, Position pos = Position{})
      : Expression(NodeType::CALL, pos),
        callee(std::move(callee_)),
        is_async(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Call(" + std::to_string(arguments.size()) + " args" +
           (is_async ? ", async" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<CallNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(callee->clone().release())),
        position);
    cloned->is_async = is_async;
    for (const auto& arg : arguments) {
      cloned->arguments.emplace_back(
          std::unique_ptr<Expression>(
              static_cast<Expression*>(arg.value->clone().release())),
          arg.name, arg.is_spread);
    }
    return cloned;
  }
};

// ===== MEMBER ACCESS =====

class MemberAccessNode : public Expression {
 public:
  ExpressionPtr object;
  std::string member;
  bool is_computed;         // obj[member] vs obj.member
  bool is_safe_navigation;  // obj?.member

  MemberAccessNode(ExpressionPtr obj, std::string mem, bool computed = false,
                   Position pos = Position{})
      : Expression(NodeType::MEMBER_ACCESS, pos),
        object(std::move(obj)),
        member(std::move(mem)),
        is_computed(computed),
        is_safe_navigation(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string op = is_safe_navigation ? "?." : (is_computed ? "[]" : ".");
    return "MemberAccess(" + op + member + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<MemberAccessNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(object->clone().release())),
        member, is_computed, position);
    cloned->is_safe_navigation = is_safe_navigation;
    return cloned;
  }
};

// ===== INDEX ACCESS =====

class IndexAccessNode : public Expression {
 public:
  ExpressionPtr object;
  ExpressionPtr index;
  bool is_safe_navigation;  // obj?[index]

  IndexAccessNode(ExpressionPtr obj, ExpressionPtr idx,
                  Position pos = Position{})
      : Expression(NodeType::INDEX_ACCESS, pos),
        object(std::move(obj)),
        index(std::move(idx)),
        is_safe_navigation(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "IndexAccess(" + std::string(is_safe_navigation ? "?[" : "[") +
           "index])";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<IndexAccessNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(object->clone().release())),
        std::unique_ptr<Expression>(
            static_cast<Expression*>(index->clone().release())),
        position);
    cloned->is_safe_navigation = is_safe_navigation;
    return cloned;
  }
};

// ===== LAMBDA/CLOSURE =====

struct LambdaCapture {
  std::string name;
  bool by_reference;
  bool by_move;

  LambdaCapture(std::string n, bool ref = false, bool move = false)
      : name(std::move(n)), by_reference(ref), by_move(move) {}
};

class LambdaNode : public Expression {
 public:
  std::vector<std::unique_ptr<class ParameterNode>> parameters;
  std::unique_ptr<class BlockStmtNode> body;
  TypeNodePtr return_type;
  std::vector<LambdaCapture> captures;
  bool is_async;
  bool is_move;

  LambdaNode(Position pos = Position{});  // Defined in .cpp
  ~LambdaNode();  // Defined in .cpp to allow incomplete BlockStmtNode/ParameterNode

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Lambda(" + std::to_string(parameters.size()) + " params, " +
           std::to_string(captures.size()) + " captures" +
           (is_async ? ", async" : "") + (is_move ? ", move" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== SPREAD ELEMENT =====

class SpreadElementNode : public Expression {
 public:
  ExpressionPtr expression;  // The expression being spread
  bool is_object_spread;     // true for {...obj}, false for [...arr]

  SpreadElementNode(ExpressionPtr expr, bool is_obj_spread = false, Position pos = Position{})
      : Expression(NodeType::SPREAD_ELEMENT, pos),
        expression(std::move(expr)),
        is_object_spread(is_obj_spread) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string prefix = is_object_spread ? "..." : "...";
    return "SpreadElement(" + prefix + 
           (expression ? expression->to_string() : "null") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<SpreadElementNode>(
        expression ? std::unique_ptr<Expression>(
            static_cast<Expression*>(expression->clone().release())) : nullptr,
        is_object_spread,
        position);
  }
};

}  // namespace sivert::ast
