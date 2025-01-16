#include <algorithm>
#include <chrono>
#include <cctype>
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

static std::optional<std::string> find_sivert_runtime_archive_near_cwd() {
  std::error_code ec;
  std::filesystem::path p = std::filesystem::current_path(ec);
  if (ec) {
    return std::nullopt;
  }

  for (int i = 0; i < 8; ++i) {
#if defined(_WIN32)
    {
      std::filesystem::path candidate = p / "sivert_runtime.lib";
      if (std::filesystem::exists(candidate, ec) && !ec) {
        return candidate.string();
      }
    }
#endif
    {
      std::filesystem::path candidate = p / "libsivert_runtime.a";
      if (std::filesystem::exists(candidate, ec) && !ec) {
        return candidate.string();
      }
    }

    auto parent = p.parent_path();
    if (parent == p || parent.empty()) {
      break;
    }
    p = parent;
  }

  return std::nullopt;
}

static std::optional<std::string> find_sivert_core_archive_near_cwd() {
  std::error_code ec;
  std::filesystem::path p = std::filesystem::current_path(ec);
  if (ec) {
    return std::nullopt;
  }

  for (int i = 0; i < 8; ++i) {
#if defined(_WIN32)
    {
      std::filesystem::path candidate = p / "sivert_core.lib";
      if (std::filesystem::exists(candidate, ec) && !ec) {
        return candidate.string();
      }
    }
#endif
    {
      std::filesystem::path candidate = p / "libsivert_core.a";
      if (std::filesystem::exists(candidate, ec) && !ec) {
        return candidate.string();
      }
    }

    auto parent = p.parent_path();
    if (parent == p || parent.empty()) {
      break;
    }
    p = parent;
  }

  return std::nullopt;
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

static bool link_executable_external(const cli::CompilerOptions& options,
                                     const std::string& object_file,
                                     const std::string& output_file) {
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
  std::vector<const char*> args;
  args.reserve(96);

  auto push = [&](std::string s) {
    str_args.push_back(std::move(s));
    args.push_back(str_args.back().c_str());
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

  bool ok = lld::elf::link(args, llvm::outs(), llvm::errs(), false, false);
  return ok;
#endif
}

static bool link_executable_lld_coff(const cli::CompilerOptions& options,
                                    const std::string& object_file,
                                    const std::string& output_file) {
  auto arch_suffix = [&]() -> std::string {
    std::string triple_str = options.target_triple.empty()
                                 ? llvm::sys::getDefaultTargetTriple()
                                 : options.target_triple;
    llvm::Triple triple(triple_str);
    switch (triple.getArch()) {
      case llvm::Triple::x86_64:
        return "x64";
      case llvm::Triple::aarch64:
        return "arm64";
      case llvm::Triple::x86:
        return "x86";
      default:
        return "x64";
    }
  }();

  auto best_windows_sdk_version = [&](const std::string& sdk_dir) -> std::optional<std::string> {
    const char* env_ver = std::getenv("WindowsSDKVersion");
    if (env_ver && *env_ver) {
      std::string v(env_ver);
      while (!v.empty() && (v.back() == '\\' || v.back() == '/')) {
        v.pop_back();
      }
      if (!v.empty()) {
        return v;
      }
    }

    std::error_code ec;
    std::filesystem::path base = std::filesystem::path(sdk_dir) / "Lib";
    if (!std::filesystem::exists(base, ec)) {
      return std::nullopt;
    }

    std::optional<std::string> best;
    for (auto it = std::filesystem::directory_iterator(base, ec);
         !ec && it != std::filesystem::directory_iterator(); ++it) {
      if (!it->is_directory(ec)) {
        continue;
      }
      std::string name = it->path().filename().string();
      if (!best || name > *best) {
        best = name;
      }
    }
    return best;
  };

  std::vector<std::string> str_args;
  str_args.reserve(64);
  std::vector<const char*> args;
  args.reserve(64);

  auto push = [&](std::string s) {
    str_args.push_back(std::move(s));
    args.push_back(str_args.back().c_str());
  };

  push("lld-link");
  push("/OUT:" + output_file);
  push("/SUBSYSTEM:CONSOLE");
  push(object_file);

  if (auto core = find_sivert_core_archive_near_cwd()) {
    push(*core);
  }

  const char* env_vc_tools = std::getenv("VCToolsInstallDir");
  if (env_vc_tools && *env_vc_tools) {
    std::filesystem::path vc_lib =
        std::filesystem::path(env_vc_tools) / "lib" / arch_suffix;
    push("/LIBPATH:" + vc_lib.string());
  }

  const char* env_windows_sdk = std::getenv("WindowsSdkDir");
  if (env_windows_sdk && *env_windows_sdk) {
    auto ver = best_windows_sdk_version(env_windows_sdk);
    if (ver) {
      std::filesystem::path um = std::filesystem::path(env_windows_sdk) / "Lib" /
                               *ver / "um" / arch_suffix;
      std::filesystem::path ucrt = std::filesystem::path(env_windows_sdk) / "Lib" /
                                 *ver / "ucrt" / arch_suffix;
      push("/LIBPATH:" + um.string());
      push("/LIBPATH:" + ucrt.string());
    }
  }

  for (const auto& lib_path : options.library_paths) {
    push("/LIBPATH:" + lib_path);
  }
  for (const auto& lib : options.libraries) {
    if (lib.size() >= 4 && lib.substr(lib.size() - 4) == ".lib") {
      push(lib);
    } else {
      push(lib + ".lib");
    }
  }
  for (const auto& arg : options.link_args) {
    push(arg);
  }

  const bool user_specified_msvcrt = std::any_of(
      options.libraries.begin(), options.libraries.end(), [](const std::string& s) {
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
    push("kernel32.lib");
    push("user32.lib");
    push("advapi32.lib");
    push("ws2_32.lib");
    push("msvcrt.lib");
    push("vcruntime.lib");
    push("ucrt.lib");
  }

  bool ok = lld::coff::link(args, llvm::outs(), llvm::errs(), false, false);
  return ok;
}

static bool link_executable_lld_macho(const cli::CompilerOptions& options,
                                     const llvm::Triple& triple,
                                     const std::string& object_file,
                                     const std::string& output_file) {
  const char* env_sdk = std::getenv("SDKROOT");
  std::string sdkroot = (env_sdk && *env_sdk) ? std::string(env_sdk) : std::string();
  if (sdkroot.empty()) {
    utils::Logger::error(
        "LLD link (Mach-O): SDKROOT not set. Install Xcode/Command Line Tools and export SDKROOT.");
    return false;
  }

  std::vector<std::string> str_args;
  str_args.reserve(96);
  std::vector<const char*> args;
  args.reserve(96);

  auto push = [&](std::string s) {
    str_args.push_back(std::move(s));
    args.push_back(str_args.back().c_str());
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

  bool ok = lld::macho::link(args, llvm::outs(), llvm::errs(), false, false);
  return ok;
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

    Lexer lexer(input, options.input_files[0]);
    auto tokens = lexer.tokenize();

    if (lexer.has_errors()) {
      utils::Logger::error("Lexical analysis failed");
      for (const auto& error : lexer.get_errors()) {
        utils::Diagnostics::report_error(error.format_error());
      }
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
      for (const auto& error : parser.get_errors()) {
        utils::Diagnostics::report_error(error.format_error());
      }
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
      std::cout << semantic.get_error_report() << std::endl;
      return 1;
    }

    if (semantic.has_warnings() && !options.no_warnings) {
      utils::Logger::warning("Semantic warnings:");
      for (const auto& warning : semantic.get_warnings()) {
        utils::Diagnostics::report_warning(warning.what());
      }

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
          for (const auto& violation : ownership.get_violations()) {
            utils::Diagnostics::report_error(violation.format());
          }
          if (options.strict_memory_safety) {
            return 1;
          }
        }
      }

      if (options.enable_lifetime_analysis) {
        lifetime.analyze(ast.get());

        if (lifetime.has_violations()) {
          utils::Logger::error("Lifetime violations detected:");
          for (const auto& violation : lifetime.get_violations()) {
            utils::Diagnostics::report_error(violation.format());
          }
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
          for (const auto& violation : borrow_checker.get_violations()) {
            utils::Diagnostics::report_error(violation.format());
          }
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
      bool ok = codegen::JITCompiler::execute_entry(codegen.get_llvm_module(),
                                                   options.jit_entry_point);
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
int main(int argc, char** argv) {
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
