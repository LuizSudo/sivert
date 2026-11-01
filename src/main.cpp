#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
#if defined(SIVERT_HAS_LLD)
 #include <lld/Common/Driver.h>
 #include <llvm/ADT/Triple.h>
 #include <llvm/Support/Host.h>
 #include <llvm/Support/raw_ostream.h>
#endif
#include "cli/cli.hpp"
#include "cli/options.hpp"
#include "codegen/jit/jit_engine.hpp"
#include "codegen/llvm/llvm_codegen.hpp"
#include "lexer/lexer.hpp"
#include "memory/borrow_checker.hpp"
#include "memory/lifetime_analyzer.hpp"
#include "memory/ownership_analyzer.hpp"
#include "parser/parser.hpp"
#include "runtime/runtime.hpp"
#include "semantic/analyzer.hpp"
#include "utils/diagnostics.hpp"
#include "utils/logger.hpp"

using namespace sivert;

namespace {
// Upper bound on diagnostics printed per phase so a broken input does not
// flood the terminal. The remaining diagnostics are summarized instead.
constexpr size_t kMaxReportedErrors = 20;

utils::Diagnostic diag_from_violation(const memory::MemoryViolation& violation) {
  utils::Diagnostic d(utils::DiagnosticSeverity::ERROR,
                      memory::violation_kind_to_string(violation.kind) +
                          ": " + violation.message,
                      violation.position);
  if (!violation.suggestion.empty()) {
    d.suggestion = violation.suggestion;
  }
  d.related_positions = violation.related_positions;
  return d;
}

void report_errors_capped(const cli::CompilerOptions& options,
                          const std::string& source,
                          const std::vector<utils::Diagnostic>& diags,
                          const std::string& stage) {
  const size_t total = diags.size();
  const size_t shown = std::min(total, kMaxReportedErrors);
  for (size_t i = 0; i < shown; ++i) {
    std::cerr << diags[i].format_with_context(source, options.input_files[0],
                                              options.color_output)
              << "\n";
  }
  if (total > shown) {
    std::cerr << (options.color_output ? "\033[1;31merror:\033[0m " : "error: ")
              << "and " << (total - shown) << " more " << stage
              << " errors suppressed (limit " << kMaxReportedErrors
              << ", total " << total << ")\n";
  }
}
}  // namespace

static std::string shell_quote(const std::string& value) {
  std::string out;
  out.reserve(value.size() + 2);
  out.push_back('"');
  for (char c : value) {
    if (c == '\\' || c == '"') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

static std::string g_self_dir;

static std::optional<std::string> find_existing_path(
    const std::vector<std::string>& candidates) {
  for (const auto& p : candidates) {
    std::error_code ec;
    if (std::filesystem::exists(p, ec)) {
      return p;
    }
  }
  return std::nullopt;
}

enum class RuntimeArchiveKind { RUNTIME, CORE };

static std::optional<std::string> find_runtime_archive(
    RuntimeArchiveKind kind) {
  const char* runtime_env = kind == RuntimeArchiveKind::RUNTIME
                                ? "SIVERT_RUNTIME_LIB"
                                : "SIVERT_CORE_LIB";
  const std::string lib_name = kind == RuntimeArchiveKind::RUNTIME
                                   ? "sivert_runtime.lib"
                                   : "sivert_core.lib";
  const std::string lib_name_a = kind == RuntimeArchiveKind::RUNTIME
                                     ? "libsivert_runtime.a"
                                     : "libsivert_core.a";

  // 1) Explicit environment override.
  if (const char* env = std::getenv(runtime_env)) {
    if (env && *env) {
      std::error_code ec;
      if (std::filesystem::exists(env, ec) && !ec) {
        return std::string(env);
      }
    }
  }

  auto candidate_paths = [&](const std::filesystem::path& base) {
    std::vector<std::string> out;
    auto add = [&](const std::filesystem::path& p) {
#if defined(_WIN32)
      out.push_back((p / lib_name).string());
#endif
      out.push_back((p / lib_name_a).string());
    };
    add(base);
    for (const auto& sub : {"build", "build/lib", "build/runtime", "lib",
                            "runtime"}) {
      add(base / sub);
    }
    // Multi-config generators (Visual Studio, Xcode) place archives under a
    // per-configuration subdirectory (build/Release, lib/Debug, ...).
    for (const auto& sub : {"build", "build/lib", "build/runtime", "lib",
                            "runtime"}) {
      for (const auto& config :
           {"Release", "Debug", "RelWithDebInfo", "MinSizeRel"}) {
        add(base / sub / config);
        add(base / config / sub);
        add(base / config);
      }
    }
    // Installed layouts: $prefix/bin/compiler + $prefix/lib/libruntime.
    // Only consulted when base has a parent directory (i.e. named layouts).
    auto parent = base.parent_path();
    if (!parent.empty() && parent != base) {
      add(parent / "lib");
      add(parent / "lib64");
    }
    return out;
  };

  // 2) Next to the compiler executable.
  if (!g_self_dir.empty()) {
    if (auto found = find_existing_path(candidate_paths(g_self_dir))) {
      return found;
    }
  }

  // 3) Working directory (and a few conventional subdirectories).
  std::error_code ec;
  std::filesystem::path cwd = std::filesystem::current_path(ec);
  if (!ec) {
    if (auto found = find_existing_path(candidate_paths(cwd))) {
      return found;
    }
  }

  // 4) Working directory ancestors (up to 8 levels) for repo-root layouts.
  std::filesystem::path p = cwd;
  for (int i = 0; i < 8; ++i) {
    auto parent = p.parent_path();
    if (parent == p || parent.empty()) {
      break;
    }
    p = parent;
    if (auto found = find_existing_path(candidate_paths(p))) {
      return found;
    }
  }

  return std::nullopt;
}

static std::optional<std::string> find_sivert_runtime_archive_near_cwd() {
  return find_runtime_archive(RuntimeArchiveKind::RUNTIME);
}

static std::optional<std::string> find_sivert_core_archive_near_cwd() {
  return find_runtime_archive(RuntimeArchiveKind::CORE);
}

static std::optional<std::string> find_file_recursive(
    const std::vector<std::string>& roots, const std::string& filename,
    int max_depth) {
  for (const auto& root : roots) {
    std::error_code ec;
    if (!std::filesystem::exists(root, ec)) {
      continue;
    }

    std::filesystem::recursive_directory_iterator it(
        root, std::filesystem::directory_options::skip_permission_denied, ec);
    std::filesystem::recursive_directory_iterator end;

    for (; !ec && it != end; ++it) {
      if (it.depth() > max_depth) {
        it.disable_recursion_pending();
        continue;
      }

      const auto& p = it->path();
      if (p.filename() == filename) {
        return p.string();
      }
    }
  }
  return std::nullopt;
}

// Runs a command and returns its trimmed stdout. Used to discover toolchain
// paths (vswhere, xcrun) without requiring a POSIX shell.
static std::string run_capture(const std::string& command) {
  std::string out;
  FILE* pipe =
#if defined(_WIN32)
      _popen(command.c_str(), "r");
#else
      popen(command.c_str(), "r");
#endif
  if (!pipe) {
    return out;
  }
  char buf[256];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof(buf) - 1, pipe)) > 0) {
    buf[n] = '\0';
    out += buf;
  }
#if defined(_WIN32)
  _pclose(pipe);
#else
  pclose(pipe);
#endif
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' ||
                          out.back() == ' ' || out.back() == '\t')) {
    out.pop_back();
  }
  return out;
}

#if defined(_WIN32)

// --- Windows toolchain discovery (no vcvars/Developer Prompt required) ---

static std::string windows_arch_suffix() {
#if defined(_M_ARM64) || defined(__aarch64__)
  return "arm64";
#elif defined(_M_IX86) || defined(__i386__)
  return "x86";
#else
  return "x64";
#endif
}

static bool find_exe_on_path(const std::string& name, std::string* out) {
  const char* path = std::getenv("PATH");
  if (!path || !*path) {
    return false;
  }
  std::stringstream ss(path);
  std::string dir;
  while (std::getline(ss, dir, ';')) {
    if (dir.empty()) {
      continue;
    }
    std::error_code ec;
    std::filesystem::path cand = std::filesystem::path(dir) / (name + ".exe");
    if (std::filesystem::exists(cand, ec) && !ec) {
      *out = cand.string();
      return true;
    }
  }
  return false;
}

static std::string newest_subdirectory(const std::filesystem::path& root) {
  std::error_code ec;
  std::string best;
  std::filesystem::directory_iterator it(root, ec);
  const std::filesystem::directory_iterator end;
  for (; !ec && it != end; ++it) {
    if (!it->is_directory(ec)) {
      continue;
    }
    const std::string name = it->path().filename().string();
    if (best.empty() || name > best) {
      best = name;
    }
  }
  return best;
}

// Directory holding the MSVC CRT/import libraries:
//   <VS>/VC/Tools/MSVC/<version>/lib/<arch>
// Located via VCToolsInstallDir (vcvars), VSINSTALLDIR, or vswhere.
static std::string windows_msvc_lib_dir() {
  if (const char* env = std::getenv("VCToolsInstallDir"); env && *env) {
    return (std::filesystem::path(env) / "lib" / windows_arch_suffix())
        .string();
  }

  std::string vs_root;
  if (const char* vs = std::getenv("VSINSTALLDIR"); vs && *vs) {
    vs_root = vs;
  } else {
    vs_root = run_capture(
        "\"C:\\Program Files (x86)\\Microsoft Visual Studio\\Installer\\"
        "vswhere.exe\" -latest -products * -requires "
        "Microsoft.VisualStudio.Component.VC.Tools.x86.x64 "
        "-property installationPath");
  }

  if (vs_root.empty()) {
    return {};
  }
  std::filesystem::path msvc =
      std::filesystem::path(vs_root) / "VC" / "Tools" / "MSVC";
  const std::string version = newest_subdirectory(msvc);
  if (version.empty()) {
    return {};
  }
  return (msvc / version / "lib" / windows_arch_suffix()).string();
}

static std::string windows_sdk_root() {
  if (const char* env = std::getenv("WindowsSdkDir"); env && *env) {
    return std::string(env);
  }
  for (const std::filesystem::path& root :
       {std::filesystem::path("C:\\Program Files (x86)\\Windows Kits\\10"),
        std::filesystem::path("C:\\Program Files\\Windows Kits\\10")}) {
    std::error_code ec;
    if (std::filesystem::exists(root, ec)) {
      return root.string();
    }
  }
  return {};
}

// Returns the WinSDK um/ucrt lib directories for the given architecture.
static bool windows_sdk_lib_dirs(const std::string& arch, std::string* um,
                                 std::string* ucrt) {
  const std::string sdk = windows_sdk_root();
  if (sdk.empty()) {
    return false;
  }
  std::string version;
  if (const char* env_ver = std::getenv("WindowsSDKVersion"); env_ver && *env_ver) {
    version = env_ver;
    while (!version.empty() && (version.back() == '\\' || version.back() == '/')) {
      version.pop_back();
    }
  } else {
    version = newest_subdirectory(std::filesystem::path(sdk) / "Lib");
  }
  if (version.empty()) {
    return false;
  }
  um->assign((std::filesystem::path(sdk) / "Lib" / version / "um" / arch).string());
  ucrt->assign(
      (std::filesystem::path(sdk) / "Lib" / version / "ucrt" / arch).string());
  return true;
}

// Assembled COFF linker arguments shared between the embedded lld::coff path
// and the external lld-link tool path, ensuring both link the Sivert runtime
// archives and the CRT/import libraries.
static bool windows_link_args(const cli::CompilerOptions& options,
                              const std::string& object_file,
                              const std::string& output_file,
                              std::vector<std::string>& args) {
  args.push_back("/OUT:" + output_file);
  args.push_back("/SUBSYSTEM:CONSOLE");
  args.push_back(object_file);

  if (auto rt = find_sivert_runtime_archive_near_cwd()) {
    args.push_back(*rt);
  } else if (auto core = find_sivert_core_archive_near_cwd()) {
    args.push_back(*core);
  }

  const std::string vc_lib = windows_msvc_lib_dir();
  if (!vc_lib.empty()) {
    args.push_back("/LIBPATH:" + vc_lib);
  }

  const std::string arch = windows_arch_suffix();
  std::string um_path, ucrt_path;
  if (windows_sdk_lib_dirs(arch, &um_path, &ucrt_path)) {
    args.push_back("/LIBPATH:" + um_path);
    args.push_back("/LIBPATH:" + ucrt_path);
  }

  for (const auto& lib_path : options.library_paths) {
    args.push_back("/LIBPATH:" + lib_path);
  }
  for (const auto& lib : options.libraries) {
    if (lib.size() >= 4 && lib.substr(lib.size() - 4) == ".lib") {
      args.push_back(lib);
    } else {
      args.push_back(lib + ".lib");
    }
  }
  for (const auto& arg : options.link_args) {
    args.push_back(arg);
  }

  const bool user_specified_msvcrt = std::any_of(
      options.libraries.begin(), options.libraries.end(),
      [](const std::string& s) {
        std::string lower;
        lower.reserve(s.size());
        for (char c : s) {
          lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
        return lower.find("msvcrt") != std::string::npos ||
               lower.find("ucrt") != std::string::npos ||
               lower.find("vcruntime") != std::string::npos;
      });
  if (!user_specified_msvcrt) {
    args.push_back("kernel32.lib");
    args.push_back("user32.lib");
    args.push_back("advapi32.lib");
    args.push_back("ws2_32.lib");
    args.push_back("msvcrt.lib");
    args.push_back("vcruntime.lib");
    args.push_back("ucrt.lib");
  }
  return true;
}

static std::string win_cmd_quote(const std::string& value) {
  std::string out;
  out.reserve(value.size() + 2);
  out.push_back('"');
  for (char c : value) {
    if (c == '"') {
      out.push_back('"');
    }
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

// Windows external linking via the lld-link tool that ships with the official
// LLVM binary package. Falls back to discovering the MSVC/SDK import
// libraries so programs link without requiring a Developer Command Prompt.
static bool link_executable_win_external(const cli::CompilerOptions& options,
                                         const std::string& object_file,
                                         const std::string& output_file) {
  std::string linker;
  const char* env_tool = std::getenv("SIVERT_LLD_TOOL");
  std::string lld_from_path;
  if (env_tool && *env_tool) {
    linker = env_tool;
  } else if (find_exe_on_path("lld-link", &lld_from_path)) {
    linker = lld_from_path;
  } else {
    utils::Logger::error(
        "Cannot link: 'lld-link' was not found in PATH. Install the official "
        "LLVM binary package (it ships lld-link.exe) or set SIVERT_LLD_TOOL "
        "to its full path.");
    return false;
  }

  std::vector<std::string> args;
  if (!windows_link_args(options, object_file, output_file, args)) {
    utils::Logger::error("Failed to assemble Windows link arguments");
    return false;
  }

  std::ostringstream cmd;
  cmd << win_cmd_quote(linker);
  for (const auto& a : args) {
    cmd << " " << win_cmd_quote(a);
  }
  int rc = std::system(cmd.str().c_str());
  return rc == 0;
}

#endif  // _WIN32

static bool link_executable_external(const cli::CompilerOptions& options,
                                     const std::string& object_file,
                                     const std::string& output_file) {
#if defined(_WIN32)
  return link_executable_win_external(options, object_file, output_file);
#else
  // POSIX driver (c++ / clang). On Apple, `c++` is clang, which resolves the
  // SDK and code-signs the produced binary automatically.
  const char* env_cxx = std::getenv("CXX");
  std::string linker = (env_cxx && *env_cxx) ? std::string(env_cxx) : "c++";

  std::ostringstream cmd;
  cmd << shell_quote(linker) << " " << shell_quote(object_file) << " -o "
      << shell_quote(output_file);

  const bool user_specified_llvm = std::any_of(
      options.libraries.begin(), options.libraries.end(), [](const std::string& s) {
        std::string lower;
        lower.reserve(s.size());
        for (char c : s) {
          lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
        return lower.find("llvm") != std::string::npos;
      });

  bool linked_core = false;
  if (auto rt = find_sivert_runtime_archive_near_cwd()) {
    cmd << " " << shell_quote(*rt);
  } else if (auto core = find_sivert_core_archive_near_cwd()) {
    cmd << " " << shell_quote(*core);
    linked_core = true;
  }

  if (options.static_link) {
    cmd << " -static";
  }

  for (const auto& lib_path : options.library_paths) {
    cmd << " -L" << shell_quote(lib_path);
  }
  for (const auto& lib : options.libraries) {
    cmd << " -l" << lib;
  }
  for (const auto& arg : options.link_args) {
    cmd << " " << arg;
  }

  if (linked_core && !user_specified_llvm) {
    cmd << " -lLLVM";
  }

  int rc = std::system(cmd.str().c_str());
  return rc == 0;
#endif
}

#if defined(SIVERT_HAS_LLD)
static bool link_executable_lld_elf(const cli::CompilerOptions& options,
                                   const llvm::Triple& triple,
                                   const std::string& object_file,
                                   const std::string& output_file) {
#if defined(_WIN32)
  (void)options;
  (void)triple;
  (void)object_file;
  (void)output_file;
  return false;
#else
  const std::vector<std::string> search_roots = {
      "/usr/lib", "/usr/lib64", "/lib", "/lib64", "/usr/lib/x86_64-linux-gnu",
      "/lib/x86_64-linux-gnu", "/usr/lib/aarch64-linux-gnu",
      "/lib/aarch64-linux-gnu"};

  std::vector<std::string> crt1_candidates;
  std::vector<std::string> scrt1_candidates;
  std::vector<std::string> crti_candidates;
  std::vector<std::string> crtn_candidates;
  crt1_candidates.reserve(search_roots.size());
  scrt1_candidates.reserve(search_roots.size());
  crti_candidates.reserve(search_roots.size());
  crtn_candidates.reserve(search_roots.size());
  for (const auto& root : search_roots) {
    crt1_candidates.push_back(root + "/crt1.o");
    scrt1_candidates.push_back(root + "/Scrt1.o");
    crti_candidates.push_back(root + "/crti.o");
    crtn_candidates.push_back(root + "/crtn.o");
  }

  auto crt1 = find_existing_path(crt1_candidates);
  auto scrt1 = find_existing_path(scrt1_candidates);
  auto crti = find_existing_path(crti_candidates);
  auto crtn = find_existing_path(crtn_candidates);
  if ((!crt1 && !scrt1) || !crti || !crtn) {
    utils::Logger::error(
        "LLD link (ELF): failed to locate crt startup objects (crt1.o/Scrt1.o/crti.o/crtn.o). "
        "Install libc development files (e.g. libc6-dev/glibc-devel) or provide a sysroot.");
    return false;
  }

  const std::vector<std::string> gcc_roots = {"/usr/lib/gcc", "/usr/lib64/gcc"};
  auto crtbeginS = find_file_recursive(gcc_roots, "crtbeginS.o", 6);
  auto crtendS = find_file_recursive(gcc_roots, "crtendS.o", 6);
  auto crtbegin = find_file_recursive(gcc_roots, "crtbegin.o", 6);
  auto crtend = find_file_recursive(gcc_roots, "crtend.o", 6);

  auto dyn_linker = [&]() -> std::optional<std::string> {
    if (triple.getArch() == llvm::Triple::x86_64) {
      return find_existing_path({"/lib64/ld-linux-x86-64.so.2",
                                "/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2"});
    }
    if (triple.getArch() == llvm::Triple::aarch64) {
      return find_existing_path({"/lib/ld-linux-aarch64.so.1",
                                "/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1"});
    }
    return std::nullopt;
  }();

  std::vector<std::string> str_args;
  str_args.reserve(96);

  auto push = [&](std::string s) {
    str_args.push_back(std::move(s));
  };

  const bool user_specified_llvm = std::any_of(
      options.libraries.begin(), options.libraries.end(), [](const std::string& s) {
        std::string lower;
        lower.reserve(s.size());
        for (char c : s) {
          lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
        return lower.find("llvm") != std::string::npos;
      });

  push("ld.lld");
  push("-o");
  push(output_file);
  if (options.static_link) {
    push("-static");
  } else {
    push("-pie");
  }

  if (dyn_linker && !options.static_link) {
    push("-dynamic-linker");
    push(*dyn_linker);
  }

  push(scrt1 ? *scrt1 : *crt1);
  push(*crti);
  if (!options.static_link) {
    if (crtbeginS) {
      push(*crtbeginS);
    }
  } else {
    if (crtbegin) {
      push(*crtbegin);
    }
  }

  push(object_file);

  bool linked_core = false;
  if (auto rt = find_sivert_runtime_archive_near_cwd()) {
    push(*rt);
  } else if (auto core = find_sivert_core_archive_near_cwd()) {
    push(*core);
    linked_core = true;
  }

  for (const auto& lib_path : options.library_paths) {
    push("-L" + lib_path);
  }
  for (const auto& lib : options.libraries) {
    push("-l" + lib);
  }
  for (const auto& arg : options.link_args) {
    push(arg);
  }

  if (linked_core && !user_specified_llvm) {
    push("-lLLVM");
  }

  push("-lc");

  if (!options.static_link) {
    if (crtendS) {
      push(*crtendS);
    }
  } else {
    if (crtend) {
      push(*crtend);
    }
  }
  push(*crtn);

  std::vector<const char*> args;
  args.reserve(str_args.size());
  for (const auto& s : str_args) {
    args.push_back(s.c_str());
  }

  bool ok = lld::elf::link(args, llvm::outs(), llvm::errs(), false, false);
  return ok;
#endif
}

static bool link_executable_lld_coff(const cli::CompilerOptions& options,
                                    const std::string& object_file,
                                    const std::string& output_file) {
#if defined(_WIN32)
  std::vector<std::string> str_args;
  if (!windows_link_args(options, object_file, output_file, str_args)) {
    return false;
  }
  str_args.insert(str_args.begin(), "lld-link");
  std::vector<const char*> args;
  args.reserve(str_args.size());
  for (const auto& s : str_args) {
    args.push_back(s.c_str());
  }
  return lld::coff::link(args, llvm::outs(), llvm::errs(), false, false);
#else
  (void)options;
  (void)object_file;
  (void)output_file;
  return false;
#endif
}

static bool link_executable_lld_macho(const cli::CompilerOptions& options,
                                     const llvm::Triple& triple,
                                     const std::string& object_file,
                                     const std::string& output_file) {
  std::string sdkroot;
  if (const char* env_sdk = std::getenv("SDKROOT"); env_sdk && *env_sdk) {
    sdkroot = env_sdk;
  } else {
    sdkroot = run_capture("xcrun --show-sdk-path");
  }
  if (sdkroot.empty()) {
    utils::Logger::error(
        "LLD link (Mach-O): could not determine the macOS SDK. Install "
        "Xcode Command Line Tools (xcode-select --install) or export SDKROOT.");
    return false;
  }

  std::vector<std::string> str_args;
  str_args.reserve(96);

  auto push = [&](std::string s) {
    str_args.push_back(std::move(s));
  };

  push("ld64.lld");
  push("-o");
  push(output_file);
  push("-syslibroot");
  push(sdkroot);

  if (triple.getArch() == llvm::Triple::x86_64) {
    push("-arch");
    push("x86_64");
  } else if (triple.getArch() == llvm::Triple::aarch64) {
    push("-arch");
    push("arm64");
  }

  push(object_file);

  for (const auto& lib_path : options.library_paths) {
    push("-L" + lib_path);
  }
  for (const auto& lib : options.libraries) {
    push("-l" + lib);
  }
  for (const auto& arg : options.link_args) {
    push(arg);
  }

  push("-lSystem");

  std::vector<const char*> args;
  args.reserve(str_args.size());
  for (const auto& s : str_args) {
    args.push_back(s.c_str());
  }

  if (!lld::macho::link(args, llvm::outs(), llvm::errs(), false, false)) {
    return false;
  }

  // ld64.lld never signs the output; arm64 binaries must be ad-hoc signed to
  // be executable.
  if (triple.getArch() == llvm::Triple::aarch64) {
    std::string sign_cmd = "codesign -s - " + shell_quote(output_file);
    if (std::system(sign_cmd.c_str()) != 0) {
      utils::Logger::error(
          "LLD link (Mach-O): codesign failed for the arm64 output. Install "
          "Xcode Command Line Tools.");
      return false;
    }
  }
  return true;
}

static bool link_executable_lld(const cli::CompilerOptions& options,
                               const std::string& object_file,
                               const std::string& output_file) {
  std::string triple_str = options.target_triple.empty()
                               ? llvm::sys::getDefaultTargetTriple()
                               : options.target_triple;
  llvm::Triple triple(triple_str);

  switch (triple.getObjectFormat()) {
    case llvm::Triple::ELF:
      return link_executable_lld_elf(options, triple, object_file, output_file);
    case llvm::Triple::COFF:
      return link_executable_lld_coff(options, object_file, output_file);
    case llvm::Triple::MachO:
      return link_executable_lld_macho(options, triple, object_file, output_file);
    default:
      utils::Logger::error(
          "LLD link: unsupported object format for target triple: " + triple_str);
      return false;
  }
}
#endif

static bool link_executable(const cli::CompilerOptions& options,
                            const std::string& object_file,
                            const std::string& output_file) {
#if defined(SIVERT_HAS_LLD)
  if (link_executable_lld(options, object_file, output_file)) {
#if !defined(_WIN32)
    std::error_code ec;
    auto perms = std::filesystem::status(output_file, ec).permissions();
    if (!ec) {
      std::filesystem::permissions(
          output_file,
          perms | std::filesystem::perms::owner_exec |
              std::filesystem::perms::group_exec |
              std::filesystem::perms::others_exec,
          ec);
    }
#endif
    return true;
  }
  utils::Logger::warning("LLD link failed; falling back to external linker");
#endif
  bool ok = link_executable_external(options, object_file, output_file);
#if !defined(_WIN32)
  if (ok) {
    std::error_code ec;
    auto perms = std::filesystem::status(output_file, ec).permissions();
    if (!ec) {
      std::filesystem::permissions(
          output_file,
          perms | std::filesystem::perms::owner_exec |
              std::filesystem::perms::group_exec |
              std::filesystem::perms::others_exec,
          ec);
    }
  }
#endif
  return ok;
}

/**
 * Main compilation pipeline
 */
int compile_file(const cli::CompilerOptions& options) {
  auto start_time = std::chrono::high_resolution_clock::now();

  try {
    // Phase 1: Lexical Analysis
    utils::Logger::info("Phase 1: Lexical Analysis");
    utils::Logger::debug("Reading file: " + options.input_files[0]);

    // Open the input file and feed its contents to the lexer
    std::ifstream input(options.input_files[0]);
    if (!input.is_open()) {
      utils::Logger::error("Failed to open source file: " +
                           options.input_files[0]);
      return 1;
    }

    std::stringstream buffer;
    buffer << input.rdbuf();
    input.close();
    const std::string source_code = buffer.str();

    Lexer lexer(source_code, options.input_files[0]);
    auto tokens = lexer.tokenize();

    if (lexer.has_errors()) {
      utils::Logger::error("Lexical analysis failed");
      std::vector<utils::Diagnostic> diags;
      for (const auto& error : lexer.get_errors()) {
        diags.emplace_back(utils::DiagnosticSeverity::ERROR, error.what(),
                           error.position);
      }
      report_errors_capped(options, source_code, diags, "lexical");
      return 1;
    }

    utils::Logger::info("Lexical analysis complete: " +
                        std::to_string(tokens.size()) + " tokens");

    if (options.dump_tokens) {
      utils::Logger::info("Token dump:");
      for (const auto& token : tokens) {
        std::cout << token.to_string() << std::endl;
      }
    }

    // Phase 2: Syntax Analysis
    utils::Logger::info("Phase 2: Syntax Analysis");

    ParserConfig parser_config;
    parser_config.strict_typing = false;
    parser_config.enable_async_await = true;
    parser_config.enable_pattern_matching = true;
    parser_config.enable_generics = true;

    Parser parser(tokens, parser_config);
    auto ast = parser.parse();

    if (parser.has_errors()) {
      utils::Logger::error("Syntax analysis failed");
      std::vector<utils::Diagnostic> diags;
      for (const auto& error : parser.get_errors()) {
        diags.emplace_back(utils::DiagnosticSeverity::ERROR, error.what(),
                           error.position);
      }
      report_errors_capped(options, source_code, diags, "syntax");
      return 1;
    }

    if (!ast) {
      utils::Logger::error("Failed to generate AST");
      return 1;
    }

    utils::Logger::info("Syntax analysis complete");

    if (options.dump_ast) {
      utils::Logger::info("AST dump:");
      std::cout << ast->to_string() << std::endl;
    }

    // Phase 3: Semantic Analysis
    utils::Logger::info("Phase 3: Semantic Analysis");

    semantic::SemanticAnalyzer semantic;
    semantic.analyze(*ast);

    if (semantic.has_errors()) {
      utils::Logger::error("Semantic analysis failed");
      std::vector<utils::Diagnostic> diags;
      for (const auto& error : semantic.get_errors()) {
        utils::Diagnostic d(utils::DiagnosticSeverity::ERROR, error.what(),
                            error.position);
        d.code = error.code;
        if (!error.suggestion.empty()) {
          d.suggestion = error.suggestion;
        }
        diags.push_back(d);
      }
      report_errors_capped(options, source_code, diags, "semantic");
      return 1;
    }

    if (semantic.has_warnings() && !options.no_warnings) {
      utils::Logger::warning("Semantic warnings:");
      std::vector<utils::Diagnostic> diags;
      for (const auto& warning : semantic.get_warnings()) {
        utils::Diagnostic d(utils::DiagnosticSeverity::WARNING, warning.what(),
                            warning.position);
        if (!warning.code.empty()) {
          d.code = warning.code;
        }
        if (!warning.suggestion.empty()) {
          d.suggestion = warning.suggestion;
        }
        diags.push_back(d);
      }
      report_errors_capped(options, source_code, diags, "warning");

      if (options.warnings_as_errors) {
        utils::Logger::error("Treating warnings as errors");
        return 1;
      }
    }

    utils::Logger::info("Semantic analysis complete");

    if (options.check_only) {
      utils::Logger::info("Check-only mode: compilation stopped");
      return 0;
    }

    auto& symbols =
        const_cast<semantic::SymbolTable&>(semantic.get_symbol_table());
    auto& types = const_cast<semantic::types::TypeRegistry&>(
        semantic.get_type_registry());

    memory::OwnershipAnalyzer ownership(symbols);
    memory::LifetimeAnalyzer lifetime(symbols, ownership);

    // Phase 4: Memory Safety Analysis
    if (options.enable_ownership_analysis || options.enable_lifetime_analysis ||
        options.enable_borrow_checking) {
      utils::Logger::info("Phase 4: Memory Safety Analysis");

      if (options.enable_ownership_analysis) {
        ownership.analyze_program(ast.get());

        if (ownership.has_violations()) {
          utils::Logger::error("Ownership violations detected:");
          std::vector<utils::Diagnostic> diags;
          for (const auto& violation : ownership.get_violations()) {
            diags.push_back(diag_from_violation(violation));
          }
          report_errors_capped(options, source_code, diags, "ownership");
          if (options.strict_memory_safety) {
            return 1;
          }
        }
      }

      if (options.enable_lifetime_analysis) {
        lifetime.analyze(ast.get());

        if (lifetime.has_violations()) {
          utils::Logger::error("Lifetime violations detected:");
          std::vector<utils::Diagnostic> diags;
          for (const auto& violation : lifetime.get_violations()) {
            diags.push_back(diag_from_violation(violation));
          }
          report_errors_capped(options, source_code, diags, "lifetime");
          if (options.strict_memory_safety) {
            return 1;
          }
        }
      }

      if (options.enable_borrow_checking) {
        memory::BorrowChecker borrow_checker(symbols, ownership, lifetime);
        borrow_checker.check_program(ast.get());

        if (borrow_checker.has_violations()) {
          utils::Logger::error("Borrow checking violations:");
          std::vector<utils::Diagnostic> diags;
          for (const auto& violation : borrow_checker.get_violations()) {
            diags.push_back(diag_from_violation(violation));
          }
          report_errors_capped(options, source_code, diags, "borrow");
          if (options.strict_memory_safety) {
            return 1;
          }
        }
      }

      utils::Logger::info("Memory safety analysis complete");

      if (options.verbose) {
        std::cout << ownership.get_stats().to_string() << std::endl;
      }
    }

    // Phase 5: Code Generation
    utils::Logger::info("Phase 5: Code Generation");

    codegen::CodeGenOptions codegen_opts;
    codegen_opts.opt_level =
        static_cast<codegen::OptimizationLevel>(options.optimization_level);
    codegen_opts.debug_info = options.generate_debug_info;
    codegen_opts.target_triple = options.target_triple;
    codegen_opts.cpu = options.target_cpu;
    codegen_opts.features = options.target_features;
    codegen_opts.enable_jit = options.enable_jit;

    if (options.emit_llvm_ir || options.output_format == cli::OutputFormat::LLVM_IR) {
      codegen_opts.output_format = codegen::OutputFormat::LLVM_IR;
    } else if (options.emit_assembly ||
               options.output_format == cli::OutputFormat::ASSEMBLY) {
      codegen_opts.output_format = codegen::OutputFormat::ASSEMBLY;
    } else if (options.output_format == cli::OutputFormat::LLVM_BC) {
      codegen_opts.output_format = codegen::OutputFormat::LLVM_BITCODE;
    } else {
      codegen_opts.output_format = codegen::OutputFormat::OBJECT_FILE;
    }

    codegen::LLVMCodeGenerator codegen(codegen_opts);

    if (!codegen.generate(ast.get(), symbols, types, ownership, lifetime)) {
      utils::Logger::error("Code generation failed");
      return 1;
    }

    // Never hand malformed IR to LLVM's target codegen passes. LLVM assumes
    // structurally valid control flow here and may crash instead of reporting
    // a useful error when a lowering path leaves a block unterminated.
    if (!codegen.verify()) {
      utils::Logger::error("Generated LLVM IR is invalid");
      return 1;
    }

    utils::Logger::info("Code generation complete");

    // Phase 6: Optimization
    if (options.optimization_level > cli::OptimizationLevel::O0) {
      utils::Logger::info("Phase 6: Optimization");

      if (!codegen.optimize()) {
        utils::Logger::error("Optimization failed");
        return 1;
      }

      utils::Logger::info("Optimization complete");
    }

    if (options.enable_jit) {
      if (!codegen.verify()) {
        utils::Logger::error("Module verification failed");
        return 1;
      }
      const unsigned opt_as_unsigned =
          static_cast<unsigned>(options.optimization_level);
      const unsigned jit_opt_level = opt_as_unsigned <= 3 ? opt_as_unsigned : 2u;
      bool ok = codegen::JITCompiler::execute_entry(codegen.get_llvm_module(),
                                                    options.jit_entry_point,
                                                    jit_opt_level);
      return ok ? 0 : 1;
    }

    // Emit output
    const bool want_executable =
        (options.output_format == cli::OutputFormat::EXECUTABLE) &&
        !options.enable_jit &&
        !options.emit_llvm_ir &&
        !options.emit_assembly;

    std::string output_file = options.output_file;
    if (output_file.empty()) {
      output_file = "output";
      if (!want_executable) {
        switch (codegen_opts.output_format) {
          case codegen::OutputFormat::LLVM_IR:
            output_file += ".ll";
            break;
          case codegen::OutputFormat::ASSEMBLY:
            output_file += ".s";
            break;
          case codegen::OutputFormat::LLVM_BITCODE:
            output_file += ".bc";
            break;
          default:
            output_file += ".o";
            break;
        }
      }
    }

#if defined(_WIN32)
    if (want_executable) {
      std::filesystem::path out_path(output_file);
      if (!out_path.has_extension()) {
        output_file += ".exe";
      }
    }
#endif

    if (want_executable) {
      std::string object_file =
#if defined(_WIN32)
          output_file + ".obj";
#else
          output_file + ".o";
#endif
      utils::Logger::info("Emitting object to: " + object_file);
      if (!codegen.emit_to_file(object_file)) {
        utils::Logger::error("Failed to emit object file");
        return 1;
      }

      utils::Logger::info("Linking executable to: " + output_file);
      if (!link_executable(options, object_file, output_file)) {
        utils::Logger::error("Link step failed");
        return 1;
      }
    } else {
      utils::Logger::info("Emitting output to: " + output_file);

      if (!codegen.emit_to_file(output_file)) {
        utils::Logger::error("Failed to emit output file");
        return 1;
      }
    }

    utils::Logger::info("Output written successfully");

    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        end_time - start_time);

    if (options.show_timings) {
      utils::Logger::info(
          "Total compilation time: " + std::to_string(duration.count()) + "ms");
    }

    utils::Logger::success("Compilation successful");
    return 0;

  } catch (const std::exception& e) {
    utils::Logger::error("Fatal error: " + std::string(e.what()));
    return 1;
  }
}

/**
 * Main entry point
 */
#if !defined(SIVERT_LIBRARY_BUILD)
int main(int argc, char** argv) {
  // Remember the compiler binary directory for runtime library discovery.
  if (argc > 0 && argv[0] && *argv[0]) {
    std::filesystem::path self(argv[0]);
    std::error_code ec;
    self = std::filesystem::absolute(self, ec);
    if (!ec) {
      self = self.lexically_normal().parent_path();
    }
    g_self_dir = self.string();
  }

  // Initialize logger
  utils::Logger::initialize();

  // Initialize runtime
  runtime::Runtime::instance().initialize();

  // Parse command line arguments
  cli::CLI cli;
  if (!cli.parse_arguments(argc, argv)) {
    return 1;
  }

  const auto& options = cli.get_options();

  // Set logger level based on options
  if (options.verbose) {
    utils::Logger::set_level(utils::LogLevel::LOG_DEBUG);
  } else if (options.no_warnings) {
    utils::Logger::set_level(utils::LogLevel::LOG_ERROR);
  }

  // Set color output
  utils::Logger::set_color_enabled(options.color_output);

  // Execute compiler
  int result = cli.execute();

  // Show statistics if requested
  if (options.show_statistics) {
    auto& rt_stats = runtime::Runtime::instance().get_statistics();
    std::cout << "\nRuntime Statistics:" << std::endl;
    std::cout << "  Total allocations: " << rt_stats.total_allocations
              << std::endl;
    std::cout << "  Peak memory: " << rt_stats.peak_memory_usage << " bytes"
              << std::endl;
    std::cout << "  GC collections: " << rt_stats.gc_collections << std::endl;
  }

  // Cleanup
  runtime::Runtime::instance().shutdown();
  utils::Logger::shutdown();

  return result;
}
#endif  // !SIVERT_LIBRARY_BUILD
