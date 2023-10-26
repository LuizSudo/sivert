#include "scope.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <sstream>
#include "symbol_table.hpp"  // For Symbol class

namespace sivert::semantic {

// Scope Implementation
Scope::Scope(ScopeType type, const std::string& name,
             std::shared_ptr<Scope> parent)
    : type_(type), name_(name), parent_(parent), depth_(0) {

  if (parent) {
    calculate_depth();
  }
}

std::shared_ptr<Scope> Scope::create_child_scope(ScopeType type,
                                                 const std::string& name) {
  auto child = std::make_shared<Scope>(type, name, shared_from_this());
  add_child(child);
  return child;
}

std::shared_ptr<Scope> Scope::get_parent() const {
  return parent_.lock();
}

const std::vector<std::shared_ptr<Scope>>& Scope::get_children() const {
  return children_;
}

bool Scope::define_symbol(const std::string& name,
                          std::shared_ptr<Symbol> symbol) {
  if (!symbol) {
    return false;
  }

  // Check for local redefinition
  if (has_local_symbol(name)) {
    return false;  // Symbol already exists in this scope
  }

  symbols_[name] = symbol;
  return true;
}

std::shared_ptr<Symbol> Scope::lookup_symbol(const std::string& name) const {
  lookup_count_++;

  // First check local scope
  auto it = symbols_.find(name);
  if (it != symbols_.end()) {
    cache_hits_++;
    return it->second;
  }

  // Then check parent scopes recursively
  auto parent = parent_.lock();
  if (parent) {
    return parent->lookup_symbol(name);
  }

  return nullptr;
}

std::shared_ptr<Symbol> Scope::lookup_local(const std::string& name) const {
  lookup_count_++;

  auto it = symbols_.find(name);
  if (it != symbols_.end()) {
    cache_hits_++;
    return it->second;
  }

  return nullptr;
}

bool Scope::has_symbol(const std::string& name) const {
  return lookup_symbol(name) != nullptr;
}

bool Scope::has_local_symbol(const std::string& name) const {
  return symbols_.find(name) != symbols_.end();
}

bool Scope::remove_symbol(const std::string& name) {
  auto it = symbols_.find(name);
  if (it != symbols_.end()) {
    symbols_.erase(it);
    return true;
  }
  return false;
}

std::shared_ptr<Symbol> Scope::find_shadowed_symbol(
    const std::string& name) const {
  // Look in parent scopes only (not current scope)
  auto parent = parent_.lock();
  if (parent) {
    return parent->lookup_symbol(name);
  }
  return nullptr;
}

bool Scope::would_shadow(const std::string& name) const {
  // Check if defining this symbol would shadow an existing one
  if (has_local_symbol(name)) {
    return false;  // Would be redefinition, not shadowing
  }

  return find_shadowed_symbol(name) != nullptr;
}

std::vector<std::shared_ptr<Symbol>> Scope::get_all_symbols() const {
  std::vector<std::shared_ptr<Symbol>> symbols;
  collect_all_symbols(symbols);
  return symbols;
}

std::vector<std::string> Scope::get_symbol_names() const {
  std::vector<std::string> names;
  names.reserve(symbols_.size());

  for (const auto& [name, symbol] : symbols_) {
    names.push_back(name);
  }

  std::sort(names.begin(), names.end());
  return names;
}

void Scope::collect_all_symbols(
    std::vector<std::shared_ptr<Symbol>>& symbols) const {
  // Add symbols from this scope
  for (const auto& [name, symbol] : symbols_) {
    symbols.push_back(symbol);
  }

  // Add symbols from children recursively
  for (const auto& child : children_) {
    child->collect_all_symbols(symbols);
  }
}

std::shared_ptr<Scope> Scope::find_enclosing_scope(ScopeType type) const {
  auto current = parent_.lock();

  while (current) {
    if (current->get_type() == type) {
      return current;
    }
    current = current->get_parent();
  }

  return nullptr;
}

std::shared_ptr<Scope> Scope::find_function_scope() const {
  return find_enclosing_scope(ScopeType::FUNCTION);
}

std::shared_ptr<Scope> Scope::find_class_scope() const {
  return find_enclosing_scope(ScopeType::CLASS);
}

std::shared_ptr<Scope> Scope::find_global_scope() const {
  auto current = std::const_pointer_cast<Scope>(shared_from_this());

  while (current->get_parent()) {
    current = current->get_parent();
  }

  return current;
}

std::string Scope::get_full_path() const {
  std::vector<std::string> path_parts;

  auto current = shared_from_this();
  while (current) {
    if (!current->name_.empty()) {
      path_parts.push_back(current->name_);
    } else {
      path_parts.push_back(scope_type_to_string(current->type_));
    }
    current = current->get_parent();
  }

  // Reverse to get root-to-leaf order
  std::reverse(path_parts.begin(), path_parts.end());

  std::ostringstream oss;
  for (size_t i = 0; i < path_parts.size(); ++i) {
    if (i > 0)
      oss << "::";
    oss << path_parts[i];
  }

  return oss.str();
}

std::string Scope::to_string() const {
  std::ostringstream oss;
  oss << scope_type_to_string(type_);

  if (!name_.empty()) {
    oss << " '" << name_ << "'";
  }

  oss << " (depth=" << depth_ << ", symbols=" << symbols_.size()
      << ", children=" << children_.size() << ")";

  return oss.str();
}

void Scope::print_tree(int indent) const {
  std::string prefix(indent * 2, ' ');
  std::cout << prefix << to_string() << std::endl;

  // Print symbols
  if (!symbols_.empty()) {
    for (const auto& [name, symbol] : symbols_) {
      std::cout << prefix << "  - " << name << std::endl;
    }
  }

  // Print children recursively
  for (const auto& child : children_) {
    child->print_tree(indent + 1);
  }
}

void Scope::reset_statistics() const {
  lookup_count_ = 0;
  cache_hits_ = 0;

  // Reset for all children too
  for (const auto& child : children_) {
    child->reset_statistics();
  }
}

double Scope::get_cache_hit_ratio() const {
  if (lookup_count_ == 0)
    return 0.0;
  return static_cast<double>(cache_hits_) / static_cast<double>(lookup_count_);
}

void Scope::update_depth() {
  calculate_depth();

  // Update depth for all children
  for (const auto& child : children_) {
    child->update_depth();
  }
}

void Scope::calculate_depth() {
  auto parent = parent_.lock();
  depth_ = parent ? parent->depth_ + 1 : 0;
}

void Scope::add_child(std::shared_ptr<Scope> child) {
  if (child) {
    children_.push_back(child);
    child->calculate_depth();
  }
}

// Utility functions
std::string scope_type_to_string(Scope::ScopeType type) {
  switch (type) {
    case Scope::ScopeType::GLOBAL:
      return "global";
    case Scope::ScopeType::FUNCTION:
      return "function";
    case Scope::ScopeType::BLOCK:
      return "block";
    case Scope::ScopeType::CLASS:
      return "class";
    case Scope::ScopeType::INTERFACE:
      return "interface";
    case Scope::ScopeType::ENUM:
      return "enum";
    case Scope::ScopeType::NAMESPACE:
      return "namespace";
    case Scope::ScopeType::LAMBDA:
      return "lambda";
    case Scope::ScopeType::MODULE:
      return "module";
    default:
      return "unknown";
  }
}

std::optional<Scope::ScopeType> string_to_scope_type(const std::string& str) {
  if (str == "global")
    return Scope::ScopeType::GLOBAL;
  if (str == "function")
    return Scope::ScopeType::FUNCTION;
  if (str == "block")
    return Scope::ScopeType::BLOCK;
  if (str == "class")
    return Scope::ScopeType::CLASS;
  if (str == "interface")
    return Scope::ScopeType::INTERFACE;
  if (str == "enum")
    return Scope::ScopeType::ENUM;
  if (str == "namespace")
    return Scope::ScopeType::NAMESPACE;
  if (str == "lambda")
    return Scope::ScopeType::LAMBDA;
  if (str == "module")
    return Scope::ScopeType::MODULE;

  return std::nullopt;
}

}  // namespace sivert::semantic
