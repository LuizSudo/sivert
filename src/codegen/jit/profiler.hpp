#pragma once
#include <chrono>
#include <string>
#include <unordered_map>

namespace sivert::codegen {

struct ProfileData {
  uint64_t call_count{0};
  double total_time_ms{0.0};
  double avg_time_ms{0.0};
  double min_time_ms{0.0};
  double max_time_ms{0.0};
};

class Profiler {
 public:
  static Profiler& instance();

  void start_profiling(const std::string& name);
  void stop_profiling(const std::string& name);

  ProfileData get_profile_data(const std::string& name) const;
  std::unordered_map<std::string, ProfileData> get_all_profiles() const;

  void reset();
  std::string generate_report() const;

 private:
  Profiler() = default;

  std::unordered_map<std::string, ProfileData> profiles_;
  std::unordered_map<std::string,
                     std::chrono::high_resolution_clock::time_point>
      active_timers_;
};

class ScopedProfiler {
 public:
  explicit ScopedProfiler(const std::string& name) : name_(name) {
    Profiler::instance().start_profiling(name_);
  }

  ~ScopedProfiler() { Profiler::instance().stop_profiling(name_); }

 private:
  std::string name_;
};

#define PROFILE_SCOPE(name) ScopedProfiler __profiler##__LINE__(name)

}  // namespace sivert::codegen
