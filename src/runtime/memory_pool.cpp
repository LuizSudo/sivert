#include "memory_pool.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace sivert::runtime {

MemoryPool::MemoryPool(size_t initial_size, size_t max_size)
    : total_size_(initial_size), max_size_(max_size > 0 ? max_size : initial_size * 8), used_size_(0) {

  pool_start_ = std::malloc(initial_size);
  pool_end_ = static_cast<char*>(pool_start_) + initial_size;

  if (pool_start_) {
    blocks_.emplace_back(pool_start_, initial_size);
  }
}

MemoryPool::~MemoryPool() {
  if (pool_start_) {
    std::free(pool_start_);
  }
}

void* MemoryPool::allocate(size_t size) {
  // Find first fit
  for (auto& block : blocks_) {
    if (!block.in_use && block.size >= size) {
      block.in_use = true;

      // Split block if too large
      if (block.size > size + 64) {  // 64 bytes minimum split
        size_t remaining = block.size - size;
        block.size = size;

        void* new_ptr = static_cast<char*>(block.ptr) + size;
        blocks_.emplace_back(new_ptr, remaining);
      }

      allocations_[block.ptr] = size;
      used_size_ += size;

      return block.ptr;
    }
  }

  // No suitable block found — try growing the pool
  return allocate_new_block(size);
}

void MemoryPool::deallocate(void* ptr) {
  if (!ptr)
    return;

  auto it = allocations_.find(ptr);
  if (it == allocations_.end())
    return;

  size_t size = it->second;
  allocations_.erase(it);
  used_size_ -= size;

  // Mark block as free
  for (auto& block : blocks_) {
    if (block.ptr == ptr) {
      block.in_use = false;
      break;
    }
  }

  // Merge adjacent free blocks
  merge_free_blocks();
}

bool MemoryPool::owns(void* ptr) const {
  return ptr >= pool_start_ && ptr < pool_end_;
}

void* MemoryPool::allocate_new_block(size_t size) {
  // Grow the pool by doubling (up to max_size_) or just enough for the request
  if (total_size_ >= max_size_) {
    return nullptr;  // At capacity
  }

  size_t grow_by = total_size_;
  while (grow_by < size) {
    grow_by *= 2;
  }
  if (total_size_ + grow_by > max_size_) {
    grow_by = max_size_ - total_size_;
  }
  if (grow_by == 0) {
    return nullptr;
  }

  void* new_mem = std::malloc(grow_by);
  if (!new_mem) {
    return nullptr;
  }

  // Add the new memory as a free block
  blocks_.emplace_back(new_mem, grow_by);
  pool_end_ = static_cast<char*>(new_mem) + grow_by;
  total_size_ += grow_by;

  // Merge with any trailing free block if adjacent (from previous tail)
  // Then retry allocation from the new block
  return allocate(size);
}

void MemoryPool::merge_free_blocks() {
  // Sort blocks by address
  std::sort(
      blocks_.begin(), blocks_.end(),
      [](const MemoryBlock& a, const MemoryBlock& b) { return a.ptr < b.ptr; });

  // Merge adjacent free blocks
  for (size_t i = 0; i < blocks_.size() - 1;) {
    if (!blocks_[i].in_use && !blocks_[i + 1].in_use) {
      void* end_of_first = static_cast<char*>(blocks_[i].ptr) + blocks_[i].size;
      if (end_of_first == blocks_[i + 1].ptr) {
        blocks_[i].size += blocks_[i + 1].size;
        blocks_.erase(blocks_.begin() + i + 1);
        continue;
      }
    }
    ++i;
  }
}

}  // namespace sivert::runtime
