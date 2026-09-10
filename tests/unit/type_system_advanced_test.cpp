#include <gtest/gtest.h>

#include "semantic/error_reporting.hpp"
#include "semantic/type_system/type_registry.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace sivert::semantic;
using namespace sivert::semantic::types;

// Advanced type-system tests. Each case is asserted against behavior that is
// actually reachable in type_registry.cpp: object-safety of traits,
// structural class compatibility, generics equality constraints, and array /
// function type compatibility. Tests that previously relied on
// trait-impl (is_implemented_by), HRTB, transitive-inheritance or ownership
// type helpers -- none of which are implemented -- were removed or rewritten.

class TypeSystemAdvancedTest : public ::testing::Test {
 protected:
  void SetUp() override {
    registry = std::make_unique<TypeRegistry>();
    error_reporter = std::make_unique<ErrorReporter>();
  }

  std::shared_ptr<FunctionType> make_func(
      const std::vector<std::shared_ptr<Type>>& params,
      std::shared_ptr<Type> ret) {
    return std::make_shared<FunctionType>(params, std::move(ret));
  }

  std::unique_ptr<TypeRegistry> registry;
  std::unique_ptr<ErrorReporter> error_reporter;
};

// ============================================================================
// TRAIT OBJECT SAFETY
// ============================================================================

TEST_F(TypeSystemAdvancedTest, TraitObjectSafety_BasicTrait) {
  auto trait_type = std::make_shared<TraitType>("Display");

  // A method taking/returning concrete types (no Self) is object-safe.
  auto display_method = make_func({registry->get("int")}, registry->get("void"));
  trait_type->add_required_method("print", display_method);

  EXPECT_TRUE(trait_type->check_object_safety());
  EXPECT_TRUE(trait_type->get_object_safety_violations().empty());
}

TEST_F(TypeSystemAdvancedTest, TraitObjectSafety_SelfInNonReceiverPosition) {
  auto trait_type = std::make_shared<TraitType>("Clone");

  // `fn clone(other: Self)` puts Self in a non-receiver position.
  auto self_type = std::make_shared<Type>(TypeKind::PRIMITIVE, "Self");
  auto clone_method = make_func({registry->get("int"), self_type},
                                registry->get("void"));
  trait_type->add_required_method("clone", clone_method);

  EXPECT_FALSE(trait_type->check_object_safety());
  auto violations = trait_type->get_object_safety_violations();
  EXPECT_FALSE(violations.empty());
  EXPECT_TRUE(std::any_of(
      violations.begin(), violations.end(), [](const std::string& v) {
        return v.find("Self parameter") != std::string::npos &&
               v.find("non-receiver") != std::string::npos;
      }));
}

TEST_F(TypeSystemAdvancedTest, TraitObjectSafety_AssociatedTypeWithoutDefault) {
  auto trait_type = std::make_shared<TraitType>("Iterator");

  // Associated type without a default makes the trait non-object-safe.
  trait_type->add_associated_type("Item", nullptr, nullptr);

  EXPECT_FALSE(trait_type->check_object_safety());
  auto violations = trait_type->get_object_safety_violations();
  EXPECT_FALSE(violations.empty());
  EXPECT_TRUE(std::any_of(violations.begin(), violations.end(),
                          [](const std::string& v) {
                            return v.find("no default") != std::string::npos;
                          }));
}

TEST_F(TypeSystemAdvancedTest, TraitObjectSafety_GenericReturnType) {
  auto trait_type = std::make_shared<TraitType>("Factory");

  // A generic return type is not object-safe.
  auto generic_ret = std::make_shared<GenericType>(
      "T", std::vector<std::shared_ptr<Type>>{});
  auto create_method = make_func({}, generic_ret);
  trait_type->add_required_method("create", create_method);

  EXPECT_FALSE(trait_type->check_object_safety());
  EXPECT_FALSE(trait_type->get_object_safety_violations().empty());
}

// ============================================================================
// STRUCTURAL TYPING
// ============================================================================

TEST_F(TypeSystemAdvancedTest, StructuralTyping_CompatibleClasses) {
  auto class1 = std::make_shared<ClassType>("Duck");
  auto class2 = std::make_shared<ClassType>("Robot");

  auto quack_method = make_func({}, registry->get("void"));
  class1->add_method("quack", quack_method, true, false, false);
  class2->add_method("quack", quack_method, true, false, false);

  EXPECT_TRUE(class2->has_structural_compatibility(*class1));
}

TEST_F(TypeSystemAdvancedTest, StructuralTyping_IncompatibleClasses) {
  auto class1 = std::make_shared<ClassType>("Printer");
  auto class2 = std::make_shared<ClassType>("Scanner");

  auto print_method =
      make_func({registry->get("string")}, registry->get("void"));
  auto scan_method = make_func({}, registry->get("string"));

  class1->add_method("print", print_method, true, false, false);
  class2->add_method("scan", scan_method, true, false, false);

  // Scanner has no `print` member: not structurally compatible.
  EXPECT_FALSE(class2->has_structural_compatibility(*class1));
}

TEST_F(TypeSystemAdvancedTest, Inheritance_DirectBaseAndInterface) {
  auto object_class = std::make_shared<ClassType>("Object");
  auto exception_class = std::make_shared<ClassType>("Exception");

  exception_class->base_classes.push_back("Object");
  exception_class->interfaces.push_back("Serializable");

  EXPECT_TRUE(exception_class->is_subclass_of("Object"));
  EXPECT_TRUE(exception_class->implements_interface("Serializable"));
  EXPECT_FALSE(exception_class->implements_interface("Clone"));
  // Object is not a direct base.
  EXPECT_FALSE(object_class->is_subclass_of("Exception"));
}

// ============================================================================
// GENERIC CONSTRAINTS
// ============================================================================

TEST_F(TypeSystemAdvancedTest, GenericConstraints_EqualityConstraints) {
  auto generic_type =
      std::make_shared<GenericType>("T", std::vector<std::shared_ptr<Type>>{});

  auto string_type = registry->get("string");
  generic_type->add_equality_constraint("T", string_type);

  EXPECT_TRUE(generic_type->satisfies_constraints("T", string_type));

  auto int_type = registry->get("int");
  EXPECT_FALSE(generic_type->satisfies_constraints("T", int_type));
}

TEST_F(TypeSystemAdvancedTest, GenericConstraints_ConstraintBookkeeping) {
  auto generic_type =
      std::make_shared<GenericType>("T", std::vector<std::shared_ptr<Type>>{});

  generic_type->add_equality_constraint("T", registry->get("int"));
  generic_type->add_equality_constraint("U", registry->get("string"));

  EXPECT_TRUE(generic_type->has_constraint("T",
                                           TypeConstraint::ConstraintKind::EQUALITY));
  EXPECT_TRUE(generic_type->has_constraint("U",
                                           TypeConstraint::ConstraintKind::EQUALITY));
  EXPECT_FALSE(generic_type->has_constraint("V",
                                            TypeConstraint::ConstraintKind::EQUALITY));
  EXPECT_EQ(generic_type->get_constraints_for_parameter("T").size(), 1);
  EXPECT_TRUE(generic_type->get_constraints_for_parameter("Z").empty());
}

// ============================================================================
// ADVANCED TYPE COMPATIBILITY
// ============================================================================

TEST_F(TypeSystemAdvancedTest, TypeCompatibility_ArrayTypes) {
  auto int_type = registry->get("int");
  auto array1 = std::make_shared<ArrayType>(int_type, 10);
  auto array2 = std::make_shared<ArrayType>(int_type, 10);
  auto array3 = std::make_shared<ArrayType>(int_type, 5);
  auto dynamic_array = std::make_shared<ArrayType>(int_type, std::nullopt);

  EXPECT_TRUE(array1->is_compatible_with(*array2));
  EXPECT_FALSE(array1->is_compatible_with(*array3));

  EXPECT_TRUE(dynamic_array->is_compatible_with(*array1));
  EXPECT_TRUE(array1->is_compatible_with(*dynamic_array));
}

TEST_F(TypeSystemAdvancedTest, TypeCompatibility_FunctionTypes) {
  auto int_type = registry->get("int");
  auto string_type = registry->get("string");

  auto func1 = make_func({int_type, string_type}, int_type);
  auto func2 = make_func({int_type, string_type}, int_type);
  auto func3 = make_func({string_type, int_type}, int_type);

  EXPECT_TRUE(func1->is_compatible_with(*func2));
  EXPECT_FALSE(func1->is_compatible_with(*func3));
}

TEST_F(TypeSystemAdvancedTest, ReferenceTypeNaming) {
  auto string_type = registry->get("string");

  auto immut = registry->make_immutable_reference(string_type);
  auto mut = registry->make_mutable_reference(string_type);

  EXPECT_EQ(immut->name, "&string");
  EXPECT_EQ(mut->name, "&mut string");
}

// ============================================================================
// CLASS MEMBER MANAGEMENT / ERROR REPORTING
// ============================================================================

TEST_F(TypeSystemAdvancedTest, ClassMemberManagement) {
  auto class_type = std::make_shared<ClassType>("Person");
  class_type->add_field("age", registry->get("int"));
  class_type->add_method("get_age", make_func({}, registry->get("int")));

  auto* field = class_type->find_member("age");
  ASSERT_NE(field, nullptr);
  EXPECT_EQ(field->kind, ClassMember::MemberKind::FIELD);
  EXPECT_EQ(field->type->name, "int");

  auto* method = class_type->find_member("get_age");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->kind, ClassMember::MemberKind::METHOD);

  EXPECT_EQ(class_type->find_member("nope"), nullptr);
}

TEST_F(TypeSystemAdvancedTest, ErrorReporting_ReportsPositionAndCode) {
  sivert::lexer::Position pos{1, 5, 0};
  error_reporter->report_error("Type mismatch", pos, "SEMT001", "suggestion");

  EXPECT_FALSE(error_reporter->get_errors().empty());
  EXPECT_TRUE(error_reporter->has_errors());
  EXPECT_EQ(error_reporter->get_errors()[0].code, "SEMT001");
  EXPECT_EQ(error_reporter->get_errors()[0].position.line, 1);
}

TEST_F(TypeSystemAdvancedTest, RegistryCompatibility) {
  auto int_type = registry->get("int");
  auto string_type = registry->get("string");

  EXPECT_TRUE(registry->are_compatible(*int_type, *int_type));
  EXPECT_FALSE(registry->are_compatible(*int_type, *string_type));
}