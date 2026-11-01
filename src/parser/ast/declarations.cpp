#include "declarations.hpp"
#include "statements.hpp"  // Needed for BlockStmtNode definition

namespace sivert::ast {

VariableDeclNode::VariableDeclNode(VariableKind k, std::string n, Position pos)
    : Declaration(NodeType::VARIABLE_DECL, pos),
      kind(k),
      name(std::move(n)),
      is_mutable(k == VariableKind::VAR || k == VariableKind::AUTO),
      is_static(false),
      is_exported(false) {}

FunctionDeclNode::FunctionDeclNode(FunctionKind k, std::string n, Position pos)
    : Declaration(NodeType::FUNCTION_DECL, pos),
      kind(k),
      name(std::move(n)),
      is_async(false),
      is_static(false),
      is_virtual(false),
      is_override(false),
      is_final(false),
      is_abstract(false),
      is_const(false),
      is_exported(false),
      access(AccessModifier::PUBLIC) {}

ClassDeclNode::ClassDeclNode(std::string n, Position pos)
    : Declaration(NodeType::CLASS_DECL, pos),
      name(std::move(n)),
      is_abstract(false),
      is_final(false),
      is_static(false),
      is_exported(false),
      access(AccessModifier::PUBLIC) {}

StructDeclNode::StructDeclNode(std::string n, Position pos)
    : Declaration(NodeType::STRUCT_DECL, pos),
      name(std::move(n)),
      is_packed(false),
      is_exported(false) {}

InterfaceDeclNode::InterfaceDeclNode(std::string n, Position pos)
    : Declaration(NodeType::INTERFACE_DECL, pos),
      name(std::move(n)),
      is_exported(false) {}

EnumVariant::EnumVariant(std::string n) : name(std::move(n)) {}

EnumVariant::~EnumVariant() = default;

EnumDeclNode::EnumDeclNode(std::string n, Position pos)
    : Declaration(NodeType::ENUM_DECL, pos),
      name(std::move(n)),
      is_class(false),
      is_exported(false) {}

TraitDeclNode::TraitDeclNode(std::string n, Position pos)
    : Declaration(NodeType::TRAIT_DECL, pos),
      name(std::move(n)),
      is_exported(false) {}

ImplDeclNode::ImplDeclNode(TypeNodePtr target, Position pos)
    : Declaration(NodeType::IMPL_DECL, pos),
      target_type(std::move(target)) {}

VariableDeclNode::~VariableDeclNode() = default;
FunctionDeclNode::~FunctionDeclNode() = default;
ClassDeclNode::~ClassDeclNode() = default;
StructDeclNode::~StructDeclNode() = default;
InterfaceDeclNode::~InterfaceDeclNode() = default;
EnumDeclNode::~EnumDeclNode() = default;
TraitDeclNode::~TraitDeclNode() = default;
ImplDeclNode::~ImplDeclNode() = default;


std::unique_ptr<ASTNode> VariableDeclNode::clone() const {
  auto cloned = std::make_unique<VariableDeclNode>(kind, name, position);

  if (declared_type) {
    cloned->declared_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(declared_type->clone().release()));
  }

  if (initializer) {
    cloned->initializer = std::unique_ptr<Expression>(
        static_cast<Expression*>(initializer->clone().release()));
  }

  cloned->is_static = is_static;
  cloned->is_mutable = is_mutable;
  cloned->is_exported = is_exported;

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// FUNCTION DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> FunctionDeclNode::clone() const {
  auto cloned = std::make_unique<FunctionDeclNode>(kind, name, position);

  // Clone parameters
  for (const auto& param : parameters) {
    cloned->parameters.emplace_back(std::unique_ptr<ParameterNode>(
        static_cast<ParameterNode*>(param->clone().release())));
  }

  // Clone return type
  if (return_type) {
    cloned->return_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(return_type->clone().release()));
  }

  // Clone body
  if (body) {
    cloned->body = std::unique_ptr<BlockStmtNode>(
        static_cast<BlockStmtNode*>(body->clone().release()));
  }

  // Copy modifiers
  cloned->is_async = is_async;
  cloned->is_static = is_static;
  cloned->is_virtual = is_virtual;
  cloned->is_override = is_override;
  cloned->is_final = is_final;
  cloned->is_abstract = is_abstract;
  cloned->is_const = is_const;
  cloned->is_exported = is_exported;
  cloned->access = access;

  // Clone type parameters
  for (const auto& type_param : type_parameters) {
    cloned->type_parameters.emplace_back(std::unique_ptr<TypeParameterNode>(
        static_cast<TypeParameterNode*>(type_param->clone().release())));
  }

  // Clone constraints
  for (const auto& constraint : constraints) {
    cloned->constraints.emplace_back(std::unique_ptr<ConstraintNode>(
        static_cast<ConstraintNode*>(constraint->clone().release())));
  }

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// CLASS DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> ClassDeclNode::clone() const {
  auto cloned = std::make_unique<ClassDeclNode>(name, position);

  // Copy base classes
  cloned->base_classes = base_classes;
  cloned->implemented_interfaces = implemented_interfaces;

  // Clone members
  for (const auto& member : members) {
    cloned->members.emplace_back(std::unique_ptr<Declaration>(
        static_cast<Declaration*>(member->clone().release())));
  }

  // Copy modifiers
  cloned->is_abstract = is_abstract;
  cloned->is_final = is_final;
  cloned->is_static = is_static;
  cloned->is_exported = is_exported;
  cloned->access = access;

  // Clone type parameters
  for (const auto& type_param : type_parameters) {
    cloned->type_parameters.emplace_back(std::unique_ptr<TypeParameterNode>(
        static_cast<TypeParameterNode*>(type_param->clone().release())));
  }

  // Clone constraints
  for (const auto& constraint : constraints) {
    cloned->constraints.emplace_back(std::unique_ptr<ConstraintNode>(
        static_cast<ConstraintNode*>(constraint->clone().release())));
  }

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// STRUCT DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> StructDeclNode::clone() const {
  auto cloned = std::make_unique<StructDeclNode>(name, position);

  // Copy base structs
  cloned->base_structs = base_structs;

  // Clone members
  for (const auto& member : members) {
    cloned->members.emplace_back(std::unique_ptr<Declaration>(
        static_cast<Declaration*>(member->clone().release())));
  }

  // Copy modifiers
  cloned->is_packed = is_packed;
  cloned->is_exported = is_exported;

  // Clone type parameters
  for (const auto& type_param : type_parameters) {
    cloned->type_parameters.emplace_back(std::unique_ptr<TypeParameterNode>(
        static_cast<TypeParameterNode*>(type_param->clone().release())));
  }

  // Clone constraints
  for (const auto& constraint : constraints) {
    cloned->constraints.emplace_back(std::unique_ptr<ConstraintNode>(
        static_cast<ConstraintNode*>(constraint->clone().release())));
  }

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// INTERFACE DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> InterfaceDeclNode::clone() const {
  auto cloned = std::make_unique<InterfaceDeclNode>(name, position);

  // Copy extended interfaces
  cloned->extended_interfaces = extended_interfaces;

  // Clone members
  for (const auto& member : members) {
    cloned->members.emplace_back(std::unique_ptr<Declaration>(
        static_cast<Declaration*>(member->clone().release())));
  }

  // Copy modifiers
  cloned->is_exported = is_exported;

  // Clone type parameters
  for (const auto& type_param : type_parameters) {
    cloned->type_parameters.emplace_back(std::unique_ptr<TypeParameterNode>(
        static_cast<TypeParameterNode*>(type_param->clone().release())));
  }

  // Clone constraints
  for (const auto& constraint : constraints) {
    cloned->constraints.emplace_back(std::unique_ptr<ConstraintNode>(
        static_cast<ConstraintNode*>(constraint->clone().release())));
  }

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// ENUM DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> EnumDeclNode::clone() const {
  auto cloned = std::make_unique<EnumDeclNode>(name, position);

  // Clone variants
  for (const auto& variant : variants) {
    EnumVariant cloned_variant(variant.name);

    if (variant.value) {
      cloned_variant.value = std::unique_ptr<Expression>(
          static_cast<Expression*>((*variant.value)->clone().release()));
    }

    // Clone associated types
    for (const auto& assoc_type : variant.associated_types) {
      cloned_variant.associated_types.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(assoc_type->clone().release())));
    }

    // Clone parameters
    for (const auto& param : variant.parameters) {
      cloned_variant.parameters.emplace_back(std::unique_ptr<ParameterNode>(
          static_cast<ParameterNode*>(param->clone().release())));
    }

    cloned->variants.push_back(std::move(cloned_variant));
  }

  // Clone underlying type
  if (underlying_type) {
    cloned->underlying_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(underlying_type->clone().release()));
  }

  // Copy modifiers
  cloned->is_class = is_class;
  cloned->is_exported = is_exported;

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// TRAIT DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> TraitDeclNode::clone() const {
  auto cloned = std::make_unique<TraitDeclNode>(name, position);

  // Copy super traits
  cloned->super_traits = super_traits;

  // Clone members
  for (const auto& member : members) {
    cloned->members.emplace_back(std::unique_ptr<Declaration>(
        static_cast<Declaration*>(member->clone().release())));
  }

  // Copy modifiers
  cloned->is_exported = is_exported;

  // Clone type parameters
  for (const auto& type_param : type_parameters) {
    cloned->type_parameters.emplace_back(std::unique_ptr<TypeParameterNode>(
        static_cast<TypeParameterNode*>(type_param->clone().release())));
  }

  // Clone constraints
  for (const auto& constraint : constraints) {
    cloned->constraints.emplace_back(std::unique_ptr<ConstraintNode>(
        static_cast<ConstraintNode*>(constraint->clone().release())));
  }

  // Clone decorators
  for (const auto& decorator : decorators) {
    cloned->decorators.emplace_back(std::unique_ptr<DecoratorNode>(
        static_cast<DecoratorNode*>(decorator->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// IMPL DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> ImplDeclNode::clone() const {
  auto cloned = std::make_unique<ImplDeclNode>(
      std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(target_type->clone().release())),
      position);

  // Clone trait type
  if (trait_type) {
    cloned->trait_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>((*trait_type)->clone().release()));
  }

  // Clone members
  for (const auto& member : members) {
    cloned->members.emplace_back(std::unique_ptr<Declaration>(
        static_cast<Declaration*>(member->clone().release())));
  }

  // Clone type parameters
  for (const auto& type_param : type_parameters) {
    cloned->type_parameters.emplace_back(std::unique_ptr<TypeParameterNode>(
        static_cast<TypeParameterNode*>(type_param->clone().release())));
  }

  // Clone constraints
  for (const auto& constraint : constraints) {
    cloned->constraints.emplace_back(std::unique_ptr<ConstraintNode>(
        static_cast<ConstraintNode*>(constraint->clone().release())));
  }

  // Clone attributes
  for (const auto& attribute : attributes) {
    cloned->attributes.emplace_back(std::unique_ptr<AttributeNode>(
        static_cast<AttributeNode*>(attribute->clone().release())));
  }

  return cloned;
}

// EXPORT DECLARATION CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> ExportDeclNode::clone() const {
  auto cloned = std::make_unique<ExportDeclNode>(position);

  // Clone declaration
  if (declaration) {
    cloned->declaration = std::unique_ptr<Declaration>(
        static_cast<Declaration*>(declaration->clone().release()));
  }

  // Copy specifiers and module path
  cloned->specifiers = specifiers;
  cloned->module_path = module_path;
  cloned->is_default_export = is_default_export;
  cloned->is_namespace_export = is_namespace_export;

  return cloned;
}

// TYPE PARAMETER CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> TypeParameterNode::clone() const {
  auto cloned = std::make_unique<TypeParameterNode>(name, position);

  // Clone bounds
  for (const auto& bound : bounds) {
    cloned->bounds.emplace_back(std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(bound->clone().release())));
  }

  // Clone default type
  if (default_type) {
    cloned->default_type = std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>((*default_type)->clone().release()));
  }

  cloned->is_variadic = is_variadic;

  return cloned;
}

// CONSTRAINT CLONE IMPLEMENTATION

std::unique_ptr<ASTNode> ConstraintNode::clone() const {
  auto cloned = std::make_unique<ConstraintNode>(type_parameter, position);

  // Clone required traits
  for (const auto& trait : required_traits) {
    cloned->required_traits.emplace_back(std::unique_ptr<TypeNode>(
        static_cast<TypeNode*>(trait->clone().release())));
  }

  return cloned;
}

}  // namespace sivert::ast
