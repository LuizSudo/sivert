#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sivert::cache {

// Cache entry with metadata
template <typename T>
struct CacheEntry {
  T data;
  std::chrono::system_clock::time_point created_at;
  std::chrono::system_clock::time_point last_accessed;
  size_t access_count = 0;
  size_t size_bytes = 0;
  std::string checksum;

  CacheEntry(T&& data, size_t size = 0, const std::string& checksum = "")
      : data(std::move(data)),
        created_at(std::chrono::system_clock::now()),
        last_accessed(created_at),
        size_bytes(size),
        checksum(checksum) {}

  void touch() {
    last_accessed = std::chrono::system_clock::now();
    access_count++;
  }

  bool is_expired(std::chrono::seconds max_age) const {
    auto now = std::chrono::system_clock::now();
    return (now - created_at) > max_age;
  }
};

// LRU Cache with size and time limits
template <typename Key, typename Value>
class LRUCache {
 public:
  explicit LRUCache(size_t max_size = 1000, size_t max_memory_mb = 100)
      : max_size_(max_size),
        max_memory_bytes_(max_memory_mb * 1024 * 1024),
        current_memory_bytes_(0) {}

  void put(const Key& key, Value value, size_t size_bytes = 0,
           const std::string& checksum = "") {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cache_.find(key);
    if (it != cache_.end()) {
      // Update existing entry
      current_memory_bytes_ -= it->second.size_bytes;
      it->second = CacheEntry<Value>(std::move(value), size_bytes, checksum);
      current_memory_bytes_ += size_bytes;
      move_to_front(it);
    } else {
      // Add new entry
      if (cache_.size() >= max_size_ ||
          current_memory_bytes_ + size_bytes > max_memory_bytes_) {
        evict_lru();
      }

      auto entry = CacheEntry<Value>(std::move(value), size_bytes, checksum);
      current_memory_bytes_ += size_bytes;

      cache_[key] = std::move(entry);
      access_order_.push_front(key);
      key_iterators_[key] = access_order_.begin();
    }
  }

  std::optional<Value> get(const Key& key) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cache_.find(key);
    if (it != cache_.end()) {
      it->second.touch();
      move_to_front(it);
      return it->second.data;
    }

    return std::nullopt;
  }

  bool contains(const Key& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.find(key) != cache_.end();
  }

  void remove(const Key& key) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = cache_.find(key);
    if (it != cache_.end()) {
      current_memory_bytes_ -= it->second.size_bytes;
      access_order_.erase(key_iterators_[key]);
      key_iterators_.erase(key);
      cache_.erase(it);
    }
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    access_order_.clear();
    key_iterators_.clear();
    current_memory_bytes_ = 0;
  }

  size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.size();
  }

  size_t memory_usage() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_memory_bytes_;
  }

  // Statistics
  struct Statistics {
    size_t hits = 0;
    size_t misses = 0;
    size_t evictions = 0;
    double hit_rate() const {
      return hits + misses > 0 ? static_cast<double>(hits) / (hits + misses)
                               : 0.0;
    }
  };

  Statistics get_statistics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return stats_;
  }

  void reset_statistics() {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_ = Statistics{};
  }

 private:
  void move_to_front(
      typename std::unordered_map<Key, CacheEntry<Value>>::iterator it) {
    const Key& key = it->first;
    access_order_.erase(key_iterators_[key]);
    access_order_.push_front(key);
    key_iterators_[key] = access_order_.begin();
  }

  void evict_lru() {
    if (!access_order_.empty()) {
      const Key& lru_key = access_order_.back();
      auto it = cache_.find(lru_key);
      if (it != cache_.end()) {
        current_memory_bytes_ -= it->second.size_bytes;
        cache_.erase(it);
      }
      access_order_.pop_back();
      key_iterators_.erase(lru_key);
      stats_.evictions++;
    }
  }

  mutable std::mutex mutex_;
  size_t max_size_;
  size_t max_memory_bytes_;
  size_t current_memory_bytes_;

  std::unordered_map<Key, CacheEntry<Value>> cache_;
  std::list<Key> access_order_;
  std::unordered_map<Key, typename std::list<Key>::iterator> key_iterators_;

  mutable Statistics stats_;
};

// Persistent disk cache
class DiskCache {
 public:
  explicit DiskCache(const std::filesystem::path& cache_dir,
                     size_t max_size_mb = 1000)
      : cache_dir_(cache_dir), max_size_bytes_(max_size_mb * 1024 * 1024) {
    std::filesystem::create_directories(cache_dir_);
    load_index();
  }

  ~DiskCache() { save_index(); }

  // Store data in cache
  bool put(const std::string& key, const std::vector<uint8_t>& data,
           const std::string& checksum = "") {
    std::lock_guard<std::mutex> lock(mutex_);

    auto file_path = get_cache_file_path(key);

    try {
      std::ofstream file(file_path, std::ios::binary);
      if (!file.is_open()) {
        return false;
      }

      file.write(reinterpret_cast<const char*>(data.data()), data.size());
      file.close();

      // Update index
      CacheFileInfo info;
      info.key = key;
      info.file_path = file_path;
      info.size_bytes = data.size();
      info.checksum = checksum;
      info.created_at = std::chrono::system_clock::now();
      info.last_accessed = info.created_at;

      index_[key] = info;
      current_size_bytes_ += data.size();

      // Evict if necessary
      if (current_size_bytes_ > max_size_bytes_) {
        evict_oldest();
      }

      return true;
    } catch (const std::exception&) {
      return false;
    }
  }

  // Retrieve data from cache
  std::optional<std::vector<uint8_t>> get(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = index_.find(key);
    if (it == index_.end()) {
      return std::nullopt;
    }

    auto& info = it->second;

    try {
      std::ifstream file(info.file_path, std::ios::binary);
      if (!file.is_open()) {
        // File doesn't exist, remove from index
        index_.erase(it);
        return std::nullopt;
      }

      std::vector<uint8_t> data(info.size_bytes);
      file.read(reinterpret_cast<char*>(data.data()), info.size_bytes);

      // Update access time
      info.last_accessed = std::chrono::system_clock::now();
      info.access_count++;

      return data;
    } catch (const std::exception&) {
      return std::nullopt;
    }
  }

  bool contains(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_.find(key) != index_.end();
  }

  void remove(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = index_.find(key);
    if (it != index_.end()) {
      try {
        std::filesystem::remove(it->second.file_path);
        current_size_bytes_ -= it->second.size_bytes;
        index_.erase(it);
      } catch (const std::exception&) {
        // Ignore file removal errors
      }
    }
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (const auto& [key, info] : index_) {
      try {
        std::filesystem::remove(info.file_path);
      } catch (const std::exception&) {
        // Ignore file removal errors
      }
    }

    index_.clear();
    current_size_bytes_ = 0;
  }

  size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_.size();
  }

  size_t disk_usage() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_size_bytes_;
  }

  // Cleanup expired entries
  void cleanup_expired(std::chrono::seconds max_age) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto now = std::chrono::system_clock::now();
    auto it = index_.begin();

    while (it != index_.end()) {
      if ((now - it->second.created_at) > max_age) {
        try {
          std::filesystem::remove(it->second.file_path);
          current_size_bytes_ -= it->second.size_bytes;
          it = index_.erase(it);
        } catch (const std::exception&) {
          ++it;
        }
      } else {
        ++it;
      }
    }
  }

 private:
  struct CacheFileInfo {
    std::string key;
    std::filesystem::path file_path;
    size_t size_bytes = 0;
    std::string checksum;
    std::chrono::system_clock::time_point created_at;
    std::chrono::system_clock::time_point last_accessed;
    size_t access_count = 0;
  };

  std::filesystem::path get_cache_file_path(const std::string& key) const {
    // Use hash of key as filename to avoid filesystem limitations
    auto hash = std::hash<std::string>{}(key);
    return cache_dir_ / (std::to_string(hash) + ".cache");
  }

  void load_index() {
    auto index_path = cache_dir_ / "index.json";
    if (!std::filesystem::exists(index_path)) {
      return;
    }

    try {
      std::ifstream file(index_path);
      // Load JSON index (simplified - would use proper JSON library)
      // For now, just scan directory
      scan_cache_directory();
    } catch (const std::exception&) {
      // If index is corrupted, rebuild it
      scan_cache_directory();
    }
  }

  void save_index() {
    auto index_path = cache_dir_ / "index.json";

    try {
      std::ofstream file(index_path);
      // Save JSON index (simplified)
      file << "{\n";
      file << "  \"version\": 1,\n";
      file << "  \"entries\": [\n";

      bool first = true;
      for (const auto& [key, info] : index_) {
        if (!first)
          file << ",\n";
        first = false;

        file << "    {\n";
        file << "      \"key\": \"" << key << "\",\n";
        file << "      \"size\": " << info.size_bytes << ",\n";
        file << "      \"checksum\": \"" << info.checksum << "\",\n";
        file << "      \"created_at\": "
             << std::chrono::duration_cast<std::chrono::seconds>(
                    info.created_at.time_since_epoch())
                    .count()
             << ",\n";
        file << "      \"access_count\": " << info.access_count << "\n";
        file << "    }";
      }

      file << "\n  ]\n";
      file << "}\n";
    } catch (const std::exception&) {
      // Ignore save errors
    }
  }

  void scan_cache_directory() {
    current_size_bytes_ = 0;
    index_.clear();

    try {
      for (const auto& entry :
           std::filesystem::directory_iterator(cache_dir_)) {
        if (entry.is_regular_file() && entry.path().extension() == ".cache") {
          auto size = entry.file_size();
          current_size_bytes_ += size;

          // Create minimal index entry
          CacheFileInfo info;
          info.file_path = entry.path();
          info.size_bytes = size;
          info.created_at = std::chrono::system_clock::from_time_t(
              std::chrono::system_clock::to_time_t(
                  std::chrono::file_clock::to_sys(entry.last_write_time())));
          info.last_accessed = info.created_at;

          // Generate key from filename (reverse of get_cache_file_path)
          auto filename = entry.path().stem().string();
          info.key = filename;  // Simplified

          index_[info.key] = info;
        }
      }
    } catch (const std::exception&) {
      // Ignore scan errors
    }
  }

  void evict_oldest() {
    if (index_.empty())
      return;

    // Find oldest entry by last access time
    auto oldest_it = index_.begin();
    for (auto it = index_.begin(); it != index_.end(); ++it) {
      if (it->second.last_accessed < oldest_it->second.last_accessed) {
        oldest_it = it;
      }
    }

    try {
      std::filesystem::remove(oldest_it->second.file_path);
      current_size_bytes_ -= oldest_it->second.size_bytes;
      index_.erase(oldest_it);
    } catch (const std::exception&) {
      // Ignore removal errors
    }
  }

  mutable std::mutex mutex_;
  std::filesystem::path cache_dir_;
  size_t max_size_bytes_;
  size_t current_size_bytes_ = 0;
  std::unordered_map<std::string, CacheFileInfo> index_;
};

// Compilation cache for incremental builds
class CompilationCache {
 public:
  struct CompilationUnit {
    std::string source_path;
    std::string source_hash;
    std::vector<std::string> dependencies;
    std::vector<uint8_t> object_code;
    std::vector<uint8_t> debug_info;
    std::chrono::system_clock::time_point compiled_at;
  };

  explicit CompilationCache(const std::filesystem::path& cache_dir)
      : disk_cache_(cache_dir / "compilation", 2000)  // 2GB cache
        ,
        memory_cache_(1000, 500) {}  // 1000 entries, 500MB memory

  // Check if compilation unit is cached and up-to-date
  bool is_cached(const std::string& source_path,
                 const std::string& source_hash) {
    auto key = make_key(source_path, source_hash);

    // Check memory cache first
    if (memory_cache_.contains(key)) {
      return true;
    }

    // Check disk cache
    return disk_cache_.contains(key);
  }

  // Store compilation result
  void store(const CompilationUnit& unit) {
    auto key = make_key(unit.source_path, unit.source_hash);

    // Serialize compilation unit
    auto data = serialize_unit(unit);

    // Store in both caches
    memory_cache_.put(key, unit, data.size());
    disk_cache_.put(key, data, unit.source_hash);
  }

  // Retrieve compilation result
  std::optional<CompilationUnit> retrieve(const std::string& source_path,
                                          const std::string& source_hash) {
    auto key = make_key(source_path, source_hash);

    // Try memory cache first
    auto memory_result = memory_cache_.get(key);
    if (memory_result) {
      return *memory_result;
    }

    // Try disk cache
    auto disk_data = disk_cache_.get(key);
    if (disk_data) {
      auto unit = deserialize_unit(*disk_data);
      if (unit) {
        // Store in memory cache for faster access
        memory_cache_.put(key, *unit, disk_data->size());
        return unit;
      }
    }

    return std::nullopt;
  }

  // Invalidate cache entries for changed dependencies
  void invalidate_dependencies(const std::vector<std::string>& changed_files) {
    // This would require a dependency graph to efficiently invalidate
    // For now, we'll implement a simple approach

    std::vector<std::string> keys_to_remove;

    // Scan all cached units (this is expensive but correct)
    // In a real implementation, we'd maintain a reverse dependency index

    // For now, just clear the cache if any dependencies changed
    if (!changed_files.empty()) {
      clear();
    }
  }

  void clear() {
    memory_cache_.clear();
    disk_cache_.clear();
  }

  // Statistics
  struct Statistics {
    size_t cache_hits = 0;
    size_t cache_misses = 0;
    size_t memory_usage_mb = 0;
    size_t disk_usage_mb = 0;
    double hit_rate() const {
      return cache_hits + cache_misses > 0
                 ? static_cast<double>(cache_hits) / (cache_hits + cache_misses)
                 : 0.0;
    }
  };

  Statistics get_statistics() const {
    Statistics stats;
    auto memory_stats = memory_cache_.get_statistics();
    stats.cache_hits = memory_stats.hits;
    stats.cache_misses = memory_stats.misses;
    stats.memory_usage_mb = memory_cache_.memory_usage() / (1024 * 1024);
    stats.disk_usage_mb = disk_cache_.disk_usage() / (1024 * 1024);
    return stats;
  }

 private:
  std::string make_key(const std::string& source_path,
                       const std::string& source_hash) const {
    return source_path + ":" + source_hash;
  }

  std::vector<uint8_t> serialize_unit(const CompilationUnit& unit) const {
    // Simplified serialization - in practice would use proper serialization library
    std::vector<uint8_t> data;

    // This is a placeholder - real implementation would properly serialize
    // all fields of CompilationUnit
    data.insert(data.end(), unit.object_code.begin(), unit.object_code.end());

    return data;
  }

  std::optional<CompilationUnit> deserialize_unit(
      const std::vector<uint8_t>& data) const {
    // Simplified deserialization - placeholder
    CompilationUnit unit;
    unit.object_code = data;
    return unit;
  }

  DiskCache disk_cache_;
  LRUCache<std::string, CompilationUnit> memory_cache_;
};

}  // namespace sivert::cache
