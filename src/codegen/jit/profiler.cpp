#include "profiler.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace sivert::codegen {

Profiler& Profiler::instance() {
  static Profiler instance;
  return instance;
}

void Profiler::start_profiling(const std::string& name) {
  active_timers_[name] = std::chrono::high_resolution_clock::now();
}

void Profiler::stop_profiling(const std::string& name) {
  auto end = std::chrono::high_resolution_clock::now();

  auto it = active_timers_.find(name);
  if (it == active_timers_.end())
    return;

  auto duration =
      std::chrono::duration<double, std::milli>(end - it->second).count();

  auto& profile = profiles_[name];
  profile.call_count++;
  profile.total_time_ms += duration;
  profile.avg_time_ms = profile.total_time_ms / profile.call_count;

  if (profile.call_count == 1) {
    profile.min_time_ms = profile.max_time_ms = duration;
  } else {
    profile.min_time_ms = std::min(profile.min_time_ms, duration);
    profile.max_time_ms = std::max(profile.max_time_ms, duration);
  }

  active_timers_.erase(it);
}

ProfileData Profiler::get_profile_data(const std::string& name) const {
  auto it = profiles_.find(name);
  return it != profiles_.end() ? it->second : ProfileData{};
}

std::unordered_map<std::string, ProfileData> Profiler::get_all_profiles()
    const {
  return profiles_;
}

void Profiler::reset() {
  profiles_.clear();
  active_timers_.clear();
}

std::string Profiler::generate_report() const {
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(3);

  oss << "=== Profiling Report ===\n\n";
  oss << std::setw(30) << "Function" << " | " << std::setw(10) << "Calls"
      << " | " << std::setw(12) << "Total (ms)" << " | " << std::setw(12)
      << "Avg (ms)" << " | " << std::setw(12) << "Min (ms)" << " | "
      << std::setw(12) << "Max (ms)" << "\n";
  oss << std::string(100, '-') << "\n";

  for (const auto& [name, data] : profiles_) {
    oss << std::setw(30) << name << " | " << std::setw(10) << data.call_count
        << " | " << std::setw(12) << data.total_time_ms << " | "
        << std::setw(12) << data.avg_time_ms << " | " << std::setw(12)
        << data.min_time_ms << " | " << std::setw(12) << data.max_time_ms
        << "\n";
  }

  return oss.str();
}

}  // namespace sivert::codegen
