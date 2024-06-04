#include "reference_counting.hpp"
#include <atomic>
#include <cassert>
#include <mutex>
#include <unordered_map>

namespace sivert::runtime {

// Internal reference counting implementation
struct RefCountData {
  std::atomic<size_t> strong_count{1};
  std::atomic<size_t> weak_count{0};
  void* ptr{nullptr};
  void (*deleter)(void*){nullptr};
  std::mutex mutex;
  bool is_alive{true};

  RefCountData(void* p, void (*del)(void*)) : ptr(p), deleter(del) {}

  ~RefCountData() {
    if (ptr && deleter && is_alive) {
      deleter(ptr);
    }
  }
};

// Global registry for reference counted objects
class RefCountRegistry {
 public:
  static RefCountRegistry& instance() {
    static RefCountRegistry inst;
    return inst;
  }

  RefCountData* create(void* ptr, void (*deleter)(void*)) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto* data = new RefCountData(ptr, deleter);
    registry_[ptr] = data;
    return data;
  }

  RefCountData* get(void* ptr) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = registry_.find(ptr);
    return (it != registry_.end()) ? it->second : nullptr;
  }

  void remove(void* ptr) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = registry_.find(ptr);
    if (it != registry_.end()) {
      delete it->second;
      registry_.erase(it);
    }
  }

  size_t count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return registry_.size();
  }

 private:
  RefCountRegistry() = default;
  mutable std::mutex mutex_;
  std::unordered_map<void*, RefCountData*> registry_;
};

// SharedPtr implementation
SharedPtr::SharedPtr() : ptr_(nullptr), control_block_(nullptr) {}

SharedPtr::SharedPtr(void* ptr, void (*deleter)(void*))
    : ptr_(ptr),
      control_block_(RefCountRegistry::instance().create(ptr, deleter)) {}

SharedPtr::SharedPtr(const SharedPtr& other)
    : ptr_(other.ptr_), control_block_(other.control_block_) {
  if (control_block_) {
    control_block_->strong_count.fetch_add(1, std::memory_order_relaxed);
  }
}

SharedPtr::SharedPtr(SharedPtr&& other) noexcept
    : ptr_(other.ptr_), control_block_(other.control_block_) {
  other.ptr_ = nullptr;
  other.control_block_ = nullptr;
}

SharedPtr::~SharedPtr() {
  reset();
}

SharedPtr& SharedPtr::operator=(const SharedPtr& other) {
  if (this != &other) {
    reset();
    ptr_ = other.ptr_;
    control_block_ = other.control_block_;
    if (control_block_) {
      control_block_->strong_count.fetch_add(1, std::memory_order_relaxed);
    }
  }
  return *this;
}

SharedPtr& SharedPtr::operator=(SharedPtr&& other) noexcept {
  if (this != &other) {
    reset();
    ptr_ = other.ptr_;
    control_block_ = other.control_block_;
    other.ptr_ = nullptr;
    other.control_block_ = nullptr;
  }
  return *this;
}

void* SharedPtr::get() const {
  return ptr_;
}

size_t SharedPtr::use_count() const {
  return control_block_
             ? control_block_->strong_count.load(std::memory_order_relaxed)
             : 0;
}

bool SharedPtr::unique() const {
  return use_count() == 1;
}

void SharedPtr::reset() {
  if (control_block_) {
    size_t old_count =
        control_block_->strong_count.fetch_sub(1, std::memory_order_acq_rel);

    if (old_count == 1) {
      // Last strong reference - destroy object
      std::lock_guard<std::mutex> lock(control_block_->mutex);
      if (control_block_->is_alive && control_block_->deleter &&
          control_block_->ptr) {
        control_block_->deleter(control_block_->ptr);
        control_block_->ptr = nullptr;
        control_block_->is_alive = false;
      }

      // Check if we should delete control block
      size_t weak = control_block_->weak_count.load(std::memory_order_acquire);
      if (weak == 0) {
        RefCountRegistry::instance().remove(ptr_);
      }
    }

    ptr_ = nullptr;
    control_block_ = nullptr;
  }
}

// WeakPtr implementation
WeakPtr::WeakPtr() : ptr_(nullptr), control_block_(nullptr) {}

WeakPtr::WeakPtr(const SharedPtr& shared)
    : ptr_(shared.ptr_), control_block_(shared.control_block_) {
  if (control_block_) {
    control_block_->weak_count.fetch_add(1, std::memory_order_relaxed);
  }
}

WeakPtr::WeakPtr(const WeakPtr& other)
    : ptr_(other.ptr_), control_block_(other.control_block_) {
  if (control_block_) {
    control_block_->weak_count.fetch_add(1, std::memory_order_relaxed);
  }
}

WeakPtr::WeakPtr(WeakPtr&& other) noexcept
    : ptr_(other.ptr_), control_block_(other.control_block_) {
  other.ptr_ = nullptr;
  other.control_block_ = nullptr;
}

WeakPtr::~WeakPtr() {
  reset();
}

WeakPtr& WeakPtr::operator=(const WeakPtr& other) {
  if (this != &other) {
    reset();
    ptr_ = other.ptr_;
    control_block_ = other.control_block_;
    if (control_block_) {
      control_block_->weak_count.fetch_add(1, std::memory_order_relaxed);
    }
  }
  return *this;
}

WeakPtr& WeakPtr::operator=(WeakPtr&& other) noexcept {
  if (this != &other) {
    reset();
    ptr_ = other.ptr_;
    control_block_ = other.control_block_;
    other.ptr_ = nullptr;
    other.control_block_ = nullptr;
  }
  return *this;
}

SharedPtr WeakPtr::lock() const {
  if (!control_block_) {
    return SharedPtr();
  }

  // Try to increment strong count
  size_t old_count =
      control_block_->strong_count.load(std::memory_order_relaxed);
  while (old_count != 0) {
    if (control_block_->strong_count.compare_exchange_weak(
            old_count, old_count + 1, std::memory_order_acq_rel,
            std::memory_order_relaxed)) {
      // Successfully incremented
      SharedPtr result;
      result.ptr_ = ptr_;
      result.control_block_ = control_block_;
      return result;
    }
  }

  // Object was deleted
  return SharedPtr();
}

bool WeakPtr::expired() const {
  return !control_block_ ||
         control_block_->strong_count.load(std::memory_order_relaxed) == 0;
}

size_t WeakPtr::use_count() const {
  return control_block_
             ? control_block_->strong_count.load(std::memory_order_relaxed)
             : 0;
}

void WeakPtr::reset() {
  if (control_block_) {
    size_t old_count =
        control_block_->weak_count.fetch_sub(1, std::memory_order_acq_rel);

    if (old_count == 1) {
      // Last weak reference
      size_t strong =
          control_block_->strong_count.load(std::memory_order_acquire);
      if (strong == 0) {
        // No strong refs either - delete control block
        RefCountRegistry::instance().remove(ptr_);
      }
    }

    ptr_ = nullptr;
    control_block_ = nullptr;
  }
}

// UniquePtr implementation
UniquePtr::UniquePtr() : ptr_(nullptr), deleter_(nullptr) {}

UniquePtr::UniquePtr(void* ptr, void (*deleter)(void*))
    : ptr_(ptr), deleter_(deleter) {}

UniquePtr::UniquePtr(UniquePtr&& other) noexcept
    : ptr_(other.ptr_), deleter_(other.deleter_) {
  other.ptr_ = nullptr;
  other.deleter_ = nullptr;
}

UniquePtr::~UniquePtr() {
  reset();
}

UniquePtr& UniquePtr::operator=(UniquePtr&& other) noexcept {
  if (this != &other) {
    reset();
    ptr_ = other.ptr_;
    deleter_ = other.deleter_;
    other.ptr_ = nullptr;
    other.deleter_ = nullptr;
  }
  return *this;
}

void* UniquePtr::get() const {
  return ptr_;
}

void* UniquePtr::release() {
  void* p = ptr_;
  ptr_ = nullptr;
  deleter_ = nullptr;
  return p;
}

void UniquePtr::reset(void* ptr, void (*deleter)(void*)) {
  if (ptr_ && deleter_) {
    deleter_(ptr_);
  }
  ptr_ = ptr;
  deleter_ = deleter;
}

// Factory functions
SharedPtr make_shared_ptr(void* ptr, void (*deleter)(void*)) {
  return SharedPtr(ptr, deleter);
}

UniquePtr make_unique_ptr(void* ptr, void (*deleter)(void*)) {
  return UniquePtr(ptr, deleter);
}

// Statistics
size_t get_active_shared_ptr_count() {
  return RefCountRegistry::instance().count();
}

}  // namespace sivert::runtime
