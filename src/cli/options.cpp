#include "options.hpp"
#include <stdexcept>

namespace sivert::cli {

std::string CompilerOptions::get_output_extension() const {
  switch (output_format) {
    case OutputFormat::EXECUTABLE:
      return "";
    case OutputFormat::OBJECT:
      return ".o";
    case OutputFormat::ASSEMBLY:
      return ".s";
    case OutputFormat::LLVM_IR:
      return ".ll";
    case OutputFormat::LLVM_BC:
      return ".bc";
    case OutputFormat::AST:
      return ".ast";
  }
  return "";
}

std::string optimization_level_to_string(OptimizationLevel level) {
  switch (level) {
    case OptimizationLevel::O0:
      return "O0";
    case OptimizationLevel::O1:
      return "O1";
    case OptimizationLevel::O2:
      return "O2";
    case OptimizationLevel::O3:
      return "O3";
    case OptimizationLevel::Os:
      return "Os";
    case OptimizationLevel::Oz:
      return "Oz";
  }
  return "O0";
}

OptimizationLevel string_to_optimization_level(const std::string& str) {
  if (str == "O0" || str == "0")
    return OptimizationLevel::O0;
  if (str == "O1" || str == "1")
    return OptimizationLevel::O1;
  if (str == "O2" || str == "2")
    return OptimizationLevel::O2;
  if (str == "O3" || str == "3")
    return OptimizationLevel::O3;
  if (str == "Os" || str == "s")
    return OptimizationLevel::Os;
  if (str == "Oz" || str == "z")
    return OptimizationLevel::Oz;
  throw std::invalid_argument("Invalid optimization level: " + str);
}

std::string output_format_to_string(OutputFormat format) {
  switch (format) {
    case OutputFormat::EXECUTABLE:
      return "executable";
    case OutputFormat::OBJECT:
      return "object";
    case OutputFormat::ASSEMBLY:
      return "assembly";
    case OutputFormat::LLVM_IR:
      return "llvm-ir";
    case OutputFormat::LLVM_BC:
      return "llvm-bc";
    case OutputFormat::AST:
      return "ast";
  }
  return "executable";
}

OutputFormat string_to_output_format(const std::string& str) {
  if (str == "exe" || str == "executable")
    return OutputFormat::EXECUTABLE;
  if (str == "obj" || str == "object" || str == "o")
    return OutputFormat::OBJECT;
  if (str == "asm" || str == "assembly" || str == "s")
    return OutputFormat::ASSEMBLY;
  if (str == "ll" || str == "llvm-ir" || str == "ir")
    return OutputFormat::LLVM_IR;
  if (str == "bc" || str == "llvm-bc" || str == "bitcode")
    return OutputFormat::LLVM_BC;
  if (str == "ast")
    return OutputFormat::AST;
  throw std::invalid_argument("Invalid output format: " + str);
}

std::string target_arch_to_string(TargetArch arch) {
  switch (arch) {
    case TargetArch::X86_64:
      return "x86_64";
    case TargetArch::AARCH64:
      return "aarch64";
    case TargetArch::RISCV64:
      return "riscv64";
    case TargetArch::WASM32:
      return "wasm32";
    case TargetArch::NATIVE:
      return "native";
  }
  return "native";
}

TargetArch string_to_target_arch(const std::string& str) {
  if (str == "x86_64" || str == "x86-64" || str == "amd64")
    return TargetArch::X86_64;
  if (str == "aarch64" || str == "arm64")
    return TargetArch::AARCH64;
  if (str == "riscv64" || str == "riscv")
    return TargetArch::RISCV64;
  if (str == "wasm32" || str == "wasm")
    return TargetArch::WASM32;
  if (str == "native" || str == "host")
    return TargetArch::NATIVE;
  throw std::invalid_argument("Invalid target architecture: " + str);
}

}  // namespace sivert::cli
