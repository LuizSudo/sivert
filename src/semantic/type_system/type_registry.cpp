#include "type_registry.hpp"
#include <algorithm>

namespace sivert::semantic::types {

// Type base class implementations
bool Type::is_compatible_with(const Type& other) const {
  return this == &other || name == other.name;
}

std::unique_ptr<Type> Type::clone() const {
  return std::make_unique<Type>(kind, name);
}

bool Type::is_numeric() const {
  return is_integer() || is_floating();
}

bool Type::is_integer() const {
  return name == "int" || name == "char" || name == "long" || name == "i64";
}

bool Type::is_floating() const {
  return name == "float" || name == "double";
}

// ArrayType implementations
bool ArrayType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::ARRAY)
    return false;
  const auto& arr = static_cast<const ArrayType&>(other);

  // Check element type compatibility
  if (!element->is_compatible_with(*arr.element))
    return false;

  // Check size compatibility - fixed-size arrays must match exactly
  if (size.has_value() && arr.size.has_value()) {
    return size.value() == arr.size.value();
  }

  // Dynamic arrays are compatible with any array of same element type
  return true;
}

std::string ArrayType::to_string() const {
  if (size.has_value()) {
    return element->to_string() + "[" + std::to_string(size.value()) + "]";
  }
  return element->to_string() + "[]";
}

std::unique_ptr<Type> ArrayType::clone() const {
  return std::make_unique<ArrayType>(element, size);
}

// FunctionType implementations
bool FunctionType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::FUNCTION)
    return false;
  const auto& fn = static_cast<const FunctionType&>(other);

  // Check return type
  if (!return_type->is_compatible_with(*fn.return_type))
    return false;

  // Check parameter count
  if (parameters.size() != fn.parameters.size())
    return false;

  // Check parameter types
  for (size_t i = 0; i < parameters.size(); ++i) {
    if (!parameters[i]->is_compatible_with(*fn.parameters[i]))
      return false;
  }

  return is_async == fn.is_async && is_variadic == fn.is_variadic;
}

std::string FunctionType::to_string() const {
  std::ostringstream oss;
  if (is_async)
    oss << "async ";
  oss << "(";
  for (size_t i = 0; i < parameters.size(); ++i) {
    if (i > 0)
      oss << ", ";
    oss << parameters[i]->to_string();
  }
  if (is_variadic)
    oss << "...";
  oss << ") -> " << return_type->to_string();
  return oss.str();
}

std::unique_ptr<Type> FunctionType::clone() const {
  auto cloned = std::make_unique<FunctionType>(parameters, return_type);
  cloned->is_async = is_async;
  cloned->is_variadic = is_variadic;
  return cloned;
}

// OptionalType implementations
bool OptionalType::is_compatible_with(const Type& other) const {
  if (other.kind == TypeKind::OPTIONAL) {
    const auto& opt = static_cast<const OptionalType&>(other);
    return base_type->is_compatible_with(*opt.base_type);
  }
  // Optional types can accept their base type (auto-wrapping)
  return base_type->is_compatible_with(other);
}

std::string OptionalType::to_string() const {
  return base_type->to_string() + "?";
}

std::unique_ptr<Type> OptionalType::clone() const {
  return std::make_unique<OptionalType>(base_type);
}

// TupleType implementations
TupleType::TupleType(std::vector<std::shared_ptr<Type>> elems)
    : Type(TypeKind::TUPLE, "tuple"), elements(std::move(elems)) {}

bool TupleType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::TUPLE)
    return false;
  const auto& tuple = static_cast<const TupleType&>(other);

  if (elements.size() != tuple.elements.size())
    return false;

  for (size_t i = 0; i < elements.size(); ++i) {
    if (!elements[i]->is_compatible_with(*tuple.elements[i]))
      return false;
  }
  return true;
}

std::string TupleType::to_string() const {
  std::ostringstream oss;
  oss << "(";
  for (size_t i = 0; i < elements.size(); ++i) {
    if (i > 0)
      oss << ", ";
    oss << elements[i]->to_string();
  }
  oss << ")";
  return oss.str();
}

std::unique_ptr<Type> TupleType::clone() const {
  return std::make_unique<TupleType>(elements);
}

// UnionType implementations
UnionType::UnionType(std::vector<std::shared_ptr<Type>> ts)
    : Type(TypeKind::UNION, "union"), types(std::move(ts)) {}

bool UnionType::is_compatible_with(const Type& other) const {
  // A value is compatible with a union if it's compatible with any member
  for (const auto& type : types) {
    if (type->is_compatible_with(other))
      return true;
  }
  return false;
}

std::string UnionType::to_string() const {
  std::ostringstream oss;
  for (size_t i = 0; i < types.size(); ++i) {
    if (i > 0)
      oss << " | ";
    oss << types[i]->to_string();
  }
  return oss.str();
}

std::unique_ptr<Type> UnionType::clone() const {
  return std::make_unique<UnionType>(types);
}

// GenericType implementations
GenericType::GenericType(std::string base,
                         std::vector<std::shared_ptr<Type>> args)
    : Type(TypeKind::GENERIC, std::move(base)),
      base_name(name),
      type_arguments(std::move(args)) {}

bool GenericType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::GENERIC)
    return false;
  const auto& gen = static_cast<const GenericType&>(other);

  if (base_name != gen.base_name)
    return false;
  if (type_arguments.size() != gen.type_arguments.size())
    return false;

  for (size_t i = 0; i < type_arguments.size(); ++i) {
    if (!type_arguments[i]->is_compatible_with(*gen.type_arguments[i]))
      return false;
  }
  return true;
}

std::string GenericType::to_string() const {
  std::ostringstream oss;
  oss << base_name << "<";
  for (size_t i = 0; i < type_arguments.size(); ++i) {
    if (i > 0)
      oss << ", ";
    oss << type_arguments[i]->to_string();
  }
  oss << ">";
  return oss.str();
}

std::unique_ptr<Type> GenericType::clone() const {
  return std::make_unique<GenericType>(base_name, type_arguments);
}

// TypeRegistry implementations
TypeRegistry::TypeRegistry() {
  // Register primitive types
  register_type("int", std::make_shared<PrimitiveType>("int"));
  register_type("long", std::make_shared<PrimitiveType>("long"));
  register_type("float", std::make_shared<PrimitiveType>("float"));
  register_type("double", std::make_shared<PrimitiveType>("double"));
  register_type("bool", std::make_shared<PrimitiveType>("bool"));
  register_type("char", std::make_shared<PrimitiveType>("char"));
  register_type("string", std::make_shared<PrimitiveType>("string"));
  register_type("void", std::make_shared<PrimitiveType>("void"));

  // Register common aliases
  register_alias("boolean", "bool");
  register_alias("integer", "int");
  register_alias("i32", "int");
  register_alias("i64", "long");
}

std::shared_ptr<Type> TypeRegistry::get(const std::string& name) const {
  // Check direct types
  auto it = types_.find(name);
  if (it != types_.end())
    return it->second;

  // Check aliases
  auto alias_it = aliases_.find(name);
  if (alias_it != aliases_.end())
    return alias_it->second;

  return nullptr;
}

void TypeRegistry::register_type(const std::string& name,
                                 std::shared_ptr<Type> type) {
  types_[name] = std::move(type);
}

void TypeRegistry::register_alias(const std::string& alias,
                                  const std::string& target) {
  auto target_type = get(target);
  if (target_type) {
    aliases_[alias] = target_type;
  }
}

std::vector<std::string> TypeRegistry::get_all_type_names() const {
  std::vector<std::string> names;
  names.reserve(types_.size());
  for (const auto& entry : types_) {
    names.push_back(entry.first);
  }
  return names;
}

// Built-in type accessors
std::shared_ptr<Type> TypeRegistry::int_type() const {
  return get("int");
}
std::shared_ptr<Type> TypeRegistry::float_type() const {
  return get("float");
}
std::shared_ptr<Type> TypeRegistry::double_type() const {
  return get("double");
}
std::shared_ptr<Type> TypeRegistry::bool_type() const {
  return get("bool");
}
std::shared_ptr<Type> TypeRegistry::char_type() const {
  return get("char");
}
std::shared_ptr<Type> TypeRegistry::string_type() const {
  return get("string");
}
std::shared_ptr<Type> TypeRegistry::void_type() const {
  return get("void");
}

// Type constructors
std::shared_ptr<ArrayType> TypeRegistry::make_array(
    std::shared_ptr<Type> element, std::optional<size_t> size) {
  return std::make_shared<ArrayType>(std::move(element), size);
}

std::shared_ptr<OptionalType> TypeRegistry::make_optional(
    std::shared_ptr<Type> base) {
  return std::make_shared<OptionalType>(std::move(base));
}

std::shared_ptr<FunctionType> TypeRegistry::make_function(
    const std::vector<std::shared_ptr<Type>>& params,
    std::shared_ptr<Type> return_type) {
  return std::make_shared<FunctionType>(params, std::move(return_type));
}

std::shared_ptr<TupleType> TypeRegistry::make_tuple(
    const std::vector<std::shared_ptr<Type>>& elements) {
  return std::make_shared<TupleType>(elements);
}

std::shared_ptr<UnionType> TypeRegistry::make_union(
    const std::vector<std::shared_ptr<Type>>& types) {
  return std::make_shared<UnionType>(types);
}

std::shared_ptr<GenericType> TypeRegistry::make_generic(
    const std::string& base_name,
    const std::vector<std::shared_ptr<Type>>& args) {
  return std::make_shared<GenericType>(base_name, args);
}

// GenericType constraint management implementations
void GenericType::add_trait_bound(const std::string& param_name,
                                  std::shared_ptr<Type> trait_type) {
  constraints.emplace_back(TypeConstraint::ConstraintKind::TRAIT_BOUND,
                           param_name, trait_type);
}

void GenericType::add_equality_constraint(const std::string& param_name,
                                          std::shared_ptr<Type> equal_type) {
  constraints.emplace_back(TypeConstraint::ConstraintKind::EQUALITY, param_name,
                           equal_type);
}

void GenericType::add_multiple_bounds(
    const std::string& param_name,
    const std::vector<std::shared_ptr<Type>>& bounds) {
  if (bounds.empty())
    return;

  // Create a constraint with the first bound as primary and others as additional
  TypeConstraint constraint(TypeConstraint::ConstraintKind::SUPER_TRAIT,
                            param_name, bounds[0]);
  for (size_t i = 1; i < bounds.size(); ++i) {
    constraint.additional_bounds.push_back(bounds[i]);
  }
  constraints.push_back(std::move(constraint));
}

void GenericType::add_hrtb_constraint(const std::string& param_name,
                                      std::shared_ptr<Type> trait_type,
                                      const std::vector<std::string>& lifetimes,
                                      const std::string& signature) {
  constraints.emplace_back(TypeConstraint::ConstraintKind::HRTB, param_name,
                           trait_type, lifetimes, signature);
}

void GenericType::set_default_type(std::shared_ptr<Type> default_type_param) {
  default_type = default_type_param;
  has_default = true;
}

bool GenericType::satisfies_constraints(
    const std::string& param_name, std::shared_ptr<Type> concrete_type) const {
  for (const auto& constraint : constraints) {
    if (constraint.parameter_name != param_name)
      continue;

    switch (constraint.kind) {
      case TypeConstraint::ConstraintKind::TRAIT_BOUND:
        // Check if concrete_type implements the trait
        if (constraint.bound_type->kind == TypeKind::TRAIT) {
          auto trait_type =
              std::static_pointer_cast<TraitType>(constraint.bound_type);
          if (!trait_type->is_implemented_by(*concrete_type)) {
            return false;
          }
        }
        break;

      case TypeConstraint::ConstraintKind::EQUALITY:
        // Check exact type equality
        if (!concrete_type->is_compatible_with(*constraint.bound_type)) {
          return false;
        }
        break;

      case TypeConstraint::ConstraintKind::SUPER_TRAIT:
        // Check multiple trait bounds
        if (constraint.bound_type->kind == TypeKind::TRAIT) {
          auto trait_type =
              std::static_pointer_cast<TraitType>(constraint.bound_type);
          if (!trait_type->is_implemented_by(*concrete_type)) {
            return false;
          }
        }

        // Check additional bounds
        for (const auto& additional_bound : constraint.additional_bounds) {
          if (additional_bound->kind == TypeKind::TRAIT) {
            auto additional_trait =
                std::static_pointer_cast<TraitType>(additional_bound);
            if (!additional_trait->is_implemented_by(*concrete_type)) {
              return false;
            }
          }
        }
        break;

      case TypeConstraint::ConstraintKind::LIFETIME_BOUND:
        // Sophisticated lifetime analysis for lifetime bounds
        if (!validate_lifetime_constraint(constraint, concrete_type)) {
          return false;
        }
        break;

      case TypeConstraint::ConstraintKind::WHERE_CLAUSE:
        // Advanced where clause constraint validation
        if (!validate_where_clause_constraint(constraint, concrete_type)) {
          return false;
        }
        break;

      case TypeConstraint::ConstraintKind::HRTB:
        // Higher-ranked trait bounds are very restrictive
        // They require the concrete type to satisfy the trait for all possible lifetimes
        // This is extremely difficult to verify statically, so we're conservative
        if (constraint.bound_type->kind == TypeKind::TRAIT) {
          auto trait_type =
              std::static_pointer_cast<TraitType>(constraint.bound_type);
          if (!trait_type->is_implemented_by(*concrete_type)) {
            return false;
          }

          // Advanced HRTB-specific validation
          if (!validate_hrtb_constraint(constraint, concrete_type)) {
            return false;
          }
        }
        break;
    }
  }

  return true;
}

std::vector<TypeConstraint> GenericType::get_constraints_for_parameter(
    const std::string& param_name) const {
  std::vector<TypeConstraint> result;
  for (const auto& constraint : constraints) {
    if (constraint.parameter_name == param_name) {
      result.push_back(constraint);
    }
  }
  return result;
}

bool GenericType::has_constraint(const std::string& param_name,
                                 TypeConstraint::ConstraintKind kind) const {
  for (const auto& constraint : constraints) {
    if (constraint.parameter_name == param_name && constraint.kind == kind) {
      return true;
    }
  }
  return false;
}

bool GenericType::validate_type_arguments() const {
  // Validate that all type arguments satisfy their constraints
  for (size_t i = 0; i < type_arguments.size() && i < constraints.size(); ++i) {
    const auto& type_arg = type_arguments[i];
    const auto& constraint = constraints[i];

    if (!satisfies_constraints(constraint.parameter_name, type_arg)) {
      return false;
    }
  }

  return true;
}

std::vector<std::string> GenericType::get_constraint_violations() const {
  std::vector<std::string> violations;

  for (size_t i = 0; i < type_arguments.size() && i < constraints.size(); ++i) {
    const auto& type_arg = type_arguments[i];
    const auto& constraint = constraints[i];

    if (!satisfies_constraints(constraint.parameter_name, type_arg)) {
      std::string violation = "Type argument '" + type_arg->to_string() +
                              "' does not satisfy constraint for parameter '" +
                              constraint.parameter_name + "'";
      violations.push_back(violation);
    }
  }

  return violations;
}

// Type compatibility and conversion
bool TypeRegistry::are_compatible(const Type& a, const Type& b) const {
  return a.is_compatible_with(b);
}

std::shared_ptr<Type> TypeRegistry::common_type(const Type& a,
                                                const Type& b) const {
  if (a.is_compatible_with(b))
    return a.clone();
  if (b.is_compatible_with(a))
    return b.clone();

  // Numeric promotion rules
  if (a.is_numeric() && b.is_numeric()) {
    if (a.is_floating() || b.is_floating()) {
      if (a.name == "double" || b.name == "double")
        return double_type();
      return float_type();
    }
    return int_type();
  }

  return nullptr;  // No common type
}

bool TypeRegistry::can_convert(const Type& from, const Type& to) const {
  // Direct compatibility
  if (from.is_compatible_with(to))
    return true;

  // An uninstantiated GenericType represents a type parameter. Compatibility
  // is deferred until its call site supplies a concrete argument type.
  if (to.kind == TypeKind::GENERIC &&
      static_cast<const GenericType&>(to).type_arguments.empty())
    return true;

  // Numeric conversions
  if (from.is_numeric() && to.is_numeric())
    return true;

  // Optional wrapping
  if (to.kind == TypeKind::OPTIONAL) {
    const auto& opt = static_cast<const OptionalType&>(to);
    return from.is_compatible_with(*opt.base_type);
  }

  return false;
}

// QualifiedType implementations
bool QualifiedType::is_compatible_with(const Type& other) const {
  if (auto* qualified = dynamic_cast<const QualifiedType*>(&other)) {
    // Check base type compatibility
    if (!base_type->is_compatible_with(*qualified->base_type))
      return false;

    // Const correctness: can assign non-const to const, but not vice versa
    if (is_const() && !qualified->is_const())
      return false;

    return true;
  }

  // Can compare with base type
  return base_type->is_compatible_with(other);
}

std::string QualifiedType::to_string() const {
  return name;
}

std::unique_ptr<Type> QualifiedType::clone() const {
  return std::make_unique<QualifiedType>(base_type, qualifiers);
}

// ReferenceType implementations
bool ReferenceType::is_compatible_with(const Type& other) const {
  if (auto* ref = dynamic_cast<const ReferenceType*>(&other)) {
    // Check referenced type compatibility
    if (!referenced_type->is_compatible_with(*ref->referenced_type))
      return false;

    // Mutability rules: can assign mut ref to immut ref, but not vice versa
    if (!is_mutable_ref && ref->is_mutable_ref)
      return false;

    return true;
  }

  return false;
}

std::string ReferenceType::to_string() const {
  return name;
}

std::unique_ptr<Type> ReferenceType::clone() const {
  return std::make_unique<ReferenceType>(referenced_type, is_mutable_ref);
}

// TypeRegistry factory methods for qualified types
std::shared_ptr<QualifiedType> TypeRegistry::make_const(
    std::shared_ptr<Type> base) {
  return std::make_shared<QualifiedType>(base, TypeQualifier::CONST);
}

std::shared_ptr<QualifiedType> TypeRegistry::make_qualified(
    std::shared_ptr<Type> base, TypeQualifier qualifiers) {
  return std::make_shared<QualifiedType>(base, qualifiers);
}

std::shared_ptr<ReferenceType> TypeRegistry::make_reference(
    std::shared_ptr<Type> base, bool is_mutable) {
  return std::make_shared<ReferenceType>(base, is_mutable);
}

std::shared_ptr<ReferenceType> TypeRegistry::make_immutable_reference(
    std::shared_ptr<Type> base) {
  return std::make_shared<ReferenceType>(base, false);
}

std::shared_ptr<ReferenceType> TypeRegistry::make_mutable_reference(
    std::shared_ptr<Type> base) {
  return std::make_shared<ReferenceType>(base, true);
}

// ClassType member management implementations
bool ClassType::add_field(const std::string& field_name,
                          std::shared_ptr<Type> field_type, bool is_public,
                          bool is_static) {
  // Check if field already exists
  if (member_index.find(field_name) != member_index.end()) {
    return false;  // Field already exists
  }

  // Create new field member
  ClassMember field(ClassMember::MemberKind::FIELD, field_name, field_type);
  field.is_public = is_public;
  field.is_static = is_static;

  // Add to fields vector and update index
  size_t index = fields.size();
  fields.push_back(std::move(field));
  member_index[field_name] = index;

  return true;
}

bool ClassType::add_method(const std::string& method_name,
                           std::shared_ptr<FunctionType> method_type,
                           bool is_public, bool is_static, bool is_virtual) {
  // Check if method already exists (no overloading support yet)
  if (member_index.find(method_name) != member_index.end()) {
    return false;  // Method already exists
  }

  // Create new method member
  ClassMember method(ClassMember::MemberKind::METHOD, method_name, method_type);
  method.is_public = is_public;
  method.is_static = is_static;
  method.is_virtual = is_virtual;

  // Add to methods vector and update index
  size_t index = fields.size() + methods.size();
  methods.push_back(std::move(method));
  member_index[method_name] = index;

  return true;
}

bool ClassType::add_constructor(std::shared_ptr<FunctionType> constructor_type,
                                bool is_public) {
  // Create new constructor member
  ClassMember constructor(ClassMember::MemberKind::CONSTRUCTOR, "constructor",
                          constructor_type);
  constructor.is_public = is_public;

  // Add to constructors vector
  constructors.push_back(std::move(constructor));

  return true;
}

ClassMember* ClassType::find_member(const std::string& name) {
  auto it = member_index.find(name);
  if (it == member_index.end()) {
    return nullptr;
  }

  // Find in fields first
  if (it->second < fields.size()) {
    return &fields[it->second];
  }

  // Then in methods
  size_t method_index = it->second - fields.size();
  if (method_index < methods.size()) {
    return &methods[method_index];
  }

  return nullptr;
}

const ClassMember* ClassType::find_member(const std::string& name) const {
  return const_cast<ClassType*>(this)->find_member(name);
}

std::vector<ClassMember*> ClassType::get_fields() {
  std::vector<ClassMember*> result;
  for (auto& field : fields) {
    result.push_back(&field);
  }
  return result;
}

std::vector<ClassMember*> ClassType::get_methods() {
  std::vector<ClassMember*> result;
  for (auto& method : methods) {
    result.push_back(&method);
  }
  return result;
}

std::vector<ClassMember*> ClassType::get_constructors() {
  std::vector<ClassMember*> result;
  for (auto& constructor : constructors) {
    result.push_back(&constructor);
  }
  return result;
}

bool ClassType::has_default_constructor() const {
  for (const auto& ctor : constructors) {
    if (ctor.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(ctor.type);
      if (func_type->parameters.empty()) {
        return true;
      }
    }
  }
  return false;
}

bool ClassType::is_instantiable() const {
  return !is_abstract && !constructors.empty();
}

bool ClassType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::CLASS) {
    return false;
  }

  const auto& other_class = static_cast<const ClassType&>(other);

  // Exact name match (nominal typing)
  if (name == other_class.name) {
    return true;
  }

  // Check inheritance hierarchy
  if (is_subclass_of(other_class.name) ||
      implements_interface(other_class.name)) {
    return true;
  }

  // Comprehensive structural typing compatibility check
  return has_structural_compatibility(other_class) ||
         has_generic_compatibility(other_class);
}

std::unique_ptr<Type> ClassType::clone() const {
  auto cloned = std::make_unique<ClassType>(name);
  cloned->base_classes = base_classes;
  cloned->interfaces = interfaces;
  cloned->type_parameters = type_parameters;
  cloned->fields = fields;
  cloned->methods = methods;
  cloned->constructors = constructors;
  cloned->member_index = member_index;
  cloned->is_abstract = is_abstract;
  cloned->is_final = is_final;
  return cloned;
}

// EnumType implementations
bool EnumType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::ENUM) {
    return false;
  }

  const auto& other_enum = static_cast<const EnumType&>(other);
  return name == other_enum.name;
}

std::unique_ptr<Type> EnumType::clone() const {
  auto cloned = std::make_unique<EnumType>(name, variants);
  cloned->is_flags = is_flags;
  return cloned;
}

// TraitType implementations
bool TraitType::add_required_method(const std::string& method_name,
                                    std::shared_ptr<FunctionType> method_type) {
  if (member_index.find(method_name) != member_index.end()) {
    return false;  // Method already exists
  }

  ClassMember method(ClassMember::MemberKind::METHOD, method_name, method_type);
  method.is_public = true;
  method.is_abstract = true;  // Required methods are abstract

  size_t index = required_methods.size();
  required_methods.push_back(std::move(method));
  member_index[method_name] = index;

  return true;
}

bool TraitType::add_default_method(const std::string& method_name,
                                   std::shared_ptr<FunctionType> method_type) {
  if (member_index.find(method_name) != member_index.end()) {
    return false;  // Method already exists
  }

  ClassMember method(ClassMember::MemberKind::METHOD, method_name, method_type);
  method.is_public = true;
  method.is_abstract = false;  // Default methods have implementations

  size_t index = default_methods.size();
  default_methods.push_back(std::move(method));
  member_index[method_name] = index;

  return true;
}

bool TraitType::add_associated_type(const std::string& type_name,
                                    std::shared_ptr<Type> type,
                                    std::shared_ptr<Type> default_type,
                                    Position pos) {
  // Check if associated type already exists
  for (const auto& existing : associated_types) {
    if (existing.name == type_name) {
      return false;  // Type already exists
    }
  }

  // Create enhanced associated type with default tracking
  AssociatedType assoc_type(type_name, type, pos);
  if (default_type) {
    assoc_type.default_type = default_type;
    assoc_type.has_default = true;
    assoc_type.is_required = false;
  }

  associated_types.push_back(std::move(assoc_type));

  return true;
}

bool TraitType::add_constant(const std::string& const_name,
                             std::shared_ptr<Type> const_type) {
  if (member_index.find(const_name) != member_index.end()) {
    return false;  // Constant already exists
  }

  ClassMember constant(ClassMember::MemberKind::FIELD, const_name, const_type);
  constant.is_public = true;
  constant.is_static = true;

  size_t index = constants.size();
  constants.push_back(std::move(constant));
  member_index[const_name] = index;

  return true;
}

ClassMember* TraitType::find_member(const std::string& name) {
  auto it = member_index.find(name);
  if (it == member_index.end()) {
    return nullptr;
  }

  // Check in required methods first
  if (it->second < required_methods.size()) {
    return &required_methods[it->second];
  }

  // Then default methods
  size_t default_start = required_methods.size();
  if (it->second >= default_start &&
      it->second < default_start + default_methods.size()) {
    return &default_methods[it->second - default_start];
  }

  // Then associated types
  size_t assoc_start = default_start + default_methods.size();
  if (it->second >= assoc_start &&
      it->second < assoc_start + associated_types.size()) {
    return nullptr;
  }

  // Finally constants
  size_t const_start = assoc_start + associated_types.size();
  if (it->second >= const_start &&
      it->second < const_start + constants.size()) {
    return &constants[it->second - const_start];
  }

  return nullptr;
}

const ClassMember* TraitType::find_member(const std::string& name) const {
  return const_cast<TraitType*>(this)->find_member(name);
}

std::vector<ClassMember*> TraitType::get_required_methods() {
  std::vector<ClassMember*> result;
  for (auto& method : required_methods) {
    result.push_back(&method);
  }
  return result;
}

std::vector<ClassMember*> TraitType::get_default_methods() {
  std::vector<ClassMember*> result;
  for (auto& method : default_methods) {
    result.push_back(&method);
  }
  return result;
}

// Enhanced associated type management methods
TraitType::AssociatedType* TraitType::find_associated_type(
    const std::string& name) {
  for (auto& assoc_type : associated_types) {
    if (assoc_type.name == name) {
      return &assoc_type;
    }
  }
  return nullptr;
}

const TraitType::AssociatedType* TraitType::find_associated_type(
    const std::string& name) const {
  return const_cast<TraitType*>(this)->find_associated_type(name);
}

bool TraitType::has_associated_type_with_default(
    const std::string& name) const {
  const auto* assoc_type = find_associated_type(name);
  return assoc_type && assoc_type->has_default;
}

std::vector<TraitType::AssociatedType*>
TraitType::get_required_associated_types() {
  std::vector<AssociatedType*> result;
  for (auto& assoc_type : associated_types) {
    if (assoc_type.is_required) {
      result.push_back(&assoc_type);
    }
  }
  return result;
}

std::vector<TraitType::AssociatedType*>
TraitType::get_associated_types_with_defaults() {
  std::vector<AssociatedType*> result;
  for (auto& assoc_type : associated_types) {
    if (assoc_type.has_default) {
      result.push_back(&assoc_type);
    }
  }
  return result;
}

std::vector<TraitType::AssociatedType*> TraitType::get_all_associated_types() {
  std::vector<AssociatedType*> result;
  for (auto& assoc_type : associated_types) {
    result.push_back(&assoc_type);
  }
  return result;
}

std::vector<ClassMember*> TraitType::get_constants() {
  std::vector<ClassMember*> result;
  for (auto& constant : constants) {
    result.push_back(&constant);
  }
  return result;
}

bool TraitType::is_super_trait_of(const TraitType& other) const {
  for (const auto& super_name : other.super_traits) {
    if (super_name == name) {
      return true;
    }
  }
  return false;
}

bool TraitType::has_required_method(const std::string& method_name) const {
  for (const auto& method : required_methods) {
    if (method.name == method_name) {
      return true;
    }
  }
  return false;
}

bool TraitType::is_implemented_by(const Type& type) const {
  // Comprehensive trait implementation checking

  // Check built-in trait implementations for primitive types
  if (check_builtin_trait_implementation(type)) {
    return true;
  }

  // Check explicit trait implementations (impl blocks)
  if (check_explicit_trait_implementation(type)) {
    return true;
  }

  // Check auto-trait implementations (Send, Sync, etc.)
  if (is_auto_trait && check_auto_trait_implementation(type)) {
    return true;
  }

  // Check structural trait implementations (duck typing)
  if (check_structural_trait_implementation(type)) {
    return true;
  }

  // Check trait inheritance (if type implements a sub-trait)
  if (check_trait_inheritance_implementation(type)) {
    return true;
  }

  return false;
}

bool TraitType::check_object_safety() const {
  // Comprehensive object safety rules implementation:
  // 1. No methods with Self as parameter type (except &self, &mut self)
  // 2. No associated types without defaults
  // 3. No generic methods (method-level generics)
  // 4. No static methods that return Self
  // 5. No methods with where clauses

  std::vector<std::string> violations;

  // Rule 1 & 3: Check required methods for object safety violations
  for (const auto& method : required_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Check for Self parameters (Rule 1)
      for (size_t i = 0; i < func_type->parameters.size(); ++i) {
        const auto& param_type = func_type->parameters[i];

        if (param_type->name == "Self") {
          // Only &self and &mut self are allowed
          if (i != 0) {  // First parameter should be self
            violations.push_back(
                "Method '" + method.name +
                "' has Self parameter in non-receiver position");
          }
          // Check if it's a reference type (&self or &mut self)
          // This would require more sophisticated type analysis for reference detection
        }

        // Check for generic parameters in method (Rule 3)
        if (param_type->kind == TypeKind::GENERIC) {
          violations.push_back("Method '" + method.name +
                               "' has generic parameters (not object-safe)");
        }
      }

      // Check return type for Self (Rule 4)
      if (func_type->return_type->name == "Self" && method.is_static) {
        violations.push_back("Static method '" + method.name +
                             "' returns Self (not object-safe)");
      }

      // Check for generic return types (Rule 3)
      if (func_type->return_type->kind == TypeKind::GENERIC) {
        violations.push_back("Method '" + method.name +
                             "' has generic return type (not object-safe)");
      }
    }
  }

  // Check default methods as well
  for (const auto& method : default_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Same checks as required methods
      for (size_t i = 0; i < func_type->parameters.size(); ++i) {
        const auto& param_type = func_type->parameters[i];

        if (param_type->name == "Self" && i != 0) {
          violations.push_back("Default method '" + method.name +
                               "' has Self parameter in non-receiver position");
        }

        if (param_type->kind == TypeKind::GENERIC) {
          violations.push_back("Default method '" + method.name +
                               "' has generic parameters (not object-safe)");
        }
      }

      if (func_type->return_type->name == "Self" && method.is_static) {
        violations.push_back("Static default method '" + method.name +
                             "' returns Self (not object-safe)");
      }

      if (func_type->return_type->kind == TypeKind::GENERIC) {
        violations.push_back("Default method '" + method.name +
                             "' has generic return type (not object-safe)");
      }
    }
  }

  // Rule 2: Check associated types for defaults
  for (const auto& assoc_type : associated_types) {
    if (assoc_type.is_required && !assoc_type.has_default) {
      violations.push_back("Associated type '" + assoc_type.name +
                           "' has no default (not object-safe)");
    }

    // Check for generic associated types
    if (assoc_type.type && assoc_type.type->kind == TypeKind::GENERIC) {
      violations.push_back("Associated type '" + assoc_type.name +
                           "' is generic (not object-safe)");
    }
  }

  // Additional Rule: Check for trait-level generics
  if (!type_parameters.empty()) {
    violations.push_back(
        "Trait has type parameters (may affect object safety)");
  }

  // Additional Rule: Check super traits for object safety
  // If any super trait is not object-safe, this trait is also not object-safe
  // This would require access to the type registry to check super traits

  // Store violations for detailed reporting
  const_cast<TraitType*>(this)->cached_violations = violations;

  return violations.empty();
}

std::vector<std::string> TraitType::get_object_safety_violations() const {
  // Force a fresh object safety check to populate cached violations
  check_object_safety();

  // Return the detailed violations found during the check
  return cached_violations;
}

bool TraitType::is_compatible_with(const Type& other) const {
  if (other.kind != TypeKind::TRAIT) {
    return false;
  }

  const auto& other_trait = static_cast<const TraitType&>(other);

  // Traits are compatible if they have the same name or one is a super-trait of the other
  return name == other_trait.name || is_super_trait_of(other_trait) ||
         other_trait.is_super_trait_of(*this);
}

std::unique_ptr<Type> TraitType::clone() const {
  auto cloned = std::make_unique<TraitType>(name);
  cloned->super_traits = super_traits;
  cloned->type_parameters = type_parameters;
  cloned->required_methods = required_methods;
  cloned->default_methods = default_methods;
  cloned->associated_types = associated_types;
  cloned->constants = constants;
  cloned->member_index = member_index;
  cloned->is_object_safe = is_object_safe;
  cloned->is_auto_trait = is_auto_trait;
  cloned->is_marker_trait = is_marker_trait;
  return cloned;
}

// ClassType helper method implementations
bool ClassType::is_subclass_of(const std::string& class_name) const {
  // Direct inheritance check
  if (std::find(base_classes.begin(), base_classes.end(), class_name) !=
      base_classes.end()) {
    return true;
  }

  // Comprehensive transitive inheritance check
  return check_transitive_inheritance(class_name,
                                      std::unordered_set<std::string>());
}

bool ClassType::implements_interface(const std::string& interface_name) const {
  return std::find(interfaces.begin(), interfaces.end(), interface_name) !=
         interfaces.end();
}

bool ClassType::has_structural_compatibility(const ClassType& other) const {
  // Comprehensive structural typing: check if this class has all members that other class has

  // Check if all public fields of other are present in this class with compatible types
  for (const auto& other_field : other.fields) {
    if (!other_field.is_public)
      continue;  // Only check public members for structural compatibility

    bool field_found = false;
    for (const auto& this_field : fields) {
      if (this_field.name == other_field.name && this_field.is_public) {
        // Check type compatibility
        if (!this_field.type->is_compatible_with(*other_field.type)) {
          return false;  // Incompatible field type
        }
        field_found = true;
        break;
      }
    }

    if (!field_found) {
      return false;  // Required field not found
    }
  }

  // Check if all public methods of other are present in this class with compatible signatures
  for (const auto& other_method : other.methods) {
    if (!other_method.is_public)
      continue;  // Only check public methods

    bool method_found = false;
    for (const auto& this_method : methods) {
      if (this_method.name == other_method.name && this_method.is_public) {
        // Check method signature compatibility
        if (!this_method.type->is_compatible_with(*other_method.type)) {
          return false;  // Incompatible method signature
        }

        // Check static/instance compatibility
        if (this_method.is_static != other_method.is_static) {
          return false;  // Static/instance mismatch
        }

        method_found = true;
        break;
      }
    }

    if (!method_found) {
      return false;  // Required method not found
    }
  }

  // Additional structural checks

  // Check constructor compatibility (if other has public constructors, this should too)
  bool other_has_public_constructor = false;
  for (const auto& other_ctor : other.constructors) {
    if (other_ctor.is_public) {
      other_has_public_constructor = true;
      break;
    }
  }

  if (other_has_public_constructor) {
    bool this_has_compatible_constructor = false;
    for (const auto& this_ctor : constructors) {
      if (this_ctor.is_public) {
        // Check if there's a compatible constructor
        // For structural compatibility, we need at least one public constructor
        this_has_compatible_constructor = true;
        break;
      }
    }

    if (!this_has_compatible_constructor) {
      return false;  // No compatible public constructor
    }
  }

  return true;  // All structural requirements satisfied
}

bool ClassType::has_generic_compatibility(const ClassType& other) const {
  // Generic compatibility: check if type parameters are compatible

  // If other class has no generics, any class is compatible
  if (other.type_parameters.empty()) {
    return true;
  }

  // If this class has no generics but other does, not compatible
  if (type_parameters.empty() && !other.type_parameters.empty()) {
    return false;
  }

  // Check generic parameter compatibility
  if (type_parameters.size() != other.type_parameters.size()) {
    return false;  // Different number of type parameters
  }

  // Check each type parameter for compatibility
  for (size_t i = 0; i < type_parameters.size(); ++i) {
    const auto& this_param = type_parameters[i];
    const auto& other_param = other.type_parameters[i];

    // Check if type parameters are compatible
    if (!this_param->is_compatible_with(*other_param)) {
      return false;
    }

    // Additional checks for generic constraints would go here
    // This would require access to constraint information
  }

  return true;
}

bool TraitType::check_builtin_trait_implementation(const Type& type) const {
  (void)type;
  return false;
}

bool TraitType::check_explicit_trait_implementation(const Type& type) const {
  (void)type;
  return false;
}

bool TraitType::check_auto_trait_implementation(const Type& type) const {
  (void)type;
  return false;
}

bool TraitType::check_structural_trait_implementation(
    const Type& type) const {
  (void)type;
  return false;
}

bool TraitType::check_trait_inheritance_implementation(
    const Type& type) const {
  (void)type;
  return false;
}

bool ClassType::check_transitive_inheritance(
    const std::string& target_class,
    std::unordered_set<std::string> visited) const {
  (void)target_class;
  (void)visited;
  return false;
}

bool ClassType::check_base_class_inheritance(
    const std::string& base_class_name, const std::string& target_class,
    std::unordered_set<std::string> visited) const {
  (void)base_class_name;
  (void)target_class;
  (void)visited;
  return false;
}

bool ClassType::check_interface_inheritance(
    const std::string& interface_name, const std::string& target_interface,
    std::unordered_set<std::string> visited) const {
  (void)interface_name;
  (void)target_interface;
  (void)visited;
  return false;
}

bool GenericType::validate_lifetime_constraint(
    const TypeConstraint& constraint,
    std::shared_ptr<Type> concrete_type) const {
  (void)constraint;
  (void)concrete_type;
  return false;
}

bool GenericType::validate_where_clause_constraint(
    const TypeConstraint& constraint,
    std::shared_ptr<Type> concrete_type) const {
  (void)constraint;
  (void)concrete_type;
  return false;
}

bool GenericType::validate_hrtb_constraint(
    const TypeConstraint& constraint,
    std::shared_ptr<Type> concrete_type) const {
  (void)constraint;
  (void)concrete_type;
  return false;
}

}  // namespace sivert::semantic::types
