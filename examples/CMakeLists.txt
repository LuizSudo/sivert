# Examples CMakeLists.txt for Sivert Compiler

# Examples are .sv files that will be compiled with the sivert compiler
# This CMakeLists.txt creates targets to compile examples

message(STATUS "Examples build enabled")

# Find all .sv example files
file(GLOB EXAMPLE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/*.sv")
list(LENGTH EXAMPLE_FILES EXAMPLE_FILE_COUNT)
message(STATUS "Found ${EXAMPLE_FILE_COUNT} example files")

# Create a custom target for building all examples
add_custom_target(build-examples ALL
    COMMENT "Building example programs"
)

# Add individual example targets
foreach(EXAMPLE_FILE ${EXAMPLE_FILES})
    get_filename_component(EXAMPLE_NAME ${EXAMPLE_FILE} NAME_WE)
    
    # Create output directory
    if(WIN32)
        set(EXAMPLE_OUTPUT "${CMAKE_BINARY_DIR}/examples/${EXAMPLE_NAME}.exe")
    else()
        set(EXAMPLE_OUTPUT "${CMAKE_BINARY_DIR}/examples/${EXAMPLE_NAME}")
    endif()
    
    # Add custom command to compile example
    add_custom_command(
        OUTPUT ${EXAMPLE_OUTPUT}
        COMMAND $<TARGET_FILE:sivert> ${EXAMPLE_FILE} -o ${EXAMPLE_OUTPUT}
        DEPENDS sivert ${EXAMPLE_FILE}
        COMMENT "Compiling example: ${EXAMPLE_NAME}"
        VERBATIM
    )
    
    # Add to build-examples target
    add_custom_target(example-${EXAMPLE_NAME}
        DEPENDS ${EXAMPLE_OUTPUT}
    )
    
    add_dependencies(build-examples example-${EXAMPLE_NAME})
endforeach()
