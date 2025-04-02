#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sivert::utils {

class FileUtils {
 public:
  // File reading
  static std::optional<std::string> read_file(const std::string& path);
  static std::optional<std::vector<uint8_t>> read_binary_file(
      const std::string& path);
  static std::optional<std::vector<std::string>> read_lines(
      const std::string& path);

  // File writing
  static bool write_file(const std::string& path, const std::string& content);
  static bool write_binary_file(const std::string& path,
                                const std::vector<uint8_t>& data);
  static bool append_file(const std::string& path, const std::string& content);

  // File operations
  static bool file_exists(const std::string& path);
  static bool directory_exists(const std::string& path);
  static bool create_directory(const std::string& path);
  static bool create_directories(const std::string& path);
  static bool remove_file(const std::string& path);
  static bool remove_directory(const std::string& path);
  static bool copy_file(const std::string& src, const std::string& dst);
  static bool move_file(const std::string& src, const std::string& dst);

  // Path operations
  static std::string get_file_name(const std::string& path);
  static std::string get_file_extension(const std::string& path);
  static std::string get_file_stem(const std::string& path);
  static std::string get_parent_path(const std::string& path);
  static std::string get_absolute_path(const std::string& path);
  static std::string normalize_path(const std::string& path);
  static std::string join_paths(const std::string& p1, const std::string& p2);

  // File information
  static size_t get_file_size(const std::string& path);
  static std::optional<std::filesystem::file_time_type> get_last_write_time(
      const std::string& path);

  // Directory listing
  static std::vector<std::string> list_directory(const std::string& path);
  static std::vector<std::string> list_files_recursive(
      const std::string& path, const std::string& extension = "");

  // Temporary files
  static std::string get_temp_directory();
  static std::string create_temp_file(const std::string& prefix = "sivert_");

 private:
  FileUtils() = default;
};

}  // namespace sivert::utils
