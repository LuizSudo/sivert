#include "jit_engine.hpp"
#include <llvm/Bitcode/BitcodeReader.h>
#include <llvm/Bitcode/BitcodeWriter.h>
#include <llvm/ExecutionEngine/Orc/ThreadSafeModule.h>
#include <llvm/ExecutionEngine/Orc/ExecutionUtils.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Transforms/Utils/Cloning.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Analysis/TargetTransformInfo.h>
#include <llvm/Analysis/LoopAnalysisManager.h>
#include <llvm/Analysis/CGSCCPassManager.h>
#include <iostream>

namespace sivert::codegen {

JITEngine::JITEngine() {
  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();
  llvm::InitializeNativeTargetAsmParser();
}

JITEngine::~JITEngine() = default;

bool JITEngine::initialize() {
  auto jit_or_err = llvm::orc::LLJITBuilder().create();

  if (!jit_or_err) {
    error_ = "Failed to create JIT: " + llvm::toString(jit_or_err.takeError());
    return false;
  }

  jit_ = std::move(*jit_or_err);
  {
    auto gen_or_err = llvm::orc::DynamicLibrarySearchGenerator::GetForCurrentProcess(
        jit_->getDataLayout().getGlobalPrefix());
    if (!gen_or_err) {
      error_ = "Failed to create symbol generator: " +
               llvm::toString(gen_or_err.takeError());
      return false;
    }
    jit_->getMainJITDylib().addGenerator(std::move(*gen_or_err));
  }

  return true;
}

bool JITEngine::add_module(std::unique_ptr<llvm::Module> module) {
  if (!jit_) {
    error_ = "JIT not initialized";
    return false;
  }

  if (optimize_) {
    optimize_module(module.get());
  }

  llvm::SmallVector<char, 0> bitcode_buffer;
  llvm::raw_svector_ostream bitcode_stream(bitcode_buffer);
  llvm::WriteBitcodeToFile(*module, bitcode_stream);

  auto ctx = std::make_unique<llvm::LLVMContext>();
  auto mem_buffer = llvm::MemoryBuffer::getMemBufferCopy(
      llvm::StringRef(bitcode_buffer.data(), bitcode_buffer.size()),
      "sivert_jit_module.bc");

  auto parsed_or_err =
      llvm::parseBitcodeFile(mem_buffer->getMemBufferRef(), *ctx);
  if (!parsed_or_err) {
    error_ = "Failed to parse bitcode for JIT: " +
             llvm::toString(parsed_or_err.takeError());
    return false;
  }

  auto tsm =
      llvm::orc::ThreadSafeModule(std::move(*parsed_or_err), std::move(ctx));

  if (auto err = jit_->addIRModule(std::move(tsm))) {
    error_ = "Failed to add module: " + llvm::toString(std::move(err));
    return false;
  }

  return true;
}

void* JITEngine::lookup_symbol(const std::string& name) {
  if (!jit_)
    return nullptr;

  auto symbol = jit_->lookup(name);
  if (!symbol) {
    error_ = "Symbol not found: " + name;
    return nullptr;
  }

  return symbol->toPtr<void*>();
}

bool JITEngine::execute_function(const std::string& name) {
  auto func = get_function<int (*)()>(name);
  if (!func)
    return false;

  int result = func();
  return result == 0;
}

void JITEngine::optimize_module(llvm::Module* module) {
  if (!module) {
    return;
  }

  // LLVM 21: Use New Pass Manager for JIT optimization
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  // Create pass builder
  llvm::PassBuilder PB;

  // Register all analysis managers
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Build optimization pipeline for JIT (equivalent to O2)
  // This provides a good balance between compile time and runtime performance
  llvm::ModulePassManager MPM = PB.buildPerModuleDefaultPipeline(
      llvm::OptimizationLevel::O2);

  // Run the optimization pipeline
  MPM.run(*module, MAM);
}

JITCompiledFunction JITCompiler::compile_function(
    llvm::Module* module, const std::string& func_name) {
  if (!module) {
    return []() {
      return -1;
    };  // Error: null module
  }

  // Create JIT engine
  JITEngine engine;
  if (!engine.initialize()) {
    return []() {
      return -1;
    };  // Error: failed to initialize
  }

  // Enable optimization
  engine.enable_optimization(true);
  engine.set_optimization_level(2);

  // Clone module for JIT (original may be used elsewhere)
  auto cloned_module = llvm::CloneModule(*module);
  if (!cloned_module) {
    return []() {
      return -1;
    };  // Error: failed to clone
  }

  // Add module to JIT
  if (!engine.add_module(std::move(cloned_module))) {
    return []() {
      return -1;
    };  // Error: failed to add module
  }

  // Lookup function
  auto func_ptr = engine.get_function<int (*)()>(func_name);
  if (!func_ptr) {
    return []() {
      return -1;
    };  // Error: function not found
  }

  // Return compiled function wrapper
  return [func_ptr]() -> int {
    try {
      return func_ptr();
    } catch (const std::exception& e) {
      std::cerr << "JIT execution error: " << e.what() << std::endl;
      return -1;
    } catch (...) {
      std::cerr << "Unknown JIT execution error" << std::endl;
      return -1;
    }
  };
}

bool JITCompiler::execute_entry(llvm::Module* module,
                                const std::string& func_name) {
  if (!module) {
    std::cerr << "Error: Null module provided to execute_entry" << std::endl;
    return false;
  }

  // Create and initialize JIT engine
  JITEngine engine;
  if (!engine.initialize()) {
    std::cerr << "Error: Failed to initialize JIT engine: "
              << engine.get_error() << std::endl;
    return false;
  }

  // Enable optimization for better performance
  engine.enable_optimization(true);
  engine.set_optimization_level(2);

  // Clone module to avoid ownership issues
  auto cloned_module = llvm::CloneModule(*module);
  if (!cloned_module) {
    std::cerr << "Error: Failed to clone module" << std::endl;
    return false;
  }

  // Add module to JIT
  if (!engine.add_module(std::move(cloned_module))) {
    std::cerr << "Error: Failed to add module to JIT: " << engine.get_error()
              << std::endl;
    return false;
  }

  // Look up entry function
  auto entry_func = engine.get_function<int (*)()>(func_name);
  if (!entry_func) {
    std::cerr << "Error: Entry function not found ('" << func_name
              << "'): " << engine.get_error()
              << std::endl;
    return false;
  }

  // Execute entry function
  try {
    int exit_code = entry_func();

    if (exit_code != 0) {
      std::cerr << "Warning: Main function returned non-zero exit code: "
                << exit_code << std::endl;
    }

    return exit_code == 0;
  } catch (const std::exception& e) {
    std::cerr << "Error: Exception during JIT execution: " << e.what()
              << std::endl;
    return false;
  } catch (...) {
    std::cerr << "Error: Unknown exception during JIT execution" << std::endl;
    return false;
  }
}

bool JITCompiler::execute_main(llvm::Module* module) {
  return execute_entry(module, "main");
}

}  // namespace sivert::codegen
