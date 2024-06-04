#include "garbage_collector.hpp"
#include <algorithm>
#include <cstdlib>

namespace sivert::runtime {

GarbageCollector::GarbageCollector(size_t threshold) : threshold_(threshold) {}

GarbageCollector::~GarbageCollector() {
  objects_.clear();
  roots_.clear();
  freed_objects_.clear();
}

void GarbageCollector::register_object(void* ptr, size_t size) {
  if (!ptr)
    return;

  objects_.emplace(ptr, GCObject(ptr, size));
  total_memory_ += size;
}

void GarbageCollector::unregister_object(void* ptr) {
  auto it = objects_.find(ptr);
  if (it != objects_.end()) {
    total_memory_ -= it->second.size;
    objects_.erase(it);
  }
}

void GarbageCollector::add_reference(void* from, void* to) {
  auto it = objects_.find(from);
  if (it != objects_.end()) {
    it->second.references.push_back(to);
  }
}

void GarbageCollector::add_root(void* ptr) {
  roots_.insert(ptr);
}

void GarbageCollector::remove_root(void* ptr) {
  roots_.erase(ptr);
}

size_t GarbageCollector::collect() {
  collections_++;

  // Mark phase
  mark();

  // Sweep phase
  size_t freed = sweep();

  return freed;
}

std::vector<void*> GarbageCollector::take_freed_objects() {
  std::vector<void*> out;
  out.swap(freed_objects_);
  return out;
}

std::vector<void*> GarbageCollector::take_all_objects() {
  std::vector<void*> out;
  out.reserve(freed_objects_.size() + objects_.size());

  for (void* ptr : freed_objects_) {
    out.push_back(ptr);
  }
  freed_objects_.clear();

  for (const auto& [ptr, _] : objects_) {
    out.push_back(ptr);
  }

  objects_.clear();
  roots_.clear();
  total_memory_ = 0;

  return out;
}

void GarbageCollector::mark() {
  // Clear all marks
  for (auto& [ptr, obj] : objects_) {
    obj.marked = false;
  }

  // Mark from roots
  for (void* root : roots_) {
    mark_object(root);
  }
}

void GarbageCollector::mark_object(void* ptr) {
  auto it = objects_.find(ptr);
  if (it == objects_.end())
    return;

  GCObject& obj = it->second;
  if (obj.marked)
    return;  // Already marked

  obj.marked = true;

  // Recursively mark referenced objects
  for (void* ref : obj.references) {
    mark_object(ref);
  }
}

size_t GarbageCollector::sweep() {
  size_t freed = 0;

  // Collect unmarked objects
  auto it = objects_.begin();
  while (it != objects_.end()) {
    if (!it->second.marked) {
      freed += it->second.size;
      total_memory_ -= it->second.size;
      freed_objects_.push_back(it->first);
      it = objects_.erase(it);
    } else {
      ++it;
    }
  }

  return freed;
}

}  // namespace sivert::runtime
