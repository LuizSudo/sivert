#include "type_checker.hpp"
#include <algorithm>
#include "../../parser/ast/types.hpp"

namespace sivert::semantic::types {

using namespace sivert::ast;

void TypeChecker::predeclare_builtin_functions() {
  {
    std::vector<std::shared_ptr<Type>> params;
    params.push_back(registry_.string_type());
    auto ft = registry_.make_function(params, registry_.void_type());
    function_types_["println"] = ft;

    Symbol sym{"println", SymbolKind::FUNCTION, Position{1, 1, 0}, "", false,
               true};
    symbols_.define(sym);
  }

  {
    std::vector<std::shared_ptr<Type>> params;
    params.push_back(registry_.int_type());
    auto ret = registry_.make_array(registry_.int_type());
    if (ret && !registry_.get(ret->to_string())) {
      registry_.register_type(ret->to_string(), ret);
    }
    auto ft = registry_.make_function(params, ret);
    function_types_["allocate_array"] = ft;

    Symbol sym{"allocate_array", SymbolKind::FUNCTION, Position{1, 1, 0}, "",
               false, true};
    symbols_.define(sym);
  }

  {
    std::vector<std::shared_ptr<Type>> params;
    params.push_back(registry_.int_type());
    auto ret = registry_.get("long");
    auto ft = registry_.make_function(params, ret ? ret : registry_.int_type());
    function_types_["tcp_listen"] = ft;

    Symbol sym{"tcp_listen", SymbolKind::FUNCTION, Position{1, 1, 0}, "", false,
               true};
    symbols_.define(sym);
  }

  {
    std::vector<std::shared_ptr<Type>> params;
    auto tlong = registry_.get("long");
    params.push_back(tlong ? tlong : registry_.int_type());
    auto ret = tlong ? tlong : registry_.int_type();
    auto ft = registry_.make_function(params, ret);
    function_types_["tcp_accept"] = ft;

    Symbol sym{"tcp_accept", SymbolKind::FUNCTION, Position{1, 1, 0}, "", false,
               true};
    symbols_.define(sym);
  }

  {
    std::vector<std::shared_ptr<Type>> params;
    auto tlong = registry_.get("long");
    params.push_back(tlong ? tlong : registry_.int_type());
    params.push_back(registry_.string_type());
    auto ft = registry_.make_function(params, registry_.int_type());
    function_types_["tcp_write_string"] = ft;

    Symbol sym{"tcp_write_string", SymbolKind::FUNCTION, Position{1, 1, 0}, "",
               false, true};
    symbols_.define(sym);
  }

  {
    std::vector<std::shared_ptr<Type>> params;
    auto tlong = registry_.get("long");
    params.push_back(tlong ? tlong : registry_.int_type());
    auto ft = registry_.make_function(params, registry_.void_type());
    function_types_["tcp_close"] = ft;

    Symbol sym{"tcp_close", SymbolKind::FUNCTION, Position{1, 1, 0}, "", false,
               true};
    symbols_.define(sym);
  }
}

void TypeChecker::check_program(Program& program) {
  for (auto& decl : program.declarations) {
    if (!decl) {
      continue;
    }

    if (auto* st = dynamic_cast<StructDeclNode*>(decl.get())) {
      if (!registry_.get(st->name)) {
        registry_.register_type(st->name, std::make_shared<ClassType>(st->name));
      }
      Symbol sym{st->name, SymbolKind::STRUCT, st->position, st->name, false,
                 st->is_exported};
      if (!symbols_.define(sym)) {
        error(st->position, "Redeclaration of struct '" + st->name + "'",
              "SEM104");
      }
      continue;
    }
    if (auto* cls = dynamic_cast<ClassDeclNode*>(decl.get())) {
      if (!registry_.get(cls->name)) {
        registry_.register_type(cls->name,
                                std::make_shared<ClassType>(cls->name));
      }
      Symbol sym{cls->name, SymbolKind::CLASS, cls->position, cls->name, false,
                 cls->is_exported};
      if (!symbols_.define(sym)) {
        error(cls->position, "Redeclaration of class '" + cls->name + "'",
              "SEM103");
      }
      continue;
    }
    if (auto* iface = dynamic_cast<InterfaceDeclNode*>(decl.get())) {
      if (!registry_.get(iface->name)) {
        registry_.register_type(iface->name,
                                std::make_shared<ClassType>(iface->name));
      }
      Symbol sym{iface->name, SymbolKind::INTERFACE, iface->position, iface->name,
                 false, iface->is_exported};
      if (!symbols_.define(sym)) {
        error(iface->position,
              "Redeclaration of interface '" + iface->name + "'", "SEM105");
      }
      continue;
    }
    if (auto* enm = dynamic_cast<EnumDeclNode*>(decl.get())) {
      if (!registry_.get(enm->name)) {
        std::vector<std::string> variant_names;
        variant_names.reserve(enm->variants.size());
        for (const auto& v : enm->variants) {
          variant_names.push_back(v.name);
        }
        registry_.register_type(enm->name,
                                std::make_shared<EnumType>(enm->name,
                                                           variant_names));
      }
      Symbol sym{enm->name, SymbolKind::ENUM, enm->position, enm->name, false,
                 enm->is_exported};
      if (!symbols_.define(sym)) {
        error(enm->position, "Redeclaration of enum '" + enm->name + "'",
              "SEM106");
      }
      continue;
    }
    if (auto* tr = dynamic_cast<TraitDeclNode*>(decl.get())) {
      if (!registry_.get(tr->name)) {
        registry_.register_type(tr->name, std::make_shared<TraitType>(tr->name));
      }
      Symbol sym{tr->name, SymbolKind::TRAIT, tr->position, tr->name, false,
                 tr->is_exported};
      if (!symbols_.define(sym)) {
        error(tr->position, "Redeclaration of trait '" + tr->name + "'",
              "SEM107");
      }
      continue;
    }
  }

  predeclare_builtin_functions();

  // Pre-declare top-level function symbols (for recursion and forward refs)
  for (auto& decl : program.declarations) {
    auto* f = dynamic_cast<FunctionDeclNode*>(decl.get());
    if (!f) {
      continue;
    }

    for (const auto& type_param : f->type_parameters) {
      if (type_param) {
        generic_parameters_[type_param->name] = std::make_shared<GenericType>(
            type_param->name, std::vector<std::shared_ptr<Type>>{});
      }
    }

    std::vector<std::shared_ptr<Type>> param_types;
    param_types.reserve(f->parameters.size());
    for (const auto& p : f->parameters) {
      if (p && p->parameter_type) {
        param_types.push_back(resolve_type_annotation(p->parameter_type));
      } else {
        param_types.push_back(registry_.void_type());
      }
    }

    auto ret = f->return_type ? resolve_type_annotation(f->return_type)
                              : registry_.void_type();
    if (!ret) {
      ret = registry_.void_type();
    }

    auto ft = registry_.make_function(param_types, ret);
    function_types_[f->name] = ft;

    Symbol sym{f->name, SymbolKind::FUNCTION, f->position, "", false,
               f->is_exported};
    if (!symbols_.define(sym)) {
      error(f->position, "Redeclaration of function '" + f->name + "'",
            "SEM102");
    }
  }

  // Analyze program
  program.accept(*this);

  // Validate trait contracts from the source declarations as well. Keeping
  // this pass over the AST avoids relying on registry entries that may be
  // shadowed by forward declarations during the first pass.
  auto named_type = [](const ast::TypeNode* type) -> std::string {
    if (auto* ref = dynamic_cast<const ast::TypeReferenceNode*>(type))
      return ref->name;
    if (auto* simple = dynamic_cast<const ast::SimpleTypeNode*>(type))
      return simple->name;
    return {};
  };
  std::unordered_map<std::string, std::unordered_set<std::string>> required;
  for (const auto& decl : program.declarations) {
    auto* trait = dynamic_cast<TraitDeclNode*>(decl.get());
    if (!trait) continue;
    for (const auto& member : trait->members) {
      auto* method = dynamic_cast<FunctionDeclNode*>(member.get());
      if (method && (!method->body || method->body->statements.empty()))
        required[trait->name].insert(method->name);
    }
  }
  for (const auto& decl : program.declarations) {
    auto* impl = dynamic_cast<ImplDeclNode*>(decl.get());
    if (!impl || !impl->trait_type || !*impl->trait_type) continue;
    const auto trait_name = named_type(impl->trait_type->get());
    auto missing = required.find(trait_name);
    if (trait_name.empty() || missing == required.end()) continue;
    std::unordered_set<std::string> methods;
    for (const auto& member : impl->members)
      if (auto* method = dynamic_cast<FunctionDeclNode*>(member.get()))
        methods.insert(method->name);
    for (const auto& method : missing->second)
      if (!methods.contains(method))
        error(impl->position, "Trait implementation for '" + trait_name +
              "' is missing required method '" + method + "'", "SEM744");
  }
}

std::shared_ptr<Type> TypeChecker::get_type(const ASTNode* node) const {
  auto it = type_cache_.find(node);
  return (it != type_cache_.end()) ? it->second : nullptr;
}

void TypeChecker::set_type(const ASTNode* node, std::shared_ptr<Type> type) {
  type_cache_[node] = std::move(type);
}

// Helper reporting
void TypeChecker::error(const Position& pos, const std::string& message,
                        const std::string& code,
                        const std::string& suggestion) {
  reporter_.report_error(message, pos, code, suggestion);
}

void TypeChecker::warning(const Position& pos, const std::string& message,
                          const std::string& code,
                          const std::string& suggestion) {
  reporter_.report_warning(message, pos, code, suggestion);
}

// Resolve a type annotation from a TypeNode (simple mapping by to_string for
// now)
std::shared_ptr<Type> TypeChecker::resolve_type_annotation(
    const ast::TypeNodePtr& type_node) {
  if (!type_node)
    return nullptr;

  if (auto* simple = dynamic_cast<const ast::SimpleTypeNode*>(type_node.get())) {
    if (auto it = generic_parameters_.find(simple->name);
        it != generic_parameters_.end())
      return it->second;
    if (auto t = registry_.get(simple->name)) {
      return t;
    }
    error(type_node->position, "Unknown type '" + simple->name + "'", "SEM401");
    return registry_.void_type();
  }

  if (auto* ref = dynamic_cast<const ast::TypeReferenceNode*>(type_node.get())) {
    if (auto it = generic_parameters_.find(ref->name);
        it != generic_parameters_.end())
      return it->second;
    if (auto t = registry_.get(ref->name)) {
      return t;
    }
    error(type_node->position, "Unknown type '" + ref->name + "'", "SEM401");
    return registry_.void_type();
  }

  if (auto* arr = dynamic_cast<const ast::ArrayTypeNode*>(type_node.get())) {
    auto elem =
        arr->element_type ? resolve_type_annotation(arr->element_type) : nullptr;
    if (!elem) {
      error(type_node->position,
            "Array type is missing element type annotation", "SEM401");
      elem = registry_.void_type();
    }
    auto at = registry_.make_array(elem);
    if (at && !registry_.get(at->to_string())) {
      registry_.register_type(at->to_string(), at);
    }
    return at;
  }

  if (auto* opt = dynamic_cast<const ast::OptionalTypeNode*>(type_node.get())) {
    auto base = opt->base_type ? resolve_type_annotation(opt->base_type) : nullptr;
    if (!base) {
      error(type_node->position,
            "Optional type is missing base type annotation", "SEM401");
      base = registry_.void_type();
    }
    auto ot = registry_.make_optional(base);
    if (ot && !registry_.get(ot->to_string())) {
      registry_.register_type(ot->to_string(), ot);
    }
    return ot;
  }

  if (auto* ref = dynamic_cast<const ast::ReferenceTypeNode*>(type_node.get())) {
    auto base = ref->referenced_type
                    ? resolve_type_annotation(ref->referenced_type)
                    : nullptr;
    if (!base) {
      error(type_node->position,
            "Reference type is missing referenced type annotation", "SEM401");
      base = registry_.void_type();
    }
    auto rt = registry_.make_reference(base, ref->is_mutable);
    if (rt && !registry_.get(rt->to_string())) {
      registry_.register_type(rt->to_string(), rt);
    }
    return rt;
  }

  if (auto* tup = dynamic_cast<const ast::TupleTypeNode*>(type_node.get())) {
    std::vector<std::shared_ptr<Type>> elems;
    elems.reserve(tup->element_types.size());
    for (const auto& e : tup->element_types) {
      elems.push_back(e ? resolve_type_annotation(e) : registry_.void_type());
    }
    return registry_.make_tuple(elems);
  }

  if (auto* uni = dynamic_cast<const ast::UnionTypeNode*>(type_node.get())) {
    std::vector<std::shared_ptr<Type>> ts;
    ts.reserve(uni->types.size());
    for (const auto& tnode : uni->types) {
      ts.push_back(tnode ? resolve_type_annotation(tnode) : registry_.void_type());
    }
    return registry_.make_union(ts);
  }

  if (auto* fn = dynamic_cast<const ast::FunctionTypeNode*>(type_node.get())) {
    std::vector<std::shared_ptr<Type>> params;
    params.reserve(fn->parameter_types.size());
    for (const auto& p : fn->parameter_types) {
      params.push_back(p ? resolve_type_annotation(p) : registry_.void_type());
    }
    auto ret = fn->return_type ? resolve_type_annotation(fn->return_type)
                               : registry_.void_type();
    return registry_.make_function(params, ret ? ret : registry_.void_type());
  }

  if (auto* gen = dynamic_cast<const ast::GenericTypeNode*>(type_node.get())) {
    std::vector<std::shared_ptr<Type>> args;
    args.reserve(gen->type_arguments.size());
    for (const auto& a : gen->type_arguments) {
      args.push_back(a ? resolve_type_annotation(a) : registry_.void_type());
    }
    return registry_.make_generic(gen->name, args);
  }

  if (auto* res = dynamic_cast<const ast::ResultTypeNode*>(type_node.get())) {
    std::vector<std::shared_ptr<Type>> args;
    args.reserve(2);
    args.push_back(res->ok_type ? resolve_type_annotation(res->ok_type)
                                : registry_.void_type());
    args.push_back(res->error_type ? resolve_type_annotation(res->error_type)
                                   : registry_.void_type());
    return registry_.make_generic("Result", args);
  }

  auto pretty = type_node->to_string();
  error(type_node->position, "Unknown type annotation '" + pretty + "'", "SEM401");
  return registry_.void_type();
}

std::shared_ptr<Type> TypeChecker::infer_type(ast::Expression& expr) {
  expr.accept(*this);
  return get_type(&expr);
}

bool TypeChecker::check_type_compatibility(const Type& expected,
                                           const Type& actual,
                                           const Position& pos,
                                           const std::string& context) {
  if (!registry_.can_convert(actual, expected)) {
    std::string ctx = context.empty() ? std::string("") : (" in " + context);
    error(pos,
          "Type mismatch" + ctx + ": expected '" + expected.to_string() +
              "', got '" + actual.to_string() + "'",
          "SEM400");
    return false;
  }
  return true;
}

void TypeChecker::check_binary_operation(ast::BinaryOpNode& node) {
  auto lt = get_type(node.left.get());
  auto rt = get_type(node.right.get());
  if (!lt || !rt) {
    set_type(&node, registry_.void_type());
    return;
  }

  using BO = ast::BinaryOperator;
  switch (node.op) {
    case BO::ADD:
    case BO::SUBTRACT:
    case BO::MULTIPLY:
    case BO::DIVIDE:
    case BO::MODULO:
    case BO::POWER: {
      if (node.op == BO::ADD && lt->name == "string" && rt->name == "string") {
        set_type(&node, registry_.string_type());
        break;
      }

      if (lt->is_numeric() && rt->is_numeric()) {
        if (lt->name != rt->name) {
          error(node.position,
                "Arithmetic operands must have matching numeric types",
                "SEM301");
          set_type(&node, registry_.void_type());
          break;
        }
        auto ct = registry_.common_type(*lt, *rt);
        set_type(&node, ct ? ct : registry_.int_type());
      } else {
        error(node.position, "Arithmetic operators require numeric operands",
              "SEM301");
        set_type(&node, registry_.void_type());
      }
      break;
    }
    case BO::EQUAL:
    case BO::NOT_EQUAL:
    case BO::LESS:
    case BO::GREATER:
    case BO::LESS_EQUAL:
    case BO::GREATER_EQUAL:
    case BO::LOGICAL_AND:
    case BO::LOGICAL_OR: {
      const bool logical = node.op == BO::LOGICAL_AND ||
                           node.op == BO::LOGICAL_OR;
      const bool valid = logical
                             ? (lt->name == "bool" && rt->name == "bool")
                             : (node.op == BO::EQUAL || node.op == BO::NOT_EQUAL
                                    ? registry_.are_compatible(*lt, *rt) ||
                                          (lt->is_numeric() && rt->is_numeric())
                                    : (lt->is_numeric() && rt->is_numeric() &&
                                       lt->name == rt->name));
      if (!valid) {
        error(node.position,
              logical ? "Logical operators require boolean operands"
                      : "Comparison operands have incompatible types",
              "SEM303");
      }
      set_type(&node, registry_.bool_type());
      break;
    }
    default:
      set_type(&node, registry_.void_type());
  }
}

void TypeChecker::check_unary_operation(ast::UnaryOpNode& node) {
  auto t = get_type(node.operand.get());
  using UO = ast::UnaryOperator;
  switch (node.op) {
    case UO::PLUS:
    case UO::MINUS:
      if (t && t->is_numeric())
        set_type(&node, t);
      else {
        error(node.position, "Unary +/- requires numeric operand", "SEM302");
        set_type(&node, registry_.void_type());
      }
      break;
    case UO::LOGICAL_NOT:
      set_type(&node, registry_.bool_type());
      break;
    case UO::REF:
    case UO::REF_MUT:
      if (!t) {
        set_type(&node, registry_.void_type());
        break;
      }
      {
        bool is_mut = (node.op == UO::REF_MUT);
        auto rt = registry_.make_reference(t, is_mut);
        if (rt && !registry_.get(rt->to_string())) {
          registry_.register_type(rt->to_string(), rt);
        }
        set_type(&node, rt ? rt : registry_.void_type());
      }
      break;
    case UO::ADDRESS_OF:
    case UO::BORROW:
      set_type(&node, t ? t : registry_.void_type());
      break;
    default:
      set_type(&node, registry_.void_type());
  }
}

void TypeChecker::check_assignment_compatibility(ast::AssignmentNode& node) {
  auto lt = get_type(node.left.get());
  auto rt = get_type(node.right.get());
  if (!lt || !rt)
    return;
  check_type_compatibility(*lt, *rt, node.position, "assignment");
}

void TypeChecker::check_function_call(ast::CallNode& node) {
  auto callee_type = get_type(node.callee.get());

  // Handle non-function callees
  if (!callee_type) {
    error(node.position, "Cannot determine type of function being called",
          "SEM700");
    set_type(&node, registry_.void_type());
    return;
  }

  if (callee_type->kind != TypeKind::FUNCTION) {
    if (auto* ident =
            dynamic_cast<ast::IdentifierNode*>(node.callee.get())) {
      if (auto t = registry_.get(ident->name)) {
        if (t->kind == TypeKind::CLASS && !node.arguments.empty()) {
          auto cls = std::static_pointer_cast<ClassType>(t);
          if (auto* literal = dynamic_cast<ObjectLiteralNode*>(
                  node.arguments.front().value.get())) {
            for (const auto& property : literal->properties) {
              auto* field = cls->find_member(property.key);
              if (!field || field->kind != ClassMember::MemberKind::FIELD) {
                error(property.value ? property.value->position : node.position,
                      "Unknown field '" + property.key + "' in '" +
                          ident->name + "' initializer",
                      "SEM702");
                continue;
              }
              if (property.value) {
                property.value->accept(*this);
                if (field->type) {
                  auto actual = get_type(property.value.get());
                  if (actual)
                    check_type_compatibility(*field->type, *actual,
                                             property.value->position,
                                             "struct field '" + property.key +
                                                 "'");
                }
              }
            }
          }
        }
        set_type(&node, t);
        return;
      }
    }

    error(node.position,
          "Cannot call non-function type '" + callee_type->to_string() + "'",
          "SEM701");
    set_type(&node, registry_.void_type());
    return;
  }

  auto fn = std::static_pointer_cast<FunctionType>(callee_type);

  // Check argument count (considering variadic functions)
  size_t required_args = fn->parameters.size();
  size_t provided_args = node.arguments.size();

  if (fn->is_variadic) {
    // Variadic functions need at least the required parameters
    if (provided_args < required_args) {
      error(node.position,
            "Too few arguments for variadic function: expected at least " +
                std::to_string(required_args) + ", got " +
                std::to_string(provided_args),
            "SEM702");
    }
  } else {
    // Non-variadic functions need exact match
    if (provided_args != required_args) {
      error(node.position,
            "Argument count mismatch: expected " +
                std::to_string(required_args) + ", got " +
                std::to_string(provided_args),
            "SEM703");
    }
  }

  // Type-check each provided argument against corresponding parameter
  size_t args_to_check = std::min(provided_args, required_args);
  for (size_t i = 0; i < args_to_check; ++i) {
    if (!node.arguments[i].value) {
      error(node.position,
            "Internal error: argument " + std::to_string(i + 1) +
                " is missing a value",
            "SEM999");
      continue;
    }
    auto arg_type = get_type(node.arguments[i].value.get());
    if (!arg_type) {
      error(node.arguments[i].value->position,
            "Cannot determine type of argument " + std::to_string(i + 1),
            "SEM704");
      continue;
    }

    auto param_type = fn->parameters[i];
    if (!registry_.can_convert(*arg_type, *param_type)) {
      error(node.arguments[i].value->position,
            "Type mismatch for argument " + std::to_string(i + 1) +
                ": expected '" + param_type->to_string() + "', got '" +
                arg_type->to_string() + "'",
            "SEM705");
    }
  }

  // For variadic functions, check that extra arguments have valid types
  if (fn->is_variadic && provided_args > required_args) {
    for (size_t i = required_args; i < provided_args; ++i) {
      if (!node.arguments[i].value) {
        error(node.position,
              "Internal error: variadic argument " + std::to_string(i + 1) +
                  " is missing a value",
              "SEM999");
        continue;
      }
      auto arg_type = get_type(node.arguments[i].value.get());
      if (!arg_type) {
        error(node.arguments[i].value->position,
              "Cannot determine type of variadic argument " +
                  std::to_string(i + 1),
              "SEM706");
      }
      // Additional validation for variadic args could be added here
      // (e.g., ensuring they're compatible with common variadic types)
    }
  }

  // Set the return type of the call expression
  set_type(&node, fn->return_type);
}

// Visitor implementations

// Program
void TypeChecker::visit(Program& node) {
  for (auto& decl : node.declarations) {
    if (decl) {
      decl->accept(*this);
    }
  }
}

void TypeChecker::visit(DeclarationStmtNode& node) {
  if (node.declaration) {
    node.declaration->accept(*this);
  } else {
    error(node.position, "Internal error: declaration statement is null",
          "SEM999");
  }
}

// Literals
void TypeChecker::visit(IntegerLiteralNode& node) {
  set_type(&node, registry_.int_type());
}
void TypeChecker::visit(FloatLiteralNode& node) {
  set_type(&node, registry_.float_type());
}
void TypeChecker::visit(StringLiteralNode& node) {
  set_type(&node, registry_.string_type());
}
void TypeChecker::visit(BooleanLiteralNode& node) {
  set_type(&node, registry_.bool_type());
}
void TypeChecker::visit(NullLiteralNode& node) {
  set_type(&node, registry_.make_optional(registry_.void_type()));
}

void TypeChecker::visit(ArrayLiteralNode& node) {
  // Infer from first element; ensure compatibility
  if (node.elements.empty()) {
    set_type(&node, registry_.make_array(registry_.void_type()));
    return;
  }
  node.elements[0]->accept(*this);
  auto elem_t = get_type(node.elements[0].get());
  for (size_t i = 1; i < node.elements.size(); ++i) {
    node.elements[i]->accept(*this);
    auto t = get_type(node.elements[i].get());
    if (t && elem_t) {
      auto common = registry_.common_type(*elem_t, *t);
      if (!common) {
        error(node.elements[i]->position,
              "Array elements must have compatible types", "SEM304");
      } else {
        elem_t = std::move(common);
      }
    }
  }
  set_type(&node,
           registry_.make_array(elem_t ? elem_t : registry_.void_type()));
}

void TypeChecker::visit(ObjectLiteralNode& node) {
  // Analyze object literal properties to create a structural type

  if (node.properties.empty()) {
    // Empty object - create a generic object type
    auto empty_object_type = std::make_shared<ClassType>("Object");
    set_type(&node, empty_object_type);
    return;
  }

  // Create a structural object type based on the properties
  auto object_type = std::make_shared<ClassType>("Object");
  bool has_errors = false;

  for (const auto& prop : node.properties) {
    if (prop.is_spread) {
      // Handle spread syntax: {...obj}
      if (prop.value) {
        prop.value->accept(*this);
        auto spread_type = get_type(prop.value.get());
        if (!spread_type) {
          error(prop.value->position,
                "Cannot determine type of spread expression", "SEM710");
          has_errors = true;
          continue;
        }

        // Merge properties from the spread type into the current object type
        if (spread_type->kind != TypeKind::CLASS) {
          error(prop.value->position,
                "Cannot spread non-object type '" + spread_type->to_string() +
                    "'",
                "SEM711");
          has_errors = true;
        } else {
          // Cast to ClassType to access members
          auto spread_class = std::static_pointer_cast<ClassType>(spread_type);

          // Merge fields from spread object
          for (const auto& spread_field : spread_class->fields) {
            if (object_type->find_member(spread_field.name)) {
              // Property will be overridden by later explicit properties
              // This is valid JavaScript/TypeScript behavior
              continue;
            }

            if (!object_type->add_field(spread_field.name, spread_field.type,
                                        spread_field.is_public,
                                        spread_field.is_static)) {
              error(prop.value->position,
                    "Failed to merge field '" + spread_field.name +
                        "' from spread object",
                    "SEM717");
              has_errors = true;
            }
          }

          // Merge methods from spread object
          for (const auto& spread_method : spread_class->methods) {
            if (object_type->find_member(spread_method.name)) {
              // Method will be overridden by later explicit properties
              continue;
            }

            auto method_func_type =
                std::static_pointer_cast<FunctionType>(spread_method.type);
            if (!object_type->add_method(spread_method.name, method_func_type,
                                         spread_method.is_public,
                                         spread_method.is_static,
                                         spread_method.is_virtual)) {
              error(prop.value->position,
                    "Failed to merge method '" + spread_method.name +
                        "' from spread object",
                    "SEM718");
              has_errors = true;
            }
          }
        }
      }
      continue;
    }

    // Regular property
    if (!prop.value) {
      error(node.position, "Property '" + prop.key + "' has no value",
            "SEM712");
      has_errors = true;
      continue;
    }

    // Type-check the property value
    prop.value->accept(*this);
    auto prop_type = get_type(prop.value.get());

    if (!prop_type) {
      error(prop.value->position,
            "Cannot determine type of property '" + prop.key + "'", "SEM713");
      has_errors = true;
      continue;
    }

    // Add property to the object type
    if (prop.is_method) {
      // Method property
      if (prop_type->kind == TypeKind::FUNCTION) {
        auto func_type = std::static_pointer_cast<FunctionType>(prop_type);
        if (!object_type->add_method(prop.key, func_type, true, false, false)) {
          error(node.position,
                "Duplicate method '" + prop.key + "' in object literal",
                "SEM714");
          has_errors = true;
        }
      } else {
        error(prop.value->position,
              "Method property '" + prop.key +
                  "' must have function type, got '" + prop_type->to_string() +
                  "'",
              "SEM715");
        has_errors = true;
      }
    } else {
      // Regular field property
      if (!object_type->add_field(prop.key, prop_type, true, false)) {
        error(node.position,
              "Duplicate property '" + prop.key + "' in object literal",
              "SEM716");
        has_errors = true;
      }
    }
  }

  if (has_errors) {
    // If there were errors, fall back to a generic object type
    set_type(&node, std::make_shared<ClassType>("Object"));
  } else {
    // Set the inferred structural type
    set_type(&node, object_type);
  }
}

void TypeChecker::visit(IdentifierNode& node) {
  auto sym = symbols_.resolve(node.name);
  if (!sym.has_value()) {
    error(node.position, "Use of undeclared identifier '" + node.name + "'",
          "SEM201");
    set_type(&node, registry_.void_type());
  } else {
    if (sym->kind == SymbolKind::FUNCTION) {
      auto it = function_types_.find(node.name);
      if (it != function_types_.end() && it->second) {
        set_type(&node, it->second);
        return;
      }
      set_type(&node, registry_.void_type());
      return;
    }
    if (!sym->type_name.empty()) {
      if (auto t = registry_.get(sym->type_name))
        set_type(&node, t);
      else
        set_type(&node, registry_.void_type());
    } else {
      set_type(&node, registry_.void_type());
    }
  }
}

void TypeChecker::visit(BinaryOpNode& node) {
  if (!node.left || !node.right) {
    error(node.position, "Internal error: binary operator missing operand",
          "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.left->accept(*this);
  node.right->accept(*this);
  check_binary_operation(node);
}

void TypeChecker::visit(UnaryOpNode& node) {
  if (!node.operand) {
    error(node.position, "Internal error: unary operator missing operand",
          "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.operand->accept(*this);
  check_unary_operation(node);
}

void TypeChecker::visit(AssignmentNode& node) {
  if (!node.left || !node.right) {
    error(node.position, "Internal error: assignment missing operand", "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.left->accept(*this);
  node.right->accept(*this);

  // Enforce const: assignment to an immutable variable is an error.
  if (auto* ident = dynamic_cast<ast::IdentifierNode*>(node.left.get())) {
    auto sym = symbols_.resolve(ident->name);
    if (sym.has_value() && sym->kind == SymbolKind::VARIABLE &&
        !sym->is_mutable) {
      error(node.position,
            "Cannot assign to const variable '" + ident->name + "'", "SEM110");
    }
  }

  check_assignment_compatibility(node);
  auto lt = get_type(node.left.get());
  set_type(&node, lt ? lt : registry_.void_type());
}

void TypeChecker::visit(TernaryNode& node) {
  if (!node.condition || !node.true_expr || !node.false_expr) {
    error(node.position, "Internal error: ternary expression is incomplete",
          "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.condition->accept(*this);
  node.true_expr->accept(*this);
  node.false_expr->accept(*this);
  auto t1 = get_type(node.true_expr.get());
  auto t2 = get_type(node.false_expr.get());
  if (t1 && t2)
    set_type(&node, registry_.common_type(*t1, *t2));
  else
    set_type(&node, registry_.void_type());
}

void TypeChecker::visit(CallNode& node) {
  if (!node.callee) {
    error(node.position, "Internal error: call expression missing callee",
          "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.callee->accept(*this);
  for (auto& arg : node.arguments) {
    if (arg.value) {
      arg.value->accept(*this);
    } else {
      error(node.position, "Internal error: call argument is missing value",
            "SEM999");
    }
  }
  check_function_call(node);
}

void TypeChecker::visit(MemberAccessNode& node) {
  if (!node.object) {
    error(node.position, "Internal error: member access missing object",
          "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.object->accept(*this);
  auto obj_t = get_type(node.object.get());
  if (!obj_t) {
    set_type(&node, registry_.void_type());
    return;
  }

  if (obj_t->kind == TypeKind::REFERENCE) {
    auto ref_t = std::static_pointer_cast<ReferenceType>(obj_t);
    obj_t = ref_t && ref_t->referenced_type ? ref_t->referenced_type : obj_t;
  }

  if (node.member == "to_string") {
    auto ft = registry_.make_function({}, registry_.string_type());
    set_type(&node, ft);
    return;
  }

  if (obj_t->kind == TypeKind::CLASS) {
    auto cls = std::static_pointer_cast<ClassType>(obj_t);
    if (auto* mem = cls->find_member(node.member)) {
      set_type(&node, mem->type ? mem->type : registry_.void_type());
      return;
    }
    if (!node.is_safe_navigation) {
      error(node.position, "Unknown member '" + node.member + "' on type '" +
                               obj_t->to_string() + "'",
            "SEM703");
    }
  }

  set_type(&node, registry_.void_type());
}

void TypeChecker::visit(IndexAccessNode& node) {
  if (!node.object || !node.index) {
    error(node.position, "Internal error: index access missing operand",
          "SEM999");
    set_type(&node, registry_.void_type());
    return;
  }
  node.object->accept(*this);
  node.index->accept(*this);
  auto obj_t = get_type(node.object.get());
  if (!obj_t) {
    set_type(&node, registry_.void_type());
    return;
  }

  if (obj_t->kind == TypeKind::REFERENCE) {
    auto ref_t = std::static_pointer_cast<ReferenceType>(obj_t);
    obj_t = ref_t && ref_t->referenced_type ? ref_t->referenced_type : obj_t;
  }

  if (obj_t->kind == TypeKind::ARRAY) {
    auto arr = std::static_pointer_cast<ArrayType>(obj_t);
    set_type(&node, arr->element ? arr->element : registry_.void_type());
    return;
  }

  set_type(&node, registry_.void_type());
}

void TypeChecker::visit(LambdaNode& node) {
  // Build function type from parameters and return_type if present
  std::vector<std::shared_ptr<Type>> params;
  symbols_.push_scope();
  for (auto& p : node.parameters) {
    auto pt = p->parameter_type ? resolve_type_annotation(p->parameter_type)
                                : registry_.void_type();
    params.push_back(pt);
    symbols_.define(Symbol{p->name, SymbolKind::PARAMETER, p->position,
                           pt->to_string(), false, false});
  }
  auto ret = node.return_type ? resolve_type_annotation(node.return_type)
                              : registry_.void_type();
  auto fnt = registry_.make_function(params, ret);
  set_type(&node, fnt);
  expected_return_types_.push(fnt->return_type);
  if (node.body)
    node.body->accept(*this);
  expected_return_types_.pop();
  symbols_.pop_scope();
}

// Statements
void TypeChecker::visit(BlockStmtNode& node) {
  symbols_.push_scope();
  for (auto& s : node.statements) {
    if (s) {
      s->accept(*this);
    }
  }
  symbols_.pop_scope();
}

void TypeChecker::visit(ExpressionStmtNode& node) {
  if (node.expression)
    node.expression->accept(*this);
}

void TypeChecker::visit(IfStmtNode& node) {
  if (!node.condition) {
    error(node.position, "Internal error: if statement missing condition",
          "SEM999");
    return;
  }
  node.condition->accept(*this);
  auto ct = get_type(node.condition.get());
  if (ct && ct->name != "bool") {
    warning(node.condition->position, "If condition is not boolean", "SEMW101");
  }
  if (node.then_body)
    node.then_body->accept(*this);
  for (auto& ei : node.else_ifs) {
    if (!ei.condition) {
      error(node.position, "Internal error: else-if missing condition", "SEM999");
      continue;
    }
    ei.condition->accept(*this);
    if (auto t = get_type(ei.condition.get()); t && t->name != "bool") {
      warning(ei.condition->position, "Elif condition is not boolean",
              "SEMW101");
    }
    if (ei.body)
      ei.body->accept(*this);
  }
  if (node.else_body)
    node.else_body->accept(*this);
}

void TypeChecker::visit(ForStmtNode& node) {
  symbols_.push_scope();

  if (node.loop_type == ast::ForLoopType::TRADITIONAL) {
    if (node.init)
      node.init->accept(*this);
    if (node.condition) {
      node.condition->accept(*this);
      if (auto t = get_type(node.condition.get()); t && t->name != "bool") {
        warning(node.condition->position, "For condition is not boolean",
                "SEMW101");
      }
    }
    if (node.update)
      node.update->accept(*this);
    if (node.body)
      node.body->accept(*this);
    symbols_.pop_scope();
    return;
  }

  if (node.iterable) {
    node.iterable->accept(*this);
  }

  std::shared_ptr<Type> loop_var_type = registry_.int_type();
  if (node.iterable) {
    if (auto it = get_type(node.iterable.get())) {
      if (it->kind == TypeKind::ARRAY) {
        auto arr = std::static_pointer_cast<ArrayType>(it);
        if (arr->element)
          loop_var_type = arr->element;
      }
    }
  }

  for (const auto& v : node.loop_variables) {
    symbols_.define(Symbol{v, SymbolKind::VARIABLE, node.position,
                           loop_var_type ? loop_var_type->to_string() : "",
                           true, false});
  }

  if (node.body)
    node.body->accept(*this);
  symbols_.pop_scope();
}

void TypeChecker::visit(WhileStmtNode& node) {
  symbols_.push_scope();
  if (!node.condition) {
    error(node.position, "Internal error: while statement missing condition",
          "SEM999");
    symbols_.pop_scope();
    return;
  }
  node.condition->accept(*this);
  if (auto t = get_type(node.condition.get()); t && t->name != "bool") {
    warning(node.condition->position, "While condition is not boolean",
            "SEMW101");
  }
  if (node.body)
    node.body->accept(*this);
  symbols_.pop_scope();
}

void TypeChecker::visit(LoopStmtNode& node) {
  enter_loop_context();
  if (node.body)
    node.body->accept(*this);
  exit_loop_context();
}

void TypeChecker::visit(MatchStmtNode& node) {
  if (!node.expression) {
    error(node.position, "Internal error: match statement missing expression",
          "SEM999");
    return;
  }
  node.expression->accept(*this);
  for (auto& arm : node.arms) {
    symbols_.push_scope();
    if (arm.guard)
      (*arm.guard)->accept(*this);
    if (arm.body)
      arm.body->accept(*this);
    symbols_.pop_scope();
  }
}

void TypeChecker::visit(ReturnStmtNode& node) {
  auto expected = expected_return_types_.empty() ? registry_.void_type()
                                                 : expected_return_types_.top();
  if (node.value) {
    node.value->accept(*this);
    if (auto vt = get_type(node.value.get())) {
      check_type_compatibility(*expected, *vt, node.position, "return");
    }
  } else if (expected->name != "void") {
    error(node.position, "Non-void function must return a value", "SEM502");
  }
  has_returned_ = true;
}

void TypeChecker::visit(BreakStmtNode& node) {
  if (in_loop_stack_.empty() || !in_loop_stack_.top()) {
    error(node.position, "'break' used outside of loop", "SEM801");
  }
}

void TypeChecker::visit(ContinueStmtNode& node) {
  if (in_loop_stack_.empty() || !in_loop_stack_.top()) {
    error(node.position, "'continue' used outside of loop", "SEM802");
  }
}

void TypeChecker::visit(ThrowStmtNode& node) {
  if (node.expression)
    node.expression->accept(*this);
}

void TypeChecker::visit(TryStmtNode& node) {
  if (node.try_body)
    node.try_body->accept(*this);
  for (auto& c : node.catch_clauses) {
    symbols_.push_scope();
    if (c.body)
      c.body->accept(*this);
    symbols_.pop_scope();
  }
  if (node.else_body)
    node.else_body->accept(*this);
  if (node.finally_body)
    node.finally_body->accept(*this);
}

// Declarations
void TypeChecker::visit(VariableDeclNode& node) {
  std::shared_ptr<Type> declared =
      node.declared_type ? resolve_type_annotation(node.declared_type)
                         : nullptr;
  std::shared_ptr<Type> init = nullptr;
  if (node.initializer)
    init = infer_type(*node.initializer);

  std::shared_ptr<Type> final_t = nullptr;
  if (declared && init) {
    if (!registry_.can_convert(*init, *declared)) {
      error(node.position,
            "Initializer type '" + init->to_string() +
                "' is not compatible with declared type '" +
                declared->to_string() + "'",
            "SEM601");
    }
    final_t = declared;
  } else if (declared) {
    final_t = declared;
  } else if (init) {
    final_t = init;
  } else {
    error(node.position,
          "Cannot infer type of variable '" + node.name +
              "' without initializer or annotation",
          "SEM602");
    final_t = registry_.void_type();
  }

  Symbol sym{node.name,
             SymbolKind::VARIABLE,
             node.position,
             final_t->to_string(),
             node.is_mutable,
             node.is_exported};
  if (!symbols_.define(sym)) {
    error(node.position, "Redeclaration of variable '" + node.name + "'",
          "SEM101");
  }
}

void TypeChecker::enter_function_context(const std::string& name,
                                         std::shared_ptr<Type> return_type) {
  current_function_.push(name);
  expected_return_types_.push(return_type);
  has_returned_ = false;
}

void TypeChecker::exit_function_context() {
  expected_return_types_.pop();
  current_function_.pop();
}

void TypeChecker::visit(FunctionDeclNode& node) {
  symbols_.push_scope();

  std::vector<std::shared_ptr<Type>> param_types;
  for (auto& p : node.parameters) {
    if (!p) {
      error(node.position, "Internal error: null parameter in function '" +
                               node.name + "'",
            "SEM999");
      continue;
    }
    auto pt = p->parameter_type ? resolve_type_annotation(p->parameter_type)
                                : registry_.void_type();
    param_types.push_back(pt);
    symbols_.define(Symbol{p->name, SymbolKind::PARAMETER, p->position,
                           pt->to_string(), false, false});
  }

  auto ret = node.return_type ? resolve_type_annotation(node.return_type)
                              : registry_.void_type();
  if (!ret) {
    ret = registry_.void_type();
  }

  enter_function_context(node.name, ret);
  if (node.body)
    node.body->accept(*this);
  if (ret->name != "void" && !has_returned_ && !node.is_external) {
    error(node.position, "Function may exit without returning a value",
          "SEM503");
  }
  exit_function_context();

  symbols_.pop_scope();
}

void TypeChecker::visit(ClassDeclNode& node) {
  // Register class type
  auto existing = registry_.get(node.name);
  auto cls = existing && existing->kind == TypeKind::CLASS
                 ? std::static_pointer_cast<ClassType>(existing)
                 : std::make_shared<ClassType>(node.name);
  for (auto& b : node.base_classes)
    cls->base_classes.push_back(b.name);
  for (auto& i : node.implemented_interfaces)
    cls->interfaces.push_back(i);
  registry_.register_type(node.name, cls);

  // Analyze members in a nested scope
  symbols_.push_scope();
  for (auto& member : node.members) {
    if (!member)
      continue;
    if (member->type == ast::NodeType::VARIABLE_DECL) {
      auto* field = static_cast<ast::VariableDeclNode*>(member.get());
      auto ft = field->declared_type ? resolve_type_annotation(field->declared_type)
                                     : registry_.void_type();
      cls->add_field(field->name, ft);
    }
    member->accept(*this);
  }
  symbols_.pop_scope();
}

void TypeChecker::visit(StructDeclNode& node) {
  // Treat structs similarly to classes for typing
  auto existing = registry_.get(node.name);
  auto cls = existing && existing->kind == TypeKind::CLASS
                 ? std::static_pointer_cast<ClassType>(existing)
                 : std::make_shared<ClassType>(node.name);
  for (auto& b : node.base_structs)
    cls->base_classes.push_back(b.name);
  registry_.register_type(node.name, cls);

  for (const auto& type_param : node.type_parameters) {
    if (type_param) {
      generic_parameters_[type_param->name] = std::make_shared<GenericType>(
          type_param->name, std::vector<std::shared_ptr<Type>>{});
    }
  }

  symbols_.push_scope();
  for (auto& member : node.members) {
    if (!member)
      continue;
    if (member->type == ast::NodeType::VARIABLE_DECL) {
      auto* field = static_cast<ast::VariableDeclNode*>(member.get());
      auto ft = field->declared_type ? resolve_type_annotation(field->declared_type)
                                     : registry_.void_type();
      cls->add_field(field->name, ft);
    }
    member->accept(*this);
  }
  symbols_.pop_scope();
}

void TypeChecker::visit(InterfaceDeclNode& node) {
  // Register interface as a type
  auto iface = std::make_shared<ClassType>(node.name);
  registry_.register_type(node.name, iface);

  symbols_.push_scope();
  for (auto& member : node.members)
    member->accept(*this);
  symbols_.pop_scope();
}

void TypeChecker::visit(EnumDeclNode& node) {
  // Extract variant names for EnumType construction
  std::vector<std::string> variant_names;
  variant_names.reserve(node.variants.size());

  for (const auto& variant : node.variants) {
    variant_names.push_back(variant.name);
  }

  // Create comprehensive enum type with variant tracking
  auto enum_type = std::make_shared<EnumType>(node.name, variant_names);

  // Set flags enum if it has explicit values that suggest bitfield usage
  bool might_be_flags = false;
  if (node.variants.size() > 1) {
    // Check if variants have explicit power-of-2 values (common flags pattern)
    size_t explicit_values = 0;
    for (const auto& variant : node.variants) {
      if (variant.value) {
        explicit_values++;
        // Could add more sophisticated power-of-2 detection here
      }
    }
    might_be_flags =
        (explicit_values > 0 && explicit_values == node.variants.size());
  }
  enum_type->is_flags = might_be_flags;

  // Register the enum type in the type registry
  registry_.register_type(node.name, enum_type);

  // Create a new scope for enum variants (they become constants in the enum's namespace)
  symbols_.push_scope();

  // Register each variant as a symbol in the enum's scope
  for (const auto& variant : node.variants) {
    // Type-check variant value if present
    if (variant.value && variant.value.value()) {
      variant.value.value()->accept(*this);
      auto value_type = get_type(variant.value.value().get());

      if (value_type) {
        // Validate that the value type is compatible with the underlying type
        if (node.underlying_type) {
          // Check compatibility with declared underlying type
          auto underlying_type = resolve_type_annotation(node.underlying_type);

          if (underlying_type) {
            // Validate that the underlying type is appropriate for enums
            if (!underlying_type->is_numeric()) {
              error(node.underlying_type->position,
                    "Enum underlying type must be numeric, got '" +
                        underlying_type->to_string() + "'",
                    "SEM723");
            }

            // Check if variant value is compatible with underlying type
            if (!registry_.are_compatible(*underlying_type, *value_type)) {
              // Try to see if there's a valid conversion
              if (!registry_.can_convert(*value_type, *underlying_type)) {
                error(variant.value.value()->position,
                      "Enum variant value type '" + value_type->to_string() +
                          "' is not compatible with underlying type '" +
                          underlying_type->to_string() + "'",
                      "SEM724");
              } else {
                // Issue a warning for implicit conversion
                warning(variant.value.value()->position,
                        "Implicit conversion from '" + value_type->to_string() +
                            "' to enum underlying type '" +
                            underlying_type->to_string() + "' for variant '" +
                            variant.name + "'",
                        "SEMW727",
                        "Consider explicit cast or use compatible type");
              }
            }

            // Additional validation for specific underlying types
            if (underlying_type->name == "char" ||
                underlying_type->name == "byte") {
              // For char/byte underlying types, ensure values fit in range
              if (value_type->name == "int") {
                // Warn about potential range issues for integer literals
                // Note: Full constant expression evaluation would be needed for complete validation
                warning(variant.value.value()->position,
                        "Integer value assigned to " + underlying_type->name +
                            " enum - ensure value fits in range",
                        "SEMW728",
                        underlying_type->name == "byte"
                            ? "Byte values should be in range 0-255"
                            : "Char values should be in range 0-127 (or "
                              "platform-specific)");
              }
            } else if (underlying_type->name == "bool") {
              // Boolean underlying type is unusual but valid in some contexts
              if (value_type->name != "bool" && value_type->name != "int") {
                error(variant.value.value()->position,
                      "Boolean enum variant values must be boolean or integer "
                      "(0/1), got '" +
                          value_type->to_string() + "'",
                      "SEM725");
              }
            }
          } else {
            error(
                node.underlying_type->position,
                "Cannot determine underlying type for enum '" + node.name + "'",
                "SEM726");
          }
        } else {
          // Default underlying type is int, so value should be numeric
          if (!value_type->is_numeric()) {
            error(variant.value.value()->position,
                  "Enum variant value must be numeric, got '" +
                      value_type->to_string() + "'",
                  "SEM721");
          }
        }
      }
    }

    // Register variant as a constant symbol of the enum type
    // In many languages, enum variants are accessible as EnumName::VariantName
    Symbol variant_symbol;
    variant_symbol.name = variant.name;
    variant_symbol.kind = SymbolKind::VARIABLE;  // Treated as constant
    variant_symbol.position = node.position;
    variant_symbol.type_name = node.name;  // Type is the enum itself
    variant_symbol.is_mutable = false;     // Enum variants are immutable

    if (!symbols_.define(variant_symbol)) {
      error(node.position,
            "Duplicate enum variant '" + variant.name + "' in enum '" +
                node.name + "'",
            "SEM722");
    }

    // Handle associated types for Rust-style enums
    if (!variant.associated_types.empty()) {
      // Create tuple types for variants with associated data
      // This enables rich enum variants like: Some(T), Error(String, int), etc.

      std::vector<std::shared_ptr<Type>> associated_type_list;
      associated_type_list.reserve(variant.associated_types.size());

      bool all_types_valid = true;
      for (const auto& assoc_type : variant.associated_types) {
        if (!assoc_type) {
          error(
              node.position,
              "Invalid associated type in enum variant '" + variant.name + "'",
              "SEM729");
          all_types_valid = false;
          continue;
        }

        // Type-check the associated type
        assoc_type->accept(*this);
        auto resolved_type = get_type(assoc_type.get());

        if (!resolved_type) {
          error(assoc_type->position,
                "Cannot resolve associated type in enum variant '" +
                    variant.name + "'",
                "SEM730");
          all_types_valid = false;
          continue;
        }

        associated_type_list.push_back(resolved_type);
      }

      if (all_types_valid && !associated_type_list.empty()) {
        // Create a tuple type for the variant's associated data
        auto variant_tuple_type = registry_.make_tuple(associated_type_list);

        // Register the variant as having a specific tuple type
        // This allows pattern matching and construction with typed data
        // Example: Some(42) where Some has associated type (int)

        // Create a specialized symbol for this variant that includes type information
        Symbol variant_with_data_symbol;
        variant_with_data_symbol.name = variant.name;
        variant_with_data_symbol.kind =
            SymbolKind::FUNCTION;  // Constructor-like
        variant_with_data_symbol.position = node.position;
        variant_with_data_symbol.type_name = variant_tuple_type->to_string();
        variant_with_data_symbol.is_mutable = false;

        // Create a function type for the variant constructor
        // This allows calling the variant like a function: Some(value)
        auto variant_constructor_type = registry_.make_function(
            associated_type_list,  // parameters are the associated types
            enum_type              // returns the enum type
        );

        // Store the constructor type information
        // This enables type checking of variant construction and pattern matching
        if (!symbols_.define(variant_with_data_symbol)) {
          // If we can't define it as a function, fall back to the simple variant
          warning(node.position,
                  "Could not register constructor for enum variant '" +
                      variant.name + "' with associated data",
                  "SEMW731",
                  "Variant will be available but constructor type checking may "
                  "be limited");
        }

        // Additional validation for complex associated types
        for (size_t i = 0; i < associated_type_list.size(); ++i) {
          const auto& assoc_type_resolved = associated_type_list[i];

          // Warn about potentially problematic associated types
          if (assoc_type_resolved->kind == TypeKind::FUNCTION) {
            warning(
                variant.associated_types[i]->position,
                "Function type as enum variant associated data may complicate "
                "pattern matching",
                "SEMW732",
                "Consider using function pointers or callable objects instead");
          }

          // Check for recursive enum types (advanced validation)
          if (assoc_type_resolved->name == node.name) {
            // Self-referential enum variant (like linked lists)
            // This is valid but requires careful handling
            warning(
                variant.associated_types[i]->position,
                "Recursive enum variant detected - ensure proper handling of "
                "infinite recursion",
                "SEMW733",
                "Consider using Box<" + node.name + "> or similar indirection");
          }
        }
      }
    }

    // Handle parameters for C++-style enum class constructors
    if (!variant.parameters.empty()) {
      for (const auto& param : variant.parameters) {
        if (param) {
          param->accept(*this);
        }
      }
    }
  }

  symbols_.pop_scope();

  // Additional validation for enum class vs regular enum
  if (node.is_class) {
    // Enum classes have stronger type safety - variants are not implicitly convertible
    // This affects how we handle the enum in type checking, but the EnumType handles this
  }
}

void TypeChecker::visit(TraitDeclNode& node) {
  // Create comprehensive trait type with full trait semantics
  auto trait_type = std::dynamic_pointer_cast<TraitType>(registry_.get(node.name));
  if (!trait_type)
    trait_type = std::make_shared<TraitType>(node.name);

  // Process super traits (trait inheritance)
  for (const auto& super_trait_name : node.super_traits) {
    // Validate that super trait exists
    auto super_trait_type = registry_.get(super_trait_name);
    if (!super_trait_type) {
      error(node.position,
            "Super trait '" + super_trait_name + "' not found for trait '" +
                node.name + "'",
            "SEM734");
      continue;
    }

    if (super_trait_type->kind != TypeKind::TRAIT) {
      error(node.position,
            "Super trait '" + super_trait_name + "' is not a trait type",
            "SEM735");
      continue;
    }

    trait_type->super_traits.push_back(super_trait_name);
  }

  // Process type parameters (generics)
  for (const auto& type_param : node.type_parameters) {
    if (!type_param)
      continue;

    // Type-check the type parameter
    type_param->accept(*this);

    // Create a generic type for the parameter
    auto generic_param_type = std::make_shared<GenericType>(
        type_param->name, std::vector<std::shared_ptr<Type>>{}
        // No type arguments for parameter itself
    );

    // Register the type parameter in the current scope
    // This allows it to be referenced within the trait definition
    registry_.register_type(type_param->name, generic_param_type);

    // Add to trait's type parameters list
    trait_type->type_parameters.push_back(generic_param_type);

    // Process type parameter bounds/constraints
    if (!type_param->bounds.empty()) {
      for (const auto& bound : type_param->bounds) {
        if (!bound)
          continue;

        // Type-check the bound
        auto bound_type = resolve_type_annotation(bound);

        if (!bound_type) {
          error(bound->position,
                "Cannot resolve type bound for parameter '" + type_param->name +
                    "'",
                "SEM743");
          continue;
        }

        // Validate that the bound is a trait or interface
        if (bound_type->kind != TypeKind::TRAIT &&
            bound_type->kind != TypeKind::INTERFACE) {
          error(bound->position,
                "Type parameter bound must be a trait or interface, got '" +
                    bound_type->to_string() + "'",
                "SEM744");
          continue;
        }

        // Store the bound information for constraint checking during trait resolution
        generic_param_type->add_trait_bound(type_param->name, bound_type);

        bool has_conflict = false;

        // Store multiple bounds if this parameter has multiple trait bounds
        if (!has_conflict && type_param->bounds.size() > 1) {
          std::vector<std::shared_ptr<Type>> all_bounds;
          for (const auto& bound_node : type_param->bounds) {
            if (bound_node) {
              bound_node->accept(*this);
              auto bound_type_multi = get_type(bound_node.get());
              if (bound_type_multi) {
                all_bounds.push_back(bound_type_multi);
              }
            }
          }

          if (all_bounds.size() > 1) {
            generic_param_type->add_multiple_bounds(type_param->name,
                                                    all_bounds);
          }
        }
      }
    } // Added closing brace here
    // Process default type (if any)
    if (type_param->default_type && type_param->default_type.value()) {
      auto default_type =
          resolve_type_annotation(type_param->default_type.value());

      if (!default_type) {
        error(type_param->default_type.value()->position,
              "Cannot resolve default type for parameter '" + type_param->name +
                  "'",
              "SEM743");
        continue;
      }

      // Validate that default type satisfies the bounds
      if (!generic_param_type->satisfies_constraints(type_param->name,
                                                     default_type)) {
        auto violations = generic_param_type->get_constraint_violations();
        std::string violation_msg = violations.empty()
                                          ? "unknown constraint violation"
                                          : violations[0];

        error(type_param->default_type.value()->position,
              "Default type '" + default_type->to_string() +
                  "' does not satisfy bounds for parameter '" +
                  type_param->name + "': " + violation_msg,
              "SEM748");
      }

      // Additional validation for specific default types
      if (default_type->kind == TypeKind::TRAIT) {
        warning(type_param->default_type.value()->position,
                "Using trait type as default for generic parameter may limit "
                "flexibility",
                "SEMW749",
                "Consider using a concrete type that implements the trait");
      }
    }

    // Validate type parameter name doesn't conflict with existing types
    if (registry_.get(type_param->name) &&
        registry_.get(type_param->name) != generic_param_type) {
      warning(type_param->position,
              "Type parameter '" + type_param->name + "' shadows existing type",
              "SEMW746",
              "Consider using a different name for the type parameter");
    }
  }

  // Process constraints
  for (const auto& constraint : node.constraints) {
    if (constraint) {
      constraint->accept(*this);
      // Trait bounds and where clauses would be processed here
    }
  }

  // Register the trait type before processing members (for self-references)
  registry_.register_type(node.name, trait_type);

  // Create new scope for trait members
  symbols_.push_scope();

  // Process trait members (methods, associated types, constants)
  for (const auto& member : node.members) {
    if (!member)
      continue;

    // Determine member type and add to trait
    if (auto* func_decl = dynamic_cast<FunctionDeclNode*>(member.get())) {
      // Method declaration in trait
      member->accept(*this);

      // Create function type for the method
      std::vector<std::shared_ptr<Type>> param_types;
      for (const auto& param : func_decl->parameters) {
        if (param && param->parameter_type) {
          auto param_type = resolve_type_annotation(param->parameter_type);
          if (param_type) {
            param_types.push_back(param_type);
          }
        }
      }

      std::shared_ptr<Type> return_type = registry_.void_type();
      if (func_decl->return_type) {
        func_decl->return_type->accept(*this);
        auto ret_type = get_type(func_decl->return_type.get());
        if (ret_type) {
          return_type = ret_type;
        }
      }

      auto method_type = registry_.make_function(param_types, return_type);

      // Determine if it's a required or default method
      // The parser represents a body-less trait signature as an empty block.
      // An empty implementation block remains a valid implementation.
      bool has_body = func_decl->body != nullptr &&
                      !func_decl->body->statements.empty();
      if (has_body) {
        // Default method (has implementation)
        if (!trait_type->add_default_method(func_decl->name, method_type)) {
          error(func_decl->position,
                "Duplicate method '" + func_decl->name + "' in trait '" +
                    node.name + "'",
                "SEM736");
        }
      } else {
        // Required method (no implementation)
        if (!trait_type->add_required_method(func_decl->name, method_type)) {
          error(func_decl->position,
                "Duplicate method '" + func_decl->name + "' in trait '" +
                    node.name + "'",
                "SEM737");
        }
      }

    } else if (auto* var_decl = dynamic_cast<VariableDeclNode*>(member.get())) {
      // Associated type or constant
      member->accept(*this);

      if (var_decl->declared_type) {
        var_decl->declared_type->accept(*this);
        auto var_type = get_type(var_decl->declared_type.get());

        if (var_type) {
          if (var_decl->kind == VariableKind::CONST) {
            // Trait constant
            if (!trait_type->add_constant(var_decl->name, var_type)) {
              error(var_decl->position,
                    "Duplicate constant '" + var_decl->name + "' in trait '" +
                        node.name + "'",
                    "SEM738");
            }
          } else {
            // Associated type
            std::shared_ptr<Type> default_type = nullptr;
            if (var_decl->initializer) {
              var_decl->initializer->accept(*this);
              default_type = get_type(var_decl->initializer.get());
            }

            if (!trait_type->add_associated_type(var_decl->name, var_type,
                                                 default_type,
                                                 var_decl->position)) {
              error(var_decl->position,
                    "Duplicate associated type '" + var_decl->name +
                        "' in trait '" + node.name + "'",
                    "SEM739");
            }
          }
        }
      }
    } else {
      // Other member types
      member->accept(*this);
    }
  }

  symbols_.pop_scope();

  // Perform trait analysis
  analyze_trait_properties(*trait_type, node);
}

void TypeChecker::visit(ImplDeclNode& node) {
  // Validate required members when an implementation targets a trait.
  if (node.trait_type.has_value() && *node.trait_type) {
    std::string trait_name = (*node.trait_type)->to_string();
    if (auto* reference = dynamic_cast<ast::TypeReferenceNode*>(
            node.trait_type->get())) {
      trait_name = reference->name;
    } else if (auto* simple = dynamic_cast<ast::SimpleTypeNode*>(
                   node.trait_type->get())) {
      trait_name = simple->name;
    }
    auto trait_base = registry_.get(trait_name);
    if (trait_base && trait_base->kind == TypeKind::TRAIT) {
      auto trait = std::static_pointer_cast<TraitType>(trait_base);
      std::unordered_set<std::string> implemented;
      for (const auto& member : node.members) {
        if (auto* function = dynamic_cast<FunctionDeclNode*>(member.get()))
          implemented.insert(function->name);
      }
      for (const auto& required : trait->required_methods) {
        if (!implemented.contains(required.name)) {
          error(node.position,
                "Trait implementation for '" + trait_name +
                    "' is missing required method '" + required.name + "'",
                "SEM744");
        }
      }
    }
  }

  symbols_.push_scope();
  for (auto& m : node.members)
    m->accept(*this);
  symbols_.pop_scope();
}

void TypeChecker::visit(ImportDeclNode& node) {
  // No-op here; module system would handle resolution
}

void TypeChecker::visit(ExportDeclNode& node) {
  // No-op here; marking symbols as exported would occur earlier
}

void TypeChecker::visit(ModuleDeclNode& node) {
  // Treat as a scope wrapper
  symbols_.push_scope();
  for (auto& d : node.declarations)
    d->accept(*this);
  symbols_.pop_scope();
}

void TypeChecker::enter_loop_context() {
  in_loop_stack_.push(true);
}
void TypeChecker::exit_loop_context() {
  if (!in_loop_stack_.empty())
    in_loop_stack_.pop();
}

void TypeChecker::check_unreachable_code(const ASTNode& /*node*/) {}
void TypeChecker::check_return_paths(const BlockStmtNode& /*block*/) {}

void TypeChecker::analyze_trait_properties(TraitType& trait_type,
                                           const ast::TraitDeclNode& node) {
  // Analyze trait properties and perform advanced validations

  // Check if trait is a marker trait (no methods or associated types)
  if (trait_type.required_methods.empty() &&
      trait_type.default_methods.empty() &&
      trait_type.associated_types.empty()) {
    trait_type.is_marker_trait = true;

    // Marker traits are often auto traits
    if (node.name == "Send" || node.name == "Sync" || node.name == "Copy" ||
        node.name == "Clone" || node.name == "Debug") {
      trait_type.is_auto_trait = true;
    }
  }

  // Check object safety
  bool object_safe = true;
  std::vector<std::string> violations;

  // Rule 1: Methods cannot have Self as a parameter (except &self, &mut self)
  for (const auto& method : trait_type.required_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Check for problematic Self usage
      for (const auto& param_type : func_type->parameters) {
        if (param_type->name == "Self" || param_type->name == node.name) {
          object_safe = false;
          violations.push_back("Method '" + method.name +
                               "' takes Self by value");
        }
      }

      // Check return type for Self
      if (func_type->return_type->name == "Self" ||
          func_type->return_type->name == node.name) {
        // This is actually okay for object safety
      }
    }
  }

  for (const auto& method : trait_type.default_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Similar checks for default methods
      for (const auto& param_type : func_type->parameters) {
        if (param_type->name == "Self" || param_type->name == node.name) {
          object_safe = false;
          violations.push_back("Default method '" + method.name +
                               "' takes Self by value");
        }
      }
    }
  }

  // Rule 2: Associated types without defaults make traits non-object-safe
  auto required_assoc_types = trait_type.get_required_associated_types();
  for (const auto* assoc_type : required_assoc_types) {
    if (!assoc_type->has_default) {
      object_safe = false;
      violations.push_back("Associated type '" + assoc_type->name +
                           "' has no default");

      // Additional context for the violation
      if (assoc_type->type->kind == TypeKind::GENERIC) {
        violations.push_back(
            "Generic associated types require defaults for object safety");
      }
    } else {
      // Validate that the default type is appropriate
      if (assoc_type->default_type) {
        // Check if default type creates circular dependencies
        if (assoc_type->default_type->name == node.name) {
          warning(
              assoc_type->declaration_position,
              "Associated type '" + assoc_type->name +
                  "' has self-referential default",
              "SEMW750",
              "Self-referential defaults may cause issues with trait objects");
        }

        // Check if default type is overly complex
        if (assoc_type->default_type->kind == TypeKind::FUNCTION) {
          warning(assoc_type->declaration_position,
                  "Function type as associated type default may complicate "
                  "trait object usage",
                  "SEMW751",
                  "Consider using simpler types for associated type defaults");
        }
      }
    }
  }

  // Additional check: Associated types with complex bounds
  for (const auto* assoc_type : trait_type.get_all_associated_types()) {
    if (assoc_type->type->kind == TypeKind::GENERIC) {
      auto generic_type =
          std::static_pointer_cast<GenericType>(assoc_type->type);
      if (!generic_type->constraints.empty()) {
        // Associated types with complex constraints may affect object safety
        warning(
            assoc_type->declaration_position,
            "Associated type '" + assoc_type->name +
                "' has complex constraints",
            "SEMW752",
            "Complex associated type constraints may limit trait object usage");
      }
    }
  }

  // Rule 3: Generic methods make traits non-object-safe
  // Analyze both required and default methods for generic parameters

  // Check required methods for generics
  for (const auto& method : trait_type.required_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Check if method has generic parameters beyond trait-level generics
      bool has_method_level_generics = false;

      // Analyze parameter types for method-level generics
      for (const auto& param_type : func_type->parameters) {
        if (is_method_level_generic(param_type, trait_type.type_parameters)) {
          has_method_level_generics = true;
          object_safe = false;
          violations.push_back("Required method '" + method.name +
                               "' has method-level generic parameters");
          break;
        }
      }

      // Analyze return type for method-level generics
      if (!has_method_level_generics &&
          is_method_level_generic(func_type->return_type,
                                  trait_type.type_parameters)) {
        has_method_level_generics = true;
        object_safe = false;
        violations.push_back("Required method '" + method.name +
                             "' has generic return type");
      }

      // Additional check: methods that take generic closures or function pointers
      for (const auto& param_type : func_type->parameters) {
        if (param_type->kind == TypeKind::FUNCTION) {
          auto param_func_type =
              std::static_pointer_cast<FunctionType>(param_type);
          if (has_generic_components(param_func_type)) {
            object_safe = false;
            violations.push_back("Required method '" + method.name +
                                 "' takes generic function parameter");
          }
        }
      }
    }
  }

  // Check default methods for generics
  for (const auto& method : trait_type.default_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Default methods with generics are also problematic for object safety
      bool has_method_level_generics = false;

      for (const auto& param_type : func_type->parameters) {
        if (is_method_level_generic(param_type, trait_type.type_parameters)) {
          has_method_level_generics = true;
          // Default methods with generics are a warning, not an error
          warning(node.position,
                  "Default method '" + method.name +
                      "' has method-level generic parameters",
                  "SEMW753",
                  "Generic default methods may limit trait object usage");
          break;
        }
      }

      if (!has_method_level_generics &&
          is_method_level_generic(func_type->return_type,
                                  trait_type.type_parameters)) {
        warning(node.position,
                "Default method '" + method.name + "' has generic return type",
                "SEMW754",
                "Generic return types in default methods may limit trait "
                "object usage");
      }
    }
  }

  // Check for methods that use 'where' clauses with additional constraints
  // Analyze method-level constraints that make traits non-object-safe

  for (const auto& method : trait_type.required_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      // Check for complex generic constraints in parameters
      bool has_where_clause_violations = false;

      for (const auto& param_type : func_type->parameters) {
        if (param_type->kind == TypeKind::GENERIC) {
          auto generic_param =
              std::static_pointer_cast<GenericType>(param_type);

          if (!generic_param->constraints.empty()) {
            // Analyze each constraint to determine object safety impact
            for (const auto& constraint : generic_param->constraints) {
              switch (constraint.kind) {
                case TypeConstraint::ConstraintKind::TRAIT_BOUND:
                  // Method-level trait bounds make traits non-object-safe
                  if (constraint.bound_type->kind == TypeKind::TRAIT) {
                    object_safe = false;
                    has_where_clause_violations = true;
                    violations.push_back(
                        "Required method '" + method.name +
                        "' has where clause with trait bound: " +
                        constraint.parameter_name + ": " +
                        constraint.bound_type->name);
                  }
                  break;

                case TypeConstraint::ConstraintKind::SUPER_TRAIT:
                  // Multiple trait bounds (T: Clone + Debug) are especially problematic
                  object_safe = false;
                  has_where_clause_violations = true;
                  violations.push_back(
                      "Required method '" + method.name +
                      "' has where clause with multiple trait bounds on " +
                      constraint.parameter_name);
                  break;

                case TypeConstraint::ConstraintKind::EQUALITY:
                  // Associated type equality constraints (T::Item = String)
                  warning(node.position,
                          "Required method '" + method.name +
                              "' has associated type equality constraint",
                          "SEMW755",
                          "Associated type constraints in methods may limit "
                          "trait object usage");
                  break;

                case TypeConstraint::ConstraintKind::WHERE_CLAUSE:
                  // Explicit where clauses
                  object_safe = false;
                  has_where_clause_violations = true;
                  violations.push_back(
                      "Required method '" + method.name +
                      "' has explicit where clause constraints");
                  break;

                case TypeConstraint::ConstraintKind::LIFETIME_BOUND:
                  // Lifetime bounds in methods can be problematic
                  warning(node.position,
                          "Required method '" + method.name +
                              "' has lifetime constraints",
                          "SEMW756",
                          "Lifetime bounds in trait methods may complicate "
                          "trait object usage");
                  break;

                case TypeConstraint::ConstraintKind::HRTB:
                  // Higher-ranked trait bounds are analyzed separately below
                  object_safe = false;
                  has_where_clause_violations = true;
                  violations.push_back(
                      "Required method '" + method.name +
                      "' has higher-ranked trait bound: " +
                      constraint.hrtb_signature);
                  break;
              }
            }
          }
        }
      }

      // Check return type for where clause constraints
      if (func_type->return_type->kind == TypeKind::GENERIC) {
        auto return_generic =
            std::static_pointer_cast<GenericType>(func_type->return_type);
        if (!return_generic->constraints.empty()) {
          object_safe = false;
          violations.push_back("Required method '" + method.name +
                               "' has constrained generic return type");
        }
      }

      // Additional analysis: Check for Self constraints in where clauses
      for (const auto& param_type : func_type->parameters) {
        if (param_type->kind == TypeKind::GENERIC) {
          auto generic_param =
              std::static_pointer_cast<GenericType>(param_type);

          for (const auto& constraint : generic_param->constraints) {
            // Check if constraint involves Self type
            if (constraint.bound_type &&
                (constraint.bound_type->name == "Self" ||
                 constraint.bound_type->name == node.name)) {
              object_safe = false;
              violations.push_back(
                  "Required method '" + method.name +
                  "' has Self-referential constraint in where clause");
            }

            // Check additional bounds for Self references
            for (const auto& additional_bound : constraint.additional_bounds) {
              if (additional_bound->name == "Self" ||
                  additional_bound->name == node.name) {
                object_safe = false;
                violations.push_back(
                    "Required method '" + method.name +
                    "' has Self-referential additional bounds");
              }
            }
          }
        }
      }

      // Check for higher-ranked trait bounds (HRTB) - for<'a> syntax
      // Detect HRTB patterns that make traits non-object-safe
      bool has_hrtb_violations = false;

      for (const auto& param_type : func_type->parameters) {
        if (param_type->kind == TypeKind::GENERIC) {
          auto generic_param =
              std::static_pointer_cast<GenericType>(param_type);

          for (const auto& constraint : generic_param->constraints) {
            if (constraint.kind == TypeConstraint::ConstraintKind::HRTB) {
              // HRTB constraints make traits definitively non-object-safe
              object_safe = false;
              has_hrtb_violations = true;

              violations.push_back("Required method '" + method.name +
                                   "' has higher-ranked trait bound: " +
                                   constraint.hrtb_signature);

              // Provide detailed analysis of the HRTB
              if (!constraint.lifetime_parameters.empty()) {
                std::string lifetime_list;
                for (size_t i = 0; i < constraint.lifetime_parameters.size();
                     ++i) {
                  if (i > 0)
                    lifetime_list += ", ";
                  lifetime_list += "'" + constraint.lifetime_parameters[i];
                }

                violations.push_back(
                    "HRTB introduces lifetime parameters: for<" +
                    lifetime_list + ">");
              }

              // Check for common problematic HRTB patterns
              if (constraint.bound_type &&
                  constraint.bound_type->kind == TypeKind::FUNCTION) {
                violations.push_back(
                    "HRTB with function trait (Fn/FnMut/FnOnce) prevents trait "
                    "object usage");
              }

              // Additional context for specific HRTB patterns
              if (constraint.hrtb_signature.find("Fn(") != std::string::npos ||
                  constraint.hrtb_signature.find("FnMut(") !=
                      std::string::npos ||
                  constraint.hrtb_signature.find("FnOnce(") !=
                      std::string::npos) {
                warning(node.position,
                        "Method '" + method.name +
                            "' uses HRTB with closure traits",
                        "SEMW759",
                        "Higher-ranked closure bounds are particularly "
                        "problematic for trait objects");
              }
            }

            // Detect potential HRTB patterns even without explicit HRTB constraints
            // Look for function types with lifetime parameters
            if (constraint.bound_type &&
                constraint.bound_type->kind == TypeKind::FUNCTION) {
              auto func_bound =
                  std::static_pointer_cast<FunctionType>(constraint.bound_type);

              // Check if function parameters or return types suggest HRTB usage
              bool suggests_hrtb = false;
              for (const auto& func_param : func_bound->parameters) {
                // Look for reference types that might involve lifetimes
                if (func_param->kind == TypeKind::CLASS &&
                    (func_param->name.find("&") == 0 ||
                     func_param->to_string().find("&") != std::string::npos)) {
                  suggests_hrtb = true;
                  break;
                }
              }

              if (suggests_hrtb) {
                warning(
                    node.position,
                    "Method '" + method.name +
                        "' has function bound that may involve implicit HRTB",
                    "SEMW760",
                    "Function bounds with references may create implicit "
                    "higher-ranked constraints");
              }
            }
          }
        }

        // Additional HRTB detection: Look for function types directly as parameters
        if (param_type->kind == TypeKind::FUNCTION) {
          auto func_param = std::static_pointer_cast<FunctionType>(param_type);

          // Check for patterns that suggest HRTB usage
          bool has_lifetime_refs = false;
          for (const auto& inner_param : func_param->parameters) {
            if (inner_param->to_string().find("&") != std::string::npos) {
              has_lifetime_refs = true;
              break;
            }
          }

          if (has_lifetime_refs) {
            warning(node.position,
                    "Method '" + method.name +
                        "' takes function parameter with lifetime references",
                    "SEMW761",
                    "Function parameters with lifetimes may require HRTB and "
                    "affect object safety");
          }
        }
      }

      // Provide comprehensive feedback about violations
      if (has_where_clause_violations || has_hrtb_violations) {
        std::string violation_type =
            has_hrtb_violations ? "HRTB constraints" : "where clauses";
        warning(node.position,
                "Method '" + method.name + "' contains " + violation_type +
                    " that prevent trait object usage",
                "SEMW757",
                "Consider moving generic constraints to the trait level or "
                "using associated types");
      }
    }
  }

  // Similar analysis for default methods (warnings instead of errors)
  for (const auto& method : trait_type.default_methods) {
    if (method.type->kind == TypeKind::FUNCTION) {
      auto func_type = std::static_pointer_cast<FunctionType>(method.type);

      for (const auto& param_type : func_type->parameters) {
        if (param_type->kind == TypeKind::GENERIC) {
          auto generic_param =
              std::static_pointer_cast<GenericType>(param_type);

          if (!generic_param->constraints.empty()) {
            warning(node.position,
                    "Default method '" + method.name +
                        "' has where clause constraints",
                    "SEMW758",
                    "Where clauses in default methods may limit trait object "
                    "flexibility");
          }
        }
      }
    }
  }

  trait_type.is_object_safe = object_safe;

  if (!object_safe) {
    warning(node.position,
            "Trait '" + node.name +
                "' is not object-safe and cannot be used as a trait object",
            "SEMW740",
            "Object safety violations: " +
                (violations.empty() ? "unknown" : violations[0]));
  }

  // Check for circular trait dependencies
  std::vector<std::string> visited_traits;
  if (has_circular_trait_dependency(node.name, trait_type.super_traits,
                                    visited_traits)) {
    error(node.position,
          "Circular trait dependency detected for trait '" + node.name + "'",
          "SEM741");
  }

  // Validate super trait compatibility
  for (const auto& super_trait_name : trait_type.super_traits) {
    auto super_trait_type = registry_.get(super_trait_name);
    if (super_trait_type && super_trait_type->kind == TypeKind::TRAIT) {
      auto super_trait = std::static_pointer_cast<TraitType>(super_trait_type);

      // Check for method conflicts
      for (const auto& method : trait_type.required_methods) {
        if (super_trait->has_required_method(method.name)) {
          // Method exists in super trait - check compatibility
          auto super_method = super_trait->find_member(method.name);
          if (super_method &&
              super_method->type->to_string() != method.type->to_string()) {
            error(node.position,
                  "Method '" + method.name + "' conflicts with super trait '" +
                      super_trait_name + "'",
                  "SEM742");
          }
        }
      }
    }
  }
}

bool TypeChecker::has_circular_trait_dependency(
    const std::string& trait_name, const std::vector<std::string>& super_traits,
    std::vector<std::string>& visited) {
  if (std::find(visited.begin(), visited.end(), trait_name) != visited.end()) {
    return true;  // Circular dependency found
  }

  visited.push_back(trait_name);

  for (const auto& super_name : super_traits) {
    auto super_type = registry_.get(super_name);
    if (super_type && super_type->kind == TypeKind::TRAIT) {
      auto super_trait = std::static_pointer_cast<TraitType>(super_type);
      if (has_circular_trait_dependency(super_name, super_trait->super_traits,
                                        visited)) {
        return true;
      }
    }
  }

  visited.pop_back();
  return false;
}

bool TypeChecker::is_method_level_generic(
    std::shared_ptr<Type> type,
    const std::vector<std::shared_ptr<Type>>& trait_generics) {
  (void)type;
  (void)trait_generics;
  return false;
}

bool TypeChecker::has_generic_components(
    std::shared_ptr<FunctionType> func_type) {
  (void)func_type;
  return false;
}

}  // namespace sivert::semantic::types
