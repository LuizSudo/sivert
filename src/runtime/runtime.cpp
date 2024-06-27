#include "runtime.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "garbage_collector.hpp"
#include "memory_pool.hpp"

namespace sivert::runtime {

Runtime& Runtime::instance() {
  static Runtime instance;
  return instance;
}

void Runtime::initialize(const RuntimeConfig& config) {
  if (initialized_)
    return;

  config_ = config;

  // Initialize memory pool
  if (config_.enable_memory_pool) {
    memory_pool_ = std::make_unique<MemoryPool>(config_.initial_heap_size);
  }

  // Initialize garbage collector
  if (config_.enable_gc) {
    gc_ = std::make_unique<GarbageCollector>(config_.gc_threshold);
  }

  initialized_ = true;
}

void Runtime::shutdown() {
  if (!initialized_)
    return;

  if (gc_) {
    auto remaining = gc_->take_all_objects();
    for (void* ptr : remaining) {
      deallocate(ptr);
    }
  }

  // Cleanup
  memory_pool_.reset();
  gc_.reset();

  initialized_ = false;
}

Runtime::~Runtime() {
  shutdown();
}

void* Runtime::allocate(size_t size) {
  if (size == 0)
    return nullptr;

  void* ptr = nullptr;

  // Try memory pool first if enabled
  if (memory_pool_) {
    ptr = memory_pool_->allocate(size);
    if (ptr) {
      stats_.pool_allocations++;
    }
  }

  // Fallback to system allocator
  if (!ptr) {
    ptr = std::malloc(size);
  }

  if (ptr) {
    // Track allocation size for safe reallocation
    allocation_sizes_[ptr] = size;

    register_gc_object(ptr, size);

    stats_.total_allocations++;
    stats_.current_memory_usage += size;
    if (stats_.current_memory_usage > stats_.peak_memory_usage) {
      stats_.peak_memory_usage = stats_.current_memory_usage;
    }

    if (config_.enable_gc && gc_ &&
        gc_->get_total_memory() > config_.gc_threshold) {
      collect_garbage();
    }
  }

  return ptr;
}

void Runtime::deallocate(void* ptr) {
  if (!ptr)
    return;

  // Unregister from GC
  if (gc_) {
    gc_->unregister_object(ptr);
  }

  // Remove from size tracking
  auto it = allocation_sizes_.find(ptr);
  if (it != allocation_sizes_.end()) {
    stats_.current_memory_usage -= it->second;
    allocation_sizes_.erase(it);
  }

  // Try memory pool first
  if (memory_pool_ && memory_pool_->owns(ptr)) {
    memory_pool_->deallocate(ptr);
  } else {
    std::free(ptr);
  }

  stats_.total_deallocations++;
}

void* Runtime::reallocate(void* ptr, size_t new_size) {
  if (!ptr)
    return allocate(new_size);
  if (new_size == 0) {
    deallocate(ptr);
    return nullptr;
  }

  // Get old allocation size from tracking map
  auto it = allocation_sizes_.find(ptr);
  size_t old_size = (it != allocation_sizes_.end()) ? it->second : new_size;

  void* new_ptr = allocate(new_size);
  if (new_ptr && ptr) {
    // Copy old data safely - we now know the exact old size
    size_t copy_size = (old_size < new_size) ? old_size : new_size;
    std::memcpy(new_ptr, ptr, copy_size);
    deallocate(ptr);
  }

  return new_ptr;
}

void Runtime::collect_garbage() {
  if (!gc_)
    return;

  size_t freed = gc_->collect();
  auto freed_ptrs = gc_->take_freed_objects();
  for (void* ptr : freed_ptrs) {
    deallocate(ptr);
  }

  stats_.gc_collections++;
  stats_.gc_objects_freed += freed;
}

void Runtime::enable_gc(bool enable) {
  config_.enable_gc = enable;

  if (enable && !gc_) {
    gc_ = std::make_unique<GarbageCollector>(config_.gc_threshold);
  } else if (!enable && gc_) {
    gc_.reset();
  }
}

bool Runtime::register_gc_object(void* ptr, size_t size) {
  if (!ptr || size == 0)
    return false;
  if (!gc_ || !config_.enable_gc)
    return false;
  if (memory_pool_ && memory_pool_->owns(ptr))
    return false;
  gc_->register_object(ptr, size);
  return true;
}

void Runtime::unregister_gc_object(void* ptr) {
  if (!ptr)
    return;
  if (!gc_)
    return;
  gc_->unregister_object(ptr);
}

void Runtime::reset_statistics() {
  stats_ = RuntimeStats{};
}

}  // namespace sivert::runtime
