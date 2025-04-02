#pragma once
#include <chrono>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>

namespace sivert::utils {

enum class LogLevel {
  LOG_DEBUG = 0,
  LOG_INFO = 1,
  LOG_WARNING = 2,
  LOG_ERROR = 3,
  LOG_FATAL = 4,
  LOG_SUCCESS = 5
};

class Logger {
 public:
  static void initialize(const std::string& log_file = "");
  static void shutdown();

  // Logging methods
  static void debug(const std::string& message);
  static void info(const std::string& message);
  static void warning(const std::string& message);
  static void error(const std::string& message);
  static void fatal(const std::string& message);
  static void success(const std::string& message);

  // Generic log with level
  static void log(LogLevel level, const std::string& message);

  // Configuration
  static void set_level(LogLevel level);
  static void set_color_enabled(bool enabled);
  static void set_timestamp_enabled(bool enabled);
  static void set_file_output(const std::string& filename);

  // Getters
  static LogLevel get_level();
  static bool is_color_enabled();
  static bool is_timestamp_enabled();

 private:
  Logger() = default;
  static Logger& instance();

  LogLevel current_level_{LogLevel::LOG_INFO};
  bool color_enabled_{true};
  bool timestamp_enabled_{true};
  std::unique_ptr<std::ofstream> log_file_;
  std::mutex mutex_;

  void log_internal(LogLevel level, const std::string& message);
  std::string format_message(LogLevel level, const std::string& message);
  std::string get_timestamp();
  std::string get_level_string(LogLevel level);
  std::string get_color_code(LogLevel level);
  std::string get_reset_code();
};

// Scoped timer for performance measurement
class ScopedTimer {
 public:
  explicit ScopedTimer(const std::string& name)
      : name_(name), start_(std::chrono::high_resolution_clock::now()) {}

  ~ScopedTimer() {
    auto end = std::chrono::high_resolution_clock::now();
    auto duration =
        std::chrono::duration_cast<std::chrono::milliseconds>(end - start_);
    Logger::debug(name_ + " took " + std::to_string(duration.count()) + "ms");
  }

 private:
  std::string name_;
  std::chrono::high_resolution_clock::time_point start_;
};

// Macro for scoped timing
#define SIVERT_TIMER(name) sivert::utils::ScopedTimer _timer_##__LINE__(name)

}  // namespace sivert::utils
