#!/bin/bash
# Sivert Compiler - Benchmark Runner
# Runs all benchmarks and generates performance reports

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
SIVERT_BIN="$PROJECT_ROOT/build/sivert"
RESULTS_DIR="$SCRIPT_DIR/results"
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

print_header() {
    echo -e "${BLUE}========================================${NC}"
    echo -e "${BLUE}$1${NC}"
    echo -e "${BLUE}========================================${NC}"
}

print_info() {
    echo -e "${BLUE}>>> $1${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

print_warning() {
    echo -e "${YELLOW}⚠ $1${NC}"
}

print_error() {
    echo -e "${RED}✗ $1${NC}" >&2
}

# Check if compiler exists
if [[ ! -f "$SIVERT_BIN" ]]; then
    print_error "Sivert compiler not found at: $SIVERT_BIN"
    echo "Please build the project first with: ./scripts/build.sh release"
    exit 1
fi

print_success "Found Sivert compiler: $SIVERT_BIN"

# Create results directory
mkdir -p "$RESULTS_DIR"
REPORT_FILE="$RESULTS_DIR/benchmark_report_$TIMESTAMP.txt"

print_header "SIVERT COMPILER BENCHMARKS"
echo "Timestamp: $(date)" | tee "$REPORT_FILE"
echo "Compiler: $SIVERT_BIN" | tee -a "$REPORT_FILE"
echo "" | tee -a "$REPORT_FILE"

# Function to run compilation benchmark
run_compilation_benchmark() {
    local name=$1
    local file=$2
    
    print_info "Running: $name"
    
    # Time compilation
    local start=$(date +%s%N)
    if "$SIVERT_BIN" "$file" -o "/tmp/bench_$name" > /dev/null 2>&1; then
        local end=$(date +%s%N)
        local duration=$(( (end - start) / 1000000 )) # Convert to ms
        
        echo "  ✓ $name: ${duration}ms" | tee -a "$REPORT_FILE"
        print_success "$name compiled in ${duration}ms"
        return 0
    else
        print_error "$name compilation failed"
        return 1
    fi
}

# Function to run runtime benchmark
run_runtime_benchmark() {
    local name=$1
    local file=$2
    local executable="/tmp/bench_runtime_$name"
    
    print_info "Running: $name"
    
    # Compile
    if ! "$SIVERT_BIN" "$file" -o "$executable" > /dev/null 2>&1; then
        print_error "$name compilation failed"
        return 1
    fi
    
    # Run and time
    local start=$(date +%s%N)
    if "$executable" > /dev/null 2>&1; then
        local end=$(date +%s%N)
        local duration=$(( (end - start) / 1000000 )) # Convert to ms
        
        echo "  ✓ $name: ${duration}ms" | tee -a "$REPORT_FILE"
        print_success "$name executed in ${duration}ms"
        rm -f "$executable"
        return 0
    else
        print_error "$name execution failed"
        rm -f "$executable"
        return 1
    fi
}

# Compilation Speed Benchmarks
print_header "COMPILATION SPEED BENCHMARKS"
echo "" | tee -a "$REPORT_FILE"
echo "## Compilation Speed Benchmarks" | tee -a "$REPORT_FILE"

if [[ -d "$SCRIPT_DIR/compilation_speed" ]]; then
    for bench in "$SCRIPT_DIR/compilation_speed"/*.sv; then
        if [[ -f "$bench" ]]; then
            name=$(basename "$bench" .sv)
            run_compilation_benchmark "$name" "$bench"
        fi
    done
else
    print_warning "Compilation speed benchmarks directory not found"
fi

echo "" | tee -a "$REPORT_FILE"

# Runtime Performance Benchmarks
print_header "RUNTIME PERFORMANCE BENCHMARKS"
echo "" | tee -a "$REPORT_FILE"
echo "## Runtime Performance Benchmarks" | tee -a "$REPORT_FILE"

if [[ -d "$SCRIPT_DIR/runtime_performance" ]]; then
    for bench in "$SCRIPT_DIR/runtime_performance"/*.sv; do
        if [[ -f "$bench" ]]; then
            name=$(basename "$bench" .sv)
            run_runtime_benchmark "$name" "$bench"
        fi
    done
else
    print_warning "Runtime performance benchmarks directory not found"
fi

echo "" | tee -a "$REPORT_FILE"

# Memory Usage Benchmarks
print_header "MEMORY USAGE BENCHMARKS"
echo "" | tee -a "$REPORT_FILE"
echo "## Memory Usage Benchmarks" | tee -a "$REPORT_FILE"

if [[ -d "$SCRIPT_DIR/memory_usage" ]]; then
    for bench in "$SCRIPT_DIR/memory_usage"/*.sv; do
        if [[ -f "$bench" ]]; then
            name=$(basename "$bench" .sv)
            executable="/tmp/bench_memory_$name"
            
            print_info "Running: $name"
            
            # Compile
            if "$SIVERT_BIN" "$bench" -o "$executable" > /dev/null 2>&1; then
                # Run with time and get peak memory
                if command -v /usr/bin/time &> /dev/null; then
                    /usr/bin/time -f "  ✓ $name: %E elapsed, %M KB peak memory" "$executable" 2>&1 | tee -a "$REPORT_FILE"
                else
                    "$executable" > /dev/null
                    echo "  ✓ $name: completed (memory tracking unavailable)" | tee -a "$REPORT_FILE"
                fi
                rm -f "$executable"
            else
                print_error "$name compilation failed"
            fi
        fi
    done
else
    print_warning "Memory usage benchmarks directory not found"
fi

echo "" | tee -a "$REPORT_FILE"

# Summary
print_header "BENCHMARK SUMMARY"
echo "" | tee -a "$REPORT_FILE"
echo "## Summary" | tee -a "$REPORT_FILE"
echo "Report saved to: $REPORT_FILE" | tee -a "$REPORT_FILE"
echo "Completed at: $(date)" | tee -a "$REPORT_FILE"

print_success "All benchmarks completed!"
print_info "Full report: $REPORT_FILE"

# Cleanup
rm -f /tmp/bench_*

exit 0
