# Changelog

All notable changes to the Sivert compiler are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **FFI declarations**: the `extern function` keyword declares functions
  implemented outside Sivert. The parser accepts `extern function name(...) ->
  ret` with no body (`is_external`/`body == nullptr` on `FunctionDeclNode`),
  the lexer maps `extern` to `TokenType::EXTERN`, symbols are registered with
  their function type (resolving calls that previously failed with SEM700),
  and code generation emits a prototype with external linkage under the plain
  symbol name, ready to be linked against C libraries via `-l`.
- CLI linking already supported `-l <lib>` / `-L <dir>` / `--static`, which is
  the consumption side of FFI declarations.
- Tests: `ExternFfiTest` suite (frontend) covering no-body declarations,
  callable extern functions (incl. `&long` pointer parameters), the SEM700
  regression for undeclared calls, and rejection of extern bodies.

### Changed
- **Cross-platform build (Fase 1)**: `CMakePresets.json` added so
  `cmake --preset windows-x64-release` (and macOS/Linux presets) work as the
  README documents; the `/tmp` `CMAKE_MODULE_PATH` hack was removed; the
  release `strip` step now uses Apple-compatible `-x` on macOS; tests no
  longer require a system GoogleTest (pinned `googletest v1.16.0` via
  `FetchContent` fallback), so `ctest` works out of the box; the diagnostics
  helpers (`diag_from_violation`, `report_errors_capped`) were moved from
  inside the LLD-only guard to true file scope so the source compiles with
  `SIVERT_HAS_LLD` undefined (official LLVM Windows installs).
- **Cross-platform link (Fase 2)**: on Windows the compiler now links through
  the `lld-link` tool that ships with the official LLVM binaries (override
  at `SIVERT_LLD_TOOL`, or auto-discovery on `PATH`), assembling `/OUT:`,
  `/SUBSYSTEM:CONSOLE`, `/LIBPATH:` for MSVC + Windows SDK (discovered via
  `vswhere`/env vars, no Developer Prompt needed) and the runtime archives.
  `link_executable_lld_coff` and the external path now share
  `windows_link_args()` and both link `sivert_runtime` (falling back to
  `sivert_core`). Runtime archive discovery also searches
  `Release/Debug/RelWithDebInfo/MinSizeRel` subdirectories (multi-config
  generators). On macOS the embedded Mach-O linker auto-detects the SDK via
  `xcrun --show-sdk-path` and ad-hoc code-signs arm64 output; the external
  fallback uses the `c++`/`clang` driver, which resolves the SDK and signs
  itself.

## [1.0.0] - 2026-09-07

### Added
- **Codegen confiável (Fase 3)**: full lowering for the 50-case codegen suite —
  variables, arithmetic/comparison operators, casts, unary/lvalue ops,
  compound assignment, ternary, null, array literals, `for-in`/`for-of`,
  generic method dispatch, and more.
- Two-phase linking with LLD (object file + link) plus a JIT mode
  (`execute_entry(module, name, opt_level)`).
- Relocatable runtime discovery: the compiler locates `libruntime`/`libcore`
  via `SIVERT_RUNTIME_LIB`/`SIVERT_CORE_LIB`, the executable directory, the
  current directory and its subdirectories, and ancestor directories.
- Generated `version.hpp` with git hash, build timestamp, compiler and build
  type; public `sivert::version::*` API.
- `Diagnostic::format_with_context`: rust-style diagnostics
  (`error[CODE]: message` with `--> file:line:col` and a source caret).
- Error flood guard: diagnostics are capped per phase
  (20 shown + "N more errors suppressed").
- Release engineering targets (`tools/CMakeLists.txt`) for `sivlsp`, `sivfmt`,
  `sivpm`, `sivdb`; all four registered with `install()` and an aggregate
  `tools` target.
- Registered and repaired the previously-unbuilt test suites:
  `memory_safety_comprehensive_test`, `type_system_advanced_test`,
  `end_to_end_compilation_test`, `platform_tests`.
- CI aligned with the codebase reality: LLVM 21, CMake-only workflows, no
  unreferenced Rust/Cargo or missing scripts; release uses the maintained
  `softprops/action-gh-release`.

### Fixed
- Memory pool: `MemoryPool` destructor now releases every allocated block;
  `owns()` detects ownership by scanning the stored block list (used by the
  runtime allocation paths).
- `merge_free_blocks` no longer underflows its index when two adjacent free
  blocks are merged at the start of the list.
- Removed the dead `reference_counting` module (and its AST hook) that was
  never wired into the pipeline.
- `version.hpp.in` template placeholders were malformed (`@VAR @`); the
  generated header now expands the version macros and includes `<cstdio>`
  for `snprintf`.
- `sivert.hpp` no longer hardcodes `0.1.0`; it consumes the generated
  `version.hpp` (falling back to `1.0.0` for non-CMake consumers).
- Borrow-checker tests validated against analyzers actually reachable in the
  pipeline (ownership/lifetime/borrow) instead of unimplemented diagnostics.
- Removed the `sivdbg`/`sivdb` product mismatch in the VS Code extension
  documentation and the `sivpm init`/`brew`/`winget` claims that had no
  backing implementation in this repository.

### Changed
- Version bumped to `1.0.0` (`project(Sivert VERSION 1.0.0)`), reflecting Fase 2
  correctness fixes and the Fase 3 codegen implementation.
- `CLI::print_version()` reports the configured version/git hash instead of a
  hardcoded string.

## [0.1.0] - 2025-01-01

### Added
- Initial compiler architecture: lexer, parser (indentation-based), semantic
  analyzer, memory-safety pipeline (ownership/lifetime/borrow), LLVM codegen.
- Next-instruction-only parser with error recovery, `sivlsp`/`sivfmt`/`sivpm`/
  `sivdb` tool skeletons, VS Code extension, docs, and the benchmark suite.

[1.0.0]: https://github.com/LuizSudo/sivert/releases/tag/v1.0.0
[0.1.0]: https://github.com/LuizSudo/sivert/releases/tag/v0.1.0