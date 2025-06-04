#!/bin/bash
# Sivert Compiler - Clean Script
# Removes all build artifacts and generated files

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

print_info() {
    echo -e "${BLUE}$1${NC}"
}

print_success() {
    echo -e "${GREEN}$1${NC}"
}

print_warning() {
    echo -e "${YELLOW}$1${NC}"
}

echo "========================================"
echo "Sivert Compiler - Clean Script"
echo "========================================"
echo

# Clean build directory
if [[ -d "$PROJECT_ROOT/build" ]]; then
    print_info "Removing build directory..."
    rm -rf "$PROJECT_ROOT/build"
    print_success "Build directory removed"
else
    print_info "Build directory does not exist"
fi

# Clean package directory
if [[ -d "$PROJECT_ROOT/package" ]]; then
    print_info "Removing package directory..."
    rm -rf "$PROJECT_ROOT/package"
    print_success "Package directory removed"
else
    print_info "Package directory does not exist"
fi

# Clean CMake artifacts
print_info "Removing CMake artifacts..."
rm -f "$PROJECT_ROOT/CMakeCache.txt"
rm -rf "$PROJECT_ROOT/CMakeFiles"
rm -f "$PROJECT_ROOT/cmake_install.cmake"
rm -f "$PROJECT_ROOT/compile_commands.json"

# Clean test results
if [[ -d "$PROJECT_ROOT/test_results" ]]; then
    print_info "Removing test results..."
    rm -rf "$PROJECT_ROOT/test_results"
    print_success "Test results removed"
fi

# Clean coverage data
print_info "Removing coverage data..."
find "$PROJECT_ROOT" -name "*.gcda" -delete 2>/dev/null || true
find "$PROJECT_ROOT" -name "*.gcno" -delete 2>/dev/null || true
find "$PROJECT_ROOT" -name "*.gcov" -delete 2>/dev/null || true
rm -f "$PROJECT_ROOT/coverage.info" 2>/dev/null || true
rm -rf "$PROJECT_ROOT/coverage_html" 2>/dev/null || true

# Clean object files
print_info "Removing object files..."
find "$PROJECT_ROOT" -name "*.o" -delete 2>/dev/null || true
find "$PROJECT_ROOT" -name "*.obj" -delete 2>/dev/null || true
find "$PROJECT_ROOT" -name "*.a" -delete 2>/dev/null || true
find "$PROJECT_ROOT" -name "*.so" -delete 2>/dev/null || true
find "$PROJECT_ROOT" -name "*.dylib" -delete 2>/dev/null || true

# Clean IDE files (optional)
print_warning "Keeping .vscode and .idea directories (use --all to remove)"

echo
print_success "========================================"
print_success "Clean completed!"
print_success "========================================"
echo

exit 0
