#!/bin/bash
# Sivert Compiler - Development Script
# Quick development workflow: build debug + run tests

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
NC='\033[0m'

print_info() {
    echo -e "${BLUE}>>> $1${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

echo "========================================"
echo "Sivert - Quick Development Build"
echo "========================================"
echo

# Quick build (debug with sanitizers)
print_info "Building debug with AddressSanitizer..."
"$SCRIPT_DIR/build.sh" debug --asan

print_success "Build completed"
echo

# Run tests
print_info "Running tests..."
"$SCRIPT_DIR/test.sh" debug --verbose

echo
print_success "========================================"
print_success "Development cycle completed!"
print_success "========================================"
echo "Ready for development. Executable: build/sivert"
echo

exit 0
