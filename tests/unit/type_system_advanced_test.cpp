#include <gtest/gtest.h>
#include "../../src/parser/ast/declarations.hpp"
#include "../../src/semantic/analyzer.hpp"
#include "../../src/semantic/type_system/type_checker.hpp"
#include "../../src/semantic/type_system/type_registry.hpp"

using namespace sivert::semantic::types;
using namespace sivert::semantic;
using namespace sivert::parser::ast;

class TypeSystemAdvancedTest : public ::testing::Test {
 protected:
  void SetUp() override {
    registry = std::make_unique<TypeRegistry>();
    error_reporter = std::make_unique<ErrorReporter>();
    type_checker = std::make_unique<TypeChecker>(*registry, *error_reporter);
  }

  std::unique_ptr<TypeRegistry> registry;
  std::unique_ptr<ErrorReporter> error_reporter;
  std::unique_ptr<TypeChecker> type_checker;
};

// Test Trait Object Safety
TEST_F(TypeSystemAdvancedTest, TraitObjectSafety_BasicTrait) {
  // Create a basic trait that should be object-safe
  auto trait_type = std::make_shared<TraitType>("Display");

  // Add a method with &self receiver (object-safe)
  auto display_method = std::make_shared<FunctionType>();
  display_method->parameters.push_back(registry->get("String"));
  display_method->return_type = registry->get("String");

  trait_type->add_required_method("to_string", display_method);

  // Test object safety
  EXPECT_TRUE(trait_type->check_object_safety());
  EXPECT_TRUE(trait_type->get_object_safety_violations().empty());
}

TEST_F(TypeSystemAdvancedTest, TraitObjectSafety_NonObjectSafeTrait) {
  // Create a trait with Self parameter (not object-safe)
  auto trait_type = std::make_shared<TraitType>("Clone");

  // Add a method that takes Self by value (not object-safe)
  auto clone_method = std::make_shared<FunctionType>();
  auto self_type = std::make_shared<Type>(TypeKind::PRIMITIVE, "Self");
  clone_method->parameters.push_back(self_type);
  clone_method->return_type = self_type;

  trait_type->add_required_method("clone", clone_method);

  // Test object safety
  EXPECT_FALSE(trait_type->check_object_safety());
  auto violations = trait_type->get_object_safety_violations();
  EXPECT_FALSE(violations.empty());
  EXPECT_TRUE(std::any_of(
      violations.begin(), violations.end(), [](const std::string& v) {
        return v.find("Self parameter") != std::string::npos;
      }));
}

TEST_F(TypeSystemAdvancedTest,
       TraitObjectSafety_AssociatedTypesWithoutDefaults) {
  // Create a trait with associated type without default (not object-safe)
  auto trait_type = std::make_shared<TraitType>("Iterator");

  // Add associated type without default
  trait_type->add_associated_type("Item", nullptr, nullptr);

  // Test object safety
  EXPECT_FALSE(trait_type->check_object_safety());
  auto violations = trait_type->get_object_safety_violations();
  EXPECT_FALSE(violations.empty());
  EXPECT_TRUE(std::any_of(violations.begin(), violations.end(),
                          [](const std::string& v) {
                            return v.find("no default") != std::string::npos;
                          }));
}

// Test Higher-Ranked Trait Bounds (HRTB)
TEST_F(TypeSystemAdvancedTest, HRTB_BasicConstraint) {
  auto generic_type =
      std::make_shared<GenericType>("F", std::vector<std::shared_ptr<Type>>{});

  // Create HRTB constraint: for<'a> F: Fn(&'a str) -> &'a str
  TypeConstraint hrtb_constraint;
  hrtb_constraint.kind = TypeConstraint::ConstraintKind::HRTB;
  hrtb_constraint.is_higher_ranked = true;
  hrtb_constraint.lifetime_parameters = {"'a"};
  hrtb_constraint.bound_type = registry->get("Fn");
  hrtb_constraint.hrtb_signature = "for<'a> Fn(&'a str) -> &'a str";

  generic_type->add_hrtb_constraint(hrtb_constraint);

  // Test constraint validation
  auto string_type = registry->get("String");
  EXPECT_TRUE(generic_type->satisfies_constraints("F", string_type));
}

// Test Structural Typing
TEST_F(TypeSystemAdvancedTest, StructuralTyping_CompatibleClasses) {
  // Create two classes with same structure
  auto class1 = std::make_shared<ClassType>("Duck");
  auto class2 = std::make_shared<ClassType>("Robot");

  // Add same methods to both
  auto quack_method = std::make_shared<FunctionType>();
  quack_method->return_type = registry->get("void");

  class1->add_method("quack", quack_method, true, false, false);
  class2->add_method("quack", quack_method, true, false, false);

  // Test structural compatibility
  EXPECT_TRUE(class2->has_structural_compatibility(*class1));
}

TEST_F(TypeSystemAdvancedTest, StructuralTyping_IncompatibleClasses) {
  // Create two classes with different structures
  auto class1 = std::make_shared<ClassType>("Printer");
  auto class2 = std::make_shared<ClassType>("Scanner");

  // Add different methods
  auto print_method = std::make_shared<FunctionType>();
  print_method->parameters.push_back(registry->get("String"));
  print_method->return_type = registry->get("void");

  auto scan_method = std::make_shared<FunctionType>();
  scan_method->return_type = registry->get("String");

  class1->add_method("print", print_method, true, false, false);
  class2->add_method("scan", scan_method, true, false, false);

  // Test structural compatibility
  EXPECT_FALSE(class2->has_structural_compatibility(*class1));
}

// Test Transitive Inheritance
TEST_F(TypeSystemAdvancedTest, TransitiveInheritance_MultiLevel) {
  // Create inheritance hierarchy: RuntimeException -> Exception -> Object
  auto object_class = std::make_shared<ClassType>("Object");
  auto exception_class = std::make_shared<ClassType>("Exception");
  auto runtime_exception_class =
      std::make_shared<ClassType>("RuntimeException");

  exception_class->base_classes.push_back("Object");
  runtime_exception_class->base_classes.push_back("Exception");

  // Test transitive inheritance
  EXPECT_TRUE(runtime_exception_class->is_subclass_of("Exception"));
  EXPECT_TRUE(runtime_exception_class->is_subclass_of("Object"));
}

// Test Generic Constraints
TEST_F(TypeSystemAdvancedTest, GenericConstraints_TraitBounds) {
  auto generic_type =
      std::make_shared<GenericType>("T", std::vector<std::shared_ptr<Type>>{});

  // Add trait bound: T: Comparable
  auto comparable_trait = std::make_shared<TraitType>("Comparable");
  generic_type->add_trait_bound("T", comparable_trait);

  // Test constraint satisfaction
  auto int_type = registry->get("int");
  EXPECT_TRUE(generic_type->satisfies_constraints("T", int_type));
}

TEST_F(TypeSystemAdvancedTest, GenericConstraints_EqualityConstraints) {
  auto generic_type =
      std::make_shared<GenericType>("T", std::vector<std::shared_ptr<Type>>{});

  // Add equality constraint: T = String
  auto string_type = registry->get("String");
  generic_type->add_equality_constraint("T", string_type);

  // Test constraint satisfaction
  EXPECT_TRUE(generic_type->satisfies_constraints("T", string_type));

  auto int_type = registry->get("int");
  EXPECT_FALSE(generic_type->satisfies_constraints("T", int_type));
}

// Test Advanced Type Compatibility
TEST_F(TypeSystemAdvancedTest, TypeCompatibility_ArrayTypes) {
  auto int_type = registry->get("int");
  auto array1 = std::make_shared<ArrayType>(int_type, 10);
  auto array2 = std::make_shared<ArrayType>(int_type, 10);
  auto array3 = std::make_shared<ArrayType>(int_type, 5);
  auto dynamic_array = std::make_shared<ArrayType>(int_type, std::nullopt);

  // Test fixed-size array compatibility
  EXPECT_TRUE(array1->is_compatible_with(*array2));
  EXPECT_FALSE(array1->is_compatible_with(*array3));

  // Test dynamic array compatibility
  EXPECT_TRUE(dynamic_array->is_compatible_with(*array1));
  EXPECT_TRUE(array1->is_compatible_with(*dynamic_array));
}

TEST_F(TypeSystemAdvancedTest, TypeCompatibility_FunctionTypes) {
  auto int_type = registry->get("int");
  auto string_type = registry->get("String");

  auto func1 = std::make_shared<FunctionType>();
  func1->parameters = {int_type, string_type};
  func1->return_type = int_type;

  auto func2 = std::make_shared<FunctionType>();
  func2->parameters = {int_type, string_type};
  func2->return_type = int_type;

  auto func3 = std::make_shared<FunctionType>();
  func3->parameters = {string_type, int_type};
  func3->return_type = int_type;

  // Test function type compatibility
  EXPECT_TRUE(func1->is_compatible_with(*func2));
  EXPECT_FALSE(func1->is_compatible_with(*func3));
}

// Test Memory Safety Integration
TEST_F(TypeSystemAdvancedTest, MemorySafety_OwnershipTypes) {
  // Test ownership type creation and validation
  auto owned_string = registry->create_owned_type("String");
  auto borrowed_string = registry->create_borrowed_type("String");

  EXPECT_EQ(owned_string->name, "String");
  EXPECT_EQ(borrowed_string->name, "&String");

  // Test ownership compatibility
  EXPECT_TRUE(owned_string->is_compatible_with(*borrowed_string));
  EXPECT_FALSE(borrowed_string->is_compatible_with(*owned_string));
}

// Test Error Reporting Integration
TEST_F(TypeSystemAdvancedTest, ErrorReporting_TypeMismatch) {
  // Create incompatible types
  auto int_type = registry->get("int");
  auto string_type = registry->get("String");

  // Simulate type checking error
  Position pos{1, 1, "test.sv"};
  type_checker->error(pos, "Type mismatch: expected 'int', found 'String'",
                      "SEMT001");

  // Verify error was reported
  EXPECT_FALSE(error_reporter->get_errors().empty());
  EXPECT_EQ(error_reporter->get_errors()[0].code, "SEMT001");
}

// Performance Tests
TEST_F(TypeSystemAdvancedTest, Performance_LargeInheritanceHierarchy) {
  // Create large inheritance hierarchy
  const int hierarchy_depth = 100;
  std::vector<std::shared_ptr<ClassType>> classes;

  for (int i = 0; i < hierarchy_depth; ++i) {
    auto class_type = std::make_shared<ClassType>("Class" + std::to_string(i));
    if (i > 0) {
      class_type->base_classes.push_back("Class" + std::to_string(i - 1));
    }
    classes.push_back(class_type);
  }

  // Test transitive inheritance performance
  auto start = std::chrono::high_resolution_clock::now();
  bool result = classes.back()->is_subclass_of("Class0");
  auto end = std::chrono::high_resolution_clock::now();

  EXPECT_TRUE(result);
  auto duration =
      std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  EXPECT_LT(duration.count(), 1000);  // Should complete in less than 1ms
}

TEST_F(TypeSystemAdvancedTest, Performance_ComplexGenericConstraints) {
  // Create complex generic type with multiple constraints
  auto generic_type =
      std::make_shared<GenericType>("T", std::vector<std::shared_ptr<Type>>{});

  // Add multiple trait bounds
  for (int i = 0; i < 10; ++i) {
    auto trait = std::make_shared<TraitType>("Trait" + std::to_string(i));
    generic_type->add_trait_bound("T", trait);
  }

  // Test constraint validation performance
  auto start = std::chrono::high_resolution_clock::now();
  auto int_type = registry->get("int");
  bool result = generic_type->satisfies_constraints("T", int_type);
  auto end = std::chrono::high_resolution_clock::now();

  auto duration =
      std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  EXPECT_LT(duration.count(), 100);  // Should complete in less than 0.1ms
}
