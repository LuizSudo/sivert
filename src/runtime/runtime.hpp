#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

namespace sivert::runtime {

// Forward declarations
class MemoryPool;
class GarbageCollector;

// Runtime configuration
struct RuntimeConfig {
  size_t initial_heap_size{1024 * 1024};    // 1 MB
  size_t max_heap_size{256 * 1024 * 1024};  // 256 MB
  bool enable_gc{true};
  bool enable_memory_pool{true};
  bool enable_reference_counting{true};
  bool strict_memory_checks{false};
  size_t gc_threshold{512 * 1024};  // 512 KB
  bool verbose{false};
};

// Runtime statistics
struct RuntimeStats {
  size_t total_allocations{0};
  size_t total_deallocations{0};
  size_t current_memory_usage{0};
  size_t peak_memory_usage{0};
  size_t gc_collections{0};
  size_t gc_objects_freed{0};
  size_t pool_allocations{0};
  size_t pool_deallocations{0};
};

// Main runtime system
class Runtime {
 public:
  static Runtime& instance();

  // Initialization
  void initialize(const RuntimeConfig& config = RuntimeConfig{});
  void shutdown();
  bool is_initialized() const { return initialized_; }

  // Memory management
  void* allocate(size_t size);
  void deallocate(void* ptr);
  void* reallocate(void* ptr, size_t new_size);

  // Garbage collection
  void collect_garbage();
  void enable_gc(bool enable);
  GarbageCollector* get_gc() { return gc_.get(); }
  bool register_gc_object(void* ptr, size_t size);
  void unregister_gc_object(void* ptr);

  // Statistics
  const RuntimeStats& get_statistics() const { return stats_; }
  void reset_statistics();

  // Configuration
  const RuntimeConfig& get_config() const { return config_; }

 private:
  Runtime() = default;
  ~Runtime();

  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;

  RuntimeConfig config_;
  RuntimeStats stats_;

  std::unique_ptr<MemoryPool> memory_pool_;
  std::unique_ptr<GarbageCollector> gc_;

  // Allocation size tracking for safe reallocation
  std::unordered_map<void*, size_t> allocation_sizes_;

  bool initialized_{false};
};

}  // namespace sivert::runtime
