# Sivert Code Formatter (sivfmt)

A production-ready code formatter for the Sivert programming language.

## Features

- **AST-based formatting**: Parses and formats code using the Sivert AST
- **Configurable styles**: Google, Mozilla, Microsoft, WebKit, or custom styles
- **Style checking**: Validates naming conventions, indentation, spacing, and more
- **CI/CD integration**: Built-in support for GitHub Actions, GitLab CI, CircleCI
- **IDE integration**: Settings generators for VS Code and CLion
- **Pre-commit hooks**: Automatic formatting on git commit

## Installation

```bash
# Build from source
cd tools/sivfmt
mkdir build && cd build
cmake ..
make
sudo make install
```

## Usage

### Format files in place
```bash
sivfmt -i src/main.sv
sivfmt -i src/*.sv
```

### Check formatting (CI/CD)
```bash
sivfmt --check src/
sivfmt --check --recursive src/
```

### Use predefined styles
```bash
sivfmt --style=google -i src/
sivfmt --style=mozilla -i src/
```

### Use custom configuration
```bash
sivfmt --config=.sivfmt.toml -i src/
```

### Pipe from stdin
```bash
cat src/main.sv | sivfmt > formatted.sv
```

### Show statistics
```bash
sivfmt --stats -i src/main.sv
```

### Show diff
```bash
sivfmt --diff --check src/main.sv
```

## Configuration File (.sivfmt.toml)

```toml
# Sivert Formatter Configuration
indent_size = 4
use_tabs = false
max_line_length = 100
brace_style = "same_line"  # or "new_line"
space_before_brace = true
space_around_operators = true
```

## Style Guide

### Naming Conventions
- **Functions**: snake_case (`my_function`)
- **Structs/Enums/Traits**: PascalCase (`MyStruct`)
- **Variables**: snake_case (`my_variable`)
- **Constants**: SCREAMING_SNAKE_CASE (`MY_CONST`)

### Brace Styles
- **Same line**: `if (cond) {`
- **New line**: `if (cond)\n{`

## CI/CD Integration

### GitHub Actions
```yaml
name: Format Check
on: [push, pull_request]
jobs:
  format-check:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v3
      - name: Check formatting
        run: sivfmt --check --recursive src/
```

### Pre-commit Hook
```bash
# Generate hook
sivfmt --generate-hook > .git/hooks/pre-commit
chmod +x .git/hooks/pre-commit
```

## IDE Integration

### VS Code
```bash
sivfmt --generate-vscode-settings .
```

### CLion
```bash
sivfmt --generate-clion-settings .
```

## Exit Codes

- `0`: Success / All files formatted correctly
- `1`: Error / Some files need formatting

## License

MIT License - See LICENSE file for details.
