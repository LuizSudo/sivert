#!/usr/bin/env python3
"""
Create release packages for Sivert compiler and tools.
"""

import os
import sys
import argparse
import shutil
import tarfile
import zipfile
import json
import hashlib
from pathlib import Path
from typing import Dict, List, Tuple

class ReleasePackager:
    def __init__(self, version: str, artifacts_dir: str, output_dir: str):
        self.version = version.lstrip('v')
        self.artifacts_dir = Path(artifacts_dir)
        self.output_dir = Path(output_dir)
        self.output_dir.mkdir(parents=True, exist_ok=True)
        
    def create_packages(self):
        """Create all release packages."""
        print(f"Creating release packages for Sivert v{self.version}")
        
        # Platform-specific packages
        platforms = [
            ('x86_64-unknown-linux-gnu', 'linux-x64'),
            ('aarch64-unknown-linux-gnu', 'linux-arm64'),
            ('x86_64-pc-windows-msvc', 'windows-x64'),
            ('aarch64-pc-windows-msvc', 'windows-arm64'),
            ('x86_64-apple-darwin', 'macos-x64'),
            ('aarch64-apple-darwin', 'macos-arm64'),
        ]
        
        packages_created = []
        
        for target, platform in platforms:
            artifact_dir = self.artifacts_dir / f"sivert-{target}"
            if artifact_dir.exists():
                package_path = self.create_platform_package(target, platform, artifact_dir)
                if package_path:
                    packages_created.append(package_path)
        
        # Create source package
        source_package = self.create_source_package()
        if source_package:
            packages_created.append(source_package)
        
        # Create universal installer
        installer = self.create_universal_installer(packages_created)
        if installer:
            packages_created.append(installer)
        
        # Generate checksums
        self.generate_checksums(packages_created)
        
        # Create package index
        self.create_package_index(packages_created)
        
        print(f"Created {len(packages_created)} packages:")
        for package in packages_created:
            print(f"  - {package.name}")
    
    def create_platform_package(self, target: str, platform: str, artifact_dir: Path) -> Path:
        """Create platform-specific package."""
        print(f"Creating package for {platform}...")
        
        # Determine package format based on platform
        if 'windows' in platform:
            package_name = f"sivert-{self.version}-{platform}.zip"
            package_path = self.output_dir / package_name
            return self.create_zip_package(artifact_dir, package_path, platform)
        else:
            package_name = f"sivert-{self.version}-{platform}.tar.gz"
            package_path = self.output_dir / package_name
            return self.create_tar_package(artifact_dir, package_path, platform)
    
    def create_zip_package(self, artifact_dir: Path, package_path: Path, platform: str) -> Path:
        """Create ZIP package for Windows."""
        with zipfile.ZipFile(package_path, 'w', zipfile.ZIP_DEFLATED) as zf:
            # Add binaries
            bin_dir = artifact_dir / "bin"
            if bin_dir.exists():
                for exe_file in bin_dir.glob("*.exe"):
                    zf.write(exe_file, f"sivert-{self.version}/bin/{exe_file.name}")
            
            # Add libraries
            lib_dir = artifact_dir / "lib"
            if lib_dir.exists():
                for lib_file in lib_dir.rglob("*"):
                    if lib_file.is_file():
                        rel_path = lib_file.relative_to(lib_dir)
                        zf.write(lib_file, f"sivert-{self.version}/lib/{rel_path}")
            
            # Add documentation
            self.add_common_files(zf, f"sivert-{self.version}")
            
            # Add Windows-specific files
            self.add_windows_files(zf, f"sivert-{self.version}")
        
        return package_path
    
    def create_tar_package(self, artifact_dir: Path, package_path: Path, platform: str) -> Path:
        """Create tar.gz package for Unix systems."""
        with tarfile.open(package_path, 'w:gz') as tf:
            # Add binaries
            bin_dir = artifact_dir / "bin"
            if bin_dir.exists():
                for binary in bin_dir.iterdir():
                    if binary.is_file() and binary.stat().st_mode & 0o111:  # Executable
                        tf.add(binary, f"sivert-{self.version}/bin/{binary.name}")
            
            # Add libraries
            lib_dir = artifact_dir / "lib"
            if lib_dir.exists():
                for lib_file in lib_dir.rglob("*"):
                    if lib_file.is_file():
                        rel_path = lib_file.relative_to(lib_dir)
                        tf.add(lib_file, f"sivert-{self.version}/lib/{rel_path}")
            
            # Add documentation
            self.add_common_files_tar(tf, f"sivert-{self.version}")
            
            # Add Unix-specific files
            self.add_unix_files(tf, f"sivert-{self.version}", platform)
        
        return package_path
    
    def add_common_files(self, archive, base_path: str):
        """Add common files to archive."""
        common_files = [
            ("README.md", "README.md"),
            ("LICENSE", "LICENSE"),
            ("CHANGELOG.md", "CHANGELOG.md"),
            ("docs/USER_GUIDE.md", "docs/USER_GUIDE.md"),
            ("docs/API_REFERENCE.md", "docs/API_REFERENCE.md"),
        ]
        
        for src, dst in common_files:
            src_path = Path(src)
            if src_path.exists():
                if isinstance(archive, zipfile.ZipFile):
                    archive.write(src_path, f"{base_path}/{dst}")
                else:  # tarfile
                    archive.add(src_path, f"{base_path}/{dst}")
    
    def add_common_files_tar(self, tf: tarfile.TarFile, base_path: str):
        """Add common files to tar archive."""
        self.add_common_files(tf, base_path)
    
    def add_windows_files(self, zf: zipfile.ZipFile, base_path: str):
        """Add Windows-specific files."""
        # Create install script
        install_script = f"""@echo off
echo Installing Sivert v{self.version}...

set INSTALL_DIR=%ProgramFiles%\\Sivert
if not exist "%INSTALL_DIR%" mkdir "%INSTALL_DIR%"

xcopy /E /I /Y bin "%INSTALL_DIR%\\bin"
xcopy /E /I /Y lib "%INSTALL_DIR%\\lib"
xcopy /E /I /Y docs "%INSTALL_DIR%\\docs"

echo Adding to PATH...
setx PATH "%PATH%;%INSTALL_DIR%\\bin" /M

echo Installation complete!
echo Run 'sivert --version' to verify installation.
pause
"""
        zf.writestr(f"{base_path}/install.bat", install_script)
        
        # Create uninstall script
        uninstall_script = f"""@echo off
echo Uninstalling Sivert v{self.version}...

set INSTALL_DIR=%ProgramFiles%\\Sivert
if exist "%INSTALL_DIR%" (
    rmdir /S /Q "%INSTALL_DIR%"
    echo Sivert has been uninstalled.
) else (
    echo Sivert is not installed.
)

echo Note: You may need to manually remove Sivert from your PATH.
pause
"""
        zf.writestr(f"{base_path}/uninstall.bat", uninstall_script)
    
    def add_unix_files(self, tf: tarfile.TarFile, base_path: str, platform: str):
        """Add Unix-specific files."""
        # Create install script
        install_script = f"""#!/bin/bash
set -e

echo "Installing Sivert v{self.version}..."

INSTALL_DIR="/usr/local"
if [ "$EUID" -ne 0 ]; then
    echo "Please run as root (use sudo)"
    exit 1
fi

# Copy binaries
cp -r bin/* "$INSTALL_DIR/bin/"
chmod +x "$INSTALL_DIR/bin/sivert"
chmod +x "$INSTALL_DIR/bin/sivpm"
chmod +x "$INSTALL_DIR/bin/sivfmt"
chmod +x "$INSTALL_DIR/bin/sivdb"
chmod +x "$INSTALL_DIR/bin/sivlsp"

# Copy libraries
if [ -d "lib" ]; then
    cp -r lib/* "$INSTALL_DIR/lib/"
fi

# Copy documentation
if [ -d "docs" ]; then
    mkdir -p "$INSTALL_DIR/share/doc/sivert"
    cp -r docs/* "$INSTALL_DIR/share/doc/sivert/"
fi

# Update library cache
if command -v ldconfig >/dev/null 2>&1; then
    ldconfig
fi

echo "Installation complete!"
echo "Run 'sivert --version' to verify installation."
"""
        
        # Add install script to tar
        install_info = tarfile.TarInfo(f"{base_path}/install.sh")
        install_info.size = len(install_script.encode())
        install_info.mode = 0o755
        tf.addfile(install_info, io.BytesIO(install_script.encode()))
    
    def create_source_package(self) -> Path:
        """Create source code package."""
        print("Creating source package...")
        
        package_name = f"sivert-{self.version}-src.tar.gz"
        package_path = self.output_dir / package_name
        
        with tarfile.open(package_path, 'w:gz') as tf:
            # Add source files
            source_dirs = ['src', 'include', 'stdlib', 'tools', 'tests', 'docs', 'scripts']
            source_files = ['CMakeLists.txt', 'README.md', 'LICENSE', 'CHANGELOG.md']
            
            base_path = f"sivert-{self.version}-src"
            
            for src_dir in source_dirs:
                src_path = Path(src_dir)
                if src_path.exists():
                    for file_path in src_path.rglob("*"):
                        if file_path.is_file() and not self.should_exclude_source_file(file_path):
                            rel_path = file_path.relative_to(".")
                            tf.add(file_path, f"{base_path}/{rel_path}")
            
            for src_file in source_files:
                src_path = Path(src_file)
                if src_path.exists():
                    tf.add(src_path, f"{base_path}/{src_file}")
        
        return package_path
    
    def should_exclude_source_file(self, file_path: Path) -> bool:
        """Check if source file should be excluded."""
        exclude_patterns = [
            '.git', '__pycache__', '*.pyc', '*.pyo',
            'build', 'build-*', '.vs', '.vscode',
            '*.tmp', '*.log', '*.cache'
        ]
        
        path_str = str(file_path)
        for pattern in exclude_patterns:
            if pattern in path_str or file_path.name.endswith(pattern.lstrip('*')):
                return True
        
        return False
    
    def create_universal_installer(self, packages: List[Path]) -> Path:
        """Create universal installer script."""
        print("Creating universal installer...")
        
        installer_name = f"sivert-{self.version}-installer.py"
        installer_path = self.output_dir / installer_name
        
        installer_script = f'''#!/usr/bin/env python3
"""
Universal Sivert Installer v{self.version}
"""

import os
import sys
import platform
import urllib.request
import tarfile
import zipfile
import tempfile
import shutil
from pathlib import Path

VERSION = "{self.version}"
BASE_URL = "https://github.com/sivert-lang/sivert/releases/download/v{self.version}"

def detect_platform():
    """Detect current platform."""
    system = platform.system().lower()
    machine = platform.machine().lower()
    
    if system == "linux":
        if machine in ["x86_64", "amd64"]:
            return "linux-x64"
        elif machine in ["aarch64", "arm64"]:
            return "linux-arm64"
    elif system == "darwin":
        if machine in ["x86_64", "amd64"]:
            return "macos-x64"
        elif machine in ["arm64", "aarch64"]:
            return "macos-arm64"
    elif system == "windows":
        if machine in ["x86_64", "amd64"]:
            return "windows-x64"
        elif machine in ["arm64", "aarch64"]:
            return "windows-arm64"
    
    raise RuntimeError(f"Unsupported platform: {{system}} {{machine}}")

def download_package(platform):
    """Download package for platform."""
    if platform.startswith("windows"):
        package_name = f"sivert-{{VERSION}}-{{platform}}.zip"
    else:
        package_name = f"sivert-{{VERSION}}-{{platform}}.tar.gz"
    
    url = f"{{BASE_URL}}/{{package_name}}"
    
    print(f"Downloading {{package_name}}...")
    with urllib.request.urlopen(url) as response:
        with tempfile.NamedTemporaryFile(delete=False) as tmp_file:
            shutil.copyfileobj(response, tmp_file)
            return tmp_file.name

def install_package(package_path, platform):
    """Install package."""
    print(f"Installing Sivert v{{VERSION}}...")
    
    with tempfile.TemporaryDirectory() as tmp_dir:
        # Extract package
        if platform.startswith("windows"):
            with zipfile.ZipFile(package_path, 'r') as zf:
                zf.extractall(tmp_dir)
        else:
            with tarfile.open(package_path, 'r:gz') as tf:
                tf.extractall(tmp_dir)
        
        # Run platform-specific installer
        extracted_dir = Path(tmp_dir) / f"sivert-{{VERSION}}"
        
        if platform.startswith("windows"):
            install_script = extracted_dir / "install.bat"
            os.system(f'"{install_script}"')
        else:
            install_script = extracted_dir / "install.sh"
            os.system(f'sudo bash "{install_script}"')

def main():
    """Main installer function."""
    print(f"Sivert Universal Installer v{{VERSION}}")
    print("=" * 40)
    
    try:
        platform = detect_platform()
        print(f"Detected platform: {{platform}}")
        
        package_path = download_package(platform)
        install_package(package_path, platform)
        
        # Cleanup
        os.unlink(package_path)
        
        print("\\nInstallation complete!")
        print("Run 'sivert --version' to verify installation.")
        
    except Exception as e:
        print(f"Installation failed: {{e}}", file=sys.stderr)
        sys.exit(1)

if __name__ == "__main__":
    main()
'''
        
        with open(installer_path, 'w') as f:
            f.write(installer_script)
        
        # Make executable on Unix
        if os.name != 'nt':
            os.chmod(installer_path, 0o755)
        
        return installer_path
    
    def generate_checksums(self, packages: List[Path]):
        """Generate SHA256 checksums for all packages."""
        print("Generating checksums...")
        
        checksums_path = self.output_dir / "SHA256SUMS"
        
        with open(checksums_path, 'w') as f:
            for package in packages:
                sha256_hash = hashlib.sha256()
                with open(package, 'rb') as pf:
                    for chunk in iter(lambda: pf.read(4096), b""):
                        sha256_hash.update(chunk)
                
                checksum = sha256_hash.hexdigest()
                f.write(f"{checksum}  {package.name}\\n")
        
        print(f"Checksums written to {checksums_path}")
    
    def create_package_index(self, packages: List[Path]):
        """Create package index JSON."""
        print("Creating package index...")
        
        index = {
            "version": self.version,
            "release_date": "2026-01-01",  # This would be set by CI
            "packages": []
        }
        
        for package in packages:
            package_info = {
                "name": package.name,
                "size": package.stat().st_size,
                "sha256": self.get_file_hash(package),
                "download_url": f"https://github.com/LuizSudo/sivert/releases/download/v{self.version}/{package.name}"
            }
            index["packages"].append(package_info)
        
        index_path = self.output_dir / "packages.json"
        with open(index_path, 'w') as f:
            json.dump(index, f, indent=2)
        
        print(f"Package index written to {index_path}")
    
    def get_file_hash(self, file_path: Path) -> str:
        """Get SHA256 hash of file."""
        sha256_hash = hashlib.sha256()
        with open(file_path, 'rb') as f:
            for chunk in iter(lambda: f.read(4096), b""):
                sha256_hash.update(chunk)
        return sha256_hash.hexdigest()

def main():
    parser = argparse.ArgumentParser(description="Create Sivert release packages")
    parser.add_argument("--version", required=True, help="Release version")
    parser.add_argument("--artifacts-dir", required=True, help="Artifacts directory")
    parser.add_argument("--output-dir", required=True, help="Output directory")
    
    args = parser.parse_args()
    
    packager = ReleasePackager(args.version, args.artifacts_dir, args.output_dir)
    packager.create_packages()

if __name__ == "__main__":
    main()
