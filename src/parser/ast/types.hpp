#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "ast.hpp"
#include "expressions.hpp"

namespace sivert::ast {

// ===== TYPE NODES =====

// Simple type reference (e.g., int, string, MyClass)
class SimpleTypeNode : public TypeNode {
 public:
  std::string name;
  bool is_primitive;

  SimpleTypeNode(std::string n, Position pos = Position{},
                 bool primitive = false)
      : TypeNode(NodeType::SIMPLE_TYPE, pos),
        name(std::move(n)),
        is_primitive(primitive) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "SimpleType(" + name + (is_primitive ? ", primitive" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    return std::make_unique<SimpleTypeNode>(name, position, is_primitive);
  }
};

// Array type (e.g., int[], string[10])
class ArrayTypeNode : public TypeNode {
 public:
  TypeNodePtr element_type;
  ExpressionPtr size;  // optional size for fixed-size arrays
  bool is_slice;       // true for dynamic arrays, false for fixed-size

  ArrayTypeNode(TypeNodePtr elem_type, Position pos = Position{})
      : TypeNode(NodeType::ARRAY_TYPE, pos),
        element_type(std::move(elem_type)),
        is_slice(true) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ArrayType(" + (element_type ? element_type->to_string() : "?") +
           (is_slice ? "[]" : "[size]") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<ArrayTypeNode>(
        element_type ? std::unique_ptr<TypeNode>(static_cast<TypeNode*>(
                           element_type->clone().release()))
                     : nullptr,
        position);
    if (size) {
      cloned->size = std::unique_ptr<Expression>(
          static_cast<Expression*>(size->clone().release()));
    }
    cloned->is_slice = is_slice;
    return std::move(cloned);
  }
};

// Tuple type (e.g., (int, string, bool))
class TupleTypeNode : public TypeNode {
 public:
  std::vector<TypeNodePtr> element_types;

  TupleTypeNode(Position pos = Position{})
      : TypeNode(NodeType::TUPLE_TYPE, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "TupleType(" + std::to_string(element_types.size()) + " elements)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<TupleTypeNode>(position);
    for (const auto& elem : element_types) {
      cloned->element_types.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(elem->clone().release())));
    }
    return std::move(cloned);
  }
};

// Union type (e.g., int | string | null)
class UnionTypeNode : public TypeNode {
 public:
  std::vector<TypeNodePtr> types;

  UnionTypeNode(Position pos = Position{})
      : TypeNode(NodeType::UNION_TYPE, pos) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "UnionType(" + std::to_string(types.size()) + " types)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<UnionTypeNode>(position);
    for (const auto& type : types) {
      cloned->types.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(type->clone().release())));
    }
    return std::move(cloned);
  }
};

// Function type (e.g., (int, string) => bool)
class FunctionTypeNode : public TypeNode {
 public:
  std::vector<TypeNodePtr> parameter_types;
  TypeNodePtr return_type;
  bool is_async;

  FunctionTypeNode(Position pos = Position{})
      : TypeNode(NodeType::FUNCTION_TYPE, pos), is_async(false) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "FunctionType(" + std::to_string(parameter_types.size()) +
           " params" + (is_async ? ", async" : "") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<FunctionTypeNode>(position);

    for (const auto& param : parameter_types) {
      cloned->parameter_types.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(param->clone().release())));
    }

    if (return_type) {
      cloned->return_type = std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(return_type->clone().release()));
    }

    cloned->is_async = is_async;
    return std::move(cloned);
  }
};

// Generic type (e.g., Array<T>, Map<K, V>)
class GenericTypeNode : public TypeNode {
 public:
  std::string name;
  std::vector<TypeNodePtr> type_arguments;

  GenericTypeNode(std::string n, Position pos = Position{})
      : TypeNode(NodeType::GENERIC_TYPE, pos), name(std::move(n)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "GenericType(" + name + "<" + std::to_string(type_arguments.size()) +
           " args>";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<GenericTypeNode>(name, position);

    for (const auto& arg : type_arguments) {
      cloned->type_arguments.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(arg->clone().release())));
    }

    return std::move(cloned);
  }
};

// Optional type (e.g., int?, string?)
class OptionalTypeNode : public TypeNode {
 public:
  TypeNodePtr base_type;

  OptionalTypeNode(TypeNodePtr base, Position pos = Position{})
      : TypeNode(NodeType::OPTIONAL_TYPE, pos), base_type(std::move(base)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "OptionalType(" + (base_type ? base_type->to_string() : "?") + "?)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned_base =
        base_type ? std::unique_ptr<TypeNode>(
                        static_cast<TypeNode*>(base_type->clone().release()))
                  : nullptr;
    return std::make_unique<OptionalTypeNode>(std::move(cloned_base), position);
  }
};

// Reference type (e.g., &T, &mut T)
class ReferenceTypeNode : public TypeNode {
 public:
  TypeNodePtr referenced_type;
  bool is_mutable;

  ReferenceTypeNode(TypeNodePtr ref, bool is_mut, Position pos = Position{})
      : TypeNode(NodeType::REFERENCE_TYPE, pos),
        referenced_type(std::move(ref)),
        is_mutable(is_mut) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return std::string("ReferenceType(") + (is_mutable ? "&mut " : "&") +
           (referenced_type ? referenced_type->to_string() : "?") + ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned_ref =
        referenced_type ? std::unique_ptr<TypeNode>(static_cast<TypeNode*>(
                             referenced_type->clone().release()))
                       : nullptr;
    return std::make_unique<ReferenceTypeNode>(std::move(cloned_ref),
                                               is_mutable, position);
  }
};

// Type reference node (for referencing named types)
class TypeReferenceNode : public TypeNode {
 public:
  std::string name;
  std::vector<TypeNodePtr> type_arguments;  // for generic instantiation

  TypeReferenceNode(std::string n, Position pos = Position{})
      : TypeNode(NodeType::TYPE_REFERENCE, pos), name(std::move(n)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "TypeReference(" + name +
           (type_arguments.empty()
                ? ""
                : "<" + std::to_string(type_arguments.size()) + " args>") +
           ")";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<TypeReferenceNode>(name, position);

    for (const auto& arg : type_arguments) {
      cloned->type_arguments.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(arg->clone().release())));
    }

    return std::move(cloned);
  }
};

// Result type (e.g., Result<int, string>)
class ResultTypeNode : public TypeNode {
 public:
  TypeNodePtr ok_type;
  TypeNodePtr error_type;

  ResultTypeNode(TypeNodePtr ok, TypeNodePtr error, Position pos = Position{})
      : TypeNode(NodeType::RESULT_TYPE, pos),
        ok_type(std::move(ok)),
        error_type(std::move(error)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "ResultType<" + (ok_type ? ok_type->to_string() : "?") + ", " +
           (error_type ? error_type->to_string() : "?") + ">";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned_ok =
        ok_type ? std::unique_ptr<TypeNode>(
                      static_cast<TypeNode*>(ok_type->clone().release()))
                : nullptr;
    auto cloned_error =
        error_type ? std::unique_ptr<TypeNode>(
                         static_cast<TypeNode*>(error_type->clone().release()))
                   : nullptr;
    return std::make_unique<ResultTypeNode>(std::move(cloned_ok),
                                           std::move(cloned_error), position);
  }
};

// ===== ENUM VARIANT NODE =====

// Enum variant node for parsing (wraps the EnumVariant struct)
class EnumVariantNode : public ASTNode {
 public:
  std::string name;
  std::vector<TypeNodePtr> parameters;  // for tuple-style variants
  std::optional<ExpressionPtr> value;   // for C-style enum values

  EnumVariantNode(std::string n, Position pos = Position{})
      : ASTNode(NodeType::ENUM_VARIANT, pos), name(std::move(n)) {}

  void accept(ASTVisitor& visitor) override { visitor.visit(*this); }
  void accept(ASTVisitor& visitor) const override { visitor.visit(*this); }

  std::string to_string() const override {
    return "EnumVariant(" + name + ", " + std::to_string(parameters.size()) +
           " params)";
  }

  std::unique_ptr<ASTNode> clone() const override {
    auto cloned = std::make_unique<EnumVariantNode>(name, position);

    for (const auto& param : parameters) {
      cloned->parameters.emplace_back(std::unique_ptr<TypeNode>(
          static_cast<TypeNode*>(param->clone().release())));
    }

    if (value) {
      cloned->value = std::unique_ptr<Expression>(
          static_cast<Expression*>((*value)->clone().release()));
    }

    return std::move(cloned);
  }
};

}  // namespace sivert::ast
