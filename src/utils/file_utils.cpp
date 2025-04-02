#include "file_utils.hpp"
#include <chrono>
#include <fstream>
#include <random>
#include <sstream>

namespace sivert::utils {

namespace fs = std::filesystem;

std::optional<std::string> FileUtils::read_file(const std::string& path) {
  std::ifstream file(path, std::ios::in);
  if (!file.is_open()) {
    return std::nullopt;
  }

  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

std::optional<std::vector<uint8_t>> FileUtils::read_binary_file(
    const std::string& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    return std::nullopt;
  }

  std::streamsize size = file.tellg();
  file.seekg(0, std::ios::beg);

  std::vector<uint8_t> buffer(size);
  if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
    return std::nullopt;
  }

  return buffer;
}

std::optional<std::vector<std::string>> FileUtils::read_lines(
    const std::string& path) {
  std::ifstream file(path);
  if (!file.is_open()) {
    return std::nullopt;
  }

  std::vector<std::string> lines;
  std::string line;
  while (std::getline(file, line)) {
    lines.push_back(line);
  }

  return lines;
}

bool FileUtils::write_file(const std::string& path,
                           const std::string& content) {
  std::ofstream file(path, std::ios::out | std::ios::trunc);
  if (!file.is_open()) {
    return false;
  }

  file << content;
  return file.good();
}

bool FileUtils::write_binary_file(const std::string& path,
                                  const std::vector<uint8_t>& data) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  if (!file.is_open()) {
    return false;
  }

  file.write(reinterpret_cast<const char*>(data.data()), data.size());
  return file.good();
}

bool FileUtils::append_file(const std::string& path,
                            const std::string& content) {
  std::ofstream file(path, std::ios::app);
  if (!file.is_open()) {
    return false;
  }

  file << content;
  return file.good();
}

bool FileUtils::file_exists(const std::string& path) {
  return fs::exists(path) && fs::is_regular_file(path);
}

bool FileUtils::directory_exists(const std::string& path) {
  return fs::exists(path) && fs::is_directory(path);
}

bool FileUtils::create_directory(const std::string& path) {
  try {
    return fs::create_directory(path);
  } catch (...) {
    return false;
  }
}

bool FileUtils::create_directories(const std::string& path) {
  try {
    return fs::create_directories(path);
  } catch (...) {
    return false;
  }
}

bool FileUtils::remove_file(const std::string& path) {
  try {
    return fs::remove(path);
  } catch (...) {
    return false;
  }
}

bool FileUtils::remove_directory(const std::string& path) {
  try {
    return fs::remove_all(path) > 0;
  } catch (...) {
    return false;
  }
}

bool FileUtils::copy_file(const std::string& src, const std::string& dst) {
  try {
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
    return true;
  } catch (...) {
    return false;
  }
}

bool FileUtils::move_file(const std::string& src, const std::string& dst) {
  try {
    fs::rename(src, dst);
    return true;
  } catch (...) {
    return false;
  }
}

std::string FileUtils::get_file_name(const std::string& path) {
  return fs::path(path).filename().string();
}

std::string FileUtils::get_file_extension(const std::string& path) {
  return fs::path(path).extension().string();
}

std::string FileUtils::get_file_stem(const std::string& path) {
  return fs::path(path).stem().string();
}

std::string FileUtils::get_parent_path(const std::string& path) {
  return fs::path(path).parent_path().string();
}

std::string FileUtils::get_absolute_path(const std::string& path) {
  try {
    return fs::absolute(path).string();
  } catch (...) {
    return path;
  }
}

std::string FileUtils::normalize_path(const std::string& path) {
  try {
    return fs::path(path).lexically_normal().string();
  } catch (...) {
    return path;
  }
}

std::string FileUtils::join_paths(const std::string& p1,
                                  const std::string& p2) {
  return (fs::path(p1) / p2).string();
}

size_t FileUtils::get_file_size(const std::string& path) {
  try {
    return fs::file_size(path);
  } catch (...) {
    return 0;
  }
}

std::optional<fs::file_time_type> FileUtils::get_last_write_time(
    const std::string& path) {
  try {
    return fs::last_write_time(path);
  } catch (...) {
    return std::nullopt;
  }
}

std::vector<std::string> FileUtils::list_directory(const std::string& path) {
  std::vector<std::string> result;
  try {
    for (const auto& entry : fs::directory_iterator(path)) {
      result.push_back(entry.path().string());
    }
  } catch (...) {
    // Return empty vector on error
  }
  return result;
}

std::vector<std::string> FileUtils::list_files_recursive(
    const std::string& path, const std::string& extension) {
  std::vector<std::string> result;
  try {
    for (const auto& entry : fs::recursive_directory_iterator(path)) {
      if (entry.is_regular_file()) {
        if (extension.empty() || entry.path().extension() == extension) {
          result.push_back(entry.path().string());
        }
      }
    }
  } catch (...) {
    // Return empty vector on error
  }
  return result;
}

std::string FileUtils::get_temp_directory() {
  return fs::temp_directory_path().string();
}

std::string FileUtils::create_temp_file(const std::string& prefix) {
  auto temp_dir = fs::temp_directory_path();

  // Generate random suffix
  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_int_distribution<> dis(0, 9999999);

  std::string filename = prefix + std::to_string(dis(gen)) + ".tmp";
  auto temp_path = temp_dir / filename;

  // Create empty file
  std::ofstream file(temp_path);
  file.close();

  return temp_path.string();
}

}  // namespace sivert::utils
