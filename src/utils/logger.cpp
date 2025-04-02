#include "logger.hpp"
#include <ctime>
#include <iomanip>
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#endif

namespace sivert::utils {

Logger& Logger::instance() {
  static Logger instance;
  return instance;
}

void Logger::initialize(const std::string& log_file) {
  auto& inst = instance();
  std::lock_guard<std::mutex> lock(inst.mutex_);

  if (!log_file.empty()) {
    inst.log_file_ = std::make_unique<std::ofstream>(log_file, std::ios::app);
    if (!inst.log_file_->is_open()) {
      std::cerr << "Failed to open log file: " << log_file << std::endl;
      inst.log_file_.reset();
    }
  }

#ifdef _WIN32
  // Enable ANSI color codes on Windows 10+
  HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD dwMode = 0;
  GetConsoleMode(hOut, &dwMode);
  dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
  SetConsoleMode(hOut, dwMode);
#endif
}

void Logger::shutdown() {
  auto& inst = instance();
  std::lock_guard<std::mutex> lock(inst.mutex_);

  if (inst.log_file_) {
    inst.log_file_->close();
    inst.log_file_.reset();
  }
}

void Logger::debug(const std::string& message) {
  instance().log_internal(LogLevel::LOG_DEBUG, message);
}

void Logger::info(const std::string& message) {
  instance().log_internal(LogLevel::LOG_INFO, message);
}

void Logger::warning(const std::string& message) {
  instance().log_internal(LogLevel::LOG_WARNING, message);
}

void Logger::error(const std::string& message) {
  instance().log_internal(LogLevel::LOG_ERROR, message);
}

void Logger::fatal(const std::string& message) {
  instance().log_internal(LogLevel::LOG_FATAL, message);
}

void Logger::success(const std::string& message) {
  instance().log_internal(LogLevel::LOG_SUCCESS, message);
}

void Logger::log(LogLevel level, const std::string& message) {
  instance().log_internal(level, message);
}

void Logger::set_level(LogLevel level) {
  auto& inst = instance();
  std::lock_guard<std::mutex> lock(inst.mutex_);
  inst.current_level_ = level;
}

void Logger::set_color_enabled(bool enabled) {
  auto& inst = instance();
  std::lock_guard<std::mutex> lock(inst.mutex_);
  inst.color_enabled_ = enabled;
}

void Logger::set_timestamp_enabled(bool enabled) {
  auto& inst = instance();
  std::lock_guard<std::mutex> lock(inst.mutex_);
  inst.timestamp_enabled_ = enabled;
}

void Logger::set_file_output(const std::string& filename) {
  auto& inst = instance();
  std::lock_guard<std::mutex> lock(inst.mutex_);

  if (inst.log_file_) {
    inst.log_file_->close();
  }

  inst.log_file_ = std::make_unique<std::ofstream>(filename, std::ios::app);
  if (!inst.log_file_->is_open()) {
    std::cerr << "Failed to open log file: " << filename << std::endl;
    inst.log_file_.reset();
  }
}

LogLevel Logger::get_level() {
  return instance().current_level_;
}

bool Logger::is_color_enabled() {
  return instance().color_enabled_;
}

bool Logger::is_timestamp_enabled() {
  return instance().timestamp_enabled_;
}

void Logger::log_internal(LogLevel level, const std::string& message) {
  std::lock_guard<std::mutex> lock(mutex_);

  // Check if level is high enough
  if (level < current_level_) {
    return;
  }

  std::string formatted = format_message(level, message);

  // Output to console
  if (level >= LogLevel::LOG_ERROR) {
    std::cerr << formatted << std::endl;
  } else {
    std::cout << formatted << std::endl;
  }

  // Output to file (without colors)
  if (log_file_ && log_file_->is_open()) {
    std::string file_message = message;
    if (timestamp_enabled_) {
      file_message =
          get_timestamp() + " [" + get_level_string(level) + "] " + message;
    } else {
      file_message = "[" + get_level_string(level) + "] " + message;
    }
    *log_file_ << file_message << std::endl;
    log_file_->flush();
  }
}

std::string Logger::format_message(LogLevel level, const std::string& message) {
  std::ostringstream oss;

  if (color_enabled_) {
    oss << get_color_code(level);
  }

  if (timestamp_enabled_) {
    oss << get_timestamp() << " ";
  }

  oss << "[" << get_level_string(level) << "] " << message;

  if (color_enabled_) {
    oss << get_reset_code();
  }

  return oss.str();
}

std::string Logger::get_timestamp() {
  auto now = std::chrono::system_clock::now();
  auto time = std::chrono::system_clock::to_time_t(now);
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()) %
            1000;

  std::tm tm_buf;
#ifdef _WIN32
  localtime_s(&tm_buf, &time);
#else
  localtime_r(&time, &tm_buf);
#endif

  std::ostringstream oss;
  oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
  oss << "." << std::setfill('0') << std::setw(3) << ms.count();

  return oss.str();
}

std::string Logger::get_level_string(LogLevel level) {
  switch (level) {
    case LogLevel::LOG_DEBUG:
      return "DEBUG";
    case LogLevel::LOG_INFO:
      return "INFO ";
    case LogLevel::LOG_WARNING:
      return "WARN ";
    case LogLevel::LOG_ERROR:
      return "ERROR";
    case LogLevel::LOG_FATAL:
      return "FATAL";
    case LogLevel::LOG_SUCCESS:
      return "SUCCESS";
    default:
      return "UNKNOWN";
  }
}

std::string Logger::get_color_code(LogLevel level) {
  switch (level) {
    case LogLevel::LOG_DEBUG:
      return "\033[36m";  // Cyan
    case LogLevel::LOG_INFO:
      return "\033[37m";  // White
    case LogLevel::LOG_WARNING:
      return "\033[33m";  // Yellow
    case LogLevel::LOG_ERROR:
      return "\033[31m";  // Red
    case LogLevel::LOG_FATAL:
      return "\033[35m";  // Magenta
    case LogLevel::LOG_SUCCESS:
      return "\033[32m";  // Green
    default:
      return "";
  }
}

std::string Logger::get_reset_code() {
  return "\033[0m";
}

}  // namespace sivert::utils
