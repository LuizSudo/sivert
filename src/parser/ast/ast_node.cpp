#include "ast_node.hpp"

namespace sivert::ast {

std::string node_type_to_string(NodeType type) {
  switch (type) {
    case NodeType::PROGRAM:
      return "Program";
    case NodeType::BINARY_OP:
      return "BinaryOp";
    case NodeType::UNARY_OP:
      return "UnaryOp";
    case NodeType::ASSIGNMENT:
      return "Assignment";
    case NodeType::TERNARY:
      return "Ternary";
    case NodeType::CALL:
      return "Call";
    case NodeType::MEMBER_ACCESS:
      return "MemberAccess";
    case NodeType::INDEX_ACCESS:
      return "IndexAccess";
    case NodeType::LAMBDA:
      return "Lambda";
    case NodeType::INTEGER_LITERAL:
      return "IntegerLiteral";
    case NodeType::FLOAT_LITERAL:
      return "FloatLiteral";
    case NodeType::STRING_LITERAL:
      return "StringLiteral";
    case NodeType::BOOLEAN_LITERAL:
      return "BooleanLiteral";
    case NodeType::ARRAY_LITERAL:
      return "ArrayLiteral";
    case NodeType::OBJECT_LITERAL:
      return "ObjectLiteral";
    case NodeType::REGEX_LITERAL:
      return "RegexLiteral";
    case NodeType::NULL_LITERAL:
      return "NullLiteral";
    case NodeType::IDENTIFIER:
      return "Identifier";
    case NodeType::EXPRESSION_STMT:
      return "ExpressionStmt";
    case NodeType::BLOCK_STMT:
      return "BlockStmt";
    case NodeType::IF_STMT:
      return "IfStmt";
    case NodeType::FOR_STMT:
      return "ForStmt";
    case NodeType::WHILE_STMT:
      return "WhileStmt";
    case NodeType::LOOP_STMT:
      return "LoopStmt";
    case NodeType::MATCH_STMT:
      return "MatchStmt";
    case NodeType::TRY_STMT:
      return "TryStmt";
    case NodeType::RETURN_STMT:
      return "ReturnStmt";
    case NodeType::BREAK_STMT:
      return "BreakStmt";
    case NodeType::CONTINUE_STMT:
      return "ContinueStmt";
    case NodeType::THROW_STMT:
      return "ThrowStmt";
    case NodeType::VARIABLE_DECL:
      return "VariableDecl";
    case NodeType::FUNCTION_DECL:
      return "FunctionDecl";
    case NodeType::CLASS_DECL:
      return "ClassDecl";
    case NodeType::STRUCT_DECL:
      return "StructDecl";
    case NodeType::INTERFACE_DECL:
      return "InterfaceDecl";
    case NodeType::ENUM_DECL:
      return "EnumDecl";
    case NodeType::TRAIT_DECL:
      return "TraitDecl";
    case NodeType::IMPL_DECL:
      return "ImplDecl";
    case NodeType::IMPORT_DECL:
      return "ImportDecl";
    case NodeType::EXPORT_DECL:
      return "ExportDecl";
    case NodeType::MODULE_DECL:
      return "ModuleDecl";
    case NodeType::TYPE_REFERENCE:
      return "TypeReference";
    case NodeType::ARRAY_TYPE:
      return "ArrayType";
    case NodeType::FUNCTION_TYPE:
      return "FunctionType";
    case NodeType::GENERIC_TYPE:
      return "GenericType";
    case NodeType::OPTIONAL_TYPE:
      return "OptionalType";
    case NodeType::PATTERN:
      return "Pattern";
    case NodeType::WILDCARD_PATTERN:
      return "WildcardPattern";
    case NodeType::LITERAL_PATTERN:
      return "LiteralPattern";
    case NodeType::IDENTIFIER_PATTERN:
      return "IdentifierPattern";
    case NodeType::ARRAY_PATTERN:
      return "ArrayPattern";
    case NodeType::OBJECT_PATTERN:
      return "ObjectPattern";
    case NodeType::GUARD_PATTERN:
      return "GuardPattern";
    case NodeType::PARAMETER:
      return "Parameter";
    case NodeType::ARGUMENT:
      return "Argument";
    case NodeType::TYPE_PARAMETER:
      return "TypeParameter";
    case NodeType::CONSTRAINT:
      return "Constraint";
    case NodeType::ATTRIBUTE:
      return "Attribute";
    case NodeType::DECORATOR:
      return "Decorator";
    default:
      return "Unknown";
  }
}

bool is_expression(NodeType type) {
  switch (type) {
    case NodeType::BINARY_OP:
    case NodeType::UNARY_OP:
    case NodeType::ASSIGNMENT:
    case NodeType::TERNARY:
    case NodeType::CALL:
    case NodeType::MEMBER_ACCESS:
    case NodeType::INDEX_ACCESS:
    case NodeType::LAMBDA:
    case NodeType::INTEGER_LITERAL:
    case NodeType::FLOAT_LITERAL:
    case NodeType::STRING_LITERAL:
    case NodeType::BOOLEAN_LITERAL:
    case NodeType::ARRAY_LITERAL:
    case NodeType::OBJECT_LITERAL:
    case NodeType::REGEX_LITERAL:
    case NodeType::NULL_LITERAL:
    case NodeType::IDENTIFIER:
      return true;
    default:
      return false;
  }
}

bool is_statement(NodeType type) {
  switch (type) {
    case NodeType::EXPRESSION_STMT:
    case NodeType::BLOCK_STMT:
    case NodeType::IF_STMT:
    case NodeType::FOR_STMT:
    case NodeType::WHILE_STMT:
    case NodeType::LOOP_STMT:
    case NodeType::MATCH_STMT:
    case NodeType::TRY_STMT:
    case NodeType::RETURN_STMT:
    case NodeType::BREAK_STMT:
    case NodeType::CONTINUE_STMT:
    case NodeType::THROW_STMT:
      return true;
    default:
      return false;
  }
}

bool is_declaration(NodeType type) {
  switch (type) {
    case NodeType::VARIABLE_DECL:
    case NodeType::FUNCTION_DECL:
    case NodeType::CLASS_DECL:
    case NodeType::STRUCT_DECL:
    case NodeType::INTERFACE_DECL:
    case NodeType::ENUM_DECL:
    case NodeType::TRAIT_DECL:
    case NodeType::IMPL_DECL:
    case NodeType::IMPORT_DECL:
    case NodeType::EXPORT_DECL:
    case NodeType::MODULE_DECL:
      return true;
    default:
      return false;
  }
}

bool is_type_node(NodeType type) {
  switch (type) {
    case NodeType::TYPE_REFERENCE:
    case NodeType::ARRAY_TYPE:
    case NodeType::FUNCTION_TYPE:
    case NodeType::GENERIC_TYPE:
    case NodeType::OPTIONAL_TYPE:
      return true;
    default:
      return false;
  }
}

bool is_pattern(NodeType type) {
  switch (type) {
    case NodeType::PATTERN:
    case NodeType::WILDCARD_PATTERN:
    case NodeType::LITERAL_PATTERN:
    case NodeType::IDENTIFIER_PATTERN:
    case NodeType::ARRAY_PATTERN:
    case NodeType::OBJECT_PATTERN:
    case NodeType::GUARD_PATTERN:
      return true;
    default:
      return false;
  }
}

}  // namespace sivert::ast
