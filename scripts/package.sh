#!/bin/bash
# Sivert Compiler - Package Script (Linux/macOS)
# Usage: ./package.sh [options]

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"
PACKAGE_DIR="$PROJECT_ROOT/package"

# Version from git or default
VERSION="${VERSION:-$(git describe --tags --always 2>/dev/null || echo "0.1.0")}"
PLATFORM="$(uname -s)"
ARCH="$(uname -m)"

# Package details
PACKAGE_NAME="sivert-${VERSION}-${PLATFORM}-${ARCH}"
BUILD_TYPE="Release"
INCLUDE_TESTS="OFF"
INCLUDE_TOOLS="ON"
COMPRESSION="gz"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

print_error() {
    echo -e "${RED}ERROR: $1${NC}" >&2
}

print_success() {
    echo -e "${GREEN}$1${NC}"
}

print_info() {
    echo -e "${BLUE}$1${NC}"
}

print_warning() {
    echo -e "${YELLOW}WARNING: $1${NC}"
}

show_help() {
    cat << EOF
Usage: ./package.sh [options]

Options:
  --version VER       Package version (default: from git or 0.1.0)
  --name NAME         Package name (default: sivert-VERSION-PLATFORM-ARCH)
  --include-tests     Include test executables
  --no-tools          Don't include tools
  --compression TYPE  Compression type: gz, xz, bz2 (default: gz)
  debug               Package debug build
  --help              Show this help message

Examples:
  ./package.sh                              # Create release package
  ./package.sh --version 1.0.0              # Package with specific version
  ./package.sh --compression xz             # Use XZ compression
  ./package.sh debug --include-tests        # Package debug with tests

Output: package/PACKAGE_NAME.tar.gz (or .xz, .bz2)
EOF
}

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --version)
            VERSION="$2"
            PACKAGE_NAME="sivert-${VERSION}-${PLATFORM}-${ARCH}"
            shift 2
            ;;
        --name)
            PACKAGE_NAME="$2"
            shift 2
            ;;
        --include-tests)
            INCLUDE_TESTS="ON"
            shift
            ;;
        --no-tools)
            INCLUDE_TOOLS="OFF"
            shift
            ;;
        --compression)
            COMPRESSION="$2"
            shift 2
            ;;
        debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        --help)
            show_help
            exit 0
            ;;
        *)
            print_error "Unknown option: $1"
            show_help
            exit 1
            ;;
    esac
done

echo "========================================"
echo "Sivert Compiler - Package Creator"
echo "========================================"
echo "Version: $VERSION"
echo "Package Name: $PACKAGE_NAME"
echo "Platform: $PLATFORM"
echo "Architecture: $ARCH"
echo "Build Type: $BUILD_TYPE"
echo "Compression: $COMPRESSION"
echo "========================================"
echo

# Check if built
SIVERT_EXE="$BUILD_DIR/sivert"
if [[ ! -f "$SIVERT_EXE" ]]; then
    print_error "sivert executable not found at: $SIVERT_EXE"
    echo "Please build the project first:"
    echo "  ./scripts/build.sh $BUILD_TYPE"
    exit 1
fi

print_success "Found sivert executable"
echo

# Clean and create package directory
print_info "Preparing package directory..."
rm -rf "$PACKAGE_DIR"
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME"

# Create directory structure
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/bin"
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/lib"
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/include"
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/share/sivert/stdlib"
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/share/sivert/examples"
mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/share/doc"

print_success "Package directory structure created"
echo

# Copy executable
print_info "Packaging executable..."
cp "$SIVERT_EXE" "$PACKAGE_DIR/$PACKAGE_NAME/bin/"
chmod +x "$PACKAGE_DIR/$PACKAGE_NAME/bin/sivert"

# Strip debug symbols from release build
if [[ "$BUILD_TYPE" == "Release" ]]; then
    strip "$PACKAGE_DIR/$PACKAGE_NAME/bin/sivert" 2>/dev/null || true
fi

print_success "Executable packaged"

# Copy library
if [[ -f "$BUILD_DIR/libsivert_core.a" ]]; then
    print_info "Packaging library..."
    cp "$BUILD_DIR/libsivert_core.a" "$PACKAGE_DIR/$PACKAGE_NAME/lib/"
    print_success "Library packaged"
fi

# Copy headers
print_info "Packaging headers..."
find "$PROJECT_ROOT/src" -name "*.hpp" -type f | while read -r header; do
    rel_path="${header#$PROJECT_ROOT/src/}"
    target_dir="$PACKAGE_DIR/$PACKAGE_NAME/include/$(dirname "$rel_path")"
    mkdir -p "$target_dir"
    cp "$header" "$target_dir/"
done
print_success "Headers packaged"

# Copy standard library
print_info "Packaging standard library..."
if [[ -d "$PROJECT_ROOT/stdlib" ]]; then
    cp -r "$PROJECT_ROOT/stdlib"/*.sv "$PACKAGE_DIR/$PACKAGE_NAME/share/sivert/stdlib/" 2>/dev/null || true
    print_success "Standard library packaged"
else
    print_warning "Stdlib not found, skipping"
fi

# Copy examples
print_info "Packaging examples..."
if [[ -d "$PROJECT_ROOT/examples" ]]; then
    cp -r "$PROJECT_ROOT/examples"/*.sv "$PACKAGE_DIR/$PACKAGE_NAME/share/sivert/examples/" 2>/dev/null || true
    print_success "Examples packaged"
else
    print_warning "Examples not found, skipping"
fi

# Copy documentation
print_info "Packaging documentation..."
[[ -f "$PROJECT_ROOT/README.md" ]] && cp "$PROJECT_ROOT/README.md" "$PACKAGE_DIR/$PACKAGE_NAME/share/doc/"
[[ -f "$PROJECT_ROOT/LICENSE" ]] && cp "$PROJECT_ROOT/LICENSE" "$PACKAGE_DIR/$PACKAGE_NAME/share/doc/"
[[ -f "$PROJECT_ROOT/CHANGELOG.md" ]] && cp "$PROJECT_ROOT/CHANGELOG.md" "$PACKAGE_DIR/$PACKAGE_NAME/share/doc/" 2>/dev/null || true
[[ -f "$PROJECT_ROOT/STDLIB_COMPLETE.md" ]] && cp "$PROJECT_ROOT/STDLIB_COMPLETE.md" "$PACKAGE_DIR/$PACKAGE_NAME/share/doc/" 2>/dev/null || true
print_success "Documentation packaged"

# Copy tests if requested
if [[ "$INCLUDE_TESTS" == "ON" ]]; then
    print_info "Packaging tests..."
    if [[ -f "$BUILD_DIR/tests/sivert_tests" ]]; then
        mkdir -p "$PACKAGE_DIR/$PACKAGE_NAME/tests"
        cp "$BUILD_DIR/tests/sivert_tests" "$PACKAGE_DIR/$PACKAGE_NAME/tests/"
        chmod +x "$PACKAGE_DIR/$PACKAGE_NAME/tests/sivert_tests"
        print_success "Tests packaged"
    else
        print_warning "Tests not found, skipping"
    fi
fi

# Create install script
print_info "Creating install script..."
cat > "$PACKAGE_DIR/$PACKAGE_NAME/install.sh" << 'INSTALL_EOF'
#!/bin/bash
# Sivert Compiler - Installation Script
set -e

PACKAGE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_PREFIX="${PREFIX:-/usr/local}"

echo "Installing Sivert to: $INSTALL_PREFIX"

if [[ $EUID -ne 0 ]] && [[ "$INSTALL_PREFIX" == "/usr"* ]]; then
    echo "ERROR: Root privileges required"
    echo "Run: sudo PREFIX=$INSTALL_PREFIX ./install.sh"
    exit 1
fi

mkdir -p "$INSTALL_PREFIX/bin"
mkdir -p "$INSTALL_PREFIX/lib"
mkdir -p "$INSTALL_PREFIX/include"
mkdir -p "$INSTALL_PREFIX/share/sivert"

cp -r "$PACKAGE_DIR/bin"/* "$INSTALL_PREFIX/bin/"
cp -r "$PACKAGE_DIR/lib"/* "$INSTALL_PREFIX/lib/" 2>/dev/null || true
cp -r "$PACKAGE_DIR/include"/* "$INSTALL_PREFIX/include/"
cp -r "$PACKAGE_DIR/share/sivert"/* "$INSTALL_PREFIX/share/sivert/"

echo "export SIVERT_HOME=\"$INSTALL_PREFIX/share/sivert\"" > "$INSTALL_PREFIX/share/sivert/env.sh"
echo "export PATH=\"$INSTALL_PREFIX/bin:\$PATH\"" >> "$INSTALL_PREFIX/share/sivert/env.sh"

echo "Installation complete!"
echo "Add to your shell profile: source $INSTALL_PREFIX/share/sivert/env.sh"
INSTALL_EOF

chmod +x "$PACKAGE_DIR/$PACKAGE_NAME/install.sh"
print_success "Install script created"

# Create VERSION file
echo "$VERSION" > "$PACKAGE_DIR/$PACKAGE_NAME/VERSION"

# Create README for package
cat > "$PACKAGE_DIR/$PACKAGE_NAME/README.txt" << README_EOF
Sivert Compiler v${VERSION}
===========================

Platform: ${PLATFORM}
Architecture: ${ARCH}
Build: ${BUILD_TYPE}

Installation
------------
1. Extract this archive
2. Run: sudo ./install.sh
3. Or set PREFIX for custom location: sudo PREFIX=/opt/sivert ./install.sh

Usage
-----
After installation:
  source /usr/local/share/sivert/env.sh
  sivert --version
  sivert --help

Directory Structure
-------------------
bin/           - Executables
lib/           - Libraries
include/       - Header files
share/sivert/  - Standard library and examples

For more information, see share/doc/README.md

README_EOF

print_info "README created"
echo

# Create archive
print_info "Creating archive..."

cd "$PACKAGE_DIR"

case "$COMPRESSION" in
    gz)
        ARCHIVE="$PACKAGE_NAME.tar.gz"
        tar -czf "$ARCHIVE" "$PACKAGE_NAME"
        ;;
    xz)
        ARCHIVE="$PACKAGE_NAME.tar.xz"
        tar -cJf "$ARCHIVE" "$PACKAGE_NAME"
        ;;
    bz2)
        ARCHIVE="$PACKAGE_NAME.tar.bz2"
        tar -cjf "$ARCHIVE" "$PACKAGE_NAME"
        ;;
    *)
        print_error "Unknown compression type: $COMPRESSION"
        exit 1
        ;;
esac

# Calculate checksum
if command -v sha256sum &> /dev/null; then
    sha256sum "$ARCHIVE" > "$ARCHIVE.sha256"
    print_success "SHA256 checksum created"
elif command -v shasum &> /dev/null; then
    shasum -a 256 "$ARCHIVE" > "$ARCHIVE.sha256"
    print_success "SHA256 checksum created"
fi

ARCHIVE_SIZE=$(du -h "$ARCHIVE" | cut -f1)

echo
print_success "========================================"
print_success "Package created successfully!"
print_success "========================================"
echo
echo "Package: $PACKAGE_DIR/$ARCHIVE"
echo "Size: $ARCHIVE_SIZE"
[[ -f "$ARCHIVE.sha256" ]] && echo "Checksum: $ARCHIVE.sha256"
echo
echo "Contents:"
echo "  - Sivert compiler (bin/sivert)"
echo "  - Standard library (share/sivert/stdlib/)"
echo "  - Examples (share/sivert/examples/)"
echo "  - Documentation (share/doc/)"
echo "  - Install script (install.sh)"
echo
echo "To distribute:"
echo "  1. Upload $ARCHIVE"
echo "  2. Upload $ARCHIVE.sha256"
echo
echo "To install:"
echo "  tar -xzf $ARCHIVE"
echo "  cd $PACKAGE_NAME"
echo "  sudo ./install.sh"
echo

exit 0
