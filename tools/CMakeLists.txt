# Development tools for Sivert Compiler:
#   sivlsp - language server protocol server
#   sivfmt - code formatter
#   sivpm  - package manager
#   sivdb  - debugger
#
# The tools share sivert_core (parsing/semantics) and nlohmann_json.

# Sources
file(GLOB_RECURSE SIVLSP_SOURCES CONFIGURE_DEPENDS "sivlsp/*.cpp")
file(GLOB_RECURSE SIVFMT_SOURCES CONFIGURE_DEPENDS "sivfmt/*.cpp")
file(GLOB_RECURSE SIVPM_SOURCES CONFIGURE_DEPENDS "sivpm/*.cpp")
file(GLOB_RECURSE SIVDB_SOURCES CONFIGURE_DEPENDS "sivdb/*.cpp")

# LSP Server
add_executable(sivlsp ${SIVLSP_SOURCES})
target_link_libraries(sivlsp PRIVATE sivert_core nlohmann_json::nlohmann_json)
target_include_directories(sivlsp PRIVATE ${CMAKE_SOURCE_DIR}/src)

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

# Install all tools
install(TARGETS sivlsp sivfmt sivpm sivdb DESTINATION ${CMAKE_INSTALL_BINDIR})

# Aggregate target for "build everything" workflows
add_custom_target(tools ALL DEPENDS sivlsp sivfmt sivpm sivdb)

if(WIN32)
    set_target_properties(sivlsp sivfmt sivpm sivdb PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()