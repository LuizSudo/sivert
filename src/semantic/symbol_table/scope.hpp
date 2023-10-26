#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sivert::semantic {

// Forward declarations
class Symbol;
class Type;

/**
 * Represents a single scope in the hierarchical scope system.
 * Each scope contains symbols and has a pointer to its parent scope.
 */
class Scope : public std::enable_shared_from_this<Scope> {
 public:
  enum class ScopeType {
    GLOBAL,     // Global/module scope
    FUNCTION,   // Function scope
    BLOCK,      // Block scope (if, while, for, etc.)
    CLASS,      // Class/struct scope
    INTERFACE,  // Interface scope
    ENUM,       // Enum scope
    NAMESPACE,  // Namespace scope
    LAMBDA,     // Lambda/closure scope
    MODULE      // Module scope
  };

 private:
  ScopeType type_;
  std::string name_;
  std::weak_ptr<Scope> parent_;
  std::vector<std::shared_ptr<Scope>> children_;
  std::unordered_map<std::string, std::shared_ptr<Symbol>> symbols_;
  size_t depth_;

  // Statistics for debugging
  mutable size_t lookup_count_ = 0;
  mutable size_t cache_hits_ = 0;

 public:
  explicit Scope(ScopeType type, const std::string& name = "",
                 std::shared_ptr<Scope> parent = nullptr);

  // Scope management
  std::shared_ptr<Scope> create_child_scope(ScopeType type,
                                            const std::string& name = "");
  std::shared_ptr<Scope> get_parent() const;
  const std::vector<std::shared_ptr<Scope>>& get_children() const;

  // Symbol management
  bool define_symbol(const std::string& name, std::shared_ptr<Symbol> symbol);
  std::shared_ptr<Symbol> lookup_symbol(const std::string& name) const;
  std::shared_ptr<Symbol> lookup_local(const std::string& name) const;
  bool has_symbol(const std::string& name) const;
  bool has_local_symbol(const std::string& name) const;
  bool remove_symbol(const std::string& name);

  // Shadow detection
  std::shared_ptr<Symbol> find_shadowed_symbol(const std::string& name) const;
  bool would_shadow(const std::string& name) const;

  // Scope traversal
  std::vector<std::shared_ptr<Symbol>> get_all_symbols() const;
  std::vector<std::string> get_symbol_names() const;
  void collect_all_symbols(std::vector<std::shared_ptr<Symbol>>& symbols) const;

  // Scope properties
  ScopeType get_type() const { return type_; }
  const std::string& get_name() const { return name_; }
  size_t get_depth() const { return depth_; }
  size_t get_symbol_count() const { return symbols_.size(); }
  bool is_global() const { return type_ == ScopeType::GLOBAL; }
  bool is_function_scope() const { return type_ == ScopeType::FUNCTION; }
  bool is_class_scope() const { return type_ == ScopeType::CLASS; }

  // Find enclosing scope of specific type
  std::shared_ptr<Scope> find_enclosing_scope(ScopeType type) const;
  std::shared_ptr<Scope> find_function_scope() const;
  std::shared_ptr<Scope> find_class_scope() const;
  std::shared_ptr<Scope> find_global_scope() const;

  // Utilities
  std::string get_full_path() const;
  std::string to_string() const;
  void print_tree(int indent = 0) const;

  // Statistics and debugging
  void reset_statistics() const;
  size_t get_lookup_count() const { return lookup_count_; }
  size_t get_cache_hits() const { return cache_hits_; }
  double get_cache_hit_ratio() const;

  // Iteration support
  using iterator =
      std::unordered_map<std::string, std::shared_ptr<Symbol>>::iterator;
  using const_iterator =
      std::unordered_map<std::string, std::shared_ptr<Symbol>>::const_iterator;

  iterator begin() { return symbols_.begin(); }
  iterator end() { return symbols_.end(); }
  const_iterator begin() const { return symbols_.begin(); }
  const_iterator end() const { return symbols_.end(); }
  const_iterator cbegin() const { return symbols_.cbegin(); }
  const_iterator cend() const { return symbols_.cend(); }

 private:
  void update_depth();
  void calculate_depth();
  void add_child(std::shared_ptr<Scope> child);
};

/**
 * RAII helper for automatic scope management
 */
class ScopeGuard {
 private:
  std::shared_ptr<Scope> scope_;
  std::function<void()> cleanup_;

 public:
  explicit ScopeGuard(std::shared_ptr<Scope> scope,
                      std::function<void()> cleanup = nullptr)
      : scope_(scope), cleanup_(cleanup) {}

  ~ScopeGuard() {
    if (cleanup_) {
      cleanup_();
    }
  }

  std::shared_ptr<Scope> get() const { return scope_; }
  std::shared_ptr<Scope> operator->() const { return scope_; }
  Scope& operator*() const { return *scope_; }

  // Non-copyable but movable
  ScopeGuard(const ScopeGuard&) = delete;
  ScopeGuard& operator=(const ScopeGuard&) = delete;
  ScopeGuard(ScopeGuard&&) = default;
  ScopeGuard& operator=(ScopeGuard&&) = default;
};

/**
 * Utility functions for scope type conversion
 */
std::string scope_type_to_string(Scope::ScopeType type);
std::optional<Scope::ScopeType> string_to_scope_type(const std::string& str);

}  // namespace sivert::semantic
