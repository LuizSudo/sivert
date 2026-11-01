#pragma once
#include <memory>
#include <stack>
#include <unordered_map>
#include "../../parser/ast/ast.hpp"
#include "../../parser/ast/declarations.hpp"
#include "../../parser/ast/expressions.hpp"
#include "../../parser/ast/statements.hpp"
#include "../error_reporting.hpp"
#include "../symbol_table/symbol_table.hpp"
#include "type_registry.hpp"

namespace sivert::semantic::types {

class TypeChecker : public ast::ASTVisitor {
 private:
  SymbolTable& symbols_;
  TypeRegistry& registry_;
  ErrorReporter& reporter_;

  // Expression type cache
  std::unordered_map<const ast::ASTNode*, std::shared_ptr<Type>> type_cache_;

  // Predeclared function types (for recursion and builtins)
  std::unordered_map<std::string, std::shared_ptr<Type>> function_types_;
  std::unordered_map<std::string, std::shared_ptr<Type>> generic_parameters_;

  // Control flow tracking
  std::stack<std::shared_ptr<Type>> expected_return_types_;
  std::stack<bool> in_loop_stack_;
  bool has_returned_ = false;

  // Function context tracking
  std::stack<std::string> current_function_;

 public:
  using ast::ASTVisitor::visit;

  TypeChecker(SymbolTable& symbols, TypeRegistry& registry,
              ErrorReporter& reporter)
      : symbols_(symbols), registry_(registry), reporter_(reporter) {}

  void check_program(ast::Program& program);

  std::shared_ptr<Type> get_type(const ast::ASTNode* node) const;

  // Main visitor methods - Expressions
  void visit(ast::IntegerLiteralNode& node) override;
  void visit(const ast::IntegerLiteralNode& node) override {}

  void visit(ast::FloatLiteralNode& node) override;
  void visit(const ast::FloatLiteralNode& node) override {}

  void visit(ast::StringLiteralNode& node) override;
  void visit(const ast::StringLiteralNode& node) override {}

  void visit(ast::BooleanLiteralNode& node) override;
  void visit(const ast::BooleanLiteralNode& node) override {}

  void visit(ast::NullLiteralNode& node) override;
  void visit(const ast::NullLiteralNode& node) override {}

  void visit(ast::ArrayLiteralNode& node) override;
  void visit(const ast::ArrayLiteralNode& node) override {}

  void visit(ast::ObjectLiteralNode& node) override;
  void visit(const ast::ObjectLiteralNode& node) override {}

  void visit(ast::IdentifierNode& node) override;
  void visit(const ast::IdentifierNode& node) override {}

  void visit(ast::BinaryOpNode& node) override;
  void visit(const ast::BinaryOpNode& node) override {}

  void visit(ast::UnaryOpNode& node) override;
  void visit(const ast::UnaryOpNode& node) override {}

  void visit(ast::AssignmentNode& node) override;
  void visit(const ast::AssignmentNode& node) override {}

  void visit(ast::TernaryNode& node) override;
  void visit(const ast::TernaryNode& node) override {}

  void visit(ast::CallNode& node) override;
  void visit(const ast::CallNode& node) override {}

  void visit(ast::MemberAccessNode& node) override;
  void visit(const ast::MemberAccessNode& node) override {}

  void visit(ast::IndexAccessNode& node) override;
  void visit(const ast::IndexAccessNode& node) override {}

  void visit(ast::LambdaNode& node) override;
  void visit(const ast::LambdaNode& node) override {}

  // Statements
  void visit(ast::Program& node) override;
  void visit(const ast::Program& node) override {}

  void visit(ast::BlockStmtNode& node) override;
  void visit(const ast::BlockStmtNode& node) override {}

  void visit(ast::ExpressionStmtNode& node) override;
  void visit(const ast::ExpressionStmtNode& node) override {}

  void visit(ast::IfStmtNode& node) override;
  void visit(const ast::IfStmtNode& node) override {}

  void visit(ast::ForStmtNode& node) override;
  void visit(const ast::ForStmtNode& node) override {}

  void visit(ast::WhileStmtNode& node) override;
  void visit(const ast::WhileStmtNode& node) override {}

  void visit(ast::LoopStmtNode& node) override;
  void visit(const ast::LoopStmtNode& node) override {}

  void visit(ast::MatchStmtNode& node) override;
  void visit(const ast::MatchStmtNode& node) override {}

  void visit(ast::ReturnStmtNode& node) override;
  void visit(const ast::ReturnStmtNode& node) override {}

  void visit(ast::BreakStmtNode& node) override;
  void visit(const ast::BreakStmtNode& node) override {}

  void visit(ast::ContinueStmtNode& node) override;
  void visit(const ast::ContinueStmtNode& node) override {}

  void visit(ast::ThrowStmtNode& node) override;
  void visit(const ast::ThrowStmtNode& node) override {}

  void visit(ast::TryStmtNode& node) override;
  void visit(const ast::TryStmtNode& node) override {}

  // Declarations
  void visit(ast::VariableDeclNode& node) override;
  void visit(const ast::VariableDeclNode& node) override {}

  void visit(ast::FunctionDeclNode& node) override;
  void visit(const ast::FunctionDeclNode& node) override {}

  void visit(ast::ClassDeclNode& node) override;
  void visit(const ast::ClassDeclNode& node) override {}

  void visit(ast::StructDeclNode& node) override;
  void visit(const ast::StructDeclNode& node) override {}

  void visit(ast::InterfaceDeclNode& node) override;
  void visit(const ast::InterfaceDeclNode& node) override {}

  void visit(ast::EnumDeclNode& node) override;
  void visit(const ast::EnumDeclNode& node) override {}

  void visit(ast::TraitDeclNode& node) override;
  void visit(const ast::TraitDeclNode& node) override {}

  void visit(ast::ImplDeclNode& node) override;
  void visit(const ast::ImplDeclNode& node) override {}

  void visit(ast::ImportDeclNode& node) override;
  void visit(const ast::ImportDeclNode& node) override {}

  void visit(ast::ExportDeclNode& node) override;
  void visit(const ast::ExportDeclNode& node) override {}

  void visit(ast::ModuleDeclNode& node) override;
  void visit(const ast::ModuleDeclNode& node) override {}

  // Additional AST nodes required by ASTVisitor
  void visit(ast::SpreadElementNode& /*node*/) override {}
  void visit(const ast::SpreadElementNode& /*node*/) override {}

  void visit(ast::RegexLiteralNode& /*node*/) override {}
  void visit(const ast::RegexLiteralNode& /*node*/) override {}

  void visit(ast::DeclarationStmtNode& node) override;
  void visit(const ast::DeclarationStmtNode& node) override {}

  // Types
  void visit(ast::TypeReferenceNode& /*node*/) override {}
  void visit(const ast::TypeReferenceNode& /*node*/) override {}
  void visit(ast::SimpleTypeNode& /*node*/) override {}
  void visit(const ast::SimpleTypeNode& /*node*/) override {}
  void visit(ast::ArrayTypeNode& /*node*/) override {}
  void visit(const ast::ArrayTypeNode& /*node*/) override {}
  void visit(ast::TupleTypeNode& /*node*/) override {}
  void visit(const ast::TupleTypeNode& /*node*/) override {}
  void visit(ast::UnionTypeNode& /*node*/) override {}
  void visit(const ast::UnionTypeNode& /*node*/) override {}
  void visit(ast::FunctionTypeNode& /*node*/) override {}
  void visit(const ast::FunctionTypeNode& /*node*/) override {}
  void visit(ast::GenericTypeNode& /*node*/) override {}
  void visit(const ast::GenericTypeNode& /*node*/) override {}
  void visit(ast::OptionalTypeNode& /*node*/) override {}
  void visit(const ast::OptionalTypeNode& /*node*/) override {}
  void visit(ast::ReferenceTypeNode& /*node*/) override {}
  void visit(const ast::ReferenceTypeNode& /*node*/) override {}
  void visit(ast::ResultTypeNode& /*node*/) override {}
  void visit(const ast::ResultTypeNode& /*node*/) override {}

  // Patterns
  void visit(ast::LiteralPatternNode& /*node*/) override {}
  void visit(const ast::LiteralPatternNode& /*node*/) override {}
  void visit(ast::IdentifierPatternNode& /*node*/) override {}
  void visit(const ast::IdentifierPatternNode& /*node*/) override {}
  void visit(ast::ArrayPatternNode& /*node*/) override {}
  void visit(const ast::ArrayPatternNode& /*node*/) override {}
  void visit(ast::ObjectPatternNode& /*node*/) override {}
  void visit(const ast::ObjectPatternNode& /*node*/) override {}
  void visit(ast::WildcardPatternNode& /*node*/) override {}
  void visit(const ast::WildcardPatternNode& /*node*/) override {}
  void visit(ast::GuardPatternNode& /*node*/) override {}
  void visit(const ast::GuardPatternNode& /*node*/) override {}
  void visit(ast::RangePatternNode& /*node*/) override {}
  void visit(const ast::RangePatternNode& /*node*/) override {}
  void visit(ast::OrPatternNode& /*node*/) override {}
  void visit(const ast::OrPatternNode& /*node*/) override {}
  void visit(ast::SpreadPatternNode& /*node*/) override {}
  void visit(const ast::SpreadPatternNode& /*node*/) override {}
  void visit(ast::TuplePatternNode& /*node*/) override {}
  void visit(const ast::TuplePatternNode& /*node*/) override {}
  void visit(ast::VariantPatternNode& /*node*/) override {}
  void visit(const ast::VariantPatternNode& /*node*/) override {}

  // Destructuring
  void visit(ast::TupleDestructuringNode& /*node*/) override {}
  void visit(const ast::TupleDestructuringNode& /*node*/) override {}
  void visit(ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(const ast::ObjectDestructuringNode& /*node*/) override {}
  void visit(ast::ArrayDestructuringNode& /*node*/) override {}
  void visit(const ast::ArrayDestructuringNode& /*node*/) override {}

  // Special nodes
  void visit(ast::ParameterNode& /*node*/) override {}
  void visit(const ast::ParameterNode& /*node*/) override {}
  void visit(ast::ArgumentNode& /*node*/) override {}
  void visit(const ast::ArgumentNode& /*node*/) override {}
  void visit(ast::TypeParameterNode& /*node*/) override {}
  void visit(const ast::TypeParameterNode& /*node*/) override {}
  void visit(ast::ConstraintNode& /*node*/) override {}
  void visit(const ast::ConstraintNode& /*node*/) override {}
  void visit(ast::AttributeNode& /*node*/) override {}
  void visit(const ast::AttributeNode& /*node*/) override {}
  void visit(ast::DecoratorNode& /*node*/) override {}
  void visit(const ast::DecoratorNode& /*node*/) override {}
  void visit(ast::EnumVariantNode& /*node*/) override {}
  void visit(const ast::EnumVariantNode& /*node*/) override {}

 private:
  // Helper methods
  void set_type(const ast::ASTNode* node, std::shared_ptr<Type> type);
  std::shared_ptr<Type> resolve_type_annotation(
      const ast::TypeNodePtr& type_node);
  std::shared_ptr<Type> infer_type(ast::Expression& expr);

  bool check_type_compatibility(const Type& expected, const Type& actual,
                                const Position& pos,
                                const std::string& context = "");

  void check_binary_operation(ast::BinaryOpNode& node);
  void check_unary_operation(ast::UnaryOpNode& node);
  void check_assignment_compatibility(ast::AssignmentNode& node);
  void check_function_call(ast::CallNode& node);

  void predeclare_builtin_functions();

  void enter_function_context(const std::string& name,
                              std::shared_ptr<Type> return_type);
  void exit_function_context();

  void enter_loop_context();
  void exit_loop_context();

  void check_unreachable_code(const ast::ASTNode& node);
  void check_return_paths(const ast::BlockStmtNode& block);

  // Trait analysis helpers
  void analyze_trait_properties(TraitType& trait_type,
                                const ast::TraitDeclNode& node);
  bool is_method_level_generic(
      std::shared_ptr<Type> type,
      const std::vector<std::shared_ptr<Type>>& trait_generics);
  bool has_generic_components(std::shared_ptr<FunctionType> func_type);
  bool has_circular_trait_dependency(
      const std::string& trait_name,
      const std::vector<std::string>& super_traits,
      std::vector<std::string>& visited);

  // Error reporting helpers
  void error(const Position& pos, const std::string& message,
             const std::string& code = "SEM000",
             const std::string& suggestion = "");
  void warning(const Position& pos, const std::string& message,
               const std::string& code = "SEMW000",
               const std::string& suggestion = "");
};

}  // namespace sivert::semantic::types
