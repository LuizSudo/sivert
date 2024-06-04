#pragma once
#include <cstddef>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sivert::runtime {

// GC object metadata
struct GCObject {
  void* ptr;
  size_t size;
  bool marked;
  std::vector<void*> references;  // Pointers this object references

  GCObject(void* p, size_t s) : ptr(p), size(s), marked(false) {}
};

// Mark-and-sweep garbage collector
class GarbageCollector {
 public:
  explicit GarbageCollector(size_t threshold);
  ~GarbageCollector();

  // Register/unregister objects
  void register_object(void* ptr, size_t size);
  void unregister_object(void* ptr);

  // Add reference from one object to another
  void add_reference(void* from, void* to);

  // Root set management
  void add_root(void* ptr);
  void remove_root(void* ptr);

  // Garbage collection
  size_t collect();  // Returns bytes freed
  std::vector<void*> take_freed_objects();
  std::vector<void*> take_all_objects();

  // Statistics
  size_t get_object_count() const { return objects_.size(); }
  size_t get_root_count() const { return roots_.size(); }
  size_t get_total_memory() const { return total_memory_; }

 private:
  void mark();
  void mark_object(void* ptr);
  size_t sweep();

  std::unordered_map<void*, GCObject> objects_;
  std::unordered_set<void*> roots_;

  size_t threshold_;
  size_t total_memory_{0};
  size_t collections_{0};

  std::vector<void*> freed_objects_;
};

}  // namespace sivert::runtime
