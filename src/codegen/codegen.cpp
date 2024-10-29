#include "codegen.hpp"
#include <iostream>
#include <sstream>
#include "llvm/llvm_codegen.hpp"

namespace sivert::codegen {

std::string CodeGenStats::to_string() const {
  std::ostringstream oss;
  oss << "Code Generation Statistics:\n";
  oss << "  Functions generated: " << functions_generated << "\n";
  oss << "  Classes generated: " << classes_generated << "\n";
  oss << "  Instructions generated: " << instructions_generated << "\n";
  oss << "  Optimizations applied: " << optimizations_applied << "\n";
  oss << "  Code generation time: " << codegen_time_ms << " ms\n";
  oss << "  Optimization time: " << optimization_time_ms << " ms\n";
  oss << "  Module size: " << module_size_bytes << " bytes\n";
  return oss.str();
}

CodeGenerator::CodeGenerator(const CodeGenOptions& options)
    : options_(options) {}

void CodeGenerator::report_error(const std::string& message) {
  errors_.push_back(message);
  std::cerr << "CodeGen Error: " << message << "\n";
}

std::unique_ptr<CodeGenerator> create_code_generator(
    const CodeGenOptions& options) {
  return std::make_unique<LLVMCodeGenerator>(options);
}

}  // namespace sivert::codegen
