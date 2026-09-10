# Tests CMakeLists.txt for Sivert Compiler

# Find GoogleTest. When no system gtest is available (fresh vcpkg/apt installs,
# CI containers), fall back to a pinned FetchContent download so that ctest
# works out of the box on Windows, macOS and Linux.
find_package(GTest QUIET)

if(NOT GTest_FOUND)
    message(STATUS "GoogleTest not found - fetching pinned googletest v1.16.0")
    include(FetchContent)
    set(gtest_force_shared_crt ON CACHE BOOL "Build gtest with the shared MSVC CRT" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "Disable gmock" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "Do not install googletest" FORCE)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.16.0
    )
    FetchContent_MakeAvailable(googletest)
    set(GTest_FOUND TRUE)
endif()

message(STATUS "Building tests")

include_directories(${GTEST_INCLUDE_DIRS})
include_directories(${CMAKE_SOURCE_DIR}/src)

# Unit tests
set(UNIT_TEST_SOURCES
    unit/lexer_test.cpp
    unit/parser_test.cpp
    unit/semantic_analyzer_test.cpp
    unit/type_checker_test.cpp
    unit/ownership_analyzer_test.cpp
    unit/borrow_checker_test.cpp
    unit/memory_safety_comprehensive_test.cpp
    unit/type_system_advanced_test.cpp
    unit/example_programs_test.cpp
    unit/robustness_fuzz_test.cpp
    unit/extern_ffi_test.cpp
)

# Integration tests
set(INTEGRATION_TEST_SOURCES
    integration/hello_world_test.cpp
    integration/end_to_end_compilation_test.cpp
)

# Cross-platform tests
set(CROSS_PLATFORM_TEST_SOURCES
    cross_platform/platform_tests.cpp
)

# Create test executable
add_executable(sivert_tests
    ${UNIT_TEST_SOURCES}
    ${INTEGRATION_TEST_SOURCES}
    ${CROSS_PLATFORM_TEST_SOURCES}
)

target_link_libraries(sivert_tests
    PRIVATE
    sivert_core
    GTest::gtest
    GTest::gtest_main
    ${CMAKE_THREAD_LIBS_INIT}
)

target_compile_definitions(sivert_tests
    PRIVATE
    EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
)

# Enable testing
enable_testing()

# Add tests
add_test(NAME LexerTests COMMAND sivert_tests --gtest_filter=LexerTest.*)
add_test(NAME ParserTests COMMAND sivert_tests --gtest_filter=ParserTest.*)
add_test(NAME SemanticAnalyzerTests COMMAND sivert_tests --gtest_filter=SemanticAnalyzerTest.*)
add_test(NAME TypeCheckerTests COMMAND sivert_tests --gtest_filter=TypeCheckerTest.*)
add_test(NAME OwnershipAnalyzerTests COMMAND sivert_tests --gtest_filter=OwnershipAnalyzerTest.*)
add_test(NAME BorrowCheckerTests COMMAND sivert_tests --gtest_filter=BorrowCheckerTest.*)
add_test(NAME MemorySafetyComprehensiveTests COMMAND sivert_tests --gtest_filter=MemorySafetyComprehensiveTest.*)
add_test(NAME TypeSystemAdvancedTests COMMAND sivert_tests --gtest_filter=TypeSystemAdvancedTest.*)
add_test(NAME EndToEndCompilationTests COMMAND sivert_tests --gtest_filter=EndToEndCompilationTest.*)
add_test(NAME CrossPlatformTests COMMAND sivert_tests --gtest_filter=CrossPlatformTest.*:ArchitectureTest.*:PerformanceInfrastructureTest.*)
add_test(NAME ExampleProgramsTests COMMAND sivert_tests --gtest_filter=ExampleProgramsTest.*)
add_test(NAME RobustnessFuzzTests COMMAND sivert_tests --gtest_filter=RobustnessFuzzTest.*)
add_test(NAME ExternFfiTests COMMAND sivert_tests --gtest_filter=ExternFfiTest.*)
add_test(NAME IntegrationTests COMMAND sivert_tests --gtest_filter=IntegrationTest.*)

# Custom target for running tests
add_custom_target(run_tests
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    DEPENDS sivert_tests
    COMMENT "Running Sivert test suite"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

message(STATUS "Test targets created: sivert_tests, run_tests")