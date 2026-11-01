# Development tools for Sivert Compiler:
#   sivlsp - language server protocol server
#   sivfmt - code formatter
#   sivpm  - package manager
#   sivdb  - debugger
#
# The tools share sivert_core (parsing/semantics) and nlohmann_json.

# Sources
file(GLOB_RECURSE SIVFMT_SOURCES CONFIGURE_DEPENDS "sivfmt/*.cpp")
file(GLOB_RECURSE SIVPM_SOURCES CONFIGURE_DEPENDS "sivpm/*.cpp")
file(GLOB_RECURSE SIVDB_SOURCES CONFIGURE_DEPENDS "sivdb/*.cpp")

# The current LSP implementation still targets an older AST API. Keep it
# available for work in progress, but do not include it in the stable default
# build until that implementation is migrated and covered by tests.
option(SIVERT_BUILD_EXPERIMENTAL_LSP "Build the experimental language server" OFF)
if(SIVERT_BUILD_EXPERIMENTAL_LSP)
    file(GLOB_RECURSE SIVLSP_SOURCES CONFIGURE_DEPENDS "sivlsp/*.cpp")
    add_executable(sivlsp ${SIVLSP_SOURCES})
    target_link_libraries(sivlsp PRIVATE sivert_core nlohmann_json::nlohmann_json)
    target_include_directories(sivlsp PRIVATE ${CMAKE_SOURCE_DIR}/src)
endif()

# Code Formatter
add_executable(sivfmt ${SIVFMT_SOURCES})
target_link_libraries(sivfmt PRIVATE sivert_core nlohmann_json::nlohmann_json)
target_include_directories(sivfmt PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Package Manager
add_executable(sivpm ${SIVPM_SOURCES})
target_link_libraries(sivpm PRIVATE sivert_core nlohmann_json::nlohmann_json)
target_include_directories(sivpm PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Debugger
add_executable(sivdb ${SIVDB_SOURCES})
target_link_libraries(sivdb PRIVATE sivert_core nlohmann_json::nlohmann_json)
target_include_directories(sivdb PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Package manager archive extraction and checksum support.
find_package(OpenSSL REQUIRED)
find_package(LibArchive REQUIRED)
target_link_libraries(sivpm PRIVATE OpenSSL::Crypto LibArchive::LibArchive)

# Install all tools
install(TARGETS sivfmt sivpm sivdb DESTINATION ${CMAKE_INSTALL_BINDIR})
if(SIVERT_BUILD_EXPERIMENTAL_LSP)
    install(TARGETS sivlsp DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

# Aggregate target for "build everything" workflows
add_custom_target(tools ALL DEPENDS sivfmt sivpm sivdb)
if(SIVERT_BUILD_EXPERIMENTAL_LSP)
    add_dependencies(tools sivlsp)
endif()

if(WIN32)
    set(SIVERT_TOOL_TARGETS sivfmt sivpm sivdb)
    if(SIVERT_BUILD_EXPERIMENTAL_LSP)
        list(APPEND SIVERT_TOOL_TARGETS sivlsp)
    endif()
    set_target_properties(${SIVERT_TOOL_TARGETS} PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
