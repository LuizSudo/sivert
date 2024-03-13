#pragma once
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../lexer/token.hpp"
#include "../semantic/type_system/type_registry.hpp"

namespace sivert::memory {

enum class OwnershipKind {
  OWNED,
  BORROWED,
  MUT_BORROWED,
  MOVED,
  SHARED,
  WEAK,
  COPY,
  UNKNOWN
};

inline std::string ownership_kind_to_string(OwnershipKind kind) {
  switch (kind) {
    case OwnershipKind::OWNED:
      return "owned";
    case OwnershipKind::BORROWED:
      return "borrowed";
    case OwnershipKind::MUT_BORROWED:
      return "mut_borrowed";
    case OwnershipKind::MOVED:
      return "moved";
    case OwnershipKind::SHARED:
      return "shared";
    case OwnershipKind::WEAK:
      return "weak";
    case OwnershipKind::COPY:
      return "copy";
    case OwnershipKind::UNKNOWN:
      return "unknown";
  }
  return "invalid";
}

class Lifetime {
 public:
  using ID = size_t;
  ID id;
  std::string name;
  Position start_position;
  std::optional<Position> end_position;
  std::set<ID> parent_lifetimes;
  std::set<ID> child_lifetimes;
  bool is_static;
  bool is_anonymous;

  // Default constructor required for use in standard containers
  Lifetime()
      : id(0),
        start_position(Position{}),
        is_static(false),
        is_anonymous(true) {}

  explicit Lifetime(ID id_, std::string name_ = "", Position start = Position{})
      : id(id_),
        name(std::move(name_)),
        start_position(start),
        is_static(false),
        is_anonymous(name_.empty()) {}

  bool outlives(const Lifetime& other) const {
    if (is_static)
      return true;
    if (other.is_static)
      return false;
    return child_lifetimes.count(other.id) > 0;
  }

  bool contained_in(const Lifetime& other) const {
    return parent_lifetimes.count(other.id) > 0;
  }

  std::string to_string() const {
    if (is_static)
      return "'static";
    if (is_anonymous)
      return "'" + std::to_string(id);
    return "'" + name;
  }
};

enum class MemoryRegionKind { STACK, HEAP, STATIC, PARAMETER, RETURN };

class MemoryRegion {
 public:
  using ID = size_t;
  ID id;
  MemoryRegionKind kind;
  Lifetime::ID lifetime_id;
  std::string description;
  Position position;

  MemoryRegion() : id(0), kind(MemoryRegionKind::STACK), lifetime_id(0) {}

  explicit MemoryRegion(ID id_, MemoryRegionKind kind_, Lifetime::ID lifetime_,
                        Position pos = Position{})
      : id(id_), kind(kind_), lifetime_id(lifetime_), position(pos) {}

  std::string to_string() const {
    std::string kind_str;
    switch (kind) {
      case MemoryRegionKind::STACK:
        kind_str = "stack";
        break;
      case MemoryRegionKind::HEAP:
        kind_str = "heap";
        break;
      case MemoryRegionKind::STATIC:
        kind_str = "static";
        break;
      case MemoryRegionKind::PARAMETER:
        kind_str = "param";
        break;
      case MemoryRegionKind::RETURN:
        kind_str = "return";
        break;
    }
    return kind_str + "_region_" + std::to_string(id);
  }
};

struct OwnershipInfo {
  OwnershipKind kind{OwnershipKind::UNKNOWN};
  std::string owner_variable;
  Lifetime::ID lifetime_id{0};
  MemoryRegion::ID region_id{0};
  bool is_mutable{false};
  Position position;
  std::optional<std::string> borrowed_from;
  std::set<std::string> active_borrows;
  std::optional<Position> moved_at;
  std::optional<std::string> moved_to;

  OwnershipInfo() = default;
  OwnershipInfo(OwnershipKind k, std::string owner, Lifetime::ID lifetime,
                bool mutable_flag = false)
      : kind(k),
        owner_variable(std::move(owner)),
        lifetime_id(lifetime),
        is_mutable(mutable_flag) {}

  bool is_valid() const {
    return kind != OwnershipKind::MOVED && kind != OwnershipKind::UNKNOWN;
  }

  bool can_borrow() const {
    return is_valid() &&
           (kind == OwnershipKind::OWNED || kind == OwnershipKind::SHARED);
  }

  bool can_mut_borrow() const {
    return is_valid() && is_mutable && kind == OwnershipKind::OWNED &&
           active_borrows.empty();
  }

  std::string to_string() const {
    std::ostringstream oss;
    oss << ownership_kind_to_string(kind);
    if (!owner_variable.empty())
      oss << "(" << owner_variable << ")";
    if (is_mutable)
      oss << " mut";
    if (moved_at.has_value())
      oss << " [moved]";
    return oss.str();
  }
};

struct BorrowInfo {
  std::string borrow_variable;
  std::string borrowed_from;
  bool is_mutable;
  Lifetime::ID borrow_lifetime;
  Position borrow_position;
  std::optional<Position> release_position;

  BorrowInfo(std::string borrow_var, std::string from_var, bool mutable_flag,
             Lifetime::ID lifetime, Position pos)
      : borrow_variable(std::move(borrow_var)),
        borrowed_from(std::move(from_var)),
        is_mutable(mutable_flag),
        borrow_lifetime(lifetime),
        borrow_position(pos) {}

  bool is_active() const { return !release_position.has_value(); }

  std::string to_string() const {
    std::ostringstream oss;
    oss << "&";
    if (is_mutable)
      oss << "mut ";
    oss << borrowed_from << " -> " << borrow_variable;
    if (!is_active())
      oss << " [released]";
    return oss.str();
  }
};

struct MoveInfo {
  std::string from_variable;
  std::string to_variable;
  Position move_position;
  Lifetime::ID original_lifetime;
  Lifetime::ID new_lifetime;

  MoveInfo(std::string from, std::string to, Position pos,
           Lifetime::ID orig_lifetime, Lifetime::ID new_lt)
      : from_variable(std::move(from)),
        to_variable(std::move(to)),
        move_position(pos),
        original_lifetime(orig_lifetime),
        new_lifetime(new_lt) {}

  std::string to_string() const {
    return from_variable + " moved to " + to_variable;
  }
};

enum class MemoryViolationKind {
  // Existing core violations
  USE_AFTER_MOVE,
  USE_AFTER_FREE,
  MULTIPLE_MUT_BORROWS,
  MUT_BORROW_WITH_IMMUT,
  BORROW_OUTLIVES_OWNER,
  RETURN_LOCAL_REFERENCE,
  DANGLING_POINTER,
  DATA_RACE,
  MEMORY_LEAK,
  INVALID_OWNERSHIP,
  LIFETIME_ERROR,
  THREAD_SAFETY_VIOLATION,

  // Extended violations used by tests and advanced analyses
  MULTIPLE_MUTABLE_BORROWS,
  MOVE_WHILE_BORROWED,
  PARTIAL_MOVE,
  REFERENCE_INVALIDATION,
  DATA_RACE_POTENTIAL,
  SEND_ERROR,
  UNSAFE_WARNING,
  UNSAFE_ERROR,
  MUTATION_WHILE_BORROWED
};

inline std::string violation_kind_to_string(MemoryViolationKind kind) {
  switch (kind) {
    case MemoryViolationKind::USE_AFTER_MOVE:
      return "use after move";
    case MemoryViolationKind::USE_AFTER_FREE:
      return "use after free";
    case MemoryViolationKind::MULTIPLE_MUT_BORROWS:
      return "multiple mutable borrows";
    case MemoryViolationKind::MUT_BORROW_WITH_IMMUT:
      return "mutable borrow with immutable borrow";
    case MemoryViolationKind::BORROW_OUTLIVES_OWNER:
      return "borrow outlives owner";
    case MemoryViolationKind::RETURN_LOCAL_REFERENCE:
      return "return reference to local variable";
    case MemoryViolationKind::DANGLING_POINTER:
      return "dangling pointer";
    case MemoryViolationKind::DATA_RACE:
      return "data race";
    case MemoryViolationKind::MEMORY_LEAK:
      return "memory leak";
    case MemoryViolationKind::INVALID_OWNERSHIP:
      return "invalid ownership";
    case MemoryViolationKind::LIFETIME_ERROR:
      return "lifetime error";
    case MemoryViolationKind::THREAD_SAFETY_VIOLATION:
      return "thread safety violation";
    case MemoryViolationKind::MULTIPLE_MUTABLE_BORROWS:
      return "multiple mutable borrows";
    case MemoryViolationKind::MOVE_WHILE_BORROWED:
      return "move while borrowed";
    case MemoryViolationKind::PARTIAL_MOVE:
      return "partial move";
    case MemoryViolationKind::REFERENCE_INVALIDATION:
      return "reference invalidation";
    case MemoryViolationKind::DATA_RACE_POTENTIAL:
      return "potential data race";
    case MemoryViolationKind::SEND_ERROR:
      return "send error";
    case MemoryViolationKind::UNSAFE_WARNING:
      return "unsafe warning";
    case MemoryViolationKind::UNSAFE_ERROR:
      return "unsafe error";
    case MemoryViolationKind::MUTATION_WHILE_BORROWED:
      return "mutation while borrowed";
  }
  return "unknown violation";
}

struct MemoryViolation {
  MemoryViolationKind kind;
  std::string message;
  Position position;
  std::vector<Position> related_positions;
  std::string suggestion;

  MemoryViolation(MemoryViolationKind k, std::string msg, Position pos,
                  std::string sug = "")
      : kind(k),
        message(std::move(msg)),
        position(pos),
        suggestion(std::move(sug)) {}

  std::string format() const {
    std::ostringstream oss;
    oss << "Memory Safety Error at " << position.line << ":" << position.column
        << "\n";
    oss << "  " << violation_kind_to_string(kind) << ": " << message << "\n";
    if (!related_positions.empty()) {
      oss << "  Related locations:\n";
      for (const auto& pos : related_positions)
        oss << "    - " << pos.line << ":" << pos.column << "\n";
    }
    if (!suggestion.empty())
      oss << "  Suggestion: " << suggestion << "\n";
    return oss.str();
  }
};

struct TypeMemoryTraits {
  bool is_copy{false};
  bool is_drop{false};
  bool is_sized{true};
  bool is_send{true};
  bool is_sync{true};
  bool needs_gc{false};
  size_t size_bytes{0};
  size_t align_bytes{0};

  bool allows_copy() const { return is_copy; }
  bool requires_drop() const { return is_drop; }
};

struct MemoryStats {
  size_t total_allocations{0};
  size_t active_allocations{0};
  size_t total_moves{0};
  size_t total_borrows{0};
  size_t active_borrows{0};
  size_t violations_found{0};
  size_t lifetimes_created{0};
  size_t regions_created{0};
  // Extended statistics used by tests and advanced analyses
  size_t total_imm_borrows{0};
  size_t total_mut_borrows{0};
  size_t total_violations{0};
  size_t unsafe_blocks{0};

  void reset() {
    total_allocations = active_allocations = total_moves = 0;
    total_borrows = active_borrows = violations_found = 0;
    lifetimes_created = regions_created = 0;
    total_imm_borrows = total_mut_borrows = total_violations = 0;
    unsafe_blocks = 0;
  }

  std::string to_string() const {
    std::ostringstream oss;
    oss << "Memory Analysis Statistics:\n";
    oss << "  Allocations: " << total_allocations
        << " (active: " << active_allocations << ")\n";
    oss << "  Moves: " << total_moves << "\n";
    oss << "  Borrows: " << total_borrows << " (active: " << active_borrows
        << ")\n";
    oss << "  Immutable borrows: " << total_imm_borrows << "\n";
    oss << "  Mutable borrows: " << total_mut_borrows << "\n";
    oss << "  Unsafe blocks: " << unsafe_blocks << "\n";
    oss << "  Lifetimes: " << lifetimes_created << "\n";
    oss << "  Memory regions: " << regions_created << "\n";
    oss << "  Violations: " << violations_found << " (total tracked: "
        << total_violations << ")\n";
    return oss.str();
  }
};

}  // namespace sivert::memory
