#!/bin/bash
# Sivert Compiler - Benchmark Script
# Runs performance benchmarks

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"
BENCHMARK_DIR="$PROJECT_ROOT/benchmarks"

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

echo "========================================"
echo "Sivert Compiler - Benchmarks"
echo "========================================"
echo

# Check if benchmarks exist
if [[ ! -d "$BENCHMARK_DIR" ]]; then
    print_error "Benchmarks directory not found: $BENCHMARK_DIR"
    exit 1
fi

# Check if compiler is built
SIVERT_EXE="$BUILD_DIR/sivert"
if [[ ! -f "$SIVERT_EXE" ]]; then
    print_error "Sivert executable not found"
    echo "Build first with: ./scripts/build.sh release"
    exit 1
fi

print_success "Found sivert: $SIVERT_EXE"
echo

# Run compilation benchmarks
print_info "Running compilation speed benchmarks..."
echo

for benchmark in "$BENCHMARK_DIR"/*.sv; do
    if [[ -f "$benchmark" ]]; then
        name=$(basename "$benchmark" .sv)
        echo "Benchmark: $name"
        
        # Time compilation
        TIME_OUTPUT=$( { time "$SIVERT_EXE" "$benchmark" -o "/tmp/bench_$name" 2>&1; } 2>&1 )
        
        echo "  Time: $(echo "$TIME_OUTPUT" | grep real | awk '{print $2}')"
        echo
    fi
done

print_success "========================================"
print_success "Benchmarks completed!"
print_success "========================================"

exit 0
