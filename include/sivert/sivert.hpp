// Sivert Compiler - Main Public Header
// Include this header to use the Sivert compiler as a library

#pragma once

// Version macros come from the CMake-generated header when building from a
// configured tree. Non-CMake consumers fall back to the defaults below.
#if defined(__has_include)
#  if __has_include("version.hpp")
#    include "version.hpp"
#    define SIVERT_HAS_GENERATED_VERSION 1
#  endif
#endif

#ifndef SIVERT_HAS_GENERATED_VERSION
#define SIVERT_VERSION_MAJOR 1
#define SIVERT_VERSION_MINOR 0
#define SIVERT_VERSION_PATCH 0
#define SIVERT_VERSION_STRING "1.0.0"
#endif

// Include all public API headers
#include "api.hpp"
#include "types.hpp"

/**
 * @file sivert.hpp
 * @brief Main header for the Sivert compiler library
 * 
 * Basic Usage:
 * @code
 * #include <sivert/sivert.hpp>
 * 
 * sivert::Compiler compiler;
 * sivert::CompilerOptions options;
 * options.input_file = "main.sv";
 * options.output_file = "main";
 * compiler.set_options(options);
 * 
 * auto result = compiler.compile_file("main.sv");
 * if (result.success) {
 *     std::cout << "Compilation successful!" << std::endl;
 * }
 * @endcode
 */

namespace sivert {

/// Initialize the Sivert compiler library
SIVERT_API bool initialize();

/// Shutdown the Sivert compiler library
SIVERT_API void shutdown();

/// Check if the library is initialized
SIVERT_API bool is_initialized();

/// Get full version information
SIVERT_API VersionInfo get_version_info();

/// Get version string (e.g., "0.1.0")
SIVERT_API std::string get_version_string();

/// Get build information
SIVERT_API std::string get_build_info();

/// Compile a single file (convenience function)
SIVERT_API CompilationResult
compile(const std::string& filename,
        const CompilerOptions& options = CompilerOptions());

/// Compile source string (convenience function)
SIVERT_API CompilationResult compile_string(
    const std::string& source, const std::string& filename = "<string>",
    const CompilerOptions& options = CompilerOptions());

}  // namespace sivert

/**
 * Usage Examples:
 * 
 * 1. Simple compilation:
 *    auto result = sivert::compile("main.sv");
 * 
 * 2. With options:
 *    sivert::CompilerOptions opts;
 *    opts.optimization_level = sivert::OptimizationLevel::Aggressive;
 *    auto result = sivert::compile("main.sv", opts);
 * 
 * 3. Using the Compiler class:
 *    sivert::Compiler compiler;
 *    compiler.set_options(opts);
 *    auto result = compiler.compile_file("main.sv");
 * 
 * 4. Lexer only:
 *    auto tokens = sivert::LexerAPI::tokenize(source);
 * 
 * 5. Parser only:
 *    auto ast = sivert::ParserAPI::parse_source(source);
 * 
 * 6. C API:
 *    SivertCompiler* c = sivert_compiler_create();
 *    SivertCompilationResult* r = sivert_compile_file(c, "main.sv");
 *    sivert_result_destroy(r);
 *    sivert_compiler_destroy(c);
 */
