#include "ast.hpp"
#include <algorithm>
#include <sstream>
#include <unordered_set>
#include "ast_node.hpp"
#include "declarations.hpp"
#include "expressions.hpp"
#include "statements.hpp"
#include "types.hpp"

namespace sivert::ast {

// ===== UTILITY FUNCTIONS =====

// Function to format Positions as strings
std::string format_position(const Position& pos) {
  std::ostringstream oss;
  oss << pos.line << ":" << pos.column;
  return oss.str();
}

// Function to escape strings, useful for debugging and output
std::string escape_string(const std::string& str) {
  std::string result;
  result.reserve(str.length() + 10);

  for (char c : str) {
    switch (c) {
      case '\n':
        result += "\\n";
        break;
      case '\t':
        result += "\\t";
        break;
      case '\r':
        result += "\\r";
        break;
      case '\\':
        result += "\\\\";
        break;
      case '"':
        result += "\\\"";
        break;
      default:
        result += c;
        break;
    }
  }
  return result;
}

// ===== TREE TRAVERSAL UTILITIES =====

// Calculate maximum depth of the AST
class DepthCounter : public ASTVisitor {
 private:
  size_t max_depth = 0;
  size_t current_depth = 0;

  void enter() {
    current_depth++;
    max_depth = std::max(max_depth, current_depth);
  }
  void exit() { current_depth--; }

 public:
  size_t get_max_depth() const { return max_depth; }

// Implement all visitor methods with default traversal behavior
#define IMPLEMENT_VISIT(NodeName)                                         \
  void visit(NodeName& node) override {                                   \
    enter();                                                              \
    /* Visit children would be implemented here for each specific node */ \
    exit();                                                               \
  }                                                                       \
  void visit(const NodeName& node) override {                             \
    enter();                                                              \
    /* Visit children would be implemented here for each specific node */ \
    exit();                                                               \
  }

  IMPLEMENT_VISIT(Program)
  IMPLEMENT_VISIT(BinaryOpNode)
  IMPLEMENT_VISIT(UnaryOpNode)
  IMPLEMENT_VISIT(AssignmentNode)
  IMPLEMENT_VISIT(TernaryNode)
  IMPLEMENT_VISIT(CallNode)
  IMPLEMENT_VISIT(MemberAccessNode)
  IMPLEMENT_VISIT(IndexAccessNode)
  IMPLEMENT_VISIT(LambdaNode)
  IMPLEMENT_VISIT(IntegerLiteralNode)
  IMPLEMENT_VISIT(FloatLiteralNode)
  IMPLEMENT_VISIT(StringLiteralNode)
  IMPLEMENT_VISIT(BooleanLiteralNode)
  IMPLEMENT_VISIT(ArrayLiteralNode)
  IMPLEMENT_VISIT(ObjectLiteralNode)
  IMPLEMENT_VISIT(RegexLiteralNode)
  IMPLEMENT_VISIT(NullLiteralNode)
  IMPLEMENT_VISIT(IdentifierNode)
  IMPLEMENT_VISIT(ExpressionStmtNode)
  IMPLEMENT_VISIT(BlockStmtNode)
  IMPLEMENT_VISIT(IfStmtNode)
  IMPLEMENT_VISIT(ForStmtNode)
  IMPLEMENT_VISIT(WhileStmtNode)
  IMPLEMENT_VISIT(LoopStmtNode)
  IMPLEMENT_VISIT(MatchStmtNode)
  IMPLEMENT_VISIT(TryStmtNode)
  IMPLEMENT_VISIT(ReturnStmtNode)
  IMPLEMENT_VISIT(BreakStmtNode)
  IMPLEMENT_VISIT(ContinueStmtNode)
  IMPLEMENT_VISIT(ThrowStmtNode)
  IMPLEMENT_VISIT(DeclarationStmtNode)
  IMPLEMENT_VISIT(VariableDeclNode)
  IMPLEMENT_VISIT(FunctionDeclNode)
  IMPLEMENT_VISIT(ClassDeclNode)
  IMPLEMENT_VISIT(StructDeclNode)
  IMPLEMENT_VISIT(InterfaceDeclNode)
  IMPLEMENT_VISIT(EnumDeclNode)
  IMPLEMENT_VISIT(TraitDeclNode)
  IMPLEMENT_VISIT(ImplDeclNode)
  IMPLEMENT_VISIT(ImportDeclNode)
  IMPLEMENT_VISIT(ExportDeclNode)
  IMPLEMENT_VISIT(ModuleDeclNode)
  IMPLEMENT_VISIT(TypeReferenceNode)
  IMPLEMENT_VISIT(SimpleTypeNode)
  IMPLEMENT_VISIT(ArrayTypeNode)
  IMPLEMENT_VISIT(FunctionTypeNode)
  IMPLEMENT_VISIT(GenericTypeNode)
  IMPLEMENT_VISIT(OptionalTypeNode)
  IMPLEMENT_VISIT(ReferenceTypeNode)
  IMPLEMENT_VISIT(LiteralPatternNode)
  IMPLEMENT_VISIT(IdentifierPatternNode)
  IMPLEMENT_VISIT(ArrayPatternNode)
  IMPLEMENT_VISIT(ObjectPatternNode)
  IMPLEMENT_VISIT(WildcardPatternNode)
  IMPLEMENT_VISIT(GuardPatternNode)
  IMPLEMENT_VISIT(OrPatternNode)
  IMPLEMENT_VISIT(SpreadPatternNode)
  IMPLEMENT_VISIT(TuplePatternNode)
  IMPLEMENT_VISIT(VariantPatternNode)
  IMPLEMENT_VISIT(ParameterNode)
  IMPLEMENT_VISIT(ArgumentNode)
  IMPLEMENT_VISIT(TypeParameterNode)
  IMPLEMENT_VISIT(ConstraintNode)
  IMPLEMENT_VISIT(AttributeNode)
  IMPLEMENT_VISIT(DecoratorNode)
  IMPLEMENT_VISIT(EnumVariantNode)
  IMPLEMENT_VISIT(RangePatternNode)
  IMPLEMENT_VISIT(TupleTypeNode)
  IMPLEMENT_VISIT(UnionTypeNode)
  IMPLEMENT_VISIT(ResultTypeNode)
  IMPLEMENT_VISIT(TupleDestructuringNode)
  IMPLEMENT_VISIT(ObjectDestructuringNode)
  IMPLEMENT_VISIT(ArrayDestructuringNode)
  IMPLEMENT_VISIT(SpreadElementNode)

#undef IMPLEMENT_VISIT
};

size_t calculate_ast_depth(const ASTNode& root) {
  DepthCounter counter;
  root.accept(counter);
  return counter.get_max_depth();
}

// ===== AST VALIDATION UTILITIES =====

class ValidationVisitor : public ASTVisitor {
 private:
  std::vector<std::string> errors;
  std::unordered_set<std::string> declared_variables;
  bool in_loop = false;
  bool in_function = false;

  void add_error(const std::string& error) { errors.push_back(error); }

  void add_error(const std::string& error, const Position& pos) {
    errors.push_back(error + " at " + format_position(pos));
  }

 public:
  const std::vector<std::string>& get_errors() const { return errors; }
  bool is_valid() const { return errors.empty(); }

  // Specific validation implementations
  void visit(VariableDeclNode& node) override {
    if (node.name.empty()) {
      add_error("Variable declaration has empty name", node.position);
    }
    if (node.kind == VariableKind::CONST && !node.initializer) {
      add_error("Const variable must have initializer", node.position);
    }
    if (node.kind == VariableKind::AUTO && !node.initializer) {
      add_error("Auto variable must have initializer", node.position);
    }
    declared_variables.insert(node.name);
  }

  void visit(const VariableDeclNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<VariableDeclNode&>(node));
  }

  void visit(FunctionDeclNode& node) override {
    if (node.name.empty()) {
      add_error("Function declaration has empty name", node.position);
    }
    if (node.is_abstract && node.body) {
      add_error("Abstract function cannot have body", node.position);
    }
    if (!node.is_abstract && !node.is_external && !node.body) {
      add_error("Non-abstract function must have body", node.position);
    }

    bool prev_in_function = in_function;
    in_function = true;

    // Visit function body if present
    if (node.body) {
      node.body->accept(*this);
    }

    in_function = prev_in_function;
  }

  void visit(const FunctionDeclNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<FunctionDeclNode&>(node));
  }

  void visit(ReturnStmtNode& node) override {
    if (!in_function) {
      add_error("Return statement outside function", node.position);
    }
  }

  void visit(const ReturnStmtNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<ReturnStmtNode&>(node));
  }

  void visit(BreakStmtNode& node) override {
    if (!in_loop) {
      add_error("Break statement outside loop", node.position);
    }
  }

  void visit(const BreakStmtNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<BreakStmtNode&>(node));
  }

  void visit(ContinueStmtNode& node) override {
    if (!in_loop) {
      add_error("Continue statement outside loop", node.position);
    }
  }

  void visit(const ContinueStmtNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<ContinueStmtNode&>(node));
  }

  void visit(ForStmtNode& node) override {
    bool prev_in_loop = in_loop;
    in_loop = true;

    if (node.body) {
      node.body->accept(*this);
    }

    in_loop = prev_in_loop;
  }

  void visit(const ForStmtNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(const_cast<ForStmtNode&>(node));
  }

  void visit(WhileStmtNode& node) override {
    bool prev_in_loop = in_loop;
    in_loop = true;

    if (node.body) {
      node.body->accept(*this);
    }

    in_loop = prev_in_loop;
  }

  void visit(const WhileStmtNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<WhileStmtNode&>(node));
  }

  void visit(LoopStmtNode& node) override {
    bool prev_in_loop = in_loop;
    in_loop = true;

    if (node.body) {
      node.body->accept(*this);
    }

    in_loop = prev_in_loop;
  }

  void visit(const LoopStmtNode& node) override {
    const_cast<ValidationVisitor*>(this)->visit(
        const_cast<LoopStmtNode&>(node));
  }

// Stub implementations for all other visitor methods
#define IMPLEMENT_STUB_VISIT(NodeName)   \
  void visit(NodeName& node) override {} \
  void visit(const NodeName& node) override {}

  IMPLEMENT_STUB_VISIT(Program)
  IMPLEMENT_STUB_VISIT(BinaryOpNode)
  IMPLEMENT_STUB_VISIT(UnaryOpNode)
  IMPLEMENT_STUB_VISIT(AssignmentNode)
  IMPLEMENT_STUB_VISIT(TernaryNode)
  IMPLEMENT_STUB_VISIT(CallNode)
  IMPLEMENT_STUB_VISIT(MemberAccessNode)
  IMPLEMENT_STUB_VISIT(IndexAccessNode)
  IMPLEMENT_STUB_VISIT(LambdaNode)
  IMPLEMENT_STUB_VISIT(IntegerLiteralNode)
  IMPLEMENT_STUB_VISIT(FloatLiteralNode)
  IMPLEMENT_STUB_VISIT(StringLiteralNode)
  IMPLEMENT_STUB_VISIT(BooleanLiteralNode)
  IMPLEMENT_STUB_VISIT(ArrayLiteralNode)
  IMPLEMENT_STUB_VISIT(ObjectLiteralNode)
  IMPLEMENT_STUB_VISIT(RegexLiteralNode)
  IMPLEMENT_STUB_VISIT(NullLiteralNode)
  IMPLEMENT_STUB_VISIT(IdentifierNode)
  IMPLEMENT_STUB_VISIT(ExpressionStmtNode)
  IMPLEMENT_STUB_VISIT(BlockStmtNode)
  IMPLEMENT_STUB_VISIT(IfStmtNode)
  IMPLEMENT_STUB_VISIT(MatchStmtNode)
  IMPLEMENT_STUB_VISIT(TryStmtNode)
  IMPLEMENT_STUB_VISIT(ThrowStmtNode)
  IMPLEMENT_STUB_VISIT(DeclarationStmtNode)
  IMPLEMENT_STUB_VISIT(ClassDeclNode)
  IMPLEMENT_STUB_VISIT(StructDeclNode)
  IMPLEMENT_STUB_VISIT(InterfaceDeclNode)
  IMPLEMENT_STUB_VISIT(EnumDeclNode)
  IMPLEMENT_STUB_VISIT(TraitDeclNode)
  IMPLEMENT_STUB_VISIT(ImplDeclNode)
  IMPLEMENT_STUB_VISIT(ImportDeclNode)
  IMPLEMENT_STUB_VISIT(ExportDeclNode)
  IMPLEMENT_STUB_VISIT(ModuleDeclNode)
  IMPLEMENT_STUB_VISIT(TypeReferenceNode)
  IMPLEMENT_STUB_VISIT(SimpleTypeNode)
  IMPLEMENT_STUB_VISIT(ArrayTypeNode)
  IMPLEMENT_STUB_VISIT(FunctionTypeNode)
  IMPLEMENT_STUB_VISIT(GenericTypeNode)
  IMPLEMENT_STUB_VISIT(OptionalTypeNode)
  IMPLEMENT_STUB_VISIT(ReferenceTypeNode)
  IMPLEMENT_STUB_VISIT(ResultTypeNode)
  IMPLEMENT_STUB_VISIT(LiteralPatternNode)
  IMPLEMENT_STUB_VISIT(IdentifierPatternNode)
  IMPLEMENT_STUB_VISIT(ArrayPatternNode)
  IMPLEMENT_STUB_VISIT(ObjectPatternNode)
  IMPLEMENT_STUB_VISIT(WildcardPatternNode)
  IMPLEMENT_STUB_VISIT(GuardPatternNode)
  IMPLEMENT_STUB_VISIT(OrPatternNode)
  IMPLEMENT_STUB_VISIT(SpreadPatternNode)
  IMPLEMENT_STUB_VISIT(TuplePatternNode)
  IMPLEMENT_STUB_VISIT(VariantPatternNode)
  IMPLEMENT_STUB_VISIT(ParameterNode)
  IMPLEMENT_STUB_VISIT(ArgumentNode)
  IMPLEMENT_STUB_VISIT(TypeParameterNode)
  IMPLEMENT_STUB_VISIT(ConstraintNode)
  IMPLEMENT_STUB_VISIT(AttributeNode)
  IMPLEMENT_STUB_VISIT(DecoratorNode)
  IMPLEMENT_STUB_VISIT(EnumVariantNode)
  IMPLEMENT_STUB_VISIT(RangePatternNode)
  IMPLEMENT_STUB_VISIT(TupleTypeNode)
  IMPLEMENT_STUB_VISIT(UnionTypeNode)
  IMPLEMENT_STUB_VISIT(TupleDestructuringNode)
  IMPLEMENT_STUB_VISIT(ObjectDestructuringNode)
  IMPLEMENT_STUB_VISIT(ArrayDestructuringNode)
  IMPLEMENT_STUB_VISIT(SpreadElementNode)

#undef IMPLEMENT_STUB_VISIT
};

std::vector<std::string> validate_ast(const ASTNode& root) {
  ValidationVisitor validator;
  root.accept(validator);
  return validator.get_errors();
}

// ===== AST PRETTY PRINTING =====

class PrettyPrinter : public ASTVisitor {
 private:
  std::ostringstream output;
  size_t indent_level = 0;
  static constexpr size_t INDENT_SIZE = 2;

  void print_indent() {
    for (size_t i = 0; i < indent_level * INDENT_SIZE; ++i) {
      output << ' ';
    }
  }

  void increase_indent() { indent_level++; }
  void decrease_indent() {
    if (indent_level > 0)
      indent_level--;
  }

 public:
  std::string get_output() const { return output.str(); }

  void visit(Program& node) override {
    output << "Program {\n";
    increase_indent();
    for (const auto& decl : node.declarations) {
      print_indent();
      decl->accept(*this);
      output << "\n";
    }
    decrease_indent();
    output << "}";
  }

  void visit(const Program& node) override {
    const_cast<PrettyPrinter*>(this)->visit(const_cast<Program&>(node));
  }

  // Add implementations for other nodes as needed...

#define IMPLEMENT_STUB_VISIT(NodeName)                                    \
  void visit(NodeName& node) override {                                   \
    output << #NodeName << "(" << node.to_string() << ")";                \
  }                                                                       \
  void visit(const NodeName& node) override {                             \
    const_cast<PrettyPrinter*>(this)->visit(const_cast<NodeName&>(node)); \
  }

  // Add stub implementations for all node types
  IMPLEMENT_STUB_VISIT(BinaryOpNode)
  IMPLEMENT_STUB_VISIT(UnaryOpNode)
  IMPLEMENT_STUB_VISIT(VariableDeclNode)
  IMPLEMENT_STUB_VISIT(FunctionDeclNode)
  IMPLEMENT_STUB_VISIT(AssignmentNode)
  IMPLEMENT_STUB_VISIT(TernaryNode)
  IMPLEMENT_STUB_VISIT(CallNode)
  IMPLEMENT_STUB_VISIT(MemberAccessNode)
  IMPLEMENT_STUB_VISIT(IndexAccessNode)
  IMPLEMENT_STUB_VISIT(LambdaNode)
  IMPLEMENT_STUB_VISIT(IntegerLiteralNode)
  IMPLEMENT_STUB_VISIT(FloatLiteralNode)
  IMPLEMENT_STUB_VISIT(StringLiteralNode)
  IMPLEMENT_STUB_VISIT(BooleanLiteralNode)
  IMPLEMENT_STUB_VISIT(ArrayLiteralNode)
  IMPLEMENT_STUB_VISIT(ObjectLiteralNode)
  IMPLEMENT_STUB_VISIT(RegexLiteralNode)
  IMPLEMENT_STUB_VISIT(NullLiteralNode)
  IMPLEMENT_STUB_VISIT(IdentifierNode)
  IMPLEMENT_STUB_VISIT(ExpressionStmtNode)
  IMPLEMENT_STUB_VISIT(BlockStmtNode)
  IMPLEMENT_STUB_VISIT(IfStmtNode)
  IMPLEMENT_STUB_VISIT(ForStmtNode)
  IMPLEMENT_STUB_VISIT(WhileStmtNode)
  IMPLEMENT_STUB_VISIT(LoopStmtNode)
  IMPLEMENT_STUB_VISIT(MatchStmtNode)
  IMPLEMENT_STUB_VISIT(TryStmtNode)
  IMPLEMENT_STUB_VISIT(ReturnStmtNode)
  IMPLEMENT_STUB_VISIT(BreakStmtNode)
  IMPLEMENT_STUB_VISIT(ContinueStmtNode)
  IMPLEMENT_STUB_VISIT(ThrowStmtNode)
  IMPLEMENT_STUB_VISIT(ClassDeclNode)
  IMPLEMENT_STUB_VISIT(StructDeclNode)
  IMPLEMENT_STUB_VISIT(InterfaceDeclNode)
  IMPLEMENT_STUB_VISIT(EnumDeclNode)
  IMPLEMENT_STUB_VISIT(TraitDeclNode)
  IMPLEMENT_STUB_VISIT(ImplDeclNode)
  IMPLEMENT_STUB_VISIT(ImportDeclNode)
  IMPLEMENT_STUB_VISIT(ExportDeclNode)
  IMPLEMENT_STUB_VISIT(ModuleDeclNode)
  IMPLEMENT_STUB_VISIT(TypeReferenceNode)
  IMPLEMENT_STUB_VISIT(SimpleTypeNode)
  IMPLEMENT_STUB_VISIT(ArrayTypeNode)
  IMPLEMENT_STUB_VISIT(FunctionTypeNode)
  IMPLEMENT_STUB_VISIT(GenericTypeNode)
  IMPLEMENT_STUB_VISIT(OptionalTypeNode)
  IMPLEMENT_STUB_VISIT(ReferenceTypeNode)
  IMPLEMENT_STUB_VISIT(ResultTypeNode)
  IMPLEMENT_STUB_VISIT(LiteralPatternNode)
  IMPLEMENT_STUB_VISIT(IdentifierPatternNode)
  IMPLEMENT_STUB_VISIT(ArrayPatternNode)
  IMPLEMENT_STUB_VISIT(ObjectPatternNode)
  IMPLEMENT_STUB_VISIT(WildcardPatternNode)
  IMPLEMENT_STUB_VISIT(GuardPatternNode)
  IMPLEMENT_STUB_VISIT(RangePatternNode)
  IMPLEMENT_STUB_VISIT(TupleDestructuringNode)
  IMPLEMENT_STUB_VISIT(ObjectDestructuringNode)
  IMPLEMENT_STUB_VISIT(ArrayDestructuringNode)
  IMPLEMENT_STUB_VISIT(ParameterNode)
  IMPLEMENT_STUB_VISIT(ArgumentNode)
  IMPLEMENT_STUB_VISIT(TypeParameterNode)
  IMPLEMENT_STUB_VISIT(ConstraintNode)
  IMPLEMENT_STUB_VISIT(AttributeNode)
  IMPLEMENT_STUB_VISIT(DecoratorNode)
  IMPLEMENT_STUB_VISIT(EnumVariantNode)
  IMPLEMENT_STUB_VISIT(OrPatternNode)
  IMPLEMENT_STUB_VISIT(SpreadPatternNode)
  IMPLEMENT_STUB_VISIT(TuplePatternNode)
  IMPLEMENT_STUB_VISIT(VariantPatternNode)
  IMPLEMENT_STUB_VISIT(TupleTypeNode)
  IMPLEMENT_STUB_VISIT(UnionTypeNode)
  IMPLEMENT_STUB_VISIT(DeclarationStmtNode)
  IMPLEMENT_STUB_VISIT(SpreadElementNode)

#undef IMPLEMENT_STUB_VISIT
};

std::string pretty_print_ast(const ASTNode& root) {
  PrettyPrinter printer;
  root.accept(printer);
  return printer.get_output();
}

// ===== AST STATISTICS =====

struct ASTStatistics {
  size_t total_nodes = 0;
  size_t max_depth = 0;
  std::unordered_map<NodeType, size_t> node_counts;
  size_t expression_count = 0;
  size_t statement_count = 0;
  size_t declaration_count = 0;
};

class StatisticsCollector : public ASTVisitor {
 private:
  ASTStatistics stats;
  size_t current_depth = 0;

  void enter_node(NodeType type) {
    stats.total_nodes++;
    stats.node_counts[type]++;
    current_depth++;
    stats.max_depth = std::max(stats.max_depth, current_depth);
  }

  void exit_node() { current_depth--; }

 public:
  const ASTStatistics& get_statistics() const { return stats; }

  // Count different types of nodes
  void visit(Expression& node) {
    enter_node(node.type);
    stats.expression_count++;
    exit_node();
  }

  void visit(Statement& node) {
    enter_node(node.type);
    stats.statement_count++;
    exit_node();
  }

  void visit(Declaration& node) {
    enter_node(node.type);
    stats.declaration_count++;
    exit_node();
  }

// Implement all required visitor methods with counting
#define IMPLEMENT_COUNTING_VISIT(NodeName)         \
  void visit(NodeName& node) override {            \
    enter_node(node.type);                         \
    exit_node();                                   \
  }                                                \
  void visit(const NodeName& node) override {      \
    const_cast<StatisticsCollector*>(this)->visit( \
        const_cast<NodeName&>(node));              \
  }

  IMPLEMENT_COUNTING_VISIT(Program)
  IMPLEMENT_COUNTING_VISIT(BinaryOpNode)
  IMPLEMENT_COUNTING_VISIT(UnaryOpNode)
  IMPLEMENT_COUNTING_VISIT(AssignmentNode)
  IMPLEMENT_COUNTING_VISIT(TernaryNode)
  IMPLEMENT_COUNTING_VISIT(CallNode)
  IMPLEMENT_COUNTING_VISIT(MemberAccessNode)
  IMPLEMENT_COUNTING_VISIT(IndexAccessNode)
  IMPLEMENT_COUNTING_VISIT(LambdaNode)
  IMPLEMENT_COUNTING_VISIT(IntegerLiteralNode)
  IMPLEMENT_COUNTING_VISIT(FloatLiteralNode)
  IMPLEMENT_COUNTING_VISIT(StringLiteralNode)
  IMPLEMENT_COUNTING_VISIT(BooleanLiteralNode)
  IMPLEMENT_COUNTING_VISIT(ArrayLiteralNode)
  IMPLEMENT_COUNTING_VISIT(ObjectLiteralNode)
  IMPLEMENT_COUNTING_VISIT(RegexLiteralNode)
  IMPLEMENT_COUNTING_VISIT(NullLiteralNode)
  IMPLEMENT_COUNTING_VISIT(IdentifierNode)
  IMPLEMENT_COUNTING_VISIT(ExpressionStmtNode)
  IMPLEMENT_COUNTING_VISIT(BlockStmtNode)
  IMPLEMENT_COUNTING_VISIT(IfStmtNode)
  IMPLEMENT_COUNTING_VISIT(ForStmtNode)
  IMPLEMENT_COUNTING_VISIT(WhileStmtNode)
  IMPLEMENT_COUNTING_VISIT(LoopStmtNode)
  IMPLEMENT_COUNTING_VISIT(MatchStmtNode)
  IMPLEMENT_COUNTING_VISIT(TryStmtNode)
  IMPLEMENT_COUNTING_VISIT(ReturnStmtNode)
  IMPLEMENT_COUNTING_VISIT(BreakStmtNode)
  IMPLEMENT_COUNTING_VISIT(ContinueStmtNode)
  IMPLEMENT_COUNTING_VISIT(ThrowStmtNode)
  IMPLEMENT_COUNTING_VISIT(DeclarationStmtNode)
  IMPLEMENT_COUNTING_VISIT(VariableDeclNode)
  IMPLEMENT_COUNTING_VISIT(FunctionDeclNode)
  IMPLEMENT_COUNTING_VISIT(ClassDeclNode)
  IMPLEMENT_COUNTING_VISIT(StructDeclNode)
  IMPLEMENT_COUNTING_VISIT(InterfaceDeclNode)
  IMPLEMENT_COUNTING_VISIT(EnumDeclNode)
  IMPLEMENT_COUNTING_VISIT(TraitDeclNode)
  IMPLEMENT_COUNTING_VISIT(ImplDeclNode)
  IMPLEMENT_COUNTING_VISIT(ImportDeclNode)
  IMPLEMENT_COUNTING_VISIT(ExportDeclNode)
  IMPLEMENT_COUNTING_VISIT(ModuleDeclNode)
  IMPLEMENT_COUNTING_VISIT(TypeReferenceNode)
  IMPLEMENT_COUNTING_VISIT(SimpleTypeNode)
  IMPLEMENT_COUNTING_VISIT(ArrayTypeNode)
  IMPLEMENT_COUNTING_VISIT(FunctionTypeNode)
  IMPLEMENT_COUNTING_VISIT(GenericTypeNode)
  IMPLEMENT_COUNTING_VISIT(OptionalTypeNode)
  IMPLEMENT_COUNTING_VISIT(ReferenceTypeNode)
  IMPLEMENT_COUNTING_VISIT(ResultTypeNode)
  IMPLEMENT_COUNTING_VISIT(LiteralPatternNode)
  IMPLEMENT_COUNTING_VISIT(IdentifierPatternNode)
  IMPLEMENT_COUNTING_VISIT(ArrayPatternNode)
  IMPLEMENT_COUNTING_VISIT(ObjectPatternNode)
  IMPLEMENT_COUNTING_VISIT(WildcardPatternNode)
  IMPLEMENT_COUNTING_VISIT(GuardPatternNode)
  IMPLEMENT_COUNTING_VISIT(OrPatternNode)
  IMPLEMENT_COUNTING_VISIT(SpreadPatternNode)
  IMPLEMENT_COUNTING_VISIT(TuplePatternNode)
  IMPLEMENT_COUNTING_VISIT(VariantPatternNode)
  IMPLEMENT_COUNTING_VISIT(RangePatternNode)
  IMPLEMENT_COUNTING_VISIT(TupleDestructuringNode)
  IMPLEMENT_COUNTING_VISIT(ObjectDestructuringNode)
  IMPLEMENT_COUNTING_VISIT(ArrayDestructuringNode)
  IMPLEMENT_COUNTING_VISIT(ParameterNode)
  IMPLEMENT_COUNTING_VISIT(ArgumentNode)
  IMPLEMENT_COUNTING_VISIT(TypeParameterNode)
  IMPLEMENT_COUNTING_VISIT(ConstraintNode)
  IMPLEMENT_COUNTING_VISIT(AttributeNode)
  IMPLEMENT_COUNTING_VISIT(DecoratorNode)
  IMPLEMENT_COUNTING_VISIT(EnumVariantNode)
  IMPLEMENT_COUNTING_VISIT(TupleTypeNode)
  IMPLEMENT_COUNTING_VISIT(UnionTypeNode)
  IMPLEMENT_COUNTING_VISIT(SpreadElementNode)

#undef IMPLEMENT_COUNTING_VISIT
};

ASTStatistics collect_ast_statistics(const ASTNode& root) {
  StatisticsCollector collector;
  root.accept(collector);
  return collector.get_statistics();
}

}  // namespace sivert::ast
