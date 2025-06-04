#!/bin/bash
# Sivert Compiler - CI/CD Script
# Complete CI pipeline: build, test, lint, package

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m'

print_info() {
    echo -e "${BLUE}>>> $1${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

print_error() {
    echo -e "${RED}✗ ERROR: $1${NC}" >&2
}

print_step() {
    echo
    echo "========================================"
    echo "$1"
    echo "========================================"
    echo
}

FAILED=0

print_step "SIVERT CI/CD PIPELINE"

# Step 1: Clean
print_info "Step 1/6: Cleaning..."
if "$SCRIPT_DIR/clean.sh"; then
    print_success "Clean completed"
else
    print_error "Clean failed"
    FAILED=1
fi

# Step 2: Build
print_step "Step 2/6: Building (Release + Tests)"
if "$SCRIPT_DIR/build.sh" release --lto -j 4; then
    print_success "Build completed"
else
    print_error "Build failed"
    exit 1
fi

# Step 3: Format check
print_step "Step 3/6: Format Check"
if command -v clang-format &> /dev/null; then
    if "$SCRIPT_DIR/format.sh"; then
        print_success "Format check passed"
    else
        print_error "Format check failed"
        FAILED=1
    fi
else
    print_info "Skipping format check (clang-format not installed)"
fi

# Step 4: Lint
print_step "Step 4/6: Static Analysis"
if command -v clang-tidy &> /dev/null; then
    if "$SCRIPT_DIR/lint.sh"; then
        print_success "Lint passed"
    else
        print_error "Lint failed"
        FAILED=1
    fi
else
    print_info "Skipping lint (clang-tidy not installed)"
fi

# Step 5: Tests
print_step "Step 5/6: Running Tests"
if "$SCRIPT_DIR/test.sh" --verbose; then
    print_success "All tests passed"
else
    print_error "Tests failed"
    exit 1
fi

# Step 6: Package
print_step "Step 6/6: Creating Package"
if "$SCRIPT_DIR/package.sh"; then
    print_success "Package created"
else
    print_error "Package creation failed"
    FAILED=1
fi

# Summary
echo
print_step "CI/CD PIPELINE SUMMARY"

if [[ $FAILED -eq 0 ]]; then
    print_success "All steps completed successfully!"
    print_success "Build artifacts ready for deployment"
    exit 0
else
    print_error "Pipeline completed with warnings/errors"
    print_info "Check logs above for details"
    exit 1
fi
