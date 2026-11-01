#pragma once

#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sivert::package {

// Version representation
struct Version {
  int major = 0;
  int minor = 0;
  int patch = 0;
  std::string pre_release;
  std::string build_metadata;

  Version() = default;
  Version(int maj, int min, int pat) : major(maj), minor(min), patch(pat) {}

  static Version parse(const std::string& version_string);
  std::string to_string() const;

  bool operator==(const Version& other) const;
  bool operator!=(const Version& other) const;
  bool operator<(const Version& other) const;
  bool operator<=(const Version& other) const;
  bool operator>(const Version& other) const;
  bool operator>=(const Version& other) const;

  bool satisfies(const std::string& constraint) const;
};

// Dependency specification
struct Dependency {
  std::string name;
  std::string version_constraint;   // e.g., "^1.2.0", ">=1.0.0,<2.0.0"
  std::string source = "registry";  // "registry", "git", "path"
  std::string url;                  // For git or custom sources
  std::string path;                 // For local dependencies
  std::string branch;               // For git dependencies
  std::string tag;                  // For git dependencies
  std::string rev;                  // For git dependencies
  bool optional = false;
  std::vector<std::string> features;

  bool matches_version(const Version& version) const;
};

// Package metadata
struct PackageMetadata {
  std::string name;
  Version version;
  std::string description;
  std::vector<std::string> authors;
  std::string license;
  std::string homepage;
  std::string repository;
  std::string documentation;
  std::vector<std::string> keywords;
  std::vector<std::string> categories;

  // Dependencies
  std::vector<Dependency> dependencies;
  std::vector<Dependency> dev_dependencies;
  std::vector<Dependency> build_dependencies;

  // Build configuration
  std::string main_file = "src/main.sv";
  std::vector<std::string> source_dirs = {"src"};
  std::vector<std::string> include_dirs;
  std::vector<std::string> exclude_patterns;

  // Features
  std::unordered_map<std::string, std::vector<std::string>> features;
  std::vector<std::string> default_features;

  // Build scripts
  std::string build_script;
  std::vector<std::string> build_dependencies_script;

  // Publishing
  bool publish = true;
  std::vector<std::string> exclude_from_package;

  static PackageMetadata from_json(const nlohmann::json& json);
  nlohmann::json to_json() const;

  static PackageMetadata load_from_file(const std::string& file_path);
  void save_to_file(const std::string& file_path) const;
};

// Package registry entry
struct RegistryPackage {
  std::string name;
  Version version;
  std::string description;
  std::vector<std::string> authors;
  std::string license;
  std::vector<Dependency> dependencies;
  std::string download_url;
  std::string checksum;
  size_t download_size;
  std::string published_at;
  bool yanked = false;
};

// Installed package information
struct InstalledPackage {
  std::string name;
  Version version;
  std::string install_path;
  std::string source;
  std::vector<Dependency> dependencies;
  std::string installed_at;
  bool is_dev_dependency = false;
};

// Lock file entry
struct LockEntry {
  std::string name;
  Version version;
  std::string source;
  std::string checksum;
  std::vector<Dependency> dependencies;
};

// Package resolution result
struct ResolvedPackage {
  std::string name;
  Version version;
  std::string source;
  std::vector<std::shared_ptr<ResolvedPackage>> dependencies;
};

class PackageRegistry {
 public:
  explicit PackageRegistry(
      const std::string& registry_url = "https://packages.sivert-lang.org");

  // Package search and information
  std::vector<RegistryPackage> search_packages(const std::string& query);
  std::optional<RegistryPackage> get_package_info(const std::string& name,
                                                  const Version& version);
  std::vector<Version> get_available_versions(const std::string& name);

  // Package download
  std::string download_package(const std::string& name, const Version& version,
                               const std::string& dest_dir);
  bool verify_package_checksum(const std::string& package_path,
                               const std::string& expected_checksum);

  // Publishing
  bool publish_package(const PackageMetadata& metadata,
                       const std::string& package_path);
  bool yank_version(const std::string& name, const Version& version);
  bool unyank_version(const std::string& name, const Version& version);

  // Authentication
  void set_auth_token(const std::string& token);
  bool login(const std::string& username, const std::string& password);
  void logout();

 private:
  std::string registry_url_;
  std::string auth_token_;

  // HTTP client methods
  std::string make_request(
      const std::string& endpoint, const std::string& method = "GET",
      const std::string& body = "",
      const std::unordered_map<std::string, std::string>& headers = {});
  std::string download_file(const std::string& url,
                            const std::string& dest_path);
};

class DependencyResolver {
 public:
  explicit DependencyResolver(std::shared_ptr<PackageRegistry> registry);

  // Dependency resolution
  std::vector<ResolvedPackage> resolve_dependencies(
      const std::vector<Dependency>& dependencies);
  std::vector<ResolvedPackage> resolve_with_lock(
      const std::vector<Dependency>& dependencies,
      const std::vector<LockEntry>& lock_entries);

  // Conflict detection and resolution
  struct ConflictInfo {
    std::string package_name;
    std::vector<std::pair<std::string, std::string>> conflicting_constraints;
    std::string resolution_suggestion;
  };

  std::vector<ConflictInfo> detect_conflicts(
      const std::vector<ResolvedPackage>& resolved);
  std::vector<ResolvedPackage> resolve_conflicts(
      const std::vector<ResolvedPackage>& resolved);

  // Version selection strategies
  enum class VersionSelectionStrategy {
    LATEST_COMPATIBLE,
    MINIMAL_VERSIONS,
    PREFER_STABLE
  };

  void set_version_selection_strategy(VersionSelectionStrategy strategy);

 private:
  std::shared_ptr<PackageRegistry> registry_;
  VersionSelectionStrategy version_strategy_ =
      VersionSelectionStrategy::LATEST_COMPATIBLE;

  // Resolution algorithms
  std::optional<Version> select_version(
      const std::string& package_name,
      const std::vector<std::string>& constraints);
  bool is_compatible(const Version& version, const std::string& constraint);
  std::vector<Version> get_compatible_versions(const std::string& package_name,
                                               const std::string& constraint);
};

class PackageManager {
 public:
  explicit PackageManager(const std::string& project_root = ".");

  // Project initialization
  bool init_project(const std::string& name,
                    const std::string& template_name = "default");
  bool is_sivert_project() const;

  // Package installation
  bool install_package(const std::string& name,
                       const std::string& version_constraint = "");
  bool install_dev_package(const std::string& name,
                           const std::string& version_constraint = "");
  bool install_all_dependencies();
  bool install_from_lock();

  // Package removal
  bool remove_package(const std::string& name);
  bool remove_dev_package(const std::string& name);

  // Package updates
  bool update_package(const std::string& name);
  bool update_all_packages();
  std::vector<std::pair<std::string, std::pair<Version, Version>>>
  check_outdated();

  // Lock file management
  bool generate_lock_file();
  bool update_lock_file();
  std::vector<LockEntry> load_lock_file() const;
  void save_lock_file(const std::vector<LockEntry>& entries);

  // Package information
  std::vector<InstalledPackage> list_installed_packages() const;
  std::optional<InstalledPackage> get_installed_package(
      const std::string& name) const;

  // Build integration
  bool build_project();
  bool test_project();
  bool clean_project();

  // Publishing
  bool publish_package();
  std::string pack_package(const std::string& output_path = "");

  // Configuration
  struct Config {
    std::string registry_url = "https://packages.sivert-lang.org";
    std::string cache_dir;
    std::string install_dir = "packages";
    bool offline_mode = false;
    int timeout_seconds = 30;
    bool verify_checksums = true;
    std::vector<std::string> trusted_registries;
  };

  void set_config(const Config& config);
  Config get_config() const;
  void load_config_from_file(const std::string& config_path = "");
  void save_config_to_file(const std::string& config_path = "") const;

 private:
  std::string project_root_;
  Config config_;
  std::shared_ptr<PackageRegistry> registry_;
  std::shared_ptr<DependencyResolver> resolver_;

  // File paths
  std::string get_package_file_path() const;
  std::string get_lock_file_path() const;
  std::string get_config_file_path() const;
  std::string get_packages_dir() const;
  std::string get_cache_dir() const;

  // Package metadata management
  PackageMetadata load_package_metadata() const;
  void save_package_metadata(const PackageMetadata& metadata);

  // Installation helpers
  bool install_resolved_packages(const std::vector<ResolvedPackage>& packages);
  bool extract_package(const std::string& package_path,
                       const std::string& dest_dir);
  void update_installed_packages_list();

  // Build system integration
  bool run_build_script(const std::string& script);
  std::vector<std::string> get_compile_flags() const;
  std::vector<std::string> get_link_flags() const;
};

// Command-line interface
class PackageManagerCLI {
 public:
  struct CLIOptions {
    std::string command;
    std::vector<std::string> args;
    bool verbose = false;
    bool offline = false;
    bool force = false;
    std::string config_file;
    std::string registry_url;
  };

  static int run(int argc, char* argv[]);
  static CLIOptions parse_arguments(int argc, char* argv[]);

  // Command handlers
  static int handle_init(const CLIOptions& options);
  static int handle_install(const CLIOptions& options);
  static int handle_remove(const CLIOptions& options);
  static int handle_update(const CLIOptions& options);
  static int handle_list(const CLIOptions& options);
  static int handle_search(const CLIOptions& options);
  static int handle_info(const CLIOptions& options);
  static int handle_build(const CLIOptions& options);
  static int handle_test(const CLIOptions& options);
  static int handle_publish(const CLIOptions& options);
  static int handle_login(const CLIOptions& options);
  static int handle_logout(const CLIOptions& options);

  static void print_help();
  static void print_version();

 private:
  static void print_package_info(const RegistryPackage& package);
  static void print_installed_packages(
      const std::vector<InstalledPackage>& packages);
  static void print_outdated_packages(
      const std::vector<std::pair<std::string, std::pair<Version, Version>>>&
          outdated);
};

// Project templates
class ProjectTemplate {
 public:
  struct Template {
    std::string name;
    std::string description;
    std::unordered_map<std::string, std::string> files;  // path -> content
    std::vector<Dependency> default_dependencies;
  };

  static std::vector<Template> get_available_templates();
  static std::optional<Template> get_template(const std::string& name);
  static bool create_project_from_template(const std::string& project_name,
                                           const Template& tmpl,
                                           const std::string& target_dir);

 private:
  static Template get_default_template();
  static Template get_library_template();
  static Template get_cli_template();
  static Template get_web_template();
};

}  // namespace sivert::package
