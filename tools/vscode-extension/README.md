# Sivert Language Support for VS Code

Full language support for the Sivert programming language with LSP, formatting, debugging, and more.

## Features

- **Language Server Protocol (LSP)**: Code completion, hover information, go-to-definition, find references, rename symbol
- **Syntax Highlighting**: Full syntax highlighting for Sivert source files
- **Code Formatting**: Integration with `sivfmt` formatter
- **Linting**: Real-time diagnostics and error detection
- **Debugging**: Debug support via `sivdbg` debugger
- **Snippets**: Code snippets for common patterns
- **Package Management**: Integration with `sivpm` package manager

## Requirements

- VS Code 1.74.0 or higher
- Sivert toolchain installed (`sivlsp`, `sivfmt`, `sivpm`, `sivdbg`)

## Installation

### From VS Code Marketplace

1. Open VS Code
2. Go to Extensions (Ctrl+Shift+X)
3. Search for "Sivert Language Support"
4. Click Install

### From Source

```bash
cd tools/vscode-extension
npm install
npm run compile
# Press F5 to launch extension host
```

## Configuration

### Settings

Open VS Code settings (Ctrl+,) and search for "Sivert" to configure:

- `sivert.languageServer.path`: Path to the language server executable
- `sivert.format.enable`: Enable/disable formatting
- `sivert.formatter.style`: Formatting style (default, google, mozilla, webkit, microsoft)
- `sivert.formatOnSave`: Format document on save
- `sivert.diagnostics.enable`: Enable/disable diagnostics
- `sivert.completion.enable`: Enable/disable auto-completion
- `sivert.debugger.path`: Path to the debugger executable

### Example Settings

```json
{
    "sivert.languageServer.path": "/usr/local/bin/sivlsp",
    "sivert.format.enable": true,
    "sivert.formatter.style": "google",
    "sivert.formatOnSave": true,
    "sivert.diagnostics.enable": true
}
```

## Commands

Press `Ctrl+Shift+P` and type "Sivert" to access commands:

- **Sivert: Restart Language Server** - Restart the LSP server
- **Sivert: Show Language Server Output** - View LSP logs
- **Sivert: Compile** - Compile current file
- **Sivert: Run** - Run current file
- **Sivert: Build Project** - Build entire project
- **Sivert: Format Document** - Format current document
- **Sivert: Check Formatting** - Check if document is formatted
- **Sivert Package: Initialize Package** - Create new package
- **Sivert Package: Install Dependencies** - Install dependencies
- **Sivert Package: Add Package** - Add a dependency
- **Sivert Package: Update Packages** - Update all dependencies
- **Sivert Debug: Start Debugging** - Start debug session
- **Sivert: Create New Project** - Create a new Sivert project

## Keybindings

- `Ctrl+Shift+B` / `Cmd+Shift+B`: Compile
- `Ctrl+F5` / `Cmd+F5`: Run
- `F5`: Debug
- `Ctrl+Shift+I` / `Cmd+Shift+I`: Format Document
- `Ctrl+Shift+R` / `Cmd+Shift+R`: Restart Language Server

## Creating a New Project

1. Open VS Code
2. Press `Ctrl+Shift+P`
3. Type "Sivert: Create New Project"
4. Enter project name
5. The extension will create a project structure with:
   - `src/main.sv` - Main entry point
   - `sivpm.json` - Package configuration
   - `.sivfmt.toml` - Formatter configuration

## Debugging

1. Open a Sivert file
2. Set breakpoints by clicking in the gutter
3. Press `F5` or run "Sivert Debug: Start Debugging"

## Troubleshooting

### Language Server Not Starting

1. Check that `sivlsp` is in your PATH
2. Verify the path in settings: `sivert.languageServer.path`
3. Check the output channel: "Sivert Language Server"

### Formatting Not Working

1. Ensure `sivfmt` is installed and in PATH
2. Check the setting `sivert.format.enable`
3. Verify the formatter path: `sivert.formatter.path`

## Contributing

Contributions are welcome! Please submit issues and pull requests on GitHub.

## License

MIT License - See LICENSE file for details.
