# Find LLVM from system
# This module searches for LLVM 21.x in the system
# LLVM must be pre-installed (building from source is too slow)

set(LLVM_REQUIRED_VERSION_MAJOR 21)

# Function to check if LLVM is usable
function(check_llvm_usable result_var)
    if(NOT LLVM_FOUND)
        set(${result_var} FALSE PARENT_SCOPE)
        return()
    endif()
    
    # Check version (only major version)
    if(LLVM_VERSION_MAJOR LESS LLVM_REQUIRED_VERSION_MAJOR)
        message(STATUS "Found LLVM ${LLVM_VERSION} but need ${LLVM_REQUIRED_VERSION_MAJOR}.x")
        set(${result_var} FALSE PARENT_SCOPE)
        return()
    endif()
    
    # Check if basic LLVM variables are set
    if(NOT LLVM_INCLUDE_DIRS OR NOT LLVM_LIBRARY_DIRS)
        message(STATUS "LLVM found but missing include/library directories")
        set(${result_var} FALSE PARENT_SCOPE)
        return()
    endif()
    
    set(${result_var} TRUE PARENT_SCOPE)
endfunction()

# Search for system LLVM
message(STATUS "========================================")
message(STATUS "Searching for system LLVM ${LLVM_REQUIRED_VERSION_MAJOR}.x or later")
message(STATUS "========================================")

# Find LLVM without strict version check
find_package(LLVM CONFIG REQUIRED)

if(LLVM_FOUND)
    check_llvm_usable(LLVM_USABLE)
    
    if(LLVM_USABLE)
        message(STATUS "✅ Found LLVM ${LLVM_VERSION}")
        message(STATUS "  LLVM DIR: ${LLVM_DIR}")
        message(STATUS "  LLVM Include: ${LLVM_INCLUDE_DIRS}")
        message(STATUS "  LLVM Libraries: ${LLVM_LIBRARY_DIRS}")
        message(STATUS "========================================")
        
        set(SIVERT_USING_SYSTEM_LLVM TRUE CACHE INTERNAL "Using system LLVM")
        return()
    else()
        message(FATAL_ERROR "System LLVM found but missing required components")
    endif()
else()
    message(FATAL_ERROR 
        "LLVM ${LLVM_REQUIRED_VERSION_MAJOR}.x or later not found!\n"
        "\n"
        "Please install LLVM 21:\n"
        "  Ubuntu/Debian: sudo apt install llvm-21 llvm-21-dev\n"
        "  Fedora/RHEL:   sudo dnf install llvm llvm-devel\n"
        "  Arch Linux:    sudo pacman -S llvm\n"
        "  macOS:         brew install llvm@21\n"
        "  Windows:       Download from https://github.com/llvm/llvm-project/releases\n"
    )
endif()

# Verify we have LLVM 21 or later
if(LLVM_VERSION_MAJOR LESS LLVM_REQUIRED_VERSION_MAJOR)
    message(FATAL_ERROR 
        "Found LLVM ${LLVM_VERSION} but need ${LLVM_REQUIRED_VERSION_MAJOR}.x or later\n"
        "Please install LLVM 21"
    )
endif()
