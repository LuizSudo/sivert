#pragma once

#include <chrono>
#include <fstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace sivert::profiler {

// High-resolution timer
class Timer {
 public:
  using Clock = std::chrono::high_resolution_clock;
  using TimePoint = Clock::time_point;
  using Duration = std::chrono::nanoseconds;

  Timer() : start_time_(Clock::now()) {}

  void reset() { start_time_ = Clock::now(); }

  Duration elapsed() const {
    return std::chrono::duration_cast<Duration>(Clock::now() - start_time_);
  }

  double elapsed_ms() const { return elapsed().count() / 1000000.0; }

  double elapsed_us() const { return elapsed().count() / 1000.0; }

 private:
  TimePoint start_time_;
};

// Performance measurement point
struct MeasurementPoint {
  std::string name;
  Timer::Duration total_time{0};
  Timer::Duration min_time{Timer::Duration::max()};
  Timer::Duration max_time{Timer::Duration::min()};
  size_t call_count = 0;
  std::thread::id thread_id;

  void add_measurement(Timer::Duration duration) {
    total_time += duration;
    min_time = std::min(min_time, duration);
    max_time = std::max(max_time, duration);
    call_count++;
  }

  double average_ms() const {
    if (call_count == 0)
      return 0.0;
    return (total_time.count() / call_count) / 1000000.0;
  }

  double total_ms() const { return total_time.count() / 1000000.0; }
};

// Memory usage tracker
struct MemorySnapshot {
  size_t heap_allocated = 0;
  size_t heap_freed = 0;
  size_t peak_usage = 0;
  size_t current_usage = 0;
  std::chrono::time_point<std::chrono::steady_clock> timestamp;
};

// Performance profiler
class Profiler {
 public:
  static Profiler& instance() {
    static Profiler instance;
    return instance;
  }

  // Enable/disable profiling
  void enable(bool enabled = true) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enabled;
  }

  bool is_enabled() const { return enabled_; }

  // Measurement recording
  void begin_measurement(const std::string& name) {
    if (!enabled_)
      return;

    std::lock_guard<std::mutex> lock(mutex_);
    active_timers_[std::this_thread::get_id()][name] = Timer();
  }

  void end_measurement(const std::string& name) {
    if (!enabled_)
      return;

    std::lock_guard<std::mutex> lock(mutex_);
    auto thread_id = std::this_thread::get_id();
    auto& thread_timers = active_timers_[thread_id];

    auto it = thread_timers.find(name);
    if (it != thread_timers.end()) {
      auto duration = it->second.elapsed();

      auto& point = measurements_[name];
      point.name = name;
      point.thread_id = thread_id;
      point.add_measurement(duration);

      thread_timers.erase(it);
    }
  }

  // Memory tracking
  void record_allocation(size_t size) {
    if (!enabled_)
      return;

    std::lock_guard<std::mutex> lock(mutex_);
    current_memory_usage_ += size;
    total_allocated_ += size;
    peak_memory_usage_ = std::max(peak_memory_usage_, current_memory_usage_);
  }

  void record_deallocation(size_t size) {
    if (!enabled_)
      return;

    std::lock_guard<std::mutex> lock(mutex_);
    current_memory_usage_ -= size;
    total_freed_ += size;
  }

  // Results
  std::vector<MeasurementPoint> get_measurements() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<MeasurementPoint> results;
    results.reserve(measurements_.size());

    for (const auto& [name, point] : measurements_) {
      results.push_back(point);
    }

    return results;
  }

  MemorySnapshot get_memory_snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return {.heap_allocated = total_allocated_,
            .heap_freed = total_freed_,
            .peak_usage = peak_memory_usage_,
            .current_usage = current_memory_usage_,
            .timestamp = std::chrono::steady_clock::now()};
  }

  // Reporting
  void print_report(std::ostream& os = std::cout) const {
    auto measurements = get_measurements();
    auto memory = get_memory_snapshot();

    os << "\n=== Performance Report ===\n";
    os << "Thread: " << std::this_thread::get_id() << "\n\n";

    // Time measurements
    os << "Time Measurements:\n";
    os << std::setw(30) << "Function" << std::setw(10) << "Calls"
       << std::setw(12) << "Total (ms)" << std::setw(12) << "Avg (ms)"
       << std::setw(12) << "Min (ms)" << std::setw(12) << "Max (ms)" << "\n";
    os << std::string(88, '-') << "\n";

    for (const auto& point : measurements) {
      os << std::setw(30) << point.name << std::setw(10) << point.call_count
         << std::setw(12) << std::fixed << std::setprecision(3)
         << point.total_ms() << std::setw(12) << std::fixed
         << std::setprecision(3) << point.average_ms() << std::setw(12)
         << std::fixed << std::setprecision(3)
         << (point.min_time.count() / 1000000.0) << std::setw(12) << std::fixed
         << std::setprecision(3) << (point.max_time.count() / 1000000.0)
         << "\n";
    }

    // Memory usage
    os << "\nMemory Usage:\n";
    os << "  Total Allocated: " << format_bytes(memory.heap_allocated) << "\n";
    os << "  Total Freed:     " << format_bytes(memory.heap_freed) << "\n";
    os << "  Current Usage:   " << format_bytes(memory.current_usage) << "\n";
    os << "  Peak Usage:      " << format_bytes(memory.peak_usage) << "\n";
  }

  void save_report(const std::string& filename) const {
    std::ofstream file(filename);
    if (file.is_open()) {
      print_report(file);
    }
  }

  // JSON export for analysis tools
  void export_json(const std::string& filename) const {
    auto measurements = get_measurements();
    auto memory = get_memory_snapshot();

    std::ofstream file(filename);
    if (!file.is_open())
      return;

    file << "{\n";
    file << "  \"measurements\": [\n";

    for (size_t i = 0; i < measurements.size(); ++i) {
      const auto& point = measurements[i];
      file << "    {\n";
      file << "      \"name\": \"" << point.name << "\",\n";
      file << "      \"call_count\": " << point.call_count << ",\n";
      file << "      \"total_time_ns\": " << point.total_time.count() << ",\n";
      file << "      \"average_time_ns\": "
           << (point.total_time.count() / point.call_count) << ",\n";
      file << "      \"min_time_ns\": " << point.min_time.count() << ",\n";
      file << "      \"max_time_ns\": " << point.max_time.count() << "\n";
      file << "    }";
      if (i < measurements.size() - 1)
        file << ",";
      file << "\n";
    }

    file << "  ],\n";
    file << "  \"memory\": {\n";
    file << "    \"total_allocated\": " << memory.heap_allocated << ",\n";
    file << "    \"total_freed\": " << memory.heap_freed << ",\n";
    file << "    \"current_usage\": " << memory.current_usage << ",\n";
    file << "    \"peak_usage\": " << memory.peak_usage << "\n";
    file << "  }\n";
    file << "}\n";
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    measurements_.clear();
    active_timers_.clear();
    current_memory_usage_ = 0;
    total_allocated_ = 0;
    total_freed_ = 0;
    peak_memory_usage_ = 0;
  }

 private:
  Profiler() = default;

  std::string format_bytes(size_t bytes) const {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit = 0;
    double size = static_cast<double>(bytes);

    while (size >= 1024.0 && unit < 4) {
      size /= 1024.0;
      unit++;
    }

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << size << " " << units[unit];
    return oss.str();
  }

  mutable std::mutex mutex_;
  bool enabled_ = false;

  std::unordered_map<std::string, MeasurementPoint> measurements_;
  std::unordered_map<std::thread::id, std::unordered_map<std::string, Timer>>
      active_timers_;

  size_t current_memory_usage_ = 0;
  size_t total_allocated_ = 0;
  size_t total_freed_ = 0;
  size_t peak_memory_usage_ = 0;
};

// RAII measurement helper
class ScopedMeasurement {
 public:
  explicit ScopedMeasurement(const std::string& name) : name_(name) {
    Profiler::instance().begin_measurement(name_);
  }

  ~ScopedMeasurement() { Profiler::instance().end_measurement(name_); }

 private:
  std::string name_;
};

// Macros for easy profiling
#define PROFILE_ENABLE() sivert::profiler::Profiler::instance().enable(true)
#define PROFILE_DISABLE() sivert::profiler::Profiler::instance().enable(false)
#define PROFILE_FUNCTION() \
  sivert::profiler::ScopedMeasurement __prof(__FUNCTION__)
#define PROFILE_SCOPE(name) sivert::profiler::ScopedMeasurement __prof(name)
#define PROFILE_BEGIN(name) \
  sivert::profiler::Profiler::instance().begin_measurement(name)
#define PROFILE_END(name) \
  sivert::profiler::Profiler::instance().end_measurement(name)
#define PROFILE_ALLOC(size) \
  sivert::profiler::Profiler::instance().record_allocation(size)
#define PROFILE_FREE(size) \
  sivert::profiler::Profiler::instance().record_deallocation(size)
#define PROFILE_REPORT() sivert::profiler::Profiler::instance().print_report()
#define PROFILE_SAVE(filename) \
  sivert::profiler::Profiler::instance().save_report(filename)
#define PROFILE_EXPORT_JSON(filename) \
  sivert::profiler::Profiler::instance().export_json(filename)
#define PROFILE_CLEAR() sivert::profiler::Profiler::instance().clear()

// Benchmark framework
class Benchmark {
 public:
  using BenchmarkFunction = std::function<void()>;

  struct Result {
    std::string name;
    size_t iterations;
    Timer::Duration total_time;
    Timer::Duration min_time;
    Timer::Duration max_time;
    double average_ns() const {
      return total_time.count() / static_cast<double>(iterations);
    }
    double ops_per_second() const { return 1e9 / average_ns(); }
  };

  static Result run(const std::string& name, BenchmarkFunction func,
                    size_t iterations = 1000) {
    Result result;
    result.name = name;
    result.iterations = iterations;
    result.min_time = Timer::Duration::max();
    result.max_time = Timer::Duration::min();

    // Warmup
    for (size_t i = 0; i < std::min(iterations / 10, size_t(100)); ++i) {
      func();
    }

    // Actual benchmark
    Timer total_timer;
    for (size_t i = 0; i < iterations; ++i) {
      Timer iter_timer;
      func();
      auto duration = iter_timer.elapsed();

      result.min_time = std::min(result.min_time, duration);
      result.max_time = std::max(result.max_time, duration);
    }
    result.total_time = total_timer.elapsed();

    return result;
  }

  static void print_result(const Result& result, std::ostream& os = std::cout) {
    os << "Benchmark: " << result.name << "\n";
    os << "  Iterations: " << result.iterations << "\n";
    os << "  Total time: " << (result.total_time.count() / 1000000.0)
       << " ms\n";
    os << "  Average:    " << result.average_ns() << " ns/op\n";
    os << "  Min:        " << result.min_time.count() << " ns\n";
    os << "  Max:        " << result.max_time.count() << " ns\n";
    os << "  Ops/sec:    " << std::fixed << std::setprecision(0)
       << result.ops_per_second() << "\n\n";
  }
};

// Memory pool for performance-critical allocations
template <typename T, size_t PoolSize = 1024>
class MemoryPool {
 public:
  MemoryPool() {
    pool_ =
        static_cast<T*>(std::aligned_alloc(alignof(T), sizeof(T) * PoolSize));
    free_list_.reserve(PoolSize);
    for (size_t i = 0; i < PoolSize; ++i) {
      free_list_.push_back(&pool_[i]);
    }
  }

  ~MemoryPool() { std::free(pool_); }

  T* allocate() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (free_list_.empty()) {
      return nullptr;  // Pool exhausted
    }

    T* ptr = free_list_.back();
    free_list_.pop_back();
    allocated_count_++;
    return ptr;
  }

  void deallocate(T* ptr) {
    std::lock_guard<std::mutex> lock(mutex_);
    free_list_.push_back(ptr);
    allocated_count_--;
  }

  size_t allocated_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return allocated_count_;
  }

  size_t available_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return free_list_.size();
  }

 private:
  T* pool_;
  std::vector<T*> free_list_;
  mutable std::mutex mutex_;
  size_t allocated_count_ = 0;
};

}  // namespace sivert::profiler
