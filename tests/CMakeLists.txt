# Tests CMakeLists.txt for Sivert Compiler

# Find GoogleTest
find_package(GTest QUIET)

if(GTest_FOUND)
    message(STATUS "GoogleTest found - building tests")
    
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
    )
    
    # Integration tests
    set(INTEGRATION_TEST_SOURCES
        integration/hello_world_test.cpp
    )
    
    # Create test executable
    add_executable(sivert_tests
        ${UNIT_TEST_SOURCES}
        ${INTEGRATION_TEST_SOURCES}
    )
    
    target_link_libraries(sivert_tests
        PRIVATE
        sivert_core
        GTest::gtest
        GTest::gtest_main
        ${CMAKE_THREAD_LIBS_INIT}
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
    add_test(NAME IntegrationTests COMMAND sivert_tests --gtest_filter=IntegrationTest.*)
    
    # Custom target for running tests
    add_custom_target(run_tests
        COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
        DEPENDS sivert_tests
        COMMENT "Running Sivert test suite"
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    )
    
    message(STATUS "Test targets created: sivert_tests, run_tests")
else()
    message(WARNING "GoogleTest not found - tests will not be built")
    message(STATUS "To install GoogleTest:")
    message(STATUS "  - vcpkg: vcpkg install gtest")
    message(STATUS "  - Or download from: https://github.com/google/googletest")
endif()
