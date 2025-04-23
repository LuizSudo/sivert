#!/bin/bash
# Sivert Compiler - Benchmark Comparison Tool
# Compares multiple benchmark runs

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RESULTS_DIR="$SCRIPT_DIR/results"

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
NC='\033[0m'

print_info() {
    echo -e "${BLUE}>>> $1${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

if [[ ! -d "$RESULTS_DIR" ]] || [[ -z "$(ls -A "$RESULTS_DIR")" ]]; then
    echo "No benchmark results found. Run ./benchmarks/run_benchmarks.sh first."
    exit 1
fi

echo "========================================"
echo "Benchmark Results Comparison"
echo "========================================"
echo

print_info "Available benchmark reports:"
ls -1t "$RESULTS_DIR"/benchmark_report_*.txt | head -5

echo
print_info "Latest 3 results:"
echo

# Show latest 3 results side by side
latest_files=$(ls -1t "$RESULTS_DIR"/benchmark_report_*.txt | head -3)

for file in $latest_files; do
    timestamp=$(basename "$file" | sed 's/benchmark_report_\(.*\)\.txt/\1/')
    echo "----------------------------------------"
    echo "Report: $timestamp"
    echo "----------------------------------------"
    grep "ms" "$file" | head -10
    echo
done

print_success "Comparison complete"
echo
echo "For detailed analysis, see files in: $RESULTS_DIR"

exit 0
