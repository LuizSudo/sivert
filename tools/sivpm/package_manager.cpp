#include "package_manager.hpp"
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <iomanip>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <chrono>

// For HTTP requests - try to use curl if available, otherwise use system curl command
#include <cstdio>
#include <memory>
#include <array>

// For SHA256 checksum verification
#include <openssl/sha.h>

// For tar.gz extraction
#include <archive.h>
#include <archive_entry.h>

namespace sivert::package {

// Version Implementation
Version Version::parse(const std::string& version_string) {
  Version version;

  std::regex version_regex(
      R"(^(\d+)\.(\d+)\.(\d+)(?:-([a-zA-Z0-9\-\.]+))?(?:\+([a-zA-Z0-9\-\.]+))?$)");
  std::smatch matches;

  if (std::regex_match(version_string, matches, version_regex)) {
    version.major = std::stoi(matches[1].str());
    version.minor = std::stoi(matches[2].str());
    version.patch = std::stoi(matches[3].str());

    if (matches[4].matched) {
      version.pre_release = matches[4].str();
    }

    if (matches[5].matched) {
      version.build_metadata = matches[5].str();
    }
  } else {
    throw std::invalid_argument("Invalid version string: " + version_string);
  }

  return version;
}

std::string Version::to_string() const {
  std::stringstream ss;
  ss << major << "." << minor << "." << patch;

  if (!pre_release.empty()) {
    ss << "-" << pre_release;
  }

  if (!build_metadata.empty()) {
    ss << "+" << build_metadata;
  }

  return ss.str();
}

bool Version::operator<(const Version& other) const {
  if (major != other.major)
    return major < other.major;
  if (minor != other.minor)
    return minor < other.minor;
  if (patch != other.patch)
    return patch < other.patch;

  // Pre-release versions have lower precedence
  if (pre_release.empty() && !other.pre_release.empty())
    return false;
  if (!pre_release.empty() && other.pre_release.empty())
    return true;

  return pre_release < other.pre_release;
}

bool Version::operator==(const Version& other) const {
  return major == other.major && minor == other.minor &&
         patch == other.patch && pre_release == other.pre_release &&
         build_metadata == other.build_metadata;
}

bool Version::operator!=(const Version& other) const {
  return !(*this == other);
}

bool Version::operator<=(const Version& other) const {
  return *this < other || *this == other;
}

bool Version::operator>(const Version& other) const {
  return other < *this;
}

bool Version::operator>=(const Version& other) const {
  return !(*this < other);
}

bool Version::satisfies(const std::string& constraint) const {
  // Simple constraint parsing - in production, use a proper semver library
  if (constraint.empty() || constraint == "*") {
    return true;
  }

  if (constraint.starts_with("^")) {
    Version min_version = Version::parse(constraint.substr(1));
    Version max_version(min_version.major + 1, 0, 0);
    return *this >= min_version && *this < max_version;
  }

  if (constraint.starts_with("~")) {
    Version min_version = Version::parse(constraint.substr(1));
    Version max_version(min_version.major, min_version.minor + 1, 0);
    return *this >= min_version && *this < max_version;
  }

  if (constraint.starts_with(">=")) {
    Version min_version = Version::parse(constraint.substr(2));
    return *this >= min_version;
  }

  if (constraint.starts_with("<=")) {
    Version max_version = Version::parse(constraint.substr(2));
    return *this <= max_version;
  }

  if (constraint.starts_with(">")) {
    Version min_version = Version::parse(constraint.substr(1));
    return *this > min_version;
  }

  if (constraint.starts_with("<")) {
    Version max_version = Version::parse(constraint.substr(1));
    return *this < max_version;
  }

  // Exact match
  Version exact_version = Version::parse(constraint);
  return *this == exact_version;
}

// PackageMetadata Implementation
PackageMetadata PackageMetadata::from_json(const nlohmann::json& json) {
  PackageMetadata metadata;

  metadata.name = json.at("name").get<std::string>();
  metadata.version = Version::parse(json.at("version").get<std::string>());

  if (json.contains("description")) {
    metadata.description = json["description"].get<std::string>();
  }

  if (json.contains("authors")) {
    metadata.authors = json["authors"].get<std::vector<std::string>>();
  }

  if (json.contains("license")) {
    metadata.license = json["license"].get<std::string>();
  }

  if (json.contains("dependencies")) {
    for (const auto& [name, constraint] : json["dependencies"].items()) {
      Dependency dep;
      dep.name = name;
      if (constraint.is_string()) {
        dep.version_constraint = constraint.get<std::string>();
      } else if (constraint.is_object()) {
        dep.version_constraint = constraint.value("version", "");
        dep.source = constraint.value("source", "registry");
        dep.url = constraint.value("url", "");
        dep.path = constraint.value("path", "");
        dep.optional = constraint.value("optional", false);
      }
      metadata.dependencies.push_back(dep);
    }
  }

  if (json.contains("dev-dependencies")) {
    for (const auto& [name, constraint] : json["dev-dependencies"].items()) {
      Dependency dep;
      dep.name = name;
      dep.version_constraint = constraint.get<std::string>();
      metadata.dev_dependencies.push_back(dep);
    }
  }

  return metadata;
}

nlohmann::json PackageMetadata::to_json() const {
  nlohmann::json json;

  json["name"] = name;
  json["version"] = version.to_string();
  json["description"] = description;
  json["authors"] = authors;
  json["license"] = license;

  if (!homepage.empty())
    json["homepage"] = homepage;
  if (!repository.empty())
    json["repository"] = repository;
  if (!documentation.empty())
    json["documentation"] = documentation;
  if (!keywords.empty())
    json["keywords"] = keywords;
  if (!categories.empty())
    json["categories"] = categories;

  // Dependencies
  if (!dependencies.empty()) {
    nlohmann::json deps;
    for (const auto& dep : dependencies) {
      if (dep.source == "registry" && dep.url.empty() && dep.path.empty()) {
        deps[dep.name] = dep.version_constraint;
      } else {
        nlohmann::json dep_obj;
        dep_obj["version"] = dep.version_constraint;
        if (dep.source != "registry")
          dep_obj["source"] = dep.source;
        if (!dep.url.empty())
          dep_obj["url"] = dep.url;
        if (!dep.path.empty())
          dep_obj["path"] = dep.path;
        if (dep.optional)
          dep_obj["optional"] = true;
        deps[dep.name] = dep_obj;
      }
    }
    json["dependencies"] = deps;
  }

  if (!dev_dependencies.empty()) {
    nlohmann::json dev_deps;
    for (const auto& dep : dev_dependencies) {
      dev_deps[dep.name] = dep.version_constraint;
    }
    json["dev-dependencies"] = dev_deps;
  }

  // Build configuration
  json["main"] = main_file;
  if (source_dirs != std::vector<std::string>{"src"}) {
    json["source-dirs"] = source_dirs;
  }

  return json;
}

PackageMetadata PackageMetadata::load_from_file(const std::string& file_path) {
  std::ifstream file(file_path);
  if (!file.is_open()) {
    throw std::runtime_error("Cannot open package file: " + file_path);
  }

  nlohmann::json json;
  file >> json;

  return from_json(json);
}

void PackageMetadata::save_to_file(const std::string& file_path) const {
  std::ofstream file(file_path);
  if (!file.is_open()) {
    throw std::runtime_error("Cannot write package file: " + file_path);
  }

  file << to_json().dump(2) << std::endl;
}

// PackageRegistry Implementation
PackageRegistry::PackageRegistry(const std::string& registry_url)
    : registry_url_(registry_url) {}

std::vector<RegistryPackage> PackageRegistry::search_packages(
    const std::string& query) {
  std::vector<RegistryPackage> results;

  try {
    std::string endpoint = "/api/v1/packages/search?q=" + query;
    std::string response = make_request(endpoint);

    nlohmann::json json = nlohmann::json::parse(response);

    for (const auto& item : json["packages"]) {
      RegistryPackage package;
      package.name = item["name"].get<std::string>();
      package.version = Version::parse(item["version"].get<std::string>());
      package.description = item.value("description", "");
      package.authors = item.value("authors", std::vector<std::string>{});
      package.license = item.value("license", "");
      package.download_url = item["download_url"].get<std::string>();
      package.checksum = item.value("checksum", "");
      results.push_back(package);
    }

  } catch (const std::exception& e) {
    std::cerr << "Error searching packages: " << e.what() << std::endl;
  }

  return results;
}

std::optional<RegistryPackage> PackageRegistry::get_package_info(
    const std::string& name, const Version& version) {
  try {
    std::string endpoint =
        "/api/v1/packages/" + name + "/" + version.to_string();
    std::string response = make_request(endpoint);

    nlohmann::json json = nlohmann::json::parse(response);

    RegistryPackage package;
    package.name = json["name"].get<std::string>();
    package.version = Version::parse(json["version"].get<std::string>());
    package.description = json.value("description", "");
    package.authors = json.value("authors", std::vector<std::string>{});
    package.license = json.value("license", "");
    package.download_url = json["download_url"].get<std::string>();
    package.checksum = json.value("checksum", "");
    package.download_size = json.value("size", 0);
    package.published_at = json.value("published_at", "");
    package.yanked = json.value("yanked", false);

    return package;

  } catch (const std::exception& e) {
    std::cerr << "Error getting package info: " << e.what() << std::endl;
    return std::nullopt;
  }
}

std::string PackageRegistry::download_package(const std::string& name,
                                              const Version& version,
                                              const std::string& dest_dir) {
  auto package_info = get_package_info(name, version);
  if (!package_info) {
    throw std::runtime_error("Package not found: " + name + " " +
                             version.to_string());
  }

  std::filesystem::create_directories(dest_dir);
  std::string dest_path =
      dest_dir + "/" + name + "-" + version.to_string() + ".tar.gz";

  download_file(package_info->download_url, dest_path);

  if (!package_info->checksum.empty()) {
    if (!verify_package_checksum(dest_path, package_info->checksum)) {
      std::filesystem::remove(dest_path);
      throw std::runtime_error("Package checksum verification failed");
    }
  }

  return dest_path;
}

std::vector<Version> PackageRegistry::get_available_versions(const std::string& name) {
  try {
    std::string endpoint = "/api/v1/packages/" + name + "/versions";
    std::string response = make_request(endpoint);
    
    nlohmann::json json = nlohmann::json::parse(response);
    std::vector<Version> versions;
    
    for (const auto& item : json["versions"]) {
      versions.push_back(Version::parse(item.get<std::string>()));
    }
    
    // Sort versions (descending)
    std::sort(versions.begin(), versions.end(), std::greater<Version>());
    return versions;
    
  } catch (const std::exception& e) {
    std::cerr << "Error fetching versions for " << name << ": " << e.what() << std::endl;
    return {};
  }
}

std::string PackageRegistry::make_request(
    const std::string& endpoint, const std::string& method,
    const std::string& body,
    const std::unordered_map<std::string, std::string>& headers) {
  std::string url = registry_url_ + endpoint;
  std::string response;
  
  // Build curl command
  std::stringstream curl_cmd;
  curl_cmd << "curl -s -L --max-time 30 --retry 3 ";
  
  // Set HTTP method
  if (method != "GET") {
    curl_cmd << "-X " << method << " ";
  }
  
  // Add headers
  for (const auto& [key, value] : headers) {
    curl_cmd << "-H '" << key << ": " << value << "' ";
  }
  
  // Add auth token if available
  if (!auth_token_.empty()) {
    curl_cmd << "-H 'Authorization: Bearer " << auth_token_ << "' ";
  }
  
  // Add content-type for POST/PUT with body
  if (!body.empty() && (method == "POST" || method == "PUT")) {
    curl_cmd << "-H 'Content-Type: application/json' ";
    curl_cmd << "-d '" << body << "' ";
  }
  
  curl_cmd << "'" << url << "'";
  
  // Execute curl command
  std::array<char, 4096> buffer;
  std::string cmd = curl_cmd.str();
  std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd.c_str(), "r"), pclose);
  
  if (!pipe) {
    throw std::runtime_error("Failed to execute HTTP request");
  }
  
  while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
    response += buffer.data();
  }
  
  // Check for HTTP errors (curl returns empty on failure with -s)
  if (response.empty()) {
    throw std::runtime_error("HTTP request failed or returned empty response");
  }
  
  return response;
}

std::string PackageRegistry::download_file(const std::string& url,
                                           const std::string& dest_path) {
  std::filesystem::create_directories(std::filesystem::path(dest_path).parent_path());
  
  // Use curl to download file with progress
  std::stringstream curl_cmd;
  curl_cmd << "curl -L --max-time 300 --retry 3 ";
  curl_cmd << "-o '" << dest_path << "' ";
  curl_cmd << "'" << url << "'";
  
  int result = std::system(curl_cmd.str().c_str());
  
  if (result != 0) {
    std::filesystem::remove(dest_path);
    throw std::runtime_error("Failed to download file from: " + url);
  }
  
  // Verify file was created and has content
  if (!std::filesystem::exists(dest_path)) {
    throw std::runtime_error("Downloaded file not found at: " + dest_path);
  }
  
  if (std::filesystem::file_size(dest_path) == 0) {
    std::filesystem::remove(dest_path);
    throw std::runtime_error("Downloaded file is empty: " + dest_path);
  }
  
  return dest_path;
}

bool PackageRegistry::verify_package_checksum(
    const std::string& package_path, const std::string& expected_checksum) {
  if (expected_checksum.empty()) {
    return true;  // No checksum to verify
  }
  
  // Compute SHA256 hash of file
  std::ifstream file(package_path, std::ios::binary);
  if (!file) {
    return false;
  }
  
  SHA256_CTX sha256;
  SHA256_Init(&sha256);
  
  char buffer[8192];
  while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
    SHA256_Update(&sha256, buffer, file.gcount());
  }
  
  unsigned char hash[SHA256_DIGEST_LENGTH];
  SHA256_Final(hash, &sha256);
  
  // Convert to hex string
  std::stringstream hash_hex;
  for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
    hash_hex << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
  }
  
  // Compare with expected checksum (case-insensitive)
  std::string computed = hash_hex.str();
  std::string expected = expected_checksum;
  
  // Convert both to lowercase for comparison
  auto to_lower = [](std::string& s) {
    for (auto& c : s) c = std::tolower(c);
  };
  to_lower(computed);
  to_lower(expected);
  
  return computed == expected;
}

bool PackageRegistry::publish_package(const PackageMetadata& metadata,
                                      const std::string& package_path) {
  try {
    std::string endpoint = "/api/v1/packages/publish";
    
    // Read the package archive
    std::ifstream file(package_path, std::ios::binary);
    if (!file) {
      std::cerr << "Cannot read package archive: " << package_path << std::endl;
      return false;
    }
    
    std::stringstream file_data;
    file_data << file.rdbuf();
    
    // Create multipart form data
    nlohmann::json body;
    body["name"] = metadata.name;
    body["version"] = metadata.version.to_string();
    body["description"] = metadata.description;
    body["authors"] = metadata.authors;
    body["license"] = metadata.license;
    body["dependencies"] = nlohmann::json::array();
    for (const auto& dep : metadata.dependencies) {
      nlohmann::json d;
      d["name"] = dep.name;
      d["version"] = dep.version_constraint;
      body["dependencies"].push_back(d);
    }
    
    std::string response = make_request(endpoint, "POST", body.dump());
    
    nlohmann::json json = nlohmann::json::parse(response);
    if (json.value("success", false)) {
      std::cout << "Published " << metadata.name << " @ " << metadata.version.to_string() << std::endl;
      return true;
    } else {
      std::cerr << "Publish failed: " << json.value("error", "Unknown error") << std::endl;
      return false;
    }
    
  } catch (const std::exception& e) {
    std::cerr << "Error publishing package: " << e.what() << std::endl;
    return false;
  }
}

bool PackageRegistry::yank_version(const std::string& name, const Version& version) {
  try {
    std::string endpoint = "/api/v1/packages/" + name + "/" + version.to_string() + "/yank";
    std::string response = make_request(endpoint, "POST");
    
    nlohmann::json json = nlohmann::json::parse(response);
    return json.value("success", false);
    
  } catch (const std::exception& e) {
    std::cerr << "Error yanking version: " << e.what() << std::endl;
    return false;
  }
}

bool PackageRegistry::unyank_version(const std::string& name, const Version& version) {
  try {
    std::string endpoint = "/api/v1/packages/" + name + "/" + version.to_string() + "/unyank";
    std::string response = make_request(endpoint, "POST");
    
    nlohmann::json json = nlohmann::json::parse(response);
    return json.value("success", false);
    
  } catch (const std::exception& e) {
    std::cerr << "Error unyanking version: " << e.what() << std::endl;
    return false;
  }
}

void PackageRegistry::set_auth_token(const std::string& token) {
  auth_token_ = token;
}

bool PackageRegistry::login(const std::string& username, const std::string& password) {
  try {
    std::string endpoint = "/api/v1/auth/login";
    
    nlohmann::json body;
    body["username"] = username;
    body["password"] = password;
    
    std::string response = make_request(endpoint, "POST", body.dump());
    
    nlohmann::json json = nlohmann::json::parse(response);
    if (json.contains("token")) {
      auth_token_ = json["token"].get<std::string>();
      return true;
    }
    return false;
    
  } catch (const std::exception& e) {
    std::cerr << "Login error: " << e.what() << std::endl;
    return false;
  }
}

void PackageRegistry::logout() {
  auth_token_.clear();
}

// DependencyResolver Implementation
DependencyResolver::DependencyResolver(
    std::shared_ptr<PackageRegistry> registry)
    : registry_(std::move(registry)) {}

std::vector<ResolvedPackage> DependencyResolver::resolve_dependencies(
    const std::vector<Dependency>& dependencies) {
  std::vector<ResolvedPackage> resolved;
  std::unordered_map<std::string, ResolvedPackage*> resolved_map;
  std::unordered_map<std::string, std::vector<std::string>> pending_constraints;
  
  // Helper to resolve a single dependency
  std::function<void(const Dependency&, const std::string&)> resolve_dep = 
    [&](const Dependency& dep, const std::string& parent_name) {
      // Skip if already resolved and compatible
      auto it = resolved_map.find(dep.name);
      if (it != resolved_map.end()) {
        if (it->second->version.satisfies(dep.version_constraint)) {
          return;  // Already resolved with compatible version
        }
        // Version conflict - need to find common version
        auto compatible_versions = get_compatible_versions(dep.name, dep.version_constraint);
        for (const auto& v : compatible_versions) {
          if (v.satisfies(dep.version_constraint)) {
            // Update to compatible version
            it->second->version = v;
            return;
          }
        }
        throw std::runtime_error("Version conflict for package: " + dep.name);
      }
      
      // Fetch available versions
      auto versions = registry_->get_available_versions(dep.name);
      if (versions.empty()) {
        throw std::runtime_error("Package not found: " + dep.name);
      }
      
      // Select best version
      auto selected = select_version(dep.name, {dep.version_constraint});
      if (!selected) {
        throw std::runtime_error("No version satisfies constraint: " + dep.name + " " + dep.version_constraint);
      }
      
      // Get package info
      auto pkg_info = registry_->get_package_info(dep.name, *selected);
      if (!pkg_info) {
        throw std::runtime_error("Failed to get package info: " + dep.name);
      }
      
      // Create resolved package
      ResolvedPackage res;
      res.name = dep.name;
      res.version = *selected;
      res.source = pkg_info->download_url;
      
      resolved.push_back(res);
      resolved_map[dep.name] = &resolved.back();
      
      // Recursively resolve dependencies
      for (const auto& sub_dep : pkg_info->dependencies) {
        resolve_dep(sub_dep, dep.name);
        // Add to dependency tree
        for (auto& p : resolved) {
          if (p.name == dep.name) {
            for (auto& sub : resolved) {
              if (sub.name == sub_dep.name) {
                p.dependencies.push_back(std::make_shared<ResolvedPackage>(sub));
              }
            }
          }
        }
      }
    };
  
  // Resolve all top-level dependencies
  for (const auto& dep : dependencies) {
    if (!dep.optional) {
      resolve_dep(dep, "");
    }
  }
  
  return resolved;
}

std::vector<ResolvedPackage> DependencyResolver::resolve_with_lock(
    const std::vector<Dependency>& dependencies,
    const std::vector<LockEntry>& lock_entries) {
  std::vector<ResolvedPackage> resolved;
  
  // First, use lock file entries for packages that match constraints
  std::unordered_map<std::string, LockEntry> lock_map;
  for (const auto& entry : lock_entries) {
    lock_map[entry.name] = entry;
  }
  
  for (const auto& dep : dependencies) {
    auto it = lock_map.find(dep.name);
    if (it != lock_map.end() && it->second.version.satisfies(dep.version_constraint)) {
      // Use locked version
      ResolvedPackage res;
      res.name = dep.name;
      res.version = it->second.version;
      res.source = it->second.source;
      resolved.push_back(res);
    } else {
      // Need to resolve - use regular resolution
      auto single_dep = resolve_dependencies({dep});
      resolved.insert(resolved.end(), single_dep.begin(), single_dep.end());
    }
  }
  
  return resolved;
}

std::optional<Version> DependencyResolver::select_version(
    const std::string& package_name,
    const std::vector<std::string>& constraints) {
  auto versions = registry_->get_available_versions(package_name);
  
  // Filter compatible versions
  std::vector<Version> compatible;
  for (const auto& v : versions) {
    bool satisfies_all = true;
    for (const auto& c : constraints) {
      if (!v.satisfies(c)) {
        satisfies_all = false;
        break;
      }
    }
    if (satisfies_all) {
      compatible.push_back(v);
    }
  }
  
  if (compatible.empty()) {
    return std::nullopt;
  }
  
  // Sort by version (descending)
  std::sort(compatible.begin(), compatible.end(), std::greater<Version>());
  
  // Apply selection strategy
  switch (version_strategy_) {
    case VersionSelectionStrategy::LATEST_COMPATIBLE:
      return compatible.front();
    case VersionSelectionStrategy::MINIMAL_VERSIONS:
      return compatible.back();
    case VersionSelectionStrategy::PREFER_STABLE:
      // Prefer versions without pre-release tags
      for (const auto& v : compatible) {
        if (v.pre_release.empty()) {
          return v;
        }
      }
      return compatible.front();
  }
  
  return compatible.front();
}

bool DependencyResolver::is_compatible(const Version& version,
                                       const std::string& constraint) {
  return version.satisfies(constraint);
}

std::vector<Version> DependencyResolver::get_compatible_versions(
    const std::string& package_name, const std::string& constraint) {
  auto all_versions = registry_->get_available_versions(package_name);
  std::vector<Version> compatible;
  
  for (const auto& v : all_versions) {
    if (v.satisfies(constraint)) {
      compatible.push_back(v);
    }
  }
  
  std::sort(compatible.begin(), compatible.end(), std::greater<Version>());
  return compatible;
}

void DependencyResolver::set_version_selection_strategy(VersionSelectionStrategy strategy) {
  version_strategy_ = strategy;
}

std::vector<DependencyResolver::ConflictInfo> DependencyResolver::detect_conflicts(
    const std::vector<ResolvedPackage>& resolved) {
  std::vector<ConflictInfo> conflicts;
  // Implementation for conflict detection would go here
  return conflicts;
}

std::vector<ResolvedPackage> DependencyResolver::resolve_conflicts(
    const std::vector<ResolvedPackage>& resolved) {
  // Implementation for conflict resolution would go here
  return resolved;
}

// PackageManager Implementation
PackageManager::PackageManager(const std::string& project_root)
    : project_root_(project_root) {
  registry_ = std::make_shared<PackageRegistry>();
  resolver_ = std::make_shared<DependencyResolver>(registry_);

  // Set default cache directory
  config_.cache_dir =
      std::filesystem::temp_directory_path() / "sivpm" / "cache";

  load_config_from_file();
}

bool PackageManager::init_project(const std::string& name,
                                  const std::string& template_name) {
  if (is_sivert_project()) {
    std::cerr << "Project already initialized" << std::endl;
    return false;
  }

  auto template_opt = ProjectTemplate::get_template(template_name);
  if (!template_opt) {
    std::cerr << "Unknown template: " << template_name << std::endl;
    return false;
  }

  // Create project structure
  std::filesystem::create_directories(project_root_);

  // Create package.json
  PackageMetadata metadata;
  metadata.name = name;
  metadata.version = Version(0, 1, 0);
  metadata.description = "A Sivert project";
  metadata.authors = {"Unknown Author"};
  metadata.license = "MIT";
  metadata.dependencies = template_opt->default_dependencies;

  metadata.save_to_file(get_package_file_path());

  // Create template files
  for (const auto& [path, content] : template_opt->files) {
    std::filesystem::path file_path =
        std::filesystem::path(project_root_) / path;
    std::filesystem::create_directories(file_path.parent_path());

    std::ofstream file(file_path);
    file << content;
  }

  std::cout << "Initialized Sivert project: " << name << std::endl;
  return true;
}

bool PackageManager::is_sivert_project() const {
  return std::filesystem::exists(get_package_file_path());
}

bool PackageManager::install_package(const std::string& name,
                                     const std::string& version_constraint) {
  if (!is_sivert_project()) {
    std::cerr << "Not a Sivert project. Run 'sivpm init' first." << std::endl;
    return false;
  }

  try {
    // Load current metadata
    auto metadata = load_package_metadata();

    // Add dependency
    Dependency dep;
    dep.name = name;
    dep.version_constraint =
        version_constraint.empty() ? "*" : version_constraint;

    // Check if already exists
    auto it =
        std::find_if(metadata.dependencies.begin(), metadata.dependencies.end(),
                     [&name](const Dependency& d) { return d.name == name; });

    if (it != metadata.dependencies.end()) {
      it->version_constraint = dep.version_constraint;
    } else {
      metadata.dependencies.push_back(dep);
    }

    // Resolve and install dependencies
    auto resolved = resolver_->resolve_dependencies(metadata.dependencies);
    if (!install_resolved_packages(resolved)) {
      return false;
    }

    // Update package.json
    save_package_metadata(metadata);

    // Update lock file
    generate_lock_file();

    std::cout << "Installed " << name << std::endl;
    return true;

  } catch (const std::exception& e) {
    std::cerr << "Error installing package: " << e.what() << std::endl;
    return false;
  }
}

bool PackageManager::install_all_dependencies() {
  if (!is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return false;
  }

  try {
    auto metadata = load_package_metadata();

    // Combine regular and dev dependencies
    std::vector<Dependency> all_deps = metadata.dependencies;
    all_deps.insert(all_deps.end(), metadata.dev_dependencies.begin(),
                    metadata.dev_dependencies.end());

    // Try to use lock file if it exists
    if (std::filesystem::exists(get_lock_file_path())) {
      auto lock_entries = load_lock_file();
      auto resolved = resolver_->resolve_with_lock(all_deps, lock_entries);
      return install_resolved_packages(resolved);
    } else {
      auto resolved = resolver_->resolve_dependencies(all_deps);
      bool success = install_resolved_packages(resolved);
      if (success) {
        generate_lock_file();
      }
      return success;
    }

  } catch (const std::exception& e) {
    std::cerr << "Error installing dependencies: " << e.what() << std::endl;
    return false;
  }
}

bool PackageManager::remove_package(const std::string& name) {
  if (!is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return false;
  }

  try {
    auto metadata = load_package_metadata();

    // Remove from dependencies
    auto it = std::remove_if(
        metadata.dependencies.begin(), metadata.dependencies.end(),
        [&name](const Dependency& d) { return d.name == name; });

    if (it == metadata.dependencies.end()) {
      std::cerr << "Package not found: " << name << std::endl;
      return false;
    }

    metadata.dependencies.erase(it, metadata.dependencies.end());

    // Remove package directory
    std::string package_dir = get_packages_dir() + "/" + name;
    if (std::filesystem::exists(package_dir)) {
      std::filesystem::remove_all(package_dir);
    }

    // Update package.json and lock file
    save_package_metadata(metadata);
    generate_lock_file();

    std::cout << "Removed " << name << std::endl;
    return true;

  } catch (const std::exception& e) {
    std::cerr << "Error removing package: " << e.what() << std::endl;
    return false;
  }
}

bool PackageManager::update_package(const std::string& name) {
  // Remove current version and reinstall
  remove_package(name);
  
  // Get metadata and find the dependency
  auto metadata = load_package_metadata();
  auto it = std::find_if(metadata.dependencies.begin(), metadata.dependencies.end(),
                         [&name](const Dependency& d) { return d.name == name; });
  
  if (it != metadata.dependencies.end()) {
    return install_package(name, it->version_constraint);
  }
  
  // Try dev dependencies
  auto it_dev = std::find_if(metadata.dev_dependencies.begin(), metadata.dev_dependencies.end(),
                             [&name](const Dependency& d) { return d.name == name; });
  if (it_dev != metadata.dev_dependencies.end()) {
    return install_dev_package(name, it_dev->version_constraint);
  }
  
  return false;
}

bool PackageManager::update_all_packages() {
  auto metadata = load_package_metadata();
  bool all_success = true;
  
  for (const auto& dep : metadata.dependencies) {
    if (!update_package(dep.name)) {
      all_success = false;
    }
  }
  
  for (const auto& dep : metadata.dev_dependencies) {
    if (!update_package(dep.name)) {
      all_success = false;
    }
  }
  
  return all_success;
}

std::vector<std::pair<std::string, std::pair<Version, Version>>>
PackageManager::check_outdated() {
  std::vector<std::pair<std::string, std::pair<Version, Version>>> outdated;
  
  auto metadata = load_package_metadata();
  auto installed = list_installed_packages();
  
  for (const auto& pkg : installed) {
    auto latest_versions = registry_->get_available_versions(pkg.name);
    if (!latest_versions.empty() && latest_versions.front() > pkg.version) {
      outdated.push_back({pkg.name, {pkg.version, latest_versions.front()}});
    }
  }
  
  return outdated;
}

bool PackageManager::install_dev_package(const std::string& name,
                                         const std::string& version_constraint) {
  if (!is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return false;
  }
  
  try {
    auto metadata = load_package_metadata();
    
    Dependency dep;
    dep.name = name;
    dep.version_constraint = version_constraint.empty() ? "*" : version_constraint;
    
    auto it = std::find_if(metadata.dev_dependencies.begin(), metadata.dev_dependencies.end(),
                           [&name](const Dependency& d) { return d.name == name; });
    
    if (it != metadata.dev_dependencies.end()) {
      it->version_constraint = dep.version_constraint;
    } else {
      metadata.dev_dependencies.push_back(dep);
    }
    
    auto resolved = resolver_->resolve_dependencies({dep});
    if (!install_resolved_packages(resolved)) {
      return false;
    }
    
    save_package_metadata(metadata);
    generate_lock_file();
    
    std::cout << "Installed dev dependency " << name << std::endl;
    return true;
    
  } catch (const std::exception& e) {
    std::cerr << "Error installing dev package: " << e.what() << std::endl;
    return false;
  }
}

bool PackageManager::remove_dev_package(const std::string& name) {
  if (!is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return false;
  }
  
  try {
    auto metadata = load_package_metadata();
    
    auto it = std::remove_if(metadata.dev_dependencies.begin(), metadata.dev_dependencies.end(),
                             [&name](const Dependency& d) { return d.name == name; });
    
    if (it == metadata.dev_dependencies.end()) {
      std::cerr << "Dev package not found: " << name << std::endl;
      return false;
    }
    
    metadata.dev_dependencies.erase(it, metadata.dev_dependencies.end());
    
    std::string package_dir = get_packages_dir() + "/" + name;
    if (std::filesystem::exists(package_dir)) {
      std::filesystem::remove_all(package_dir);
    }
    
    save_package_metadata(metadata);
    generate_lock_file();
    
    std::cout << "Removed dev dependency " << name << std::endl;
    return true;
    
  } catch (const std::exception& e) {
    std::cerr << "Error removing dev package: " << e.what() << std::endl;
    return false;
  }
}

bool PackageManager::install_from_lock() {
  if (!is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return false;
  }
  
  if (!std::filesystem::exists(get_lock_file_path())) {
    std::cerr << "No lock file found. Run 'sivpm install' first." << std::endl;
    return false;
  }
  
  auto lock_entries = load_lock_file();
  std::vector<ResolvedPackage> resolved;
  
  for (const auto& entry : lock_entries) {
    ResolvedPackage pkg;
    pkg.name = entry.name;
    pkg.version = entry.version;
    pkg.source = entry.source;
    resolved.push_back(pkg);
  }
  
  return install_resolved_packages(resolved);
}

std::vector<InstalledPackage> PackageManager::list_installed_packages() const {
  std::vector<InstalledPackage> packages;
  
  std::string packages_dir = get_packages_dir();
  if (!std::filesystem::exists(packages_dir)) {
    return packages;
  }
  
  for (const auto& entry : std::filesystem::directory_iterator(packages_dir)) {
    if (entry.is_directory()) {
      InstalledPackage pkg;
      pkg.name = entry.path().filename().string();
      pkg.install_path = entry.path().string();
      
      // Try to read version from package metadata in the installed package
      std::string pkg_file = entry.path().string() + "/package.json";
      if (std::filesystem::exists(pkg_file)) {
        try {
          auto metadata = PackageMetadata::load_from_file(pkg_file);
          pkg.version = metadata.version;
        } catch (...) {
          // Ignore errors, leave version as default
        }
      }
      
      packages.push_back(pkg);
    }
  }
  
  return packages;
}

std::optional<InstalledPackage> PackageManager::get_installed_package(
    const std::string& name) const {
  auto packages = list_installed_packages();
  
  for (const auto& pkg : packages) {
    if (pkg.name == name) {
      return pkg;
    }
  }
  
  return std::nullopt;
}

bool PackageManager::build_project() {
  // Run sivert compiler on the project
  std::string cmd = "sivert build";
  int result = std::system(cmd.c_str());
  return result == 0;
}

bool PackageManager::test_project() {
  // Run tests using sivert test runner
  std::string cmd = "sivert test";
  int result = std::system(cmd.c_str());
  return result == 0;
}

bool PackageManager::clean_project() {
  std::string target_dir = project_root_ + "/target";
  if (std::filesystem::exists(target_dir)) {
    std::filesystem::remove_all(target_dir);
  }
  return true;
}

bool PackageManager::update_lock_file() {
  return generate_lock_file();
}

std::string PackageManager::pack_package(const std::string& output_path) {
  try {
    auto metadata = load_package_metadata();
    
    // Create temporary directory for packing
    std::string temp_dir = config_.cache_dir + "/pack-" + metadata.name + "-" + metadata.version.to_string();
    std::filesystem::create_directories(temp_dir);
    
    // Copy source files
    for (const auto& src_dir : metadata.source_dirs) {
      std::string full_src = project_root_ + "/" + src_dir;
      if (std::filesystem::exists(full_src)) {
        std::string dest = temp_dir + "/" + src_dir;
        std::filesystem::create_directories(dest);
        
        for (const auto& entry : std::filesystem::recursive_directory_iterator(full_src)) {
          if (entry.is_regular_file()) {
            std::string rel_path = entry.path().string().substr(full_src.length());
            std::string dest_file = dest + rel_path;
            std::filesystem::create_directories(std::filesystem::path(dest_file).parent_path());
            std::filesystem::copy_file(entry.path(), dest_file, 
                                       std::filesystem::copy_options::overwrite_existing);
          }
        }
      }
    }
    
    // Copy package.json
    std::filesystem::copy_file(get_package_file_path(), temp_dir + "/package.json",
                               std::filesystem::copy_options::overwrite_existing);
    
    // Create tarball
    std::string out_path = output_path.empty() ? 
        (config_.cache_dir + "/" + metadata.name + "-" + metadata.version.to_string() + ".tar.gz") :
        output_path;
    
    std::stringstream tar_cmd;
    tar_cmd << "tar -czf '" << out_path << "' -C '" << temp_dir << "' .";
    int result = std::system(tar_cmd.str().c_str());
    
    // Cleanup temp directory
    std::filesystem::remove_all(temp_dir);
    
    if (result != 0) {
      std::cerr << "Failed to create package archive" << std::endl;
      return "";
    }
    
    std::cout << "Created package archive: " << out_path << std::endl;
    return out_path;
    
  } catch (const std::exception& e) {
    std::cerr << "Error packing package: " << e.what() << std::endl;
    return "";
  }
}

bool PackageManager::publish_package() {
  // First pack the package
  std::string archive_path = pack_package();
  if (archive_path.empty()) {
    return false;
  }
  
  auto metadata = load_package_metadata();
  
  // Publish to registry
  return registry_->publish_package(metadata, archive_path);
}

bool PackageManager::run_build_script(const std::string& script) {
  int result = std::system(script.c_str());
  return result == 0;
}

std::vector<std::string> PackageManager::get_compile_flags() const {
  // Return default compile flags for sivert
  return {"-O2", "--warnings"};
}

std::vector<std::string> PackageManager::get_link_flags() const {
  // Return default link flags
  return {};
}

void PackageManager::update_installed_packages_list() {
  // Update the installed packages manifest file
  // This provides faster lookup than scanning the directory
  std::string manifest_path = get_packages_dir() + "/.installed_manifest.json";
  
  try {
    nlohmann::json manifest;
    manifest["updated_at"] = std::time(nullptr);
    manifest["packages"] = nlohmann::json::array();
    
    auto packages = list_installed_packages();
    for (const auto& pkg : packages) {
      nlohmann::json pkg_json;
      pkg_json["name"] = pkg.name;
      pkg_json["version"] = pkg.version.to_string();
      pkg_json["install_path"] = pkg.install_path;
      pkg_json["source"] = pkg.source;
      pkg_json["installed_at"] = pkg.installed_at;
      pkg_json["is_dev_dependency"] = pkg.is_dev_dependency;
      
      // Store dependencies if available
      if (!pkg.dependencies.empty()) {
        nlohmann::json deps = nlohmann::json::array();
        for (const auto& dep : pkg.dependencies) {
          nlohmann::json d;
          d["name"] = dep.name;
          d["version"] = dep.version_constraint;
          deps.push_back(d);
        }
        pkg_json["dependencies"] = deps;
      }
      
      manifest["packages"].push_back(pkg_json);
    }
    
    std::ofstream file(manifest_path);
    if (file.is_open()) {
      file << manifest.dump(2) << std::endl;
    }
    
  } catch (const std::exception& e) {
    std::cerr << "Warning: Failed to update installed packages list: " << e.what() << std::endl;
  }
}

// PackageManagerCLI helper implementations
void PackageManagerCLI::print_package_info(const RegistryPackage& package) {
  std::cout << "Package: " << package.name << std::endl;
  std::cout << "Version: " << package.version.to_string() << std::endl;
  if (!package.description.empty()) {
    std::cout << "Description: " << package.description << std::endl;
  }
  if (!package.authors.empty()) {
    std::cout << "Authors: ";
    for (size_t i = 0; i < package.authors.size(); ++i) {
      if (i > 0) std::cout << ", ";
      std::cout << package.authors[i];
    }
    std::cout << std::endl;
  }
  if (!package.license.empty()) {
    std::cout << "License: " << package.license << std::endl;
  }
  if (package.download_size > 0) {
    std::cout << "Download size: " << package.download_size << " bytes" << std::endl;
  }
  if (!package.published_at.empty()) {
    std::cout << "Published: " << package.published_at << std::endl;
  }
  if (package.yanked) {
    std::cout << "WARNING: This version has been yanked!" << std::endl;
  }
}

void PackageManagerCLI::print_installed_packages(
    const std::vector<InstalledPackage>& packages) {
  if (packages.empty()) {
    std::cout << "No packages installed." << std::endl;
    return;
  }
  
  std::cout << "Installed packages:" << std::endl;
  for (const auto& pkg : packages) {
    std::cout << "  " << pkg.name << " @ " << pkg.version.to_string();
    if (pkg.is_dev_dependency) {
      std::cout << " [dev]";
    }
    std::cout << std::endl;
  }
}

void PackageManagerCLI::print_outdated_packages(
    const std::vector<std::pair<std::string, std::pair<Version, Version>>>& outdated) {
  if (outdated.empty()) {
    std::cout << "All packages are up to date!" << std::endl;
    return;
  }
  
  std::cout << "Outdated packages:" << std::endl;
  for (const auto& [name, versions] : outdated) {
    std::cout << "  " << name << ": " << versions.first.to_string() 
              << " -> " << versions.second.to_string() << std::endl;
  }
}

// Helper method implementations
std::string PackageManager::get_package_file_path() const {
  return project_root_ + "/package.json";
}

std::string PackageManager::get_lock_file_path() const {
  return project_root_ + "/package-lock.json";
}

std::string PackageManager::get_packages_dir() const {
  return project_root_ + "/" + config_.install_dir;
}

std::string PackageManager::get_config_file_path() const {
  return project_root_ + "/sivpm.json";
}

std::string PackageManager::get_cache_dir() const {
  return config_.cache_dir;
}

PackageMetadata PackageManager::load_package_metadata() const {
  return PackageMetadata::load_from_file(get_package_file_path());
}

void PackageManager::save_package_metadata(const PackageMetadata& metadata) {
  metadata.save_to_file(get_package_file_path());
}

bool PackageManager::install_resolved_packages(
    const std::vector<ResolvedPackage>& packages) {
  bool all_success = true;
  
  for (const auto& pkg : packages) {
    try {
      std::cout << "Installing " << pkg.name << " @ " << pkg.version.to_string() << std::endl;
      
      // Create package directory
      std::string package_dir = get_packages_dir() + "/" + pkg.name;
      std::filesystem::create_directories(package_dir);
      
      // Download package to cache
      std::string cache_file = config_.cache_dir + "/" + pkg.name + "-" + pkg.version.to_string() + ".tar.gz";
      std::filesystem::create_directories(config_.cache_dir);
      
      if (!std::filesystem::exists(cache_file)) {
        registry_->download_package(pkg.name, pkg.version, config_.cache_dir);
      }
      
      // Extract package
      if (!extract_package(cache_file, package_dir)) {
        std::cerr << "Failed to extract package: " << pkg.name << std::endl;
        all_success = false;
        continue;
      }
      
      std::cout << "  ✓ " << pkg.name << " installed successfully" << std::endl;
      
    } catch (const std::exception& e) {
      std::cerr << "Error installing " << pkg.name << ": " << e.what() << std::endl;
      all_success = false;
    }
  }
  
  return all_success;
}

bool PackageManager::extract_package(const std::string& package_path,
                                     const std::string& dest_dir) {
  struct archive* a = archive_read_new();
  archive_read_support_format_tar(a);
  archive_read_support_filter_gzip(a);
  
  if (archive_read_open_filename(a, package_path.c_str(), 10240) != ARCHIVE_OK) {
    archive_read_free(a);
    return false;
  }
  
  struct archive_entry* entry;
  while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
    const char* current_file = archive_entry_pathname(entry);
    std::string full_path = dest_dir + "/" + current_file;
    
    // Create parent directories
    std::filesystem::create_directories(std::filesystem::path(full_path).parent_path());
    
    if (archive_entry_size(entry) > 0) {
      std::ofstream out(full_path, std::ios::binary);
      const void* buff;
      size_t size;
      la_int64_t offset;
      
      while (archive_read_data_block(a, &buff, &size, &offset) == ARCHIVE_OK) {
        out.write(static_cast<const char*>(buff), size);
      }
    }
    
    // Set permissions
    std::filesystem::perms perms = static_cast<std::filesystem::perms>(archive_entry_perm(entry));
    std::filesystem::permissions(full_path, perms, std::filesystem::perm_options::replace);
  }
  
  archive_read_free(a);
  return true;
}

bool PackageManager::generate_lock_file() {
  try {
    auto metadata = load_package_metadata();
    
    // Resolve dependencies to get exact versions
    std::vector<LockEntry> entries;
    auto resolved = resolver_->resolve_dependencies(metadata.dependencies);
    
    for (const auto& pkg : resolved) {
      LockEntry entry;
      entry.name = pkg.name;
      entry.version = pkg.version;
      entry.source = pkg.source;
      
      // Compute checksum if package exists in cache
      std::string cache_file = config_.cache_dir + "/" + pkg.name + "-" + pkg.version.to_string() + ".tar.gz";
      if (std::filesystem::exists(cache_file)) {
        std::ifstream file(cache_file, std::ios::binary);
        if (file) {
          SHA256_CTX sha256;
          SHA256_Init(&sha256);
          char buffer[8192];
          while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
            SHA256_Update(&sha256, buffer, file.gcount());
          }
          unsigned char hash[SHA256_DIGEST_LENGTH];
          SHA256_Final(hash, &sha256);
          std::stringstream hash_hex;
          for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
            hash_hex << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
          }
          entry.checksum = hash_hex.str();
        }
      }
      
      entries.push_back(entry);
    }
    
    save_lock_file(entries);
    return true;
    
  } catch (const std::exception& e) {
    std::cerr << "Error generating lock file: " << e.what() << std::endl;
    return false;
  }
}

std::vector<LockEntry> PackageManager::load_lock_file() const {
  std::vector<LockEntry> entries;
  
  std::ifstream file(get_lock_file_path());
  if (!file.is_open()) {
    return entries;
  }
  
  try {
    nlohmann::json json;
    file >> json;
    
    for (const auto& item : json["packages"]) {
      LockEntry entry;
      entry.name = item["name"].get<std::string>();
      entry.version = Version::parse(item["version"].get<std::string>());
      entry.source = item.value("source", "");
      entry.checksum = item.value("checksum", "");
      
      // Load nested dependencies if present
      if (item.contains("dependencies")) {
        for (const auto& dep : item["dependencies"]) {
          Dependency d;
          d.name = dep["name"].get<std::string>();
          d.version_constraint = dep.value("version", "*");
          entry.dependencies.push_back(d);
        }
      }
      
      entries.push_back(entry);
    }
  } catch (const std::exception& e) {
    std::cerr << "Error parsing lock file: " << e.what() << std::endl;
  }
  
  return entries;
}

void PackageManager::save_lock_file(
    const std::vector<LockEntry>& entries) {
  nlohmann::json json;
  json["version"] = "1";
  json["created_at"] = std::time(nullptr);
  
  nlohmann::json packages = nlohmann::json::array();
  for (const auto& entry : entries) {
    nlohmann::json pkg;
    pkg["name"] = entry.name;
    pkg["version"] = entry.version.to_string();
    if (!entry.source.empty()) {
      pkg["source"] = entry.source;
    }
    if (!entry.checksum.empty()) {
      pkg["checksum"] = entry.checksum;
    }
    if (!entry.dependencies.empty()) {
      nlohmann::json deps = nlohmann::json::array();
      for (const auto& dep : entry.dependencies) {
        nlohmann::json d;
        d["name"] = dep.name;
        d["version"] = dep.version_constraint;
        deps.push_back(d);
      }
      pkg["dependencies"] = deps;
    }
    packages.push_back(pkg);
  }
  
  json["packages"] = packages;
  
  std::ofstream file(get_lock_file_path());
  if (file.is_open()) {
    file << json.dump(2) << std::endl;
  }
}

void PackageManager::set_config(const Config& config) {
  config_ = config;
}

PackageManager::Config PackageManager::get_config() const {
  return config_;
}

void PackageManager::load_config_from_file(
    const std::string& config_path) {
  std::string path = config_path.empty() ? get_config_file_path() : config_path;
  
  if (!std::filesystem::exists(path)) {
    return;  // Use defaults
  }
  
  try {
    std::ifstream file(path);
    if (!file.is_open()) {
      return;
    }
    
    nlohmann::json json;
    file >> json;
    
    if (json.contains("registry_url")) {
      config_.registry_url = json["registry_url"].get<std::string>();
    }
    if (json.contains("cache_dir")) {
      config_.cache_dir = json["cache_dir"].get<std::string>();
    }
    if (json.contains("install_dir")) {
      config_.install_dir = json["install_dir"].get<std::string>();
    }
    if (json.contains("offline_mode")) {
      config_.offline_mode = json["offline_mode"].get<bool>();
    }
    if (json.contains("timeout_seconds")) {
      config_.timeout_seconds = json["timeout_seconds"].get<int>();
    }
    if (json.contains("verify_checksums")) {
      config_.verify_checksums = json["verify_checksums"].get<bool>();
    }
    if (json.contains("trusted_registries")) {
      config_.trusted_registries = json["trusted_registries"].get<std::vector<std::string>>();
    }
    
  } catch (const std::exception& e) {
    std::cerr << "Error loading config: " << e.what() << std::endl;
  }
}

void PackageManager::save_config_to_file(
    const std::string& config_path) const {
  std::string path = config_path.empty() ? get_config_file_path() : config_path;
  
  try {
    nlohmann::json json;
    json["registry_url"] = config_.registry_url;
    json["cache_dir"] = config_.cache_dir;
    json["install_dir"] = config_.install_dir;
    json["offline_mode"] = config_.offline_mode;
    json["timeout_seconds"] = config_.timeout_seconds;
    json["verify_checksums"] = config_.verify_checksums;
    json["trusted_registries"] = config_.trusted_registries;
    
    std::ofstream file(path);
    if (file.is_open()) {
      file << json.dump(2) << std::endl;
    }
  } catch (const std::exception& e) {
    std::cerr << "Error saving config: " << e.what() << std::endl;
  }
}

// PackageManagerCLI Implementation
int PackageManagerCLI::run(int argc, char* argv[]) {
  try {
    auto options = parse_arguments(argc, argv);

    if (options.command == "init") {
      return handle_init(options);
    } else if (options.command == "install") {
      return handle_install(options);
    } else if (options.command == "remove") {
      return handle_remove(options);
    } else if (options.command == "update") {
      return handle_update(options);
    } else if (options.command == "list") {
      return handle_list(options);
    } else if (options.command == "search") {
      return handle_search(options);
    } else if (options.command == "info") {
      return handle_info(options);
    } else if (options.command == "build") {
      return handle_build(options);
    } else if (options.command == "test") {
      return handle_test(options);
    } else if (options.command == "publish") {
      return handle_publish(options);
    } else {
      std::cerr << "Unknown command: " << options.command << std::endl;
      print_help();
      return 1;
    }

  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }
}

PackageManagerCLI::CLIOptions PackageManagerCLI::parse_arguments(int argc,
                                                                 char* argv[]) {
  CLIOptions options;

  if (argc < 2) {
    print_help();
    exit(0);
  }

  options.command = argv[1];

  for (int i = 2; i < argc; ++i) {
    std::string arg = argv[i];

    if (arg == "--help" || arg == "-h") {
      print_help();
      exit(0);
    } else if (arg == "--version") {
      print_version();
      exit(0);
    } else if (arg == "--verbose" || arg == "-v") {
      options.verbose = true;
    } else if (arg == "--offline") {
      options.offline = true;
    } else if (arg == "--force") {
      options.force = true;
    } else if (arg.starts_with("--config=")) {
      options.config_file = arg.substr(9);
    } else if (arg.starts_with("--registry=")) {
      options.registry_url = arg.substr(11);
    } else if (!arg.starts_with("-")) {
      options.args.push_back(arg);
    }
  }

  return options;
}

int PackageManagerCLI::handle_init(const CLIOptions& options) {
  std::string project_name = "my-project";
  std::string template_name = "default";

  if (!options.args.empty()) {
    project_name = options.args[0];
  }

  if (options.args.size() > 1) {
    template_name = options.args[1];
  }

  PackageManager pm;
  return pm.init_project(project_name, template_name) ? 0 : 1;
}

int PackageManagerCLI::handle_install(const CLIOptions& options) {
  PackageManager pm;

  if (options.args.empty()) {
    // Install all dependencies
    return pm.install_all_dependencies() ? 0 : 1;
  } else {
    // Install specific package
    std::string package_name = options.args[0];
    std::string version_constraint =
        options.args.size() > 1 ? options.args[1] : "";

    return pm.install_package(package_name, version_constraint) ? 0 : 1;
  }
}

int PackageManagerCLI::handle_remove(const CLIOptions& options) {
  if (options.args.empty()) {
    std::cerr << "Usage: sivpm remove <package>" << std::endl;
    return 1;
  }

  PackageManager pm;
  const std::string& package_name = options.args[0];
  return pm.remove_package(package_name) ? 0 : 1;
}

int PackageManagerCLI::handle_update(const CLIOptions& options) {
  PackageManager pm;
  
  if (!pm.is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return 1;
  }
  
  if (options.args.empty()) {
    // Update all packages
    if (options.verbose) {
      std::cout << "Checking for outdated packages..." << std::endl;
    }
    
    auto outdated = pm.check_outdated();
    if (outdated.empty()) {
      std::cout << "All packages are up to date" << std::endl;
      return 0;
    }
    
    std::cout << "Updating packages:" << std::endl;
    for (const auto& [name, versions] : outdated) {
      std::cout << "  " << name << " " << versions.first.to_string() 
                << " -> " << versions.second.to_string() << std::endl;
      if (!pm.update_package(name)) {
        std::cerr << "Failed to update " << name << std::endl;
        return 1;
      }
    }
    
    return 0;
  } else {
    // Update specific package
    const std::string& package_name = options.args[0];
    return pm.update_package(package_name) ? 0 : 1;
  }
}

int PackageManagerCLI::handle_list(const CLIOptions& options) {
  (void)options;
  PackageManager pm;
  
  if (!pm.is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return 1;
  }
  
  auto packages = pm.list_installed_packages();
  if (packages.empty()) {
    std::cout << "No packages installed" << std::endl;
    return 0;
  }
  
  std::cout << "Installed packages:" << std::endl;
  for (const auto& pkg : packages) {
    std::cout << "  " << pkg.name << " @ " << pkg.version.to_string();
    if (pkg.is_dev_dependency) {
      std::cout << " [dev]";
    }
    std::cout << std::endl;
  }
  
  return 0;
}

int PackageManagerCLI::handle_search(const CLIOptions& options) {
  if (options.args.empty()) {
    std::cerr << "Usage: sivpm search <query>" << std::endl;
    return 1;
  }
  
  std::string query = options.args[0];
  PackageRegistry registry;
  
  if (options.verbose) {
    std::cout << "Searching for packages matching: " << query << std::endl;
  }
  
  auto results = registry.search_packages(query);
  if (results.empty()) {
    std::cout << "No packages found matching: " << query << std::endl;
    return 0;
  }
  
  std::cout << "Packages found:" << std::endl;
  for (const auto& pkg : results) {
    std::cout << "  " << pkg.name << " @ " << pkg.version.to_string() << std::endl;
    if (!pkg.description.empty()) {
      std::cout << "    " << pkg.description << std::endl;
    }
    if (!pkg.authors.empty()) {
      std::cout << "    Authors: ";
      for (size_t i = 0; i < pkg.authors.size(); ++i) {
        if (i > 0) std::cout << ", ";
        std::cout << pkg.authors[i];
      }
      std::cout << std::endl;
    }
    std::cout << std::endl;
  }
  
  return 0;
}

int PackageManagerCLI::handle_info(const CLIOptions& options) {
  if (options.args.empty()) {
    std::cerr << "Usage: sivpm info <package>" << std::endl;
    return 1;
  }
  
  std::string package_name = options.args[0];
  PackageManager pm;
  
  // Try to get installed package info first
  auto installed = pm.get_installed_package(package_name);
  if (installed) {
    std::cout << "Package: " << installed->name << std::endl;
    std::cout << "Version: " << installed->version.to_string() << std::endl;
    std::cout << "Installed at: " << installed->install_path << std::endl;
    std::cout << "Source: " << installed->source << std::endl;
    if (!installed->installed_at.empty()) {
      std::cout << "Installation date: " << installed->installed_at << std::endl;
    }
    if (installed->is_dev_dependency) {
      std::cout << "Type: dev dependency" << std::endl;
    }
    return 0;
  }
  
  // Try to get from registry
  PackageRegistry registry;
  std::cerr << "Package not installed locally. Querying registry..." << std::endl;
  
  auto versions = registry.get_available_versions(package_name);
  if (versions.empty()) {
    std::cerr << "Package not found: " << package_name << std::endl;
    return 1;
  }
  
  auto info = registry.get_package_info(package_name, versions.front());
  if (info) {
    print_package_info(*info);
  } else {
    std::cerr << "Failed to get package info from registry" << std::endl;
    return 1;
  }
  
  return 0;
}

int PackageManagerCLI::handle_build(const CLIOptions& options) {
  (void)options;
  PackageManager pm;
  
  if (!pm.is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return 1;
  }
  
  std::cout << "Building project..." << std::endl;
  return pm.build_project() ? 0 : 1;
}

int PackageManagerCLI::handle_test(const CLIOptions& options) {
  (void)options;
  PackageManager pm;
  
  if (!pm.is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return 1;
  }
  
  std::cout << "Running tests..." << std::endl;
  return pm.test_project() ? 0 : 1;
}

int PackageManagerCLI::handle_publish(const CLIOptions& options) {
  (void)options;
  PackageManager pm;
  
  if (!pm.is_sivert_project()) {
    std::cerr << "Not a Sivert project" << std::endl;
    return 1;
  }
  
  std::cout << "Publishing package..." << std::endl;
  
  // First pack the package
  std::string package_path = pm.pack_package();
  if (package_path.empty()) {
    std::cerr << "Failed to create package archive" << std::endl;
    return 1;
  }
  
  // Then publish
  return pm.publish_package() ? 0 : 1;
}

int PackageManagerCLI::handle_login(const CLIOptions& options) {
  (void)options;
  
  std::string username, password;
  
  std::cout << "Username: ";
  std::cin >> username;
  
  std::cout << "Password: ";
  std::cin >> password;
  
  PackageRegistry registry;
  if (registry.login(username, password)) {
    std::cout << "Login successful" << std::endl;
    return 0;
  } else {
    std::cerr << "Login failed" << std::endl;
    return 1;
  }
}

int PackageManagerCLI::handle_logout(const CLIOptions& options) {
  (void)options;
  
  PackageRegistry registry;
  registry.logout();
  std::cout << "Logged out successfully" << std::endl;
  return 0;
}

void PackageManagerCLI::print_help() {
  std::cout << R"(
Sivert Package Manager (sivpm) - Manage Sivert packages and dependencies

USAGE:
    sivpm <command> [options] [args]

COMMANDS:
    init [name] [template]     Initialize a new Sivert project
    install [package]          Install dependencies or a specific package
    remove <package>           Remove a package
    update [package]           Update packages
    list                       List installed packages
    search <query>             Search for packages
    info <package>             Show package information
    build                      Build the project
    test                       Run tests
    publish                    Publish package to registry
    login                      Login to package registry
    logout                     Logout from package registry

OPTIONS:
    -v, --verbose              Verbose output
    --offline                  Work in offline mode
    --force                    Force operation
    --config=<file>            Use custom config file
    --registry=<url>           Use custom registry URL
    -h, --help                 Show this help message
    --version                  Show version information

EXAMPLES:
    sivpm init my-project                    # Initialize new project
    sivpm install                            # Install all dependencies
    sivpm install collections ^1.0.0        # Install specific package
    sivpm remove collections                 # Remove package
    sivpm search json                        # Search for packages
    sivpm info collections                   # Show package info
    sivpm build                              # Build project
    sivpm publish                            # Publish to registry
)";
}

void PackageManagerCLI::print_version() {
  std::cout << "sivpm 0.1.0 - Sivert Package Manager" << std::endl;
}

// ProjectTemplate Implementation
std::vector<ProjectTemplate::Template>
ProjectTemplate::get_available_templates() {
  return {get_default_template(), get_library_template(), get_cli_template(),
          get_web_template()};
}

std::optional<ProjectTemplate::Template> ProjectTemplate::get_template(
    const std::string& name) {
  if (name == "default")
    return get_default_template();
  if (name == "library")
    return get_library_template();
  if (name == "cli")
    return get_cli_template();
  if (name == "web")
    return get_web_template();

  return std::nullopt;
}

ProjectTemplate::Template ProjectTemplate::get_default_template() {
  Template tmpl;
  tmpl.name = "default";
  tmpl.description = "A basic Sivert project";

  tmpl.files["src/main.sv"] = R"(function main() -> int {
    println("Hello, Sivert!")
    return 0
}
)";

  tmpl.files["README.md"] = R"(# My Sivert Project

A Sivert project created with sivpm.

## Building

```bash
sivpm build
```

## Running

```bash
./target/main
```
)";

  tmpl.files[".gitignore"] = R"(# Build outputs
/target/
/packages/

# Lock file (commit this)
# package-lock.json

# IDE files
.vscode/
.idea/
*.swp
*.swo

# OS files
.DS_Store
Thumbs.db
)";

  return tmpl;
}

ProjectTemplate::Template ProjectTemplate::get_library_template() {
  Template tmpl;
  tmpl.name = "library";
  tmpl.description = "A Sivert library project";

  tmpl.files["src/lib.sv"] = R"(// Library main module

pub function hello() -> String {
    return "Hello from library!"
}

#[cfg(test)]
mod tests {
    use super::*
    
    #[test]
    function test_hello() {
        assert_eq!(hello(), "Hello from library!")
    }
}
)";

  tmpl.files["examples/basic.sv"] = R"(use my_library

function main() -> int {
    println(my_library::hello())
    return 0
}
)";

  return tmpl;
}

ProjectTemplate::Template ProjectTemplate::get_cli_template() {
  Template tmpl;
  tmpl.name = "cli";
  tmpl.description = "A Sivert command-line application";

  tmpl.files["src/main.sv"] = R"(function main() -> int {
    println("Hello from CLI project!")
    return 0
}
)";

  tmpl.files["README.md"] = R"(# Sivert CLI Project

This is a command-line application created with sivpm.
)";

  return tmpl;
}

ProjectTemplate::Template ProjectTemplate::get_web_template() {
  Template tmpl;
  tmpl.name = "web";
  tmpl.description = "A Sivert web project";

  tmpl.files["src/main.sv"] = R"(function main() -> int {
    println("Hello from web project!")
    return 0
}
)";

  tmpl.files["README.md"] = R"(# Sivert Web Project

This is a web-oriented project created with sivpm.
)";

  return tmpl;
}

}  // namespace sivert::package
