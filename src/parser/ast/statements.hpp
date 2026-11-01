#pragma once
#define SIVERT_AST_STATEMENTS_INCLUDED
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "ast.hpp"
#include "expressions.hpp"
#include "declarations.hpp"

namespace sivert::ast {

// Forward declarations
class TypeNode;
class ImportDeclNode;
class ExportDeclNode;

// ===== PATTERN MATCHING NODES =====

class LiteralPatternNode : public Pattern {
 public:
  ExpressionPtr literal;

  LiteralPatternNode(ExpressionPtr lit, Position pos = Position{})
      : Pattern(NodeType::LITERAL_PATTERN, pos), literal(std::move(lit)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override { return "LiteralPattern()"; }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<LiteralPatternNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(literal->clone().release())),
        position);
  }
};

class IdentifierPatternNode : public Pattern {
 public:
  std::string name;
  bool is_mutable;

  IdentifierPatternNode(std::string n, Position pos = Position{})
      : Pattern(NodeType::IDENTIFIER_PATTERN, pos),
        name(std::move(n)),
        is_mutable(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "IdentifierPattern(" + name + (is_mutable ? ", mut" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<IdentifierPatternNode>(name, position);
    cloned->is_mutable = is_mutable;
    return cloned;
  }
};

class WildcardPatternNode : public Pattern {
 public:
  WildcardPatternNode(Position pos = Position{})
      : Pattern(NodeType::WILDCARD_PATTERN, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override { return "WildcardPattern(_)"; }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<WildcardPatternNode>(position);
  }
};

struct ArrayPatternElement {
  PatternPtr pattern;
  bool is_spread;

  ArrayPatternElement(PatternPtr pat, bool spread = false)
      : pattern(std::move(pat)), is_spread(spread) {}
};

class ArrayPatternNode : public Pattern {
 public:
  std::vector<ArrayPatternElement> elements;

  ArrayPatternNode(Position pos = Position{})
      : Pattern(NodeType::ARRAY_PATTERN, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ArrayPattern(" + std::to_string(elements.size()) + " elements)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ArrayPatternNode>(position);
    for (const auto& elem : elements) {
      cloned->elements.emplace_back(
          std::unique_ptr<Pattern>(
              static_cast<Pattern*>(elem.pattern->clone().release())),
          elem.is_spread);
    }
    return cloned;
  }
};

struct ObjectPatternProperty {
  std::string key;
  PatternPtr pattern;
  bool is_computed;

  ObjectPatternProperty(std::string k, PatternPtr pat, bool computed = false)
      : key(std::move(k)), pattern(std::move(pat)), is_computed(computed) {}
};

class ObjectPatternNode : public Pattern {
 public:
  std::vector<ObjectPatternProperty> properties;
  bool has_rest;  // { x, y, ...rest }
  std::optional<std::string> rest_name;

  ObjectPatternNode(Position pos = Position{})
      : Pattern(NodeType::OBJECT_PATTERN, pos), has_rest(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ObjectPattern(" + std::to_string(properties.size()) +
           " properties" + (has_rest ? ", rest" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ObjectPatternNode>(position);
    cloned->has_rest = has_rest;
    cloned->rest_name = rest_name;
    for (const auto& prop : properties) {
      cloned->properties.emplace_back(
          prop.key,
          std::unique_ptr<Pattern>(
              static_cast<Pattern*>(prop.pattern->clone().release())),
          prop.is_computed);
    }
    return cloned;
  }
};

class GuardPatternNode : public Pattern {
 public:
  PatternPtr pattern;
  ExpressionPtr guard_condition;

  GuardPatternNode(PatternPtr pat, ExpressionPtr guard,
                   Position pos = Position{})
      : Pattern(NodeType::GUARD_PATTERN, pos),
        pattern(std::move(pat)),
        guard_condition(std::move(guard)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "GuardPattern(with condition)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<GuardPatternNode>(
        std::unique_ptr<Pattern>(
            static_cast<Pattern*>(pattern->clone().release())),
        std::unique_ptr<Expression>(
            static_cast<Expression*>(guard_condition->clone().release())),
        position);
  }
};

class RangePatternNode : public Pattern {
 public:
  ExpressionPtr start;
  ExpressionPtr end;
  bool is_inclusive;  // true for .., false for ..<

  RangePatternNode(ExpressionPtr s, ExpressionPtr e, bool inclusive,
                   Position pos = Position{})
      : Pattern(NodeType::RANGE_PATTERN, pos),
        start(std::move(s)),
        end(std::move(e)),
        is_inclusive(inclusive) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return std::string("RangePattern(") + (is_inclusive ? ".." : "..<") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<RangePatternNode>(
        start ? std::unique_ptr<Expression>(
                    static_cast<Expression*>(start->clone().release()))
              : nullptr,
        end ? std::unique_ptr<Expression>(
                  static_cast<Expression*>(end->clone().release()))
            : nullptr,
        is_inclusive, position);
  }
};

// ===== PROGRAM =====
// Note: ImportDeclNode and ExportDeclNode are defined in declarations.hpp

class Program : public ASTNode {
 public:
  DeclarationPtrVec declarations;
  std::vector<std::unique_ptr<ImportDeclNode>> imports;
  std::vector<std::unique_ptr<ExportDeclNode>> exports;
  std::optional<std::string> module_name;

  Program(Position pos = Position{}) : ASTNode(NodeType::PROGRAM, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Program(" + std::to_string(declarations.size()) + " declarations)";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

class OrPatternNode : public Pattern {
 public:
  std::vector<PatternPtr> alternatives;

  OrPatternNode(Position pos = Position{})
      : Pattern(NodeType::OR_PATTERN, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "OrPattern(" + std::to_string(alternatives.size()) + " alternatives)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<OrPatternNode>(position);
    for (const auto& alt : alternatives) {
      cloned->alternatives.emplace_back(std::unique_ptr<Pattern>(
          static_cast<Pattern*>(alt->clone().release())));
    }
    return cloned;
  }
};

class SpreadPatternNode : public Pattern {
 public:
  PatternPtr inner_pattern;  // The pattern being spread (can be null for anonymous spread)
  bool is_rest;              // true for rest patterns (...rest), false for spread patterns

  SpreadPatternNode(PatternPtr inner = nullptr, bool rest = true, Position pos = Position{})
      : Pattern(NodeType::SPREAD_PATTERN, pos), 
        inner_pattern(std::move(inner)), 
        is_rest(rest) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string prefix = is_rest ? "RestPattern" : "SpreadPattern";
    if (inner_pattern) {
      return prefix + "(" + inner_pattern->to_string() + ")";
    } else {
      return prefix + "(anonymous)";
    }
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned_inner = inner_pattern ? 
        std::unique_ptr<Pattern>(static_cast<Pattern*>(inner_pattern->clone().release())) : 
        nullptr;
    return std::make_unique<SpreadPatternNode>(std::move(cloned_inner), is_rest, position);
  }
};

class TuplePatternNode : public Pattern {
 public:
  std::vector<PatternPtr> elements;
  std::optional<std::string> variant_name;  // For enum variant tuples like Some(x, y)

  TuplePatternNode(std::optional<std::string> variant = std::nullopt, Position pos = Position{})
      : Pattern(NodeType::TUPLE_PATTERN, pos), variant_name(variant) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string result = variant_name ? *variant_name + "(" : "(";
    result += std::to_string(elements.size()) + " elements)";
    return result;
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<TuplePatternNode>(variant_name, position);
    for (const auto& elem : elements) {
      cloned->elements.emplace_back(std::unique_ptr<Pattern>(
          static_cast<Pattern*>(elem->clone().release())));
    }
    return cloned;
  }
};

enum class VariantPatternKind {
  TUPLE,    // Variant(pattern1, pattern2, ...)
  STRUCT,   // Variant { field1: pattern1, field2: pattern2, ... }
  UNIT      // Variant (no data)
};

class VariantPatternNode : public Pattern {
 public:
  std::string variant_name;
  VariantPatternKind kind;
  
  // For tuple variants
  std::vector<PatternPtr> tuple_elements;
  
  // For struct variants
  std::vector<ObjectPatternProperty> struct_fields;
  bool has_rest;
  std::optional<std::string> rest_name;
  
  // Semantic information (populated during analysis)
  std::optional<std::string> enum_type_name;  // The enum this variant belongs to
  bool requires_semantic_validation;          // Whether semantic check is needed
  std::vector<std::string> expected_field_types; // For validation

  VariantPatternNode(std::string name, VariantPatternKind k, Position pos = Position{})
      : Pattern(NodeType::VARIANT_PATTERN, pos), 
        variant_name(std::move(name)), 
        kind(k),
        has_rest(false),
        requires_semantic_validation(true) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string result = "VariantPattern(" + variant_name;
    switch (kind) {
      case VariantPatternKind::TUPLE:
        result += ", tuple, " + std::to_string(tuple_elements.size()) + " elements";
        break;
      case VariantPatternKind::STRUCT:
        result += ", struct, " + std::to_string(struct_fields.size()) + " fields";
        break;
      case VariantPatternKind::UNIT:
        result += ", unit";
        break;
    }
    result += ")";
    return result;
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<VariantPatternNode>(variant_name, kind, position);
    
    // Clone tuple elements
    for (const auto& elem : tuple_elements) {
      cloned->tuple_elements.emplace_back(std::unique_ptr<Pattern>(
          static_cast<Pattern*>(elem->clone().release())));
    }
    
    // Clone struct fields
    for (const auto& field : struct_fields) {
      cloned->struct_fields.emplace_back(
          field.key,
          std::unique_ptr<Pattern>(static_cast<Pattern*>(field.pattern->clone().release())),
          field.is_computed);
    }
    
    // Clone semantic information
    cloned->has_rest = has_rest;
    cloned->rest_name = rest_name;
    cloned->enum_type_name = enum_type_name;
    cloned->requires_semantic_validation = requires_semantic_validation;
    cloned->expected_field_types = expected_field_types;
    
    return cloned;
  }
};

// ===== BASIC STATEMENTS =====

class ExpressionStmtNode : public Statement {
 public:
  ExpressionPtr expression;

  ExpressionStmtNode(ExpressionPtr expr, Position pos = Position{})
      : Statement(NodeType::EXPRESSION_STMT, pos),
        expression(std::move(expr)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override { return "ExpressionStmt()"; }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<ExpressionStmtNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(expression->clone().release())),
        position);
  }
};

class BlockStmtNode : public Statement {
 public:
  StatementPtrVec statements;
  bool creates_scope;
  bool is_unsafe = false;

  BlockStmtNode(Position pos = Position{})
      : Statement(NodeType::BLOCK_STMT, pos), creates_scope(true) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "BlockStmt(" + std::to_string(statements.size()) + " statements)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<BlockStmtNode>(position);
    cloned->creates_scope = creates_scope;
    cloned->is_unsafe = is_unsafe;
    for (const auto& stmt : statements) {
      cloned->statements.emplace_back(std::unique_ptr<Statement>(
          static_cast<Statement*>(stmt->clone().release())));
    }
    return cloned;
  }
};

class DeclarationStmtNode : public Statement {
 public:
  DeclarationPtr declaration;

  DeclarationStmtNode(DeclarationPtr decl, Position pos = Position{})
      : Statement(NodeType::DECLARATION_STMT, pos),
        declaration(std::move(decl)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override { 
    return "DeclarationStmt(" + (declaration ? declaration->to_string() : "null") + ")"; 
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<DeclarationStmtNode>(
        declaration ? std::unique_ptr<Declaration>(
            static_cast<Declaration*>(declaration->clone().release())) : nullptr,
        position);
  }
};

// ===== CONTROL FLOW =====

struct ElseIf {
  ExpressionPtr condition;
  std::unique_ptr<BlockStmtNode> body;

  ElseIf(ExpressionPtr cond, std::unique_ptr<BlockStmtNode> b)
      : condition(std::move(cond)), body(std::move(b)) {}
};

class IfStmtNode : public Statement {
 public:
  ExpressionPtr condition;
  std::unique_ptr<BlockStmtNode> then_body;
  std::vector<ElseIf> else_ifs;
  std::unique_ptr<BlockStmtNode> else_body;
  bool is_unless;  // unless statement (inverse if)

  IfStmtNode(ExpressionPtr cond, std::unique_ptr<BlockStmtNode> then_b,
             Position pos = Position{})
      : Statement(NodeType::IF_STMT, pos),
        condition(std::move(cond)),
        then_body(std::move(then_b)),
        is_unless(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return std::string(is_unless ? "Unless" : "If") + "Stmt(" +
           std::to_string(else_ifs.size()) + " elifs, " +
           (else_body ? "has else" : "no else") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

enum class ForLoopType {
  TRADITIONAL,  // for (init; cond; update)
  FOR_IN,       // for item in iterable
  FOR_OF,       // for (key, value) in pairs(table)
  RANGE         // for i in 0..10
};

class ForStmtNode : public Statement {
 public:
  ForLoopType loop_type;

  // Traditional for loop
  std::unique_ptr<Statement> init;
  ExpressionPtr condition;
  ExpressionPtr update;

  // For-in/for-of loops
  std::vector<std::string> loop_variables;
  ExpressionPtr iterable;

  // Loop body
  std::unique_ptr<BlockStmtNode> body;

  // Optional else clause
  std::unique_ptr<BlockStmtNode> else_body;

  ForStmtNode(ForLoopType type, Position pos = Position{})
      : Statement(NodeType::FOR_STMT, pos), loop_type(type) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string type_str;
    switch (loop_type) {
      case ForLoopType::TRADITIONAL:
        type_str = "traditional";
        break;
      case ForLoopType::FOR_IN:
        type_str = "for-in";
        break;
      case ForLoopType::FOR_OF:
        type_str = "for-of";
        break;
      case ForLoopType::RANGE:
        type_str = "range";
        break;
    }
    return "ForStmt(" + type_str + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

class WhileStmtNode : public Statement {
 public:
  ExpressionPtr condition;
  std::unique_ptr<BlockStmtNode> body;
  std::unique_ptr<BlockStmtNode> else_body;
  bool is_do_while;

  WhileStmtNode(ExpressionPtr cond, std::unique_ptr<BlockStmtNode> b,
                Position pos = Position{})
      : Statement(NodeType::WHILE_STMT, pos),
        condition(std::move(cond)),
        body(std::move(b)),
        is_do_while(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return std::string(is_do_while ? "DoWhile" : "While") + "Stmt()";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

class LoopStmtNode : public Statement {
 public:
  std::unique_ptr<BlockStmtNode> body;
  std::optional<std::string> label;

  LoopStmtNode(std::unique_ptr<BlockStmtNode> b, Position pos = Position{})
      : Statement(NodeType::LOOP_STMT, pos), body(std::move(b)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "LoopStmt(" + (label ? *label : "unlabeled") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<LoopStmtNode>(
        std::unique_ptr<BlockStmtNode>(
            static_cast<BlockStmtNode*>(body->clone().release())),
        position);
    cloned->label = label;
    return cloned;
  }
};

// ===== PATTERN MATCHING =====

struct MatchArm {
  PatternPtr pattern;
  std::optional<ExpressionPtr> guard;  // when condition
  std::unique_ptr<BlockStmtNode> body;

  MatchArm(PatternPtr pat, std::unique_ptr<BlockStmtNode> b)
      : pattern(std::move(pat)), body(std::move(b)) {}
};

class MatchStmtNode : public Statement {
 public:
  ExpressionPtr expression;
  std::vector<MatchArm> arms;
  bool is_exhaustive;

  MatchStmtNode(ExpressionPtr expr, Position pos = Position{})
      : Statement(NodeType::MATCH_STMT, pos),
        expression(std::move(expr)),
        is_exhaustive(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "MatchStmt(" + std::to_string(arms.size()) + " arms)";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== ERROR HANDLING =====

struct CatchClause {
  std::vector<TypeNodePtr> exception_types;
  std::optional<std::string> variable_name;
  std::unique_ptr<BlockStmtNode> body;

  CatchClause(std::unique_ptr<BlockStmtNode> b) : body(std::move(b)) {}
};

class TryStmtNode : public Statement {
 public:
  std::unique_ptr<BlockStmtNode> try_body;
  std::vector<CatchClause> catch_clauses;
  std::unique_ptr<BlockStmtNode> else_body;
  std::unique_ptr<BlockStmtNode> finally_body;

  TryStmtNode(std::unique_ptr<BlockStmtNode> try_b, Position pos = Position{})
      : Statement(NodeType::TRY_STMT, pos), try_body(std::move(try_b)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "TryStmt(" + std::to_string(catch_clauses.size()) + " catches)";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== JUMP STATEMENTS =====

class ReturnStmtNode : public Statement {
 public:
  ExpressionPtr value;

  ReturnStmtNode(ExpressionPtr val = nullptr, Position pos = Position{})
      : Statement(NodeType::RETURN_STMT, pos), value(std::move(val)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ReturnStmt(" + std::string(value ? "with value" : "void") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<ReturnStmtNode>(
        value ? std::unique_ptr<Expression>(
                    static_cast<Expression*>(value->clone().release()))
              : nullptr,
        position);
  }
};

class BreakStmtNode : public Statement {
 public:
  std::optional<std::string> label;

  BreakStmtNode(std::optional<std::string> lbl = std::nullopt,
                Position pos = Position{})
      : Statement(NodeType::BREAK_STMT, pos), label(lbl) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "BreakStmt(" + (label ? *label : "unlabeled") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<BreakStmtNode>(label, position);
    return cloned;
  }
};

class ContinueStmtNode : public Statement {
 public:
  std::optional<std::string> label;

  ContinueStmtNode(std::optional<std::string> lbl = std::nullopt,
                   Position pos = Position{})
      : Statement(NodeType::CONTINUE_STMT, pos), label(lbl) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ContinueStmt(" + (label ? *label : "unlabeled") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ContinueStmtNode>(label, position);
    return cloned;
  }
};

class ThrowStmtNode : public Statement {
 public:
  ExpressionPtr expression;

  ThrowStmtNode(ExpressionPtr expr, Position pos = Position{})
      : Statement(NodeType::THROW_STMT, pos), expression(std::move(expr)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override { return "ThrowStmt()"; }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<ThrowStmtNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(expression->clone().release())),
        position);
  }
};

// ===== SPECIAL NODES =====

class ParameterNode : public ASTNode {
 public:
  std::string name;
  TypeNodePtr parameter_type;
  ExpressionPtr default_value;
  bool is_variadic;
  bool is_keyword_only;
  bool is_move;

  ParameterNode(std::string n, Position pos = Position{})
      : ASTNode(NodeType::PARAMETER, pos),
        name(std::move(n)),
        is_variadic(false),
        is_keyword_only(false),
        is_move(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Parameter(" + name + (is_variadic ? ", variadic" : "") +
           (is_keyword_only ? ", keyword-only" : "") +
           (is_move ? ", move" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

class ArgumentNode : public ASTNode {
 public:
  ExpressionPtr value;
  std::optional<std::string> name;  // for named arguments
  bool is_spread;

  ArgumentNode(ExpressionPtr val, Position pos = Position{})
      : ASTNode(NodeType::ARGUMENT, pos),
        value(std::move(val)),
        is_spread(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Argument(" + (name ? *name + "=" : "") + (is_spread ? "..." : "") +
           ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ArgumentNode>(
        std::unique_ptr<Expression>(
            static_cast<Expression*>(value->clone().release())),
        position);
    cloned->name = name;
    cloned->is_spread = is_spread;
    return cloned;
  }
};

// ===== DECORATORS AND ATTRIBUTES =====

class DecoratorNode : public ASTNode {
 public:
  std::string name;
  std::vector<std::unique_ptr<ArgumentNode>> arguments;

  DecoratorNode(std::string n, Position pos = Position{})
      : ASTNode(NodeType::DECORATOR, pos), name(std::move(n)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Decorator(@" + name + ", " + std::to_string(arguments.size()) +
           " args)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<DecoratorNode>(name, position);
    for (const auto& arg : arguments) {
      cloned->arguments.emplace_back(std::unique_ptr<ArgumentNode>(
          static_cast<ArgumentNode*>(arg->clone().release())));
    }
    return cloned;
  }
};

class AttributeNode : public ASTNode {
 public:
  std::string name;
  std::vector<std::unique_ptr<ArgumentNode>> arguments;

  AttributeNode(std::string n, Position pos = Position{})
      : ASTNode(NodeType::ATTRIBUTE, pos), name(std::move(n)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Attribute(#[" + name + "], " + std::to_string(arguments.size()) +
           " args)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<AttributeNode>(name, position);
    for (const auto& arg : arguments) {
      cloned->arguments.emplace_back(std::unique_ptr<ArgumentNode>(
          static_cast<ArgumentNode*>(arg->clone().release())));
    }
    return cloned;
  }
};

// ===== DESTRUCTURING NODES =====

class TupleDestructuringNode : public Statement {
 public:
  std::vector<std::string> names;
  bool has_rest;
  std::string rest_name;
  bool is_const;
  ExpressionPtr initializer;

  TupleDestructuringNode(Position pos = Position{})
      : Statement(NodeType::TUPLE_DESTRUCTURING, pos),
        has_rest(false),
        is_const(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "TupleDestructuring(" + std::to_string(names.size()) + " bindings)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<TupleDestructuringNode>(position);
    cloned->names = names;
    cloned->has_rest = has_rest;
    cloned->rest_name = rest_name;
    cloned->is_const = is_const;
    if (initializer) {
      cloned->initializer = std::unique_ptr<Expression>(
          static_cast<Expression*>(initializer->clone().release()));
    }
    return cloned;
  }
};

class ObjectDestructuringNode : public Statement {
 public:
  std::vector<std::pair<std::string, std::string>> properties;  // (property, binding)
  bool is_const;
  ExpressionPtr initializer;

  ObjectDestructuringNode(Position pos = Position{})
      : Statement(NodeType::OBJECT_DESTRUCTURING, pos), is_const(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ObjectDestructuring(" + std::to_string(properties.size()) + " properties)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ObjectDestructuringNode>(position);
    cloned->properties = properties;
    cloned->is_const = is_const;
    if (initializer) {
      cloned->initializer = std::unique_ptr<Expression>(
          static_cast<Expression*>(initializer->clone().release()));
    }
    return cloned;
  }
};

class ArrayDestructuringNode : public Statement {
 public:
  std::vector<std::string> names;
  bool has_rest;
  std::string rest_name;
  bool is_const;
  ExpressionPtr initializer;

  ArrayDestructuringNode(Position pos = Position{})
      : Statement(NodeType::ARRAY_DESTRUCTURING, pos),
        has_rest(false),
        is_const(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ArrayDestructuring(" + std::to_string(names.size()) + " bindings)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ArrayDestructuringNode>(position);
    cloned->names = names;
    cloned->has_rest = has_rest;
    cloned->rest_name = rest_name;
    cloned->is_const = is_const;
    if (initializer) {
      cloned->initializer = std::unique_ptr<Expression>(
          static_cast<Expression*>(initializer->clone().release()));
    }
    return cloned;
  }
};

}  // namespace sivert::ast
