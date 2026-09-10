#pragma once
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "../../lexer/token.hpp"
#include "scope.hpp"

namespace sivert::semantic {

enum class SymbolKind {
  VARIABLE,
  FUNCTION,
  PARAMETER,
  CLASS,
  STRUCT,
  INTERFACE,
  ENUM,
  TRAIT,
  MODULE
};

struct Symbol {
  std::string name;
  SymbolKind kind;
  Position position;
  std::string type_name;  // human-readable type
  bool is_mutable{true};
  bool is_exported{false};
};

class SymbolTable {
  std::shared_ptr<Scope> global_;
  std::shared_ptr<Scope> current_;

 public:
  SymbolTable() {
    global_ = std::make_shared<Scope>(Scope::ScopeType::GLOBAL, "global", nullptr);
    current_ = global_;
  }

  std::shared_ptr<Scope> global() const { return global_; }
  std::shared_ptr<Scope> current() const { return current_; }

  // Push/pop scopes. `type` defaults to BLOCK but callers may pass
  // FUNCTION/CLASS/etc. so that find_function_scope()/find_class_scope()
  // work correctly. The lookup cache is invalidated whenever the scope
  // chain changes to avoid stale symbol lookups.
  void push_scope(Scope::ScopeType type = Scope::ScopeType::BLOCK) {
    current_ = current_->create_child_scope(type);
    invalidate_cache();
  }
  void invalidate_cache() { lookup_cache_.clear(); }
  void pop_scope() {
    if (auto p = current_->get_parent()) {
      current_ = p;
      invalidate_cache();
    }
  }

  bool define(const Symbol& sym) {
    return current_->define_symbol(sym.name, std::make_shared<Symbol>(sym));
  }

  std::optional<Symbol> resolve(const std::string& name) const {
    auto s = current_->lookup_symbol(name);
    return s ? std::optional<Symbol>(*s) : std::nullopt;
  }
  std::optional<Symbol> resolve_here(const std::string& name) const {
    auto s = current_->lookup_local(name);
    return s ? std::optional<Symbol>(*s) : std::nullopt;
  }

  // Compatibility method for codegen
  Symbol* lookup(const std::string& name) {
    auto result = resolve(name);
    if (result) {
      auto& slot = lookup_cache_[name];
      if (!slot) {
        slot = std::make_unique<Symbol>(*result);
      } else {
        *slot = *result;
      }
      return slot.get();
    }
    return nullptr;
  }

  const Symbol* lookup(const std::string& name) const {
    auto result = resolve(name);
    if (result) {
      auto& slot = lookup_cache_[name];
      if (!slot) {
        slot = std::make_unique<Symbol>(*result);
      } else {
        *slot = *result;
      }
      return slot.get();
    }
    return nullptr;
  }

private:
  mutable std::unordered_map<std::string, std::unique_ptr<Symbol>> lookup_cache_;
};

}  // namespace sivert::semantic
