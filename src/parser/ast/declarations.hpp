#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "ast.hpp"
#include "expressions.hpp"

namespace sivert::ast {

// Forward declarations (defined in statements.hpp)
class BlockStmtNode;
class ParameterNode;
class DecoratorNode;
class AttributeNode;

// Forward declarations
class TypeNode;
class Pattern;

// ===== ACCESS MODIFIERS =====

enum class AccessModifier { PUBLIC, PRIVATE, PROTECTED };

inline std::string access_modifier_to_string(AccessModifier mod) {
  switch (mod) {
    case AccessModifier::PUBLIC:
      return "public";
    case AccessModifier::PRIVATE:
      return "private";
    case AccessModifier::PROTECTED:
      return "protected";
  }
  return "unknown";
}

// ===== VARIABLE DECLARATIONS =====

enum class VariableKind {
  LET,    // immutable binding unless explicitly marked `mut`
  CONST,  // immutable constant
  VAR,    // legacy var (function-scoped)
  AUTO    // auto-inferred type
};

class VariableDeclNode : public Declaration {
 public:
  VariableKind kind;
  std::string name;
  TypeNodePtr declared_type;
  ExpressionPtr initializer;
  bool is_mutable{false};
  bool is_static;
  bool is_exported;
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  VariableDeclNode(VariableKind k, std::string n, Position pos = Position{});

  ~VariableDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string kind_str;
    switch (kind) {
      case VariableKind::LET:
        kind_str = "let";
        break;
      case VariableKind::CONST:
        kind_str = "const";
        break;
      case VariableKind::VAR:
        kind_str = "var";
        break;
      case VariableKind::AUTO:
        kind_str = "auto";
        break;
    }
    return "VariableDecl(" + kind_str + " " + name +
           (is_static ? ", static" : "") + (is_exported ? ", exported" : "") +
           ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== TYPE SYSTEM (moved before use in FunctionDeclNode) =====

class TypeParameterNode : public ASTNode {
 public:
  std::string name;
  std::vector<TypeNodePtr> bounds;  // T: Trait1 + Trait2
  std::optional<TypeNodePtr> default_type;
  bool is_variadic;

  TypeParameterNode(std::string n, Position pos = Position{})
      : ASTNode(NodeType::TYPE_PARAMETER, pos),
        name(std::move(n)),
        is_variadic(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "TypeParameter(" + name + ", " + std::to_string(bounds.size()) +
           " bounds" + (default_type ? ", default" : "") +
           (is_variadic ? ", variadic" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

class ConstraintNode : public ASTNode {
 public:
  std::string type_parameter;
  std::vector<TypeNodePtr> required_traits;

  ConstraintNode(std::string param, Position pos = Position{})
      : ASTNode(NodeType::CONSTRAINT, pos), type_parameter(std::move(param)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "Constraint(" + type_parameter + " : " +
           std::to_string(required_traits.size()) + " traits)";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== FUNCTION DECLARATIONS =====

enum class FunctionKind {
  FUNCTION,  // function keyword
  DEF,       // def keyword (Ruby-style)
  METHOD,    // class method
  CONSTRUCTOR,
  DESTRUCTOR,
  OPERATOR,  // operator overload
  LAMBDA     // lambda/closure
};

class FunctionDeclNode : public Declaration {
 public:
  FunctionKind kind;
  std::string name;
  std::vector<std::unique_ptr<ParameterNode>> parameters;
  TypeNodePtr return_type;
  std::unique_ptr<BlockStmtNode> body;

  // Function modifiers
  bool is_async;
  bool is_static;
  bool is_virtual;
  bool is_override;
  bool is_final;
  bool is_abstract;
  bool is_const;
  bool is_exported;
  bool is_external{false};  // extern function - FFI declaration w/o body
  AccessModifier access;

  // Generics
  std::vector<std::unique_ptr<TypeParameterNode>> type_parameters;
  std::vector<std::unique_ptr<ConstraintNode>> constraints;

  // Exception specification
  std::vector<TypeNodePtr> throws_types;  // Types that can be thrown
  bool is_noexcept{false};                // noexcept specification
  ExpressionPtr
      noexcept_condition;  // Conditional noexcept expression (optional)

  // Metadata
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  FunctionDeclNode(FunctionKind k, std::string n, Position pos = Position{});

  ~FunctionDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    std::string kind_str;
    switch (kind) {
      case FunctionKind::FUNCTION:
        kind_str = "function";
        break;
      case FunctionKind::DEF:
        kind_str = "def";
        break;
      case FunctionKind::METHOD:
        kind_str = "method";
        break;
      case FunctionKind::CONSTRUCTOR:
        kind_str = "constructor";
        break;
      case FunctionKind::DESTRUCTOR:
        kind_str = "destructor";
        break;
      case FunctionKind::OPERATOR:
        kind_str = "operator";
        break;
      case FunctionKind::LAMBDA:
        kind_str = "lambda";
        break;
    }

    return "FunctionDecl(" + kind_str + " " + name + ", " +
           std::to_string(parameters.size()) + " params" +
           (is_async ? ", async" : "") + (is_static ? ", static" : "") +
           (is_virtual ? ", virtual" : "") + (is_override ? ", override" : "") +
           (is_final ? ", final" : "") + (is_abstract ? ", abstract" : "") +
           (is_const ? ", const" : "") + (is_exported ? ", exported" : "") +
           ", " + access_modifier_to_string(access) + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== CLASS DECLARATIONS =====

struct BaseClass {
  std::string name;
  AccessModifier access;
  bool is_virtual;

  BaseClass(std::string n, AccessModifier acc = AccessModifier::PUBLIC,
            bool virt = false)
      : name(std::move(n)), access(acc), is_virtual(virt) {}
};

class ClassDeclNode : public Declaration {
 public:
  std::string name;
  std::vector<BaseClass> base_classes;
  std::vector<std::string> implemented_interfaces;
  DeclarationPtrVec members;

  // Class modifiers
  bool is_abstract;
  bool is_final;
  bool is_static;
  bool is_exported;
  AccessModifier access;

  // Generics
  std::vector<std::unique_ptr<TypeParameterNode>> type_parameters;
  std::vector<std::unique_ptr<ConstraintNode>> constraints;

  // Metadata
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  ClassDeclNode(std::string n, Position pos = Position{});

  ~ClassDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ClassDecl(" + name + ", " + std::to_string(base_classes.size()) +
           " bases" + ", " + std::to_string(members.size()) + " members" +
           (is_abstract ? ", abstract" : "") + (is_final ? ", final" : "") +
           (is_static ? ", static" : "") + (is_exported ? ", exported" : "") +
           ", " + access_modifier_to_string(access) + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== STRUCT DECLARATIONS =====

class StructDeclNode : public Declaration {
 public:
  std::string name;
  std::vector<BaseClass> base_structs;
  DeclarationPtrVec members;

  // Struct modifiers
  bool is_packed;
  bool is_exported;

  // Generics
  std::vector<std::unique_ptr<TypeParameterNode>> type_parameters;
  std::vector<std::unique_ptr<ConstraintNode>> constraints;

  // Metadata
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  StructDeclNode(std::string n, Position pos = Position{});

  ~StructDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "StructDecl(" + name + ", " + std::to_string(members.size()) +
           " members" + (is_packed ? ", packed" : "") +
           (is_exported ? ", exported" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== INTERFACE DECLARATIONS =====

class InterfaceDeclNode : public Declaration {
 public:
  std::string name;
  std::vector<std::string> extended_interfaces;
  DeclarationPtrVec members;

  // Interface modifiers
  bool is_exported;

  // Generics
  std::vector<std::unique_ptr<TypeParameterNode>> type_parameters;
  std::vector<std::unique_ptr<ConstraintNode>> constraints;

  // Metadata
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  InterfaceDeclNode(std::string n, Position pos = Position{});

  ~InterfaceDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "InterfaceDecl(" + name + ", " +
           std::to_string(extended_interfaces.size()) + " extends" + ", " +
           std::to_string(members.size()) + " members" +
           (is_exported ? ", exported" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== ENUM DECLARATIONS =====


struct EnumVariant {
  std::string name;
  std::optional<ExpressionPtr> value;
  std::vector<TypeNodePtr> associated_types;  // for Rust-style enums
  std::vector<std::unique_ptr<ParameterNode>> parameters;  // for C++ enum class

  EnumVariant(std::string n);
  ~EnumVariant();

  // EnumVariant contains move-only members (unique_ptr), so it must be movable
  // and non-copyable.
  EnumVariant(const EnumVariant&) = delete;
  EnumVariant& operator=(const EnumVariant&) = delete;
  EnumVariant(EnumVariant&&) noexcept = default;
  EnumVariant& operator=(EnumVariant&&) noexcept = default;
};

class EnumDeclNode : public Declaration {
 public:
  std::string name;
  std::vector<EnumVariant> variants;
  TypeNodePtr underlying_type;

  // Enum modifiers
  bool is_class;  // enum class (C++ style)
  bool is_exported;

  // Metadata
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  EnumDeclNode(std::string n, Position pos = Position{});

  ~EnumDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "EnumDecl(" + name + ", " + std::to_string(variants.size()) +
           " variants" + (is_class ? ", class" : "") +
           (is_exported ? ", exported" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== TRAIT DECLARATIONS =====

class TraitDeclNode : public Declaration {
 public:
  std::string name;
  std::vector<std::string> super_traits;
  DeclarationPtrVec members;

  // Trait modifiers
  bool is_exported;

  // Generics
  std::vector<std::unique_ptr<TypeParameterNode>> type_parameters;
  std::vector<std::unique_ptr<ConstraintNode>> constraints;

  // Metadata
  std::vector<std::unique_ptr<DecoratorNode>> decorators;
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  TraitDeclNode(std::string n, Position pos = Position{});

  ~TraitDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "TraitDecl(" + name + ", " + std::to_string(super_traits.size()) +
           " supers" + ", " + std::to_string(members.size()) + " members" +
           (is_exported ? ", exported" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== IMPL DECLARATIONS =====

class ImplDeclNode : public Declaration {
 public:
  TypeNodePtr target_type;
  std::optional<TypeNodePtr> trait_type;  // impl Trait for Type
  DeclarationPtrVec members;

  // Generics
  std::vector<std::unique_ptr<TypeParameterNode>> type_parameters;
  std::vector<std::unique_ptr<ConstraintNode>> constraints;

  // Metadata
  std::vector<std::unique_ptr<AttributeNode>> attributes;

  ImplDeclNode(TypeNodePtr target, Position pos = Position{});

  ~ImplDeclNode() override;

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ImplDecl(" +
           std::string(trait_type.has_value() ? "trait for type" : "type") +
           ", " + std::to_string(members.size()) + " members)";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

// ===== MODULE SYSTEM =====

struct ImportSpecifier {
  std::string imported_name;
  std::optional<std::string> local_name;  // alias
  bool is_wildcard;

  ImportSpecifier(std::string imported,
                  std::optional<std::string> local = std::nullopt)
      : imported_name(std::move(imported)),
        local_name(local),
        is_wildcard(false) {}
};

class ImportDeclNode : public Declaration {
 public:
  std::string module_path;
  std::vector<ImportSpecifier> specifiers;
  std::optional<std::string> namespace_alias;  // import * as name
  bool is_namespace_import;

  ImportDeclNode(std::string path, Position pos = Position{})
      : Declaration(NodeType::IMPORT_DECL, pos),
        module_path(std::move(path)),
        is_namespace_import(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ImportDecl(" + module_path + ", " +
           std::to_string(specifiers.size()) + " specifiers" +
           (is_namespace_import ? ", namespace" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ImportDeclNode>(module_path, position);
    cloned->specifiers = specifiers;
    cloned->namespace_alias = namespace_alias;
    cloned->is_namespace_import = is_namespace_import;
    return cloned;
  }
};

struct ExportSpecifier {
  std::string local_name;
  std::optional<std::string> exported_name;  // export { x as y }

  ExportSpecifier(std::string local,
                  std::optional<std::string> exported = std::nullopt)
      : local_name(std::move(local)), exported_name(exported) {}
};

class ExportDeclNode : public Declaration {
 public:
  DeclarationPtr declaration;               // export function/class/etc
  std::vector<ExportSpecifier> specifiers;  // export { x, y }
  std::optional<std::string> module_path;   // export { x } from "module"
  bool is_default_export;
  bool is_namespace_export;  // export *

  ExportDeclNode(Position pos = Position{})
      : Declaration(NodeType::EXPORT_DECL, pos),
        is_default_export(false),
        is_namespace_export(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ExportDecl(" +
           (declaration ? "declaration"
                        : std::to_string(specifiers.size()) + " specifiers") +
           (is_default_export ? ", default" : "") +
           (is_namespace_export ? ", namespace" : "") +
           (module_path ? ", from " + *module_path : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override;
};

class ModuleDeclNode : public Declaration {
 public:
  std::string name;
  DeclarationPtrVec declarations;
  bool is_exported;

  ModuleDeclNode(std::string n, Position pos = Position{})
      : Declaration(NodeType::MODULE_DECL, pos),
        name(std::move(n)),
        is_exported(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ModuleDecl(" + name + ", " + std::to_string(declarations.size()) +
           " declarations" + (is_exported ? ", exported" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ModuleDeclNode>(name, position);
    cloned->is_exported = is_exported;
    for (const auto& decl : declarations) {
      cloned->declarations.emplace_back(std::unique_ptr<Declaration>(
          static_cast<Declaration*>(decl->clone().release())));
    }
    return cloned;
  }
};

}  // namespace sivert::ast
