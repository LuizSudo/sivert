# CMake Configuration Files

This directory contains CMake configuration files for the Sivert project.

## Files

### `SivertConfig.cmake.in`
Package configuration file template used by CMake to generate `SivertConfig.cmake`.
This file allows other projects to find and use Sivert as a dependency using `find_package(Sivert)`.

## Usage in Other Projects

```cmake
find_package(Sivert REQUIRED)

add_executable(myapp main.cpp)
target_link_libraries(myapp PRIVATE Sivert::sivert_core)
```

## Variables Provided

- `Sivert_VERSION` - Full version string
- `Sivert_INCLUDE_DIRS` - Include directories
- `Sivert_LIBRARY_DIRS` - Library directories  
- `Sivert_LIBRARIES` - Libraries to link
- `Sivert_STDLIB_DIR` - Standard library path
- `Sivert_EXAMPLES_DIR` - Examples path
