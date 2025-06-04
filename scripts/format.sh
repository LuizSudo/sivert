#!/bin/bash
# Sivert Compiler - Code Format Script
# Formats C++ code using clang-format

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
RED='\033[0;31m'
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

# Check for clang-format
if ! command -v clang-format &> /dev/null; then
    print_error "clang-format not found"
    echo "Install with:"
    echo "  Ubuntu/Debian: sudo apt install clang-format"
    echo "  macOS: brew install clang-format"
    exit 1
fi

echo "========================================"
echo "Sivert Compiler - Code Formatter"
echo "========================================"
echo "Using: $(clang-format --version)"
echo "========================================"
echo

# Find all C++ files
print_info "Finding C++ files..."
CPP_FILES=$(find "$PROJECT_ROOT/src" "$PROJECT_ROOT/tests" -type f \( -name "*.cpp" -o -name "*.hpp" -o -name "*.h" -o -name "*.cc" \) 2>/dev/null)

if [[ -z "$CPP_FILES" ]]; then
    print_error "No C++ files found"
    exit 1
fi

FILE_COUNT=$(echo "$CPP_FILES" | wc -l)
print_info "Found $FILE_COUNT files"
echo

# Format files
print_info "Formatting files..."
echo "$CPP_FILES" | while read -r file; do
    echo "  Formatting: ${file#$PROJECT_ROOT/}"
    clang-format -i "$file"
done

echo
print_success "========================================"
print_success "Formatting completed!"
print_success "========================================"
echo "Formatted $FILE_COUNT files"
echo

exit 0
