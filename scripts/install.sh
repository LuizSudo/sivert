#!/bin/bash
# Sivert Compiler - Installation Script (Linux/macOS)
# Usage: sudo ./install.sh [options]

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"

# Default values
BUILD_TYPE="Release"
INSTALL_PREFIX="${PREFIX:-/usr/local}"
CREATE_SYMLINKS="ON"
INSTALL_STDLIB="ON"
INSTALL_EXAMPLES="ON"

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
Usage: sudo ./install.sh [options]

Options:
  --prefix DIR       Installation prefix (default: /usr/local)
  --no-symlinks      Don't create symlinks in /usr/bin
  --no-stdlib        Don't install standard library
  --no-examples      Don't install examples
  debug              Install debug build
  --help             Show this help message

Environment Variables:
  PREFIX             Installation prefix (same as --prefix)

Examples:
  sudo ./install.sh                          # Install to /usr/local
  sudo PREFIX=/opt/sivert ./install.sh       # Install to /opt/sivert
  sudo ./install.sh --prefix=~/.local        # Install to user directory

Note: Root privileges required for system-wide installation
EOF
}

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --prefix)
            INSTALL_PREFIX="$2"
            shift 2
            ;;
        --prefix=*)
            INSTALL_PREFIX="${1#*=}"
            shift
            ;;
        --no-symlinks)
            CREATE_SYMLINKS="OFF"
            shift
            ;;
        --no-stdlib)
            INSTALL_STDLIB="OFF"
            shift
            ;;
        --no-examples)
            INSTALL_EXAMPLES="OFF"
            shift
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
echo "Sivert Compiler - Installation"
echo "========================================"
echo "Build Type: $BUILD_TYPE"
echo "Install Prefix: $INSTALL_PREFIX"
echo "Symlinks: $CREATE_SYMLINKS"
echo "Install Stdlib: $INSTALL_STDLIB"
echo "Install Examples: $INSTALL_EXAMPLES"
echo "========================================"
echo

# Check if running as root for system-wide install
if [[ "$INSTALL_PREFIX" == "/usr"* ]] || [[ "$INSTALL_PREFIX" == "/opt"* ]]; then
    if [[ $EUID -ne 0 ]]; then
        print_error "Root privileges required for system-wide installation"
        echo "Please run: sudo ./install.sh"
        exit 1
    fi
fi

# Check if built
SIVERT_EXE="$BUILD_DIR/sivert"
if [[ ! -f "$SIVERT_EXE" ]]; then
    print_error "sivert executable not found at: $SIVERT_EXE"
    echo "Please build the project first with: ./scripts/build.sh"
    exit 1
fi

print_success "Found sivert executable: $SIVERT_EXE"
echo

# Create installation directories
print_info "Creating installation directories..."
mkdir -p "$INSTALL_PREFIX/bin"
mkdir -p "$INSTALL_PREFIX/lib"
mkdir -p "$INSTALL_PREFIX/include/sivert"
mkdir -p "$INSTALL_PREFIX/share/sivert"

if [[ "$INSTALL_STDLIB" == "ON" ]]; then
    mkdir -p "$INSTALL_PREFIX/share/sivert/stdlib"
fi

if [[ "$INSTALL_EXAMPLES" == "ON" ]]; then
    mkdir -p "$INSTALL_PREFIX/share/sivert/examples"
fi

print_success "Directories created"
echo

# Copy executable
print_info "Installing executable..."
cp "$SIVERT_EXE" "$INSTALL_PREFIX/bin/sivert"
chmod +x "$INSTALL_PREFIX/bin/sivert"
print_success "Installed: $INSTALL_PREFIX/bin/sivert"

# Copy library if exists
if [[ -f "$BUILD_DIR/libsivert_core.a" ]]; then
    print_info "Installing library..."
    cp "$BUILD_DIR/libsivert_core.a" "$INSTALL_PREFIX/lib/"
    print_success "Installed: $INSTALL_PREFIX/lib/libsivert_core.a"
fi

# Copy headers
print_info "Installing headers..."
cp -r "$PROJECT_ROOT/src"/*.hpp "$INSTALL_PREFIX/include/sivert/" 2>/dev/null || true
find "$PROJECT_ROOT/src" -name "*.hpp" -exec cp --parents {} "$INSTALL_PREFIX/include/sivert/" \; 2>/dev/null || true
print_success "Headers installed to: $INSTALL_PREFIX/include/sivert/"

# Copy standard library
if [[ "$INSTALL_STDLIB" == "ON" ]]; then
    print_info "Installing standard library..."
    if [[ -d "$PROJECT_ROOT/stdlib" ]]; then
        cp -r "$PROJECT_ROOT/stdlib"/*.sv "$INSTALL_PREFIX/share/sivert/stdlib/" 2>/dev/null || true
        print_success "Stdlib installed to: $INSTALL_PREFIX/share/sivert/stdlib/"
    else
        print_warning "Stdlib directory not found, skipping"
    fi
fi

# Copy examples
if [[ "$INSTALL_EXAMPLES" == "ON" ]]; then
    print_info "Installing examples..."
    if [[ -d "$PROJECT_ROOT/examples" ]]; then
        cp -r "$PROJECT_ROOT/examples"/*.sv "$INSTALL_PREFIX/share/sivert/examples/" 2>/dev/null || true
        print_success "Examples installed to: $INSTALL_PREFIX/share/sivert/examples/"
    else
        print_warning "Examples directory not found, skipping"
    fi
fi

# Copy documentation
print_info "Installing documentation..."
[[ -f "$PROJECT_ROOT/README.md" ]] && cp "$PROJECT_ROOT/README.md" "$INSTALL_PREFIX/share/sivert/"
[[ -f "$PROJECT_ROOT/LICENSE" ]] && cp "$PROJECT_ROOT/LICENSE" "$INSTALL_PREFIX/share/sivert/"
[[ -f "$PROJECT_ROOT/CHANGELOG.md" ]] && cp "$PROJECT_ROOT/CHANGELOG.md" "$INSTALL_PREFIX/share/sivert/" 2>/dev/null || true
print_success "Documentation installed"

# Create symlinks if requested
if [[ "$CREATE_SYMLINKS" == "ON" ]] && [[ "$INSTALL_PREFIX" != "/usr/local" ]] && [[ "$INSTALL_PREFIX" != "/usr" ]]; then
    print_info "Creating symlinks..."
    if [[ -w /usr/local/bin ]]; then
        ln -sf "$INSTALL_PREFIX/bin/sivert" /usr/local/bin/sivert 2>/dev/null || true
        print_success "Symlink created: /usr/local/bin/sivert"
    else
        print_warning "Cannot create symlink in /usr/local/bin (permission denied)"
    fi
fi

# Set environment variables
print_info "Setting up environment..."

# Create environment script
ENV_SCRIPT="$INSTALL_PREFIX/share/sivert/env.sh"
cat > "$ENV_SCRIPT" << EOF
# Sivert Compiler Environment
export SIVERT_HOME="$INSTALL_PREFIX/share/sivert"
export PATH="$INSTALL_PREFIX/bin:\$PATH"

# Optional: Add library path
export LD_LIBRARY_PATH="$INSTALL_PREFIX/lib:\$LD_LIBRARY_PATH"
EOF

print_success "Environment script created: $ENV_SCRIPT"

# Suggest adding to shell profile
echo
print_info "To use Sivert, add the following to your ~/.bashrc or ~/.zshrc:"
echo
echo "  source $ENV_SCRIPT"
echo
print_info "Or manually set:"
echo "  export SIVERT_HOME=\"$INSTALL_PREFIX/share/sivert\""
echo "  export PATH=\"$INSTALL_PREFIX/bin:\$PATH\""
echo

# Create uninstall script
print_info "Creating uninstall script..."
UNINSTALL_SCRIPT="$INSTALL_PREFIX/share/sivert/uninstall.sh"
cat > "$UNINSTALL_SCRIPT" << 'UNINSTALL_EOF'
#!/bin/bash
# Sivert Compiler - Uninstall Script
set -e

INSTALL_PREFIX="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

echo "Uninstalling Sivert from: $INSTALL_PREFIX"

rm -f "$INSTALL_PREFIX/bin/sivert"
rm -f "$INSTALL_PREFIX/lib/libsivert_core.a"
rm -rf "$INSTALL_PREFIX/include/sivert"
rm -rf "$INSTALL_PREFIX/share/sivert"
rm -f /usr/local/bin/sivert 2>/dev/null || true

echo "Sivert uninstalled successfully"
UNINSTALL_EOF

chmod +x "$UNINSTALL_SCRIPT"
print_success "Uninstall script created: $UNINSTALL_SCRIPT"

echo
print_success "========================================"
print_success "Installation completed successfully!"
print_success "========================================"
echo
echo "Sivert Compiler installed to: $INSTALL_PREFIX"
echo
echo "Quick Start:"
echo "  1. Source environment: source $ENV_SCRIPT"
echo "  2. Verify installation: sivert --version"
echo "  3. View examples: ls $INSTALL_PREFIX/share/sivert/examples/"
echo "  4. Compile example: sivert hello.sv -o hello"
echo
echo "To uninstall: $UNINSTALL_SCRIPT"
echo

exit 0
