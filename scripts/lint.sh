#!/bin/bash
# Sivert Compiler - Lint Script
# Runs static analysis with clang-tidy

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m'

print_info() {
    echo -e "${BLUE}$1${NC}"
}

print_success() {
    echo -e "${GREEN}$1${NC}"
}

print_error() {
    echo -e "${RED}ERROR: $1${NC}" >&2
}

print_warning() {
    echo -e "${YELLOW}WARNING: $1${NC}"
}

# Check for clang-tidy
if ! command -v clang-tidy &> /dev/null; then
    print_error "clang-tidy not found"
    echo "Install with:"
    echo "  Ubuntu/Debian: sudo apt install clang-tidy"
    echo "  macOS: brew install llvm"
    exit 1
fi

echo "========================================"
echo "Sivert Compiler - Static Analysis"
echo "========================================"
echo "Using: $(clang-tidy --version | head -1)"
echo "========================================"
echo

# Check for compile_commands.json
if [[ ! -f "$BUILD_DIR/compile_commands.json" ]]; then
    print_warning "compile_commands.json not found"
    print_info "Building project to generate compile_commands.json..."
    "$SCRIPT_DIR/build.sh" --no-tests --no-tools
fi

# Find C++ source files
print_info "Finding C++ source files..."
CPP_FILES=$(find "$PROJECT_ROOT/src" -type f \( -name "*.cpp" -o -name "*.cc" \) 2>/dev/null)

if [[ -z "$CPP_FILES" ]]; then
    print_error "No C++ source files found"
    exit 1
fi

FILE_COUNT=$(echo "$CPP_FILES" | wc -l)
print_info "Found $FILE_COUNT files to analyze"
echo

# Run clang-tidy
print_info "Running static analysis..."
FAILED=0

echo "$CPP_FILES" | while read -r file; do
    echo "  Analyzing: ${file#$PROJECT_ROOT/}"
    if ! clang-tidy "$file" -p "$BUILD_DIR" --quiet 2>&1 | grep -v "^$"; then
        FAILED=1
    fi
done

echo
if [[ $FAILED -eq 0 ]]; then
    print_success "========================================"
    print_success "All checks passed!"
    print_success "========================================"
else
    print_warning "========================================"
    print_warning "Some issues found"
    print_warning "========================================"
fi

echo

exit $FAILED
