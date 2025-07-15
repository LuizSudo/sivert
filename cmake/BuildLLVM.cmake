# Build LLVM from source using FetchContent
# This module downloads and compiles LLVM from release/21.x branch

include(FetchContent)

set(LLVM_VERSION "21.x" CACHE STRING "LLVM version to build")
set(LLVM_GIT_BRANCH "release/21.x" CACHE STRING "LLVM git branch")
set(LLVM_ENABLE_PROJECTS "clang" CACHE STRING "LLVM projects to enable")
set(LLVM_BUILD_TYPE "${CMAKE_BUILD_TYPE}" CACHE STRING "LLVM build type")

# LLVM source and build directories
set(LLVM_SOURCE_DIR "${CMAKE_BINARY_DIR}/external/llvm-project")
set(LLVM_BUILD_DIR "${CMAKE_BINARY_DIR}/external/llvm-build")
set(LLVM_INSTALL_DIR "${CMAKE_BINARY_DIR}/external/llvm-install")

# Platform-specific settings
if(WIN32)
    set(LLVM_CMAKE_GENERATOR "Ninja")
    set(LLVM_ENABLE_ZLIB OFF)
    set(LLVM_ENABLE_ZSTD OFF)
else()
    set(LLVM_CMAKE_GENERATOR "${CMAKE_GENERATOR}")
    set(LLVM_ENABLE_ZLIB ON)
    set(LLVM_ENABLE_ZSTD ON)
endif()

# Determine number of parallel jobs
include(ProcessorCount)
ProcessorCount(N)
if(NOT N EQUAL 0)
    set(LLVM_BUILD_JOBS ${N})
else()
    set(LLVM_BUILD_JOBS 4)
endif()

message(STATUS "========================================")
message(STATUS "LLVM Build Configuration")
message(STATUS "========================================")
message(STATUS "Version:        ${LLVM_VERSION}")
message(STATUS "Source dir:     ${LLVM_SOURCE_DIR}")
message(STATUS "Build dir:      ${LLVM_BUILD_DIR}")
message(STATUS "Install dir:    ${LLVM_INSTALL_DIR}")
message(STATUS "Build type:     ${LLVM_BUILD_TYPE}")
message(STATUS "Parallel jobs:  ${LLVM_BUILD_JOBS}")
message(STATUS "Generator:      ${LLVM_CMAKE_GENERATOR}")
message(STATUS "========================================")

# LLVM build options - set as cache variables for FetchContent
set(CMAKE_INSTALL_PREFIX ${LLVM_INSTALL_DIR} CACHE PATH "" FORCE)

# Projects and targets
set(LLVM_ENABLE_PROJECTS "${LLVM_ENABLE_PROJECTS}" CACHE STRING "" FORCE)
set(LLVM_TARGETS_TO_BUILD "X86;ARM;AArch64;RISCV" CACHE STRING "" FORCE)

# Features
set(LLVM_ENABLE_RTTI ON CACHE BOOL "" FORCE)
set(LLVM_ENABLE_EH ON CACHE BOOL "" FORCE)
set(LLVM_ENABLE_ASSERTIONS ON CACHE BOOL "" FORCE)
set(LLVM_ENABLE_THREADS ON CACHE BOOL "" FORCE)
set(LLVM_ENABLE_PIC ON CACHE BOOL "" FORCE)

# Disable unnecessary features for faster build
set(LLVM_ENABLE_DOXYGEN OFF CACHE BOOL "" FORCE)
set(LLVM_ENABLE_SPHINX OFF CACHE BOOL "" FORCE)
set(LLVM_ENABLE_OCAMLDOC OFF CACHE BOOL "" FORCE)
set(LLVM_ENABLE_BINDINGS OFF CACHE BOOL "" FORCE)
set(LLVM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LLVM_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(LLVM_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LLVM_INCLUDE_TESTS OFF CACHE BOOL "" FORCE)
set(LLVM_INCLUDE_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(LLVM_INCLUDE_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LLVM_INCLUDE_DOCS OFF CACHE BOOL "" FORCE)

# Build optimizations
set(LLVM_OPTIMIZED_TABLEGEN ON CACHE BOOL "" FORCE)
if(NOT WIN32)
    set(LLVM_USE_SPLIT_DWARF ON CACHE BOOL "" FORCE)
endif()
set(LLVM_PARALLEL_LINK_JOBS 1 CACHE STRING "" FORCE)

# Compression libraries
set(LLVM_ENABLE_ZLIB ${LLVM_ENABLE_ZLIB} CACHE BOOL "" FORCE)
set(LLVM_ENABLE_ZSTD ${LLVM_ENABLE_ZSTD} CACHE BOOL "" FORCE)

# Fetch LLVM using FetchContent
message(STATUS "Fetching LLVM from branch ${LLVM_GIT_BRANCH}...")
message(STATUS "This may take several minutes depending on your connection...")
message(STATUS "")

# Enable verbose output for FetchContent
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    llvm_project
    GIT_REPOSITORY https://github.com/llvm/llvm-project.git
    GIT_TAG ${LLVM_GIT_BRANCH}
    GIT_SHALLOW ON
    GIT_PROGRESS ON
    SOURCE_DIR ${LLVM_SOURCE_DIR}
    SOURCE_SUBDIR llvm
    # Show git clone output in real-time
    DOWNLOAD_NO_EXTRACT FALSE
    UPDATE_DISCONNECTED OFF
    LOG_DOWNLOAD OFF
    LOG_UPDATE OFF
    LOG_PATCH OFF
)

message(STATUS "Starting LLVM download...")
message(STATUS "Repository: https://github.com/llvm/llvm-project.git")
message(STATUS "Branch: ${LLVM_GIT_BRANCH}")
message(STATUS "")

# Make LLVM available (this will show git output)
FetchContent_MakeAvailable(llvm_project)

message(STATUS "")
message(STATUS "LLVM download complete!")

# Get FetchContent properties
FetchContent_GetProperties(llvm_project)
if(NOT llvm_project_POPULATED)
    message(FATAL_ERROR "LLVM FetchContent failed to populate")
endif()

# Export LLVM paths
set(LLVM_DIR "${llvm_project_BINARY_DIR}/lib/cmake/llvm" CACHE PATH "LLVM CMake directory" FORCE)
set(LLVM_ROOT "${llvm_project_SOURCE_DIR}" CACHE PATH "LLVM source root" FORCE)
set(LLVM_INCLUDE_DIRS "${llvm_project_SOURCE_DIR}/llvm/include;${llvm_project_BINARY_DIR}/include" CACHE PATH "LLVM include directories" FORCE)
set(LLVM_LIBRARY_DIRS "${llvm_project_BINARY_DIR}/lib" CACHE PATH "LLVM library directories" FORCE)
set(LLVM_TOOLS_BINARY_DIR "${llvm_project_BINARY_DIR}/bin" CACHE PATH "LLVM tools directory" FORCE)

message(STATUS "LLVM will be downloaded and built from source")
message(STATUS "This may take 30-60 minutes on first build")
message(STATUS "Subsequent builds will use the cached LLVM installation")
