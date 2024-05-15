#pragma once
#include <cstddef>
#include <unordered_map>
#include <vector>

namespace sivert::runtime {

// Memory block
struct MemoryBlock {
  void* ptr;
  size_t size;
  bool in_use;

  MemoryBlock(void* p, size_t s) : ptr(p), size(s), in_use(false) {}
};

// Memory pool for efficient allocation
class MemoryPool {
 public:
  explicit MemoryPool(size_t initial_size, size_t max_size = 0);
  ~MemoryPool();

  void* allocate(size_t size);
  void deallocate(void* ptr);
  bool owns(void* ptr) const;

  size_t get_total_size() const { return total_size_; }
  size_t get_used_size() const { return used_size_; }
  size_t get_free_size() const { return total_size_ - used_size_; }

 private:
  void* allocate_new_block(size_t size);
  void merge_free_blocks();

  std::vector<MemoryBlock> blocks_;
  std::unordered_map<void*, size_t> allocations_;

  void* pool_start_;
  void* pool_end_;
  size_t total_size_;
  size_t max_size_;
  size_t used_size_;
};

}  // namespace sivert::runtime
