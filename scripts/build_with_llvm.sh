#!/bin/bash
# Build Sivert with automatic LLVM download and compilation

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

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

# Parse arguments
BUILD_TYPE="Release"
BUILD_LLVM=false
USE_NINJA=false
JOBS=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

while [[ $# -gt 0 ]]; do
    case $1 in
        debug|Debug|DEBUG)
            BUILD_TYPE="Debug"
            shift
            ;;
        release|Release|RELEASE)
            BUILD_TYPE="Release"
            shift
            ;;
        --build-llvm)
            BUILD_LLVM=true
            shift
            ;;
        --ninja)
            USE_NINJA=true
            shift
            ;;
        -j)
            JOBS="$2"
            shift 2
            ;;
        --help|-h)
            echo "Usage: $0 [debug|release] [options]"
            echo ""
            echo "Options:"
            echo "  --build-llvm    Force building LLVM from source"
            echo "  --ninja         Use Ninja generator instead of Make"
            echo "  -j N            Use N parallel jobs (default: $JOBS)"
            echo ""
            echo "Examples:"
            echo "  $0 release"
            echo "  $0 debug --build-llvm"
            echo "  $0 release --ninja -j 16"
            exit 0
            ;;
        *)
            print_error "Unknown option: $1"
            exit 1
            ;;
    esac
done

print_header "Sivert Compiler Build with LLVM 21"

echo "Configuration:"
echo "  Build type: $BUILD_TYPE"
echo "  Build LLVM: $BUILD_LLVM"
echo "  Parallel jobs: $JOBS"
echo ""

# Check for required tools
print_info "Checking build tools..."

if ! command -v cmake &> /dev/null; then
    print_error "CMake not found. Please install CMake 3.20 or later."
    exit 1
fi

if ! command -v git &> /dev/null; then
    print_error "Git not found. Please install Git."
    exit 1
fi

CMAKE_VERSION=$(cmake --version | head -n1 | awk '{print $3}')
print_success "CMake $CMAKE_VERSION found"

if $USE_NINJA; then
    if ! command -v ninja &> /dev/null; then
        print_warning "Ninja not found. Falling back to Make."
        USE_NINJA=false
        GENERATOR=""
    else
        print_success "Ninja found"
        GENERATOR="-G Ninja"
    fi
else
    GENERATOR=""
fi

# Create build directory
BUILD_DIR="$PROJECT_ROOT/build"
if [[ -d "$BUILD_DIR" ]]; then
    print_info "Build directory exists: $BUILD_DIR"
else
    print_info "Creating build directory: $BUILD_DIR"
    mkdir -p "$BUILD_DIR"
fi

cd "$BUILD_DIR"

# Configure CMake options
CMAKE_OPTIONS=(
    "-DCMAKE_BUILD_TYPE=$BUILD_TYPE"
    "-DSIVERT_BUILD_TESTS=ON"
    "-DSIVERT_BUILD_EXAMPLES=ON"
)

if $BUILD_LLVM; then
    CMAKE_OPTIONS+=("-DSIVERT_BUILD_LLVM=ON")
    CMAKE_OPTIONS+=("-DSIVERT_USE_SYSTEM_LLVM=OFF")
    
    print_warning "LLVM will be downloaded and built from source"
    print_warning "This will take 30-60 minutes on first build"
    print_warning "You will need ~20GB of disk space"
    echo ""
    read -p "Continue? (y/N) " -n 1 -r
    echo
    if [[ ! $REPLY =~ ^[Yy]$ ]]; then
        print_info "Build cancelled"
        exit 0
    fi
fi

# Configure
print_header "Configuring Build"
cmake $GENERATOR "${CMAKE_OPTIONS[@]}" ..

if [[ $? -ne 0 ]]; then
    print_error "CMake configuration failed"
    exit 1
fi

print_success "Configuration complete"
echo ""

# Check if we need to build LLVM
if [[ -f "external/llvm-build/CMakeCache.txt" ]]; then
    print_info "LLVM build directory detected"
    
    # Build LLVM first if needed
    if $BUILD_LLVM || [[ ! -f "external/llvm-install/bin/llvm-config" ]]; then
        print_header "Building LLVM 21"
        print_warning "This may take 30-60 minutes..."
        
        cmake --build . --target build_llvm --parallel $JOBS
        
        if [[ $? -ne 0 ]]; then
            print_error "LLVM build failed"
            exit 1
        fi
        
        print_success "LLVM built successfully"
        echo ""
        
        # Reconfigure to use built LLVM
        print_info "Reconfiguring with built LLVM..."
        cmake $GENERATOR "${CMAKE_OPTIONS[@]}" ..
    fi
fi

# Build Sivert
print_header "Building Sivert Compiler"
cmake --build . --config $BUILD_TYPE --parallel $JOBS

if [[ $? -ne 0 ]]; then
    print_error "Build failed"
    exit 1
fi

print_success "Build complete"
echo ""

# Print summary
print_header "Build Summary"
echo "Executable: $BUILD_DIR/sivert"
echo "Build type: $BUILD_TYPE"

if [[ -f "$BUILD_DIR/sivert" ]]; then
    SIZE=$(du -h "$BUILD_DIR/sivert" | cut -f1)
    echo "Size: $SIZE"
    print_success "Sivert compiler ready!"
else
    print_error "Executable not found"
    exit 1
fi

echo ""
print_info "To run tests: cd build && ctest"
print_info "To install: sudo cmake --install build"

exit 0
