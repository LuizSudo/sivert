#pragma once

// NOTE: Type inference engine is experimental and currently disabled.
// The implementation depends on an older ErrorReporter API
// (SemanticError::ErrorType enum, with_suggestion/with_note methods)
// that is not compatible with the current error_reporting.hpp.
// To enable: rewrite against the current ErrorReporter interface.

#if 0

#include <functional>
#include <memory>
#include <optional>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include "../../parser/ast/ast.hpp"
#include "../error_reporting.hpp"
#include "type_registry.hpp"

namespace sivert::semantic {

// Forward declarations
class SymbolTable;
class TypeChecker;

/**
 * Represents a type variable used during type inference
 */
class TypeVariable {
 public:
  static inline size_t next_id = 0;

 private:
  size_t id_;
  std::string name_;
  std::shared_ptr<Type> bound_type_;
  std::unordered_set<std::shared_ptr<TypeVariable>> constraints_;
  bool is_generic_ = false;

 public:
  explicit TypeVariable(const std::string& name = "")
      : id_(next_id++),
        name_(name.empty() ? ("T" + std::to_string(id_)) : name) {}

  size_t get_id() const { return id_; }
  const std::string& get_name() const { return name_; }

  // Type binding
  void bind_to(std::shared_ptr<Type> type) { bound_type_ = type; }
  std::shared_ptr<Type> get_bound_type() const { return bound_type_; }
  bool is_bound() const { return bound_type_ != nullptr; }

  // Constraints
  void add_constraint(std::shared_ptr<TypeVariable> var) {
    constraints_.insert(var);
  }
  const std::unordered_set<std::shared_ptr<TypeVariable>>& get_constraints()
      const {
    return constraints_;
  }

  // Generics
  void set_generic(bool generic) { is_generic_ = generic; }
  bool is_generic() const { return is_generic_; }

  std::string to_string() const {
    if (is_bound()) {
      return bound_type_->to_string();
    }
    return name_;
  }
};

/**
 * Represents substitution of type variables with concrete types
 */
using Substitution = std::unordered_map<size_t, std::shared_ptr<Type>>;

/**
 * Represents a constraint between two types during inference
 */
struct TypeConstraint {
  enum class ConstraintType {
    EQUALITY,    // T1 = T2
    SUBTYPE,     // T1 <: T2
    SUPERTYPE,   // T1 :> T2
    INSTANCE,    // T1 instance of T2
    HAS_MEMBER,  // T1 has member M : T2
    CALLABLE     // T1 callable with signature T2
  };

  ConstraintType type;
  std::shared_ptr<Type> left;
  std::shared_ptr<Type> right;
  Position position;
  std::string context;  // For better error messages

  TypeConstraint(ConstraintType t, std::shared_ptr<Type> l,
                 std::shared_ptr<Type> r, const Position& pos = {},
                 const std::string& ctx = "")
      : type(t), left(l), right(r), position(pos), context(ctx) {}

  std::string to_string() const;
};

/**
 * Main type inference engine implementing Algorithm W (Hindley-Milner)
 */
class TypeInference {
 private:
  TypeRegistry& registry_;
  SymbolTable& symbols_;
  ErrorReporter& reporter_;

  // Type variable management
  std::unordered_map<size_t, std::shared_ptr<TypeVariable>> type_vars_;
  size_t next_var_id_ = 0;

  // Constraint solving
  std::vector<TypeConstraint> constraints_;
  std::unordered_map<std::shared_ptr<Type>, std::shared_ptr<Type>>
      substitutions_;

  // Generic type management
  std::unordered_map<std::string, std::shared_ptr<TypeVariable>> generics_;
  std::unordered_set<std::string> bound_generics_;

  // Cache for performance
  std::unordered_map<const ast::ASTNode*, std::shared_ptr<Type>> type_cache_;

  // Statistics
  size_t inference_count_ = 0;
  size_t constraint_count_ = 0;
  size_t unification_count_ = 0;

 public:
  TypeInference(TypeRegistry& registry, SymbolTable& symbols,
                ErrorReporter& reporter)
      : registry_(registry), symbols_(symbols), reporter_(reporter) {}

  // Main inference interface
  std::shared_ptr<Type> infer_type(ast::ASTNode* node);
  std::shared_ptr<Type> infer_expression_type(ast::Expression* expr);
  std::shared_ptr<Type> infer_variable_type(const std::string& name,
                                            ast::Expression* initializer);

  // Constraint generation
  void generate_constraints(ast::ASTNode* node);
  bool solve_constraints();
  void add_constraint(const TypeConstraint& constraint);

  // Unification algorithm
  bool unify(std::shared_ptr<Type> type1, std::shared_ptr<Type> type2);
  Substitution most_general_unifier(std::shared_ptr<Type> type1,
                                    std::shared_ptr<Type> type2);

  // Type variable management
  std::shared_ptr<TypeVariable> create_type_var(const std::string& name = "");
  std::shared_ptr<Type> instantiate_generic_type(
      std::shared_ptr<Type> generic_type);
  std::shared_ptr<Type> generalize_type(std::shared_ptr<Type> type);

  // Substitution operations
  std::shared_ptr<Type> apply_substitution(std::shared_ptr<Type> type,
                                           const Substitution& subst);
  Substitution compose_substitutions(const Substitution& s1,
                                     const Substitution& s2);

  // Specific inference methods
  std::shared_ptr<Type> infer_binary_op_type(const std::string& op,
                                             std::shared_ptr<Type> left,
                                             std::shared_ptr<Type> right,
                                             const Position& pos);
  std::shared_ptr<Type> infer_unary_op_type(const std::string& op,
                                            std::shared_ptr<Type> operand,
                                            const Position& pos);
  std::shared_ptr<Type> infer_function_call_type(
      std::shared_ptr<Type> function_type,
      const std::vector<std::shared_ptr<Type>>& arg_types, const Position& pos);
  std::shared_ptr<Type> infer_member_access_type(
      std::shared_ptr<Type> object_type, const std::string& member_name,
      const Position& pos);
  std::shared_ptr<Type> infer_index_access_type(
      std::shared_ptr<Type> container_type, std::shared_ptr<Type> index_type,
      const Position& pos);

  // Lambda and closure inference
  std::shared_ptr<Type> infer_lambda_type(ast::LambdaExpression* lambda);
  std::shared_ptr<Type> infer_closure_type(ast::LambdaExpression* lambda);

  // Array and collection inference
  std::shared_ptr<Type> infer_array_literal_type(
      const std::vector<std::shared_ptr<Type>>& element_types);
  std::shared_ptr<Type> infer_object_literal_type(
      const std::unordered_map<std::string, std::shared_ptr<Type>>& fields);

  // Control flow inference
  std::shared_ptr<Type> infer_if_expression_type(
      std::shared_ptr<Type> condition_type, std::shared_ptr<Type> then_type,
      std::shared_ptr<Type> else_type);
  std::shared_ptr<Type> infer_match_expression_type(
      const std::vector<std::shared_ptr<Type>>& case_types);

  // Generic type inference
  void enter_generic_scope();
  void exit_generic_scope();
  void bind_generic(const std::string& name, std::shared_ptr<TypeVariable> var);
  std::shared_ptr<TypeVariable> lookup_generic(const std::string& name);

  // Error handling and reporting
  void report_unification_error(std::shared_ptr<Type> type1,
                                std::shared_ptr<Type> type2,
                                const Position& pos,
                                const std::string& context = "");
  void report_inference_error(const std::string& message, const Position& pos);

  // Utilities
  bool occurs_check(std::shared_ptr<TypeVariable> var,
                    std::shared_ptr<Type> type);
  std::shared_ptr<Type> resolve_type(std::shared_ptr<Type> type);
  std::vector<std::shared_ptr<TypeVariable>> free_variables(
      std::shared_ptr<Type> type);

  // Statistics and debugging
  void print_constraints() const;
  void print_substitutions() const;
  void print_statistics() const;
  void reset_statistics();

  // Cache management
  void cache_type(const ast::ASTNode* node, std::shared_ptr<Type> type);
  std::shared_ptr<Type> get_cached_type(const ast::ASTNode* node);
  void clear_cache();

 private:
  // Internal constraint solving
  bool solve_equality_constraint(const TypeConstraint& constraint);
  bool solve_subtype_constraint(const TypeConstraint& constraint);
  bool solve_member_constraint(const TypeConstraint& constraint);

  // Internal unification helpers
  bool unify_primitive_types(std::shared_ptr<PrimitiveType> t1,
                             std::shared_ptr<PrimitiveType> t2);
  bool unify_array_types(std::shared_ptr<ArrayType> t1,
                         std::shared_ptr<ArrayType> t2);
  bool unify_function_types(std::shared_ptr<FunctionType> t1,
                            std::shared_ptr<FunctionType> t2);
  bool unify_class_types(std::shared_ptr<ClassType> t1,
                         std::shared_ptr<ClassType> t2);

  // Type instantiation helpers
  std::shared_ptr<Type> fresh_type_instance(std::shared_ptr<Type> type);
  std::unordered_map<std::string, std::shared_ptr<TypeVariable>>
  create_fresh_variables(const std::vector<std::string>& generic_names);
};

/**
 * RAII helper for managing generic type scopes
 */
class GenericScope {
 private:
  TypeInference& inference_;

 public:
  explicit GenericScope(TypeInference& inf) : inference_(inf) {
    inference_.enter_generic_scope();
  }

  ~GenericScope() { inference_.exit_generic_scope(); }

  // Non-copyable but movable
  GenericScope(const GenericScope&) = delete;
  GenericScope& operator=(const GenericScope&) = delete;
  GenericScope(GenericScope&&) = default;
  GenericScope& operator=(GenericScope&&) = default;
};

/**
 * Utility functions for type inference
 */
std::string constraint_type_to_string(TypeConstraint::ConstraintType type);
bool is_numeric_type(std::shared_ptr<Type> type);
bool is_comparable_type(std::shared_ptr<Type> type);
bool is_iterable_type(std::shared_ptr<Type> type);
std::shared_ptr<Type> get_common_supertype(std::shared_ptr<Type> t1,
                                           std::shared_ptr<Type> t2);

}  // namespace sivert::semantic

#endif
