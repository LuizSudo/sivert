cmake_minimum_required(VERSION 3.20)
project(Sivert 
    VERSION 0.1.0
    DESCRIPTION "A modern systems programming language with memory safety"
    HOMEPAGE_URL "https://github.com/LuizSudo/sivert"
    LANGUAGES C CXX
)

# Project metadata
set(SIVERT_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(SIVERT_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(SIVERT_VERSION_PATCH ${PROJECT_VERSION_PATCH})
set(SIVERT_VERSION_STRING "${PROJECT_VERSION}")

# Get git commit hash
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_COMMIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
endif()
if(NOT GIT_COMMIT_HASH)
    set(GIT_COMMIT_HASH "unknown")
endif()

# Build date
string(TIMESTAMP BUILD_TIMESTAMP "%Y-%m-%d %H:%M:%S UTC" UTC)

# C++ Standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for IDEs and tools
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Set default build type
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose the type of build" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

# =============================================================================
# OPTIONS
# =============================================================================

# Build options
option(SIVERT_BUILD_TESTS "Build test suite" ON)
option(SIVERT_BUILD_TOOLS "Build additional tools" ON)
option(SIVERT_BUILD_EXAMPLES "Build example programs" ON)
option(SIVERT_BUILD_BENCHMARKS "Build benchmarks" ON)
option(SIVERT_BUILD_DOCS "Build documentation with Doxygen" OFF)
option(SIVERT_BUILD_SHARED_LIBS "Build shared libraries instead of static" OFF)

# Install LLVM 21 before building: pacman -S llvm

# Features
option(SIVERT_ENABLE_LTO "Enable Link-Time Optimization" OFF)
option(SIVERT_ENABLE_CCACHE "Enable ccache for faster rebuilds" ON)
option(SIVERT_ENABLE_PCH "Enable precompiled headers" ON)

# Sanitizers and analysis
option(SIVERT_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(SIVERT_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(SIVERT_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(SIVERT_ENABLE_MSAN "Enable MemorySanitizer" OFF)
option(SIVERT_ENABLE_COVERAGE "Enable code coverage" OFF)
option(SIVERT_ENABLE_PROFILING "Enable profiling with gprof" OFF)

# Installation options
option(SIVERT_INSTALL_STDLIB "Install standard library" ON)
option(SIVERT_INSTALL_EXAMPLES "Install example programs" ON)

# Advanced options
option(SIVERT_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(SIVERT_ENABLE_INTERPROCEDURAL_OPTIMIZATION "Enable IPO/LTO" OFF)

# =============================================================================
# DEPENDENCIES
# =============================================================================

# Prepend /tmp to module path so our stub finders for ZLIB/zstd are found first
list(PREPEND CMAKE_MODULE_PATH "/tmp")

# Find system LLVM 21
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(FindOrBuildLLVM)

# LLVM is now found (or CMake would have errored)
message(STATUS "")
message(STATUS "Using LLVM ${LLVM_PACKAGE_VERSION} from system")
message(STATUS "  Config: ${LLVM_DIR}")
message(STATUS "  Include: ${LLVM_INCLUDE_DIRS}")
message(STATUS "  Libraries: ${LLVM_LIBRARY_DIRS}")
message(STATUS "  Tools: ${LLVM_TOOLS_BINARY_DIR}")
message(STATUS "")

# Verify LLVM version
if(LLVM_VERSION_MAJOR LESS 21)
    message(FATAL_ERROR "LLVM version 21 or later required, found ${LLVM_VERSION}")
endif()

# Include LLVM directories and definitions
include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND ${LLVM_DEFINITIONS})
add_definitions(${LLVM_DEFINITIONS_LIST})
link_directories(${LLVM_LIBRARY_DIRS})

# LLVM libraries needed for compiler
# Map the LLVM components we need to concrete library names
llvm_map_components_to_libnames(llvm_libs
  Core
  Support
  IRPrinter
  IRReader
  Target
  TargetParser
  Passes
  Analysis
  TransformUtils
  ScalarOpts
  InstCombine
 ipo
  MC
  BitReader
  BitWriter
  Linker
  ExecutionEngine
  JITLink
  RuntimeDyld
  Object
  OrcJIT
  native
  AArch64CodeGen AArch64AsmParser AArch64Desc AArch64Disassembler AArch64Info
  AMDGPUCodeGen AMDGPUAsmParser AMDGPUDesc AMDGPUDisassembler AMDGPUInfo
  ARMCodeGen ARMAsmParser ARMDesc ARMDisassembler ARMInfo
  AVRCodeGen AVRAsmParser AVRDesc AVRDisassembler AVRInfo
  BPFCodeGen BPFAsmParser BPFDesc BPFDisassembler BPFInfo
  HexagonCodeGen HexagonAsmParser HexagonDesc HexagonDisassembler HexagonInfo
  LanaiCodeGen LanaiAsmParser LanaiDesc LanaiDisassembler LanaiInfo
  LoongArchCodeGen LoongArchAsmParser LoongArchDesc LoongArchDisassembler LoongArchInfo
  MipsCodeGen MipsAsmParser MipsDesc MipsDisassembler MipsInfo
  MSP430CodeGen MSP430AsmParser MSP430Desc MSP430Disassembler MSP430Info
  NVPTXCodeGen NVPTXDesc NVPTXInfo
  PowerPCCodeGen PowerPCAsmParser PowerPCDesc PowerPCDisassembler PowerPCInfo
  RISCVCodeGen RISCVAsmParser RISCVDesc RISCVDisassembler RISCVInfo
  SparcCodeGen SparcAsmParser SparcDesc SparcDisassembler SparcInfo
  SystemZCodeGen SystemZAsmParser SystemZDesc SystemZDisassembler SystemZInfo
  VECodeGen VEAsmParser VEDesc VEDisassembler VEInfo
  WebAssemblyCodeGen WebAssemblyAsmParser WebAssemblyDesc WebAssemblyDisassembler WebAssemblyInfo
  SPIRVCodeGen SPIRVDesc SPIRVInfo SPIRVAnalysis
  X86CodeGen X86AsmParser X86Desc X86Disassembler X86Info
  XCoreCodeGen XCoreDesc XCoreDisassembler XCoreInfo
)

message(STATUS "LLVM libraries: ${llvm_libs}")

option(SIVERT_ENABLE_LLD_LINKER "Enable embedded LLD linker for executable emission" ON)

set(SIVERT_HAS_LLD FALSE)
set(SIVERT_LLD_LIBS "")

if(SIVERT_ENABLE_LLD_LINKER)
    include(CheckIncludeFileCXX)
    check_include_file_cxx("lld/Common/Driver.h" SIVERT_LLD_HEADER_FOUND)

    if(SIVERT_LLD_HEADER_FOUND)
        find_package(LLD CONFIG QUIET)

        if(LLD_FOUND)
            set(SIVERT_LLD_LIBS lldCommon lldELF lldCOFF lldMachO)
            set(SIVERT_HAS_LLD TRUE)
        else()
            find_library(SIVERT_LLD_COMMON_LIB NAMES lldCommon HINTS ${LLVM_LIBRARY_DIRS})
            find_library(SIVERT_LLD_ELF_LIB NAMES lldELF HINTS ${LLVM_LIBRARY_DIRS})
            find_library(SIVERT_LLD_COFF_LIB NAMES lldCOFF HINTS ${LLVM_LIBRARY_DIRS})
            find_library(SIVERT_LLD_MACHO_LIB NAMES lldMachO HINTS ${LLVM_LIBRARY_DIRS})

            if(SIVERT_LLD_COMMON_LIB AND SIVERT_LLD_ELF_LIB AND SIVERT_LLD_COFF_LIB AND SIVERT_LLD_MACHO_LIB)
                set(SIVERT_LLD_LIBS ${SIVERT_LLD_COMMON_LIB} ${SIVERT_LLD_ELF_LIB} ${SIVERT_LLD_COFF_LIB} ${SIVERT_LLD_MACHO_LIB})
                set(SIVERT_HAS_LLD TRUE)
            endif()
        endif()
    endif()
endif()

if(SIVERT_HAS_LLD)
    message(STATUS "LLD: enabled")
else()
    message(STATUS "LLD: disabled")
endif()

# Find Threads (required for tests)
find_package(Threads REQUIRED)

# =============================================================================
# FETCHCONTENT FOR DEPENDENCIES
# =============================================================================

include(FetchContent)

# Show download progress
set(FETCHCONTENT_QUIET OFF)

# nlohmann_json - Header-only JSON library
# Used by: LSP server, formatter, package manager, debugger, tests
message(STATUS "")
message(STATUS "========================================")
message(STATUS "Downloading nlohmann_json v3.12.0...")
message(STATUS "========================================")

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0  # Latest stable version
    GIT_SHALLOW    TRUE     # Only download latest commit
    GIT_PROGRESS   TRUE     # Show git clone progress
)

# Don't build tests/benchmarks for nlohmann_json
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")

FetchContent_MakeAvailable(nlohmann_json)

message(STATUS "")
message(STATUS "✅ nlohmann_json downloaded and configured successfully")
message(STATUS "")

# =============================================================================
# CCACHE SUPPORT
# =============================================================================

if(SIVERT_ENABLE_CCACHE)
    find_program(CCACHE_PROGRAM ccache)
    if(CCACHE_PROGRAM)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
        message(STATUS "ccache found: ${CCACHE_PROGRAM}")
    else()
        message(STATUS "ccache not found")
    endif()
endif()

# =============================================================================
# PROJECT INCLUDE DIRECTORIES
# =============================================================================

include_directories(
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/include
)

# Configure version header
configure_file(
    "${CMAKE_SOURCE_DIR}/include/sivert/version.hpp.in"
    "${CMAKE_BINARY_DIR}/include/sivert/version.hpp"
    @ONLY
)

# =============================================================================
# COMPILER FLAGS
# =============================================================================

if(MSVC)
    # Windows-specific flags
    add_compile_options(
        /W4                 # Warning level 4
        /WX-                # Warnings not as errors (too strict with LLVM)
        /permissive-        # Standards conformance
        /Zc:__cplusplus     # Enable correct __cplusplus macro
        /EHsc               # Exception handling model
        /MP                 # Multi-processor compilation
        /bigobj             # Large object files
    )
    
    # Disable specific warnings from LLVM headers
    add_compile_options(
        /wd4244  # Conversion warnings
        /wd4267  # Size_t conversion
        /wd4141  # Inline modifier
        /wd4146  # Unary minus on unsigned
        /wd4291  # No matching delete
        /wd4624  # Destructor implicitly deleted
    )
    
    # Release optimizations
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 /Ob2 /DNDEBUG")
    
    # Debug flags
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /Od /Zi /DDEBUG")
    
    # Link flags
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /STACK:10000000")
    
else()
    # Unix-like (Linux, macOS, MinGW) flags
    add_compile_options(
        -Wall
        -Wextra
        -Wpedantic
        -Wno-unused-parameter
        -Wno-missing-field-initializers
    )
    
    # Release optimizations
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DNDEBUG")
    
    # Debug flags
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG")
endif()

# Warnings as errors
if(SIVERT_WARNINGS_AS_ERRORS)
    if(MSVC)
        add_compile_options(/WX)
    else()
        add_compile_options(-Werror)
    endif()
endif()

# =============================================================================
# SANITIZERS AND ANALYSIS TOOLS
# =============================================================================

if(NOT MSVC)
    if(SIVERT_ENABLE_ASAN)
        message(STATUS "AddressSanitizer enabled")
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address)
    endif()
    
    if(SIVERT_ENABLE_UBSAN)
        message(STATUS "UndefinedBehaviorSanitizer enabled")
        add_compile_options(-fsanitize=undefined)
        add_link_options(-fsanitize=undefined)
    endif()
    
    if(SIVERT_ENABLE_TSAN)
        message(STATUS "ThreadSanitizer enabled")
        add_compile_options(-fsanitize=thread -g)
        add_link_options(-fsanitize=thread)
    endif()
    
    if(SIVERT_ENABLE_MSAN)
        message(STATUS "MemorySanitizer enabled")
        add_compile_options(-fsanitize=memory -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=memory)
    endif()
    
    if(SIVERT_ENABLE_COVERAGE)
        message(STATUS "Code coverage enabled")
        add_compile_options(--coverage -O0 -g)
        add_link_options(--coverage)
    endif()
    
    if(SIVERT_ENABLE_PROFILING)
        message(STATUS "Profiling enabled (gprof)")
        add_compile_options(-pg)
        add_link_options(-pg)
    endif()
endif()

# =============================================================================
# SOURCE FILES
# =============================================================================

# Core library source files
file(GLOB_RECURSE SIVERT_CORE_SOURCES
    "src/lexer/*.cpp"
    "src/parser/*.cpp"
    "src/semantic/*.cpp"
    "src/memory/*.cpp"
    "src/codegen/*.cpp"
    "src/runtime/*.cpp"
    "src/utils/*.cpp"
)

file(GLOB_RECURSE SIVERT_RUNTIME_SOURCES
    "src/runtime/*.cpp"
)

# Remove main.cpp and test files from library sources
list(FILTER SIVERT_CORE_SOURCES EXCLUDE REGEX ".*main\.cpp$")
list(FILTER SIVERT_CORE_SOURCES EXCLUDE REGEX ".*_test\.cpp$")
list(FILTER SIVERT_CORE_SOURCES EXCLUDE REGEX "src/runtime/.*\\.cpp$")

add_library(sivert_runtime STATIC ${SIVERT_RUNTIME_SOURCES})

target_include_directories(sivert_runtime
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

target_compile_features(sivert_runtime PUBLIC cxx_std_23)

if(WIN32)
    target_link_libraries(sivert_runtime PUBLIC ws2_32)
endif()

# Core library (static or shared based on option)
if(SIVERT_BUILD_SHARED_LIBS)
    add_library(sivert_core SHARED ${SIVERT_CORE_SOURCES})
    set_target_properties(sivert_core PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
    )
else()
    add_library(sivert_core STATIC ${SIVERT_CORE_SOURCES})
endif()

target_include_directories(sivert_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(sivert_core PUBLIC ${llvm_libs})
target_link_libraries(sivert_core PUBLIC sivert_runtime)
target_compile_features(sivert_core PUBLIC cxx_std_23)

add_dependencies(sivert_core sivert_runtime)

# Set library properties
set_target_properties(sivert_core PROPERTIES
    OUTPUT_NAME "sivert_core"
    POSITION_INDEPENDENT_CODE ON
)

# Precompiled headers
if(SIVERT_ENABLE_PCH)
    target_precompile_headers(sivert_core PRIVATE
        <memory>
        <vector>
        <string>
        <unordered_map>
        <optional>
        <variant>
        <llvm/IR/Module.h>
        <llvm/IR/IRBuilder.h>
    )
endif()

# CLI source files
file(GLOB SIVERT_CLI_SOURCES "src/cli/*.cpp")

# =============================================================================
# MAIN EXECUTABLE (Compiler + REPL in single binary)
# =============================================================================

# Main executable: sivert (compiler + REPL)
add_executable(sivert
    src/main.cpp
    ${SIVERT_CLI_SOURCES}
)

target_link_libraries(sivert PRIVATE sivert_core ${llvm_libs})

if(SIVERT_HAS_LLD)
    target_compile_definitions(sivert PRIVATE SIVERT_HAS_LLD)
    target_link_libraries(sivert PRIVATE ${SIVERT_LLD_LIBS})
endif()

# =============================================================================
# TOOLING (Future implementation)
# =============================================================================

# When tools are implemented, they will be built as separate executables:
# - sivert-fmt: Code formatter
# - sivert-pkg: Package manager
# - sivert-lsp: Language Server Protocol
# - sivert-doc: Documentation generator
#
# Example structure:
# if(SIVERT_BUILD_TOOLS)
#     if(EXISTS "${CMAKE_SOURCE_DIR}/tools/formatter")
#        add_executable(sivert-fmt tools/formatter/main.cpp)
#        target_link_libraries(sivert-fmt PRIVATE sivert_core)
#        install(TARGETS sivert-fmt DESTINATION bin)
#     endif()

# Add development tools
if(SIVERT_BUILD_TOOLS)
    # LSP Server
    file(GLOB_RECURSE LSP_SOURCES "tools/sivlsp/*.cpp")
    add_executable(sivlsp ${LSP_SOURCES})
    target_link_libraries(sivlsp PRIVATE sivert_core nlohmann_json::nlohmann_json)
    target_include_directories(sivlsp PRIVATE ${CMAKE_SOURCE_DIR}/src)
    
    # Code Formatter
    file(GLOB_RECURSE FORMATTER_SOURCES "tools/sivfmt/*.cpp")
    add_executable(sivfmt ${FORMATTER_SOURCES})
    target_link_libraries(sivfmt PRIVATE sivert_core nlohmann_json::nlohmann_json)
    target_include_directories(sivfmt PRIVATE ${CMAKE_SOURCE_DIR}/src)
    
    # Package Manager
    file(GLOB_RECURSE PACKAGE_MANAGER_SOURCES "tools/sivpm/*.cpp")
    add_executable(sivpm ${PACKAGE_MANAGER_SOURCES})
    target_link_libraries(sivpm PRIVATE sivert_core nlohmann_json::nlohmann_json)
    target_include_directories(sivpm PRIVATE ${CMAKE_SOURCE_DIR}/src)
    
    # Debugger
    file(GLOB_RECURSE DEBUGGER_SOURCES "tools/sivdb/*.cpp")
    add_executable(sivdb ${DEBUGGER_SOURCES})
    target_link_libraries(sivdb PRIVATE sivert_core nlohmann_json::nlohmann_json)
    target_include_directories(sivdb PRIVATE ${CMAKE_SOURCE_DIR}/src)
    
    # Install all tools
    install(TARGETS sivlsp sivfmt sivpm sivdb DESTINATION bin)
    
    # Create tool aliases
    add_custom_target(tools ALL DEPENDS sivlsp sivfmt sivpm sivdb)
    
    # Tool-specific configurations
    if(WIN32)
        # Windows-specific configurations
        set_target_properties(sivlsp sivfmt sivpm sivdb PROPERTIES
            WIN32_EXECUTABLE TRUE
        )
    endif()
endif()

# Test configuration is handled by tests/CMakeLists.txt
# (Duplicate configuration removed to avoid target redefinition)
#     endif()
# endif()

# Link-Time Optimization / Interprocedural Optimization
if(SIVERT_ENABLE_LTO OR SIVERT_ENABLE_INTERPROCEDURAL_OPTIMIZATION)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT lto_supported OUTPUT lto_error)
    if(lto_supported)
        set_property(TARGET sivert PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
        set_property(TARGET sivert_core PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
        message(STATUS "Link-Time Optimization (IPO/LTO) enabled")
    else()
        message(WARNING "LTO/IPO not supported: ${lto_error}")
    endif()
endif()

# Strip symbols in release builds
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT MSVC)
    add_custom_command(TARGET sivert POST_BUILD
        COMMAND ${CMAKE_STRIP} --strip-unneeded $<TARGET_FILE:sivert>
        COMMENT "Stripping symbols from sivert executable"
    )
endif()

# =============================================================================
# EXAMPLES
# =============================================================================

if(SIVERT_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# =============================================================================
# BENCHMARKS
# =============================================================================

if(SIVERT_BUILD_BENCHMARKS)
    message(STATUS "Benchmarks enabled (run with: ./benchmarks/run_benchmarks.sh)")
    # Benchmarks are .sv files, not compiled here
endif()

# =============================================================================
# DOCUMENTATION
# =============================================================================

if(SIVERT_BUILD_DOCS)
    find_package(Doxygen)
    if(DOXYGEN_FOUND)
        set(DOXYGEN_IN ${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile.in)
        set(DOXYGEN_OUT ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile)
        
        configure_file(${DOXYGEN_IN} ${DOXYGEN_OUT} @ONLY)
        
        add_custom_target(docs
            COMMAND ${DOXYGEN_EXECUTABLE} ${DOXYGEN_OUT}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            COMMENT "Generating API documentation with Doxygen"
            VERBATIM
        )
        
        message(STATUS "Documentation target added: make docs")
    else()
        message(WARNING "Doxygen not found - documentation will not be built")
    endif()
endif()

# =============================================================================
# INSTALLATION
# =============================================================================

include(GNUInstallDirs)

# Install executable
install(TARGETS sivert
    EXPORT SivertTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

# Install core libraries
install(TARGETS sivert_core sivert_runtime
    EXPORT SivertTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Install public headers
install(DIRECTORY include/sivert
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.hpp"
)

# Install generated version header
install(FILES "${CMAKE_BINARY_DIR}/include/sivert/version.hpp"
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/sivert
)

# Install standard library
if(SIVERT_INSTALL_STDLIB)
    install(DIRECTORY stdlib/
        DESTINATION ${CMAKE_INSTALL_DATADIR}/sivert/stdlib
        FILES_MATCHING PATTERN "*.sv"
    )
endif()

# Install examples
if(SIVERT_INSTALL_EXAMPLES)
    install(DIRECTORY examples/
        DESTINATION ${CMAKE_INSTALL_DATADIR}/sivert/examples
        FILES_MATCHING PATTERN "*.sv"
    )
endif()

# Install documentation
install(FILES README.md LICENSE
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

# Install CMake package configuration
install(EXPORT SivertTargets
    FILE SivertTargets.cmake
    NAMESPACE Sivert::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Sivert
)

# Create and install package config file
include(CMakePackageConfigHelpers)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/SivertConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/SivertConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Sivert
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/SivertConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/SivertConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/SivertConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Sivert
)

# Tests subdirectory
if(SIVERT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Tools subdirectory
if(SIVERT_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

# =============================================================================
# CPACK CONFIGURATION (for packaging)
# =============================================================================

include(CPack)

set(CPACK_PACKAGE_NAME "sivert")
set(CPACK_PACKAGE_VENDOR "Sivert Project")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH ${PROJECT_VERSION_PATCH})
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Sivert ${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")

# Platform-specific package generators
if(WIN32)
    set(CPACK_GENERATOR "ZIP;NSIS")
elseif(APPLE)
    set(CPACK_GENERATOR "TGZ;DragNDrop")
else()
    set(CPACK_GENERATOR "TGZ;DEB;RPM")
    
    # DEB package settings
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Sivert Developers")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "llvm-21 | llvm-21-dev")
    set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
    
    # RPM package settings
    set(CPACK_RPM_PACKAGE_LICENSE "MIT")
    set(CPACK_RPM_PACKAGE_GROUP "Development/Languages")
    set(CPACK_RPM_PACKAGE_REQUIRES "llvm >= 21.0")
endif()

# =============================================================================
# CUSTOM TARGETS
# =============================================================================

# Format code with clang-format
add_custom_target(format
    COMMAND ${CMAKE_SOURCE_DIR}/scripts/format.sh
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Formatting code with clang-format"
)

# Lint code with clang-tidy
add_custom_target(lint
    COMMAND ${CMAKE_SOURCE_DIR}/scripts/lint.sh
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Linting code with clang-tidy"
)

# Clean all build artifacts
add_custom_target(clean-all
    COMMAND ${CMAKE_SOURCE_DIR}/scripts/clean.sh
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Cleaning all build artifacts"
)

# =============================================================================
# CONFIGURATION SUMMARY
# =============================================================================

message(STATUS "")
message(STATUS "==========================================")
message(STATUS "  Sivert Compiler - Build Configuration")
message(STATUS "==========================================")
message(STATUS "")
message(STATUS "Project Information:")
message(STATUS "  Name:           ${PROJECT_NAME}")
message(STATUS "  Version:        ${PROJECT_VERSION}")
message(STATUS "  Description:    ${PROJECT_DESCRIPTION}")
message(STATUS "  Git commit:     ${GIT_COMMIT_HASH}")
message(STATUS "  Build date:     ${BUILD_TIMESTAMP}")
message(STATUS "")
message(STATUS "Build Configuration:")
message(STATUS "  Build type:     ${CMAKE_BUILD_TYPE}")
message(STATUS "  C++ Standard:   ${CMAKE_CXX_STANDARD}")
message(STATUS "  Compiler:       ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "")
message(STATUS "Dependencies:")
message(STATUS "  LLVM Version:   ${LLVM_PACKAGE_VERSION}")
message(STATUS "  LLVM Dir:       ${LLVM_DIR}")
message(STATUS "")
message(STATUS "Build Options:")
message(STATUS "  Tests:          ${SIVERT_BUILD_TESTS}")
message(STATUS "  Tools:          ${SIVERT_BUILD_TOOLS}")
message(STATUS "  Examples:       ${SIVERT_BUILD_EXAMPLES}")
message(STATUS "  Benchmarks:     ${SIVERT_BUILD_BENCHMARKS}")
message(STATUS "  Documentation:  ${SIVERT_BUILD_DOCS}")
message(STATUS "  Shared libs:    ${SIVERT_BUILD_SHARED_LIBS}")
message(STATUS "")
message(STATUS "Features:")
message(STATUS "  LTO/IPO:        ${SIVERT_ENABLE_LTO}")
message(STATUS "  ccache:         ${SIVERT_ENABLE_CCACHE}")
message(STATUS "  PCH:            ${SIVERT_ENABLE_PCH}")
message(STATUS "")
message(STATUS "Analysis Tools:")
message(STATUS "  ASAN:           ${SIVERT_ENABLE_ASAN}")
message(STATUS "  UBSAN:          ${SIVERT_ENABLE_UBSAN}")
message(STATUS "  TSAN:           ${SIVERT_ENABLE_TSAN}")
message(STATUS "  MSAN:           ${SIVERT_ENABLE_MSAN}")
message(STATUS "  Coverage:       ${SIVERT_ENABLE_COVERAGE}")
message(STATUS "  Profiling:      ${SIVERT_ENABLE_PROFILING}")
message(STATUS "")
message(STATUS "Install Options:")
message(STATUS "  Stdlib:         ${SIVERT_INSTALL_STDLIB}")
message(STATUS "  Examples:       ${SIVERT_INSTALL_EXAMPLES}")
message(STATUS "")
message(STATUS "==========================================")
message(STATUS "")
