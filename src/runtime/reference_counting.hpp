#pragma once
#include <atomic>
#include <cstddef>
#include <utility>

namespace sivert::runtime {

struct RefCountData;

// Reference counted object base
class RefCounted {
 public:
  RefCounted() : ref_count_(0) {}
  virtual ~RefCounted() = default;

  void add_ref() { ref_count_.fetch_add(1, std::memory_order_relaxed); }

  void release() {
    if (ref_count_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
      delete this;
    }
  }

  size_t ref_count() const {
    return ref_count_.load(std::memory_order_relaxed);
  }

 private:
  std::atomic<size_t> ref_count_;
};

// Smart pointer with reference counting
template <typename T>
class Ref {
 public:
  Ref() : ptr_(nullptr) {}

  explicit Ref(T* ptr) : ptr_(ptr) {
    if (ptr_)
      ptr_->add_ref();
  }

  Ref(const Ref& other) : ptr_(other.ptr_) {
    if (ptr_)
      ptr_->add_ref();
  }

  Ref(Ref&& other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

  ~Ref() {
    if (ptr_)
      ptr_->release();
  }

  Ref& operator=(const Ref& other) {
    if (this != &other) {
      if (ptr_)
        ptr_->release();
      ptr_ = other.ptr_;
      if (ptr_)
        ptr_->add_ref();
    }
    return *this;
  }

  Ref& operator=(Ref&& other) noexcept {
    if (this != &other) {
      if (ptr_)
        ptr_->release();
      ptr_ = other.ptr_;
      other.ptr_ = nullptr;
    }
    return *this;
  }

  T* get() const { return ptr_; }
  T* operator->() const { return ptr_; }
  T& operator*() const { return *ptr_; }

  explicit operator bool() const { return ptr_ != nullptr; }

  void reset() {
    if (ptr_) {
      ptr_->release();
      ptr_ = nullptr;
    }
  }

 private:
  T* ptr_;
};

class SharedPtr {
 public:
  SharedPtr();
  SharedPtr(void* ptr, void (*deleter)(void*));
  SharedPtr(const SharedPtr& other);
  SharedPtr(SharedPtr&& other) noexcept;
  ~SharedPtr();

  SharedPtr& operator=(const SharedPtr& other);
  SharedPtr& operator=(SharedPtr&& other) noexcept;

  void* get() const;
  size_t use_count() const;
  bool unique() const;
  void reset();

 private:
  void* ptr_;
  RefCountData* control_block_;

  friend class WeakPtr;
};

class WeakPtr {
 public:
  WeakPtr();
  WeakPtr(const SharedPtr& shared);
  WeakPtr(const WeakPtr& other);
  WeakPtr(WeakPtr&& other) noexcept;
  ~WeakPtr();

  WeakPtr& operator=(const WeakPtr& other);
  WeakPtr& operator=(WeakPtr&& other) noexcept;

  SharedPtr lock() const;
  bool expired() const;
  size_t use_count() const;
  void reset();

 private:
  void* ptr_;
  RefCountData* control_block_;
};

class UniquePtr {
 public:
  UniquePtr();
  UniquePtr(void* ptr, void (*deleter)(void*));
  UniquePtr(UniquePtr&& other) noexcept;
  ~UniquePtr();

  UniquePtr& operator=(UniquePtr&& other) noexcept;

  void* get() const;
  void* release();
  void reset(void* ptr = nullptr, void (*deleter)(void*) = nullptr);

 private:
  void* ptr_;
  void (*deleter_)(void*);
};

SharedPtr make_shared_ptr(void* ptr, void (*deleter)(void*));
UniquePtr make_unique_ptr(void* ptr, void (*deleter)(void*));

size_t get_active_shared_ptr_count();

// Helper to create Ref
template <typename T, typename... Args>
Ref<T> make_ref(Args&&... args) {
  return Ref<T>(new T(std::forward<Args>(args)...));
}

}  // namespace sivert::runtime
