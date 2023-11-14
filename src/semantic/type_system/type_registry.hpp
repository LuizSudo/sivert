#pragma once
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../../parser/ast/ast.hpp"  // For Position type

namespace sivert::semantic::types {

enum class TypeKind {
  PRIMITIVE,
  ARRAY,
  FUNCTION,
  CLASS,
  INTERFACE,
  TRAIT,
  ENUM,
  OPTIONAL,
  REFERENCE,
  TUPLE,
  UNION,
  GENERIC,
  UNKNOWN
};

class Type {
 public:
  TypeKind kind{TypeKind::UNKNOWN};
  std::string name;

  explicit Type(TypeKind k, std::string n) : kind(k), name(std::move(n)) {}
  virtual ~Type() = default;

  virtual bool is_compatible_with(const Type& other) const;
  virtual std::string to_string() const { return name; }
  virtual std::unique_ptr<Type> clone() const;

  bool is_numeric() const;
  bool is_integer() const;
  bool is_floating() const;
};

class PrimitiveType : public Type {
 public:
  explicit PrimitiveType(std::string n)
      : Type(TypeKind::PRIMITIVE, std::move(n)) {}

  std::unique_ptr<Type> clone() const override {
    return std::make_unique<PrimitiveType>(name);
  }
};

class ArrayType : public Type {
 public:
  std::shared_ptr<Type> element;
  std::optional<size_t> size;  // fixed-size arrays

  explicit ArrayType(std::shared_ptr<Type> elem,
                     std::optional<size_t> sz = std::nullopt)
      : Type(TypeKind::ARRAY, elem->to_string() + "[]"),
        element(std::move(elem)),
        size(sz) {}

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;
};

class FunctionType : public Type {
 public:
  std::vector<std::shared_ptr<Type>> parameters;
  std::shared_ptr<Type> return_type;
  bool is_async{false};
  bool is_variadic{false};

  FunctionType(std::vector<std::shared_ptr<Type>> params,
               std::shared_ptr<Type> ret)
      : Type(TypeKind::FUNCTION, "function"),
        parameters(std::move(params)),
        return_type(std::move(ret)) {}

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;
};

class OptionalType : public Type {
 public:
  std::shared_ptr<Type> base_type;

  explicit OptionalType(std::shared_ptr<Type> base)
      : Type(TypeKind::OPTIONAL, base->to_string() + "?"),
        base_type(std::move(base)) {}

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;
};

class TupleType : public Type {
 public:
  std::vector<std::shared_ptr<Type>> elements;

  explicit TupleType(std::vector<std::shared_ptr<Type>> elems);

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;
};

class UnionType : public Type {
 public:
  std::vector<std::shared_ptr<Type>> types;

  explicit UnionType(std::vector<std::shared_ptr<Type>> ts);

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;
};

// Type constraint system for generics
struct TypeConstraint {
  enum class ConstraintKind {
    TRAIT_BOUND,     // T: Display
    LIFETIME_BOUND,  // T: 'static
    EQUALITY,        // T = String
    SUPER_TRAIT,     // T: Clone + Debug
    WHERE_CLAUSE,    // where T: Clone
    HRTB             // for<'a> F: Fn(&'a str) -> &'a str
  };

  ConstraintKind kind;
  std::string parameter_name;
  std::shared_ptr<Type> bound_type;
  std::vector<std::shared_ptr<Type>> additional_bounds;  // For multiple bounds

  // HRTB-specific information
  std::vector<std::string> lifetime_parameters;  // for<'a, 'b>
  bool is_higher_ranked{false};
  std::string hrtb_signature;  // Original HRTB signature for diagnostics

  TypeConstraint(ConstraintKind k, std::string param,
                 std::shared_ptr<Type> bound)
      : kind(k),
        parameter_name(std::move(param)),
        bound_type(std::move(bound)) {}

  // Constructor for HRTB constraints
  TypeConstraint(ConstraintKind k, std::string param,
                 std::shared_ptr<Type> bound,
                 std::vector<std::string> lifetimes, std::string signature)
      : kind(k),
        parameter_name(std::move(param)),
        bound_type(std::move(bound)),
        lifetime_parameters(std::move(lifetimes)),
        is_higher_ranked(true),
        hrtb_signature(std::move(signature)) {}
};

class GenericType : public Type {
 public:
  std::string base_name;
  std::vector<std::shared_ptr<Type>> type_arguments;

  // Constraint tracking for generic parameters
  std::vector<TypeConstraint> constraints;
  std::shared_ptr<Type> default_type;
  bool has_default{false};

  GenericType(std::string base, std::vector<std::shared_ptr<Type>> args);

  // Constraint management
  void add_trait_bound(const std::string& param_name,
                       std::shared_ptr<Type> trait_type);
  void add_equality_constraint(const std::string& param_name,
                               std::shared_ptr<Type> equal_type);
  void add_multiple_bounds(const std::string& param_name,
                           const std::vector<std::shared_ptr<Type>>& bounds);
  void add_hrtb_constraint(const std::string& param_name,
                           std::shared_ptr<Type> trait_type,
                           const std::vector<std::string>& lifetimes,
                           const std::string& signature);
  void set_default_type(std::shared_ptr<Type> default_type);

  // Constraint checking
  bool satisfies_constraints(const std::string& param_name,
                             std::shared_ptr<Type> concrete_type) const;
  std::vector<TypeConstraint> get_constraints_for_parameter(
      const std::string& param_name) const;
  bool has_constraint(const std::string& param_name,
                      TypeConstraint::ConstraintKind kind) const;

  // Validation
  bool validate_type_arguments() const;
  std::vector<std::string> get_constraint_violations() const;

  // Advanced constraint validation
  bool validate_lifetime_constraint(const TypeConstraint& constraint,
                                    std::shared_ptr<Type> concrete_type) const;
  bool validate_where_clause_constraint(
      const TypeConstraint& constraint,
      std::shared_ptr<Type> concrete_type) const;
  bool validate_hrtb_constraint(const TypeConstraint& constraint,
                                std::shared_ptr<Type> concrete_type) const;

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;
};

// Forward declarations for member management
struct ClassMember {
  enum class MemberKind { FIELD, METHOD, CONSTRUCTOR, DESTRUCTOR };

  MemberKind kind;
  std::string name;
  std::shared_ptr<Type> type;
  bool is_public{true};
  bool is_static{false};
  bool is_virtual{false};
  bool is_abstract{false};

  ClassMember(MemberKind k, std::string n, std::shared_ptr<Type> t)
      : kind(k), name(std::move(n)), type(std::move(t)) {}
};

class ClassType : public Type {
 public:
  std::vector<std::string> base_classes;
  std::vector<std::string> interfaces;
  std::vector<std::shared_ptr<Type>> type_parameters;

  // Member management
  std::vector<ClassMember> fields;
  std::vector<ClassMember> methods;
  std::vector<ClassMember> constructors;
  std::unordered_map<std::string, size_t> member_index;  // name -> index lookup

  bool is_abstract{false};
  bool is_final{false};

  explicit ClassType(std::string n) : Type(TypeKind::CLASS, std::move(n)) {}

  // Member management methods
  bool add_field(const std::string& field_name,
                 std::shared_ptr<Type> field_type, bool is_public = true,
                 bool is_static = false);
  bool add_method(const std::string& method_name,
                  std::shared_ptr<FunctionType> method_type,
                  bool is_public = true, bool is_static = false,
                  bool is_virtual = false);
  bool add_constructor(std::shared_ptr<FunctionType> constructor_type,
                       bool is_public = true);

  ClassMember* find_member(const std::string& name);
  const ClassMember* find_member(const std::string& name) const;

  std::vector<ClassMember*> get_fields();
  std::vector<ClassMember*> get_methods();
  std::vector<ClassMember*> get_constructors();

  bool has_default_constructor() const;
  bool is_instantiable() const;

  // Inheritance and compatibility checking
  bool is_subclass_of(const std::string& class_name) const;
  bool implements_interface(const std::string& interface_name) const;
  bool has_structural_compatibility(const ClassType& other) const;
  bool has_generic_compatibility(const ClassType& other) const;

  // Transitive inheritance helpers
  bool check_transitive_inheritance(
      const std::string& target_class,
      std::unordered_set<std::string> visited) const;
  bool check_base_class_inheritance(
      const std::string& base_class_name, const std::string& target_class,
      std::unordered_set<std::string> visited) const;
  bool check_interface_inheritance(
      const std::string& interface_name, const std::string& target_interface,
      std::unordered_set<std::string> visited) const;

  bool is_compatible_with(const Type& other) const override;
  std::unique_ptr<Type> clone() const override;
};

class EnumType : public Type {
 public:
  std::vector<std::string> variants;
  std::unordered_map<std::string, size_t>
      variant_index;     // name -> index lookup
  bool is_flags{false};  // bitfield enum

  EnumType(std::string n, std::vector<std::string> vars)
      : Type(TypeKind::ENUM, std::move(n)), variants(std::move(vars)) {
    // Build variant index for fast lookup
    for (size_t i = 0; i < variants.size(); ++i) {
      variant_index[variants[i]] = i;
    }
  }

  bool has_variant(const std::string& variant_name) const {
    return variant_index.find(variant_name) != variant_index.end();
  }

  size_t get_variant_index(const std::string& variant_name) const {
    auto it = variant_index.find(variant_name);
    return it != variant_index.end() ? it->second : SIZE_MAX;
  }

  bool is_compatible_with(const Type& other) const override;
  std::unique_ptr<Type> clone() const override;
};

class TraitType : public Type {
 public:
  std::vector<std::string> super_traits;
  std::vector<std::shared_ptr<Type>> type_parameters;

  // Associated type tracking with defaults
  struct AssociatedType {
    std::string name;
    std::shared_ptr<Type> type;
    std::shared_ptr<Type> default_type;  // nullptr if no default
    bool has_default{false};
    bool is_required{true};  // false if has default
    Position declaration_position;

    AssociatedType(std::string n, std::shared_ptr<Type> t,
                   Position pos = Position{})
        : name(std::move(n)), type(std::move(t)), declaration_position(pos) {}
  };

  // Trait members (method signatures, associated types, constants)
  std::vector<ClassMember> required_methods;
  std::vector<ClassMember> default_methods;
  std::vector<AssociatedType>
      associated_types;  // Enhanced associated type tracking
  std::vector<ClassMember> constants;
  std::unordered_map<std::string, size_t> member_index;

  // Trait properties
  bool is_object_safe{true};    // Can be used as trait object
  bool is_auto_trait{false};    // Automatically implemented (like Send, Sync)
  bool is_marker_trait{false};  // No methods, just a marker

  // Cached object safety violations for detailed reporting
  mutable std::vector<std::string> cached_violations;

  explicit TraitType(std::string n) : Type(TypeKind::TRAIT, std::move(n)) {}

  // Trait member management
  bool add_required_method(const std::string& method_name,
                           std::shared_ptr<FunctionType> method_type);
  bool add_default_method(const std::string& method_name,
                          std::shared_ptr<FunctionType> method_type);
  bool add_associated_type(const std::string& type_name,
                           std::shared_ptr<Type> type,
                           std::shared_ptr<Type> default_type = nullptr,
                           Position pos = Position{});
  bool add_constant(const std::string& const_name,
                    std::shared_ptr<Type> const_type);

  ClassMember* find_member(const std::string& name);
  const ClassMember* find_member(const std::string& name) const;

  // Enhanced associated type management
  AssociatedType* find_associated_type(const std::string& name);
  const AssociatedType* find_associated_type(const std::string& name) const;
  bool has_associated_type_with_default(const std::string& name) const;
  std::vector<AssociatedType*> get_required_associated_types();
  std::vector<AssociatedType*> get_associated_types_with_defaults();

  std::vector<ClassMember*> get_required_methods();
  std::vector<ClassMember*> get_default_methods();
  std::vector<AssociatedType*> get_all_associated_types();
  std::vector<ClassMember*> get_constants();

  bool is_super_trait_of(const TraitType& other) const;
  bool has_required_method(const std::string& method_name) const;
  bool is_implemented_by(const Type& type) const;

  // Trait implementation checking helpers
  bool check_builtin_trait_implementation(const Type& type) const;
  bool check_explicit_trait_implementation(const Type& type) const;
  bool check_auto_trait_implementation(const Type& type) const;
  bool check_structural_trait_implementation(const Type& type) const;
  bool check_trait_inheritance_implementation(const Type& type) const;

  // Object safety checking
  bool check_object_safety() const;
  std::vector<std::string> get_object_safety_violations() const;

  bool is_compatible_with(const Type& other) const override;
  std::unique_ptr<Type> clone() const override;
};

// Type qualifiers
enum class TypeQualifier {
  NONE = 0,
  CONST = 1 << 0,     // const qualifier
  MUTABLE = 1 << 1,   // mut qualifier (Rust-style)
  VOLATILE = 1 << 2,  // volatile qualifier
  RESTRICT = 1 << 3   // restrict qualifier (C-style)
};

inline TypeQualifier operator|(TypeQualifier a, TypeQualifier b) {
  return static_cast<TypeQualifier>(static_cast<int>(a) | static_cast<int>(b));
}

inline TypeQualifier operator&(TypeQualifier a, TypeQualifier b) {
  return static_cast<TypeQualifier>(static_cast<int>(a) & static_cast<int>(b));
}

inline bool has_qualifier(TypeQualifier qualifiers, TypeQualifier check) {
  return (static_cast<int>(qualifiers) & static_cast<int>(check)) != 0;
}

// Qualified type with const/mut/volatile qualifiers
class QualifiedType : public Type {
 public:
  std::shared_ptr<Type> base_type;
  TypeQualifier qualifiers;

  explicit QualifiedType(std::shared_ptr<Type> base,
                         TypeQualifier quals = TypeQualifier::NONE)
      : Type(base->kind, build_qualified_name(base, quals)),
        base_type(std::move(base)),
        qualifiers(quals) {}

  bool is_const() const {
    return has_qualifier(qualifiers, TypeQualifier::CONST);
  }
  bool is_mutable() const {
    return has_qualifier(qualifiers, TypeQualifier::MUTABLE);
  }
  bool is_volatile() const {
    return has_qualifier(qualifiers, TypeQualifier::VOLATILE);
  }
  bool is_restrict() const {
    return has_qualifier(qualifiers, TypeQualifier::RESTRICT);
  }

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;

 private:
  static std::string build_qualified_name(const std::shared_ptr<Type>& base,
                                          TypeQualifier quals) {
    std::string name;
    if (has_qualifier(quals, TypeQualifier::CONST))
      name += "const ";
    if (has_qualifier(quals, TypeQualifier::VOLATILE))
      name += "volatile ";
    if (has_qualifier(quals, TypeQualifier::RESTRICT))
      name += "restrict ";
    name += base->name;
    if (has_qualifier(quals, TypeQualifier::MUTABLE))
      name = "mut " + name;
    return name;
  }
};

// Reference type with mutability tracking
class ReferenceType : public Type {
 public:
  std::shared_ptr<Type> referenced_type;
  bool is_mutable_ref;

  explicit ReferenceType(std::shared_ptr<Type> ref, bool is_mut = false)
      : Type(TypeKind::REFERENCE, build_reference_name(ref, is_mut)),
        referenced_type(std::move(ref)),
        is_mutable_ref(is_mut) {}

  bool is_compatible_with(const Type& other) const override;
  std::string to_string() const override;
  std::unique_ptr<Type> clone() const override;

 private:
  static std::string build_reference_name(const std::shared_ptr<Type>& ref,
                                          bool is_mut) {
    return is_mut ? ("&mut " + ref->name) : ("&" + ref->name);
  }
};

class TypeRegistry {
  std::unordered_map<std::string, std::shared_ptr<Type>> types_;
  std::unordered_map<std::string, std::shared_ptr<Type>> aliases_;

 public:
  TypeRegistry();

  std::shared_ptr<Type> get(const std::string& name) const;
  void register_type(const std::string& name, std::shared_ptr<Type> type);
  void register_alias(const std::string& alias, const std::string& target);

  // Built-in types
  std::shared_ptr<Type> int_type() const;
  std::shared_ptr<Type> float_type() const;
  std::shared_ptr<Type> double_type() const;
  std::shared_ptr<Type> bool_type() const;
  std::shared_ptr<Type> char_type() const;
  std::shared_ptr<Type> string_type() const;
  std::shared_ptr<Type> void_type() const;

  // Type constructors
  std::shared_ptr<ArrayType> make_array(
      std::shared_ptr<Type> element, std::optional<size_t> size = std::nullopt);
  std::shared_ptr<OptionalType> make_optional(std::shared_ptr<Type> base);
  std::shared_ptr<FunctionType> make_function(
      const std::vector<std::shared_ptr<Type>>& params,
      std::shared_ptr<Type> return_type);
  std::shared_ptr<TupleType> make_tuple(
      const std::vector<std::shared_ptr<Type>>& elements);
  std::shared_ptr<UnionType> make_union(
      const std::vector<std::shared_ptr<Type>>& types);
  std::shared_ptr<GenericType> make_generic(
      const std::string& base_name,
      const std::vector<std::shared_ptr<Type>>& args);

  std::shared_ptr<QualifiedType> make_const(std::shared_ptr<Type> base);
  std::shared_ptr<QualifiedType> make_qualified(std::shared_ptr<Type> base,
                                                TypeQualifier qualifiers);

  std::shared_ptr<ReferenceType> make_reference(std::shared_ptr<Type> base,
                                                bool is_mutable = false);
  std::shared_ptr<ReferenceType> make_immutable_reference(
      std::shared_ptr<Type> base);
  std::shared_ptr<ReferenceType> make_mutable_reference(
      std::shared_ptr<Type> base);

  // Type compatibility and conversion
  bool are_compatible(const Type& a, const Type& b) const;
  std::shared_ptr<Type> common_type(const Type& a, const Type& b) const;
  bool can_convert(const Type& from, const Type& to) const;

  // Compatibility methods for codegen
  std::shared_ptr<Type> lookup(const std::string& name) {
    return get(name);
  }

  const std::shared_ptr<Type> lookup(const std::string& name) const {
    return get(name);
  }

  std::shared_ptr<Type> get_type(const std::string& name) {
    return get(name);
  }

  const std::shared_ptr<Type> get_type(const std::string& name) const {
    return get(name);
  }

  // Introspection helpers
  std::vector<std::string> get_all_type_names() const;
};

}  // namespace sivert::semantic::types
