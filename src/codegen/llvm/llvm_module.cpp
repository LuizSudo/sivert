#include "llvm_module.hpp"
#include <llvm/Bitcode/BitcodeWriter.h>
#include <llvm/IR/DIBuilder.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Verifier.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/TargetParser/Host.h>  // LLVM 21: moved from Support/Host.h
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Triple.h>
#include <system_error>

namespace sivert::codegen {

LLVMModuleManager::LLVMModuleManager(llvm::LLVMContext& context,
                                     const std::string& module_name)
    : context_(context), module_name_(module_name) {
  module_ = std::make_unique<llvm::Module>(module_name, context);

  // Initialize targets
  llvm::InitializeAllTargetInfos();
  llvm::InitializeAllTargets();
  llvm::InitializeAllTargetMCs();
  llvm::InitializeAllAsmParsers();
  llvm::InitializeAllAsmPrinters();
}

bool LLVMModuleManager::configure_target(
    const std::string& triple, const std::string& cpu,
    const std::vector<std::string>& features) {
  std::string target_triple_str =
      triple.empty() ? llvm::sys::getDefaultTargetTriple() : triple;
  llvm::Triple target_triple(target_triple_str);
  module_->setTargetTriple(target_triple);

  std::string error;
  const llvm::Target* target =
      llvm::TargetRegistry::lookupTarget(target_triple, error);

  if (!target) {
    llvm::errs() << "Error: " << error << "\n";
    return false;
  }

  // Build feature string
  std::string feature_str;
  for (size_t i = 0; i < features.size(); ++i) {
    if (i > 0)
      feature_str += ",";
    feature_str += features[i];
  }

  llvm::TargetOptions opt;
  // LLVM 21: Use Triple-based createTargetMachine
  target_machine_ =
      std::unique_ptr<llvm::TargetMachine>(target->createTargetMachine(
          target_triple, cpu, feature_str, opt, llvm::Reloc::PIC_));

  if (!target_machine_) {
    return false;
  }

  module_->setDataLayout(target_machine_->createDataLayout());
  return true;
}

bool LLVMModuleManager::verify_module(std::string& error_msg) {
  std::string err_str;
  llvm::raw_string_ostream err_stream(err_str);

  if (llvm::verifyModule(*module_, &err_stream)) {
    error_msg = err_str;
    return false;
  }

  return true;
}

void LLVMModuleManager::print_module(llvm::raw_ostream& os) {
  module_->print(os, nullptr);
}

std::string LLVMModuleManager::get_module_ir() {
  std::string ir_str;
  llvm::raw_string_ostream ir_stream(ir_str);
  module_->print(ir_stream, nullptr);
  return ir_str;
}

bool LLVMModuleManager::emit_to_file(const std::string& filename,
                                     llvm::CodeGenFileType file_type) {
  if (!target_machine_) {
    llvm::errs() << "Error: Target machine not configured\n";
    return false;
  }

  std::string verification_error;
  if (!verify_module(verification_error)) {
    llvm::errs() << "Refusing to emit invalid LLVM IR:\n"
                 << verification_error << "\n";
    return false;
  }

  std::error_code ec;
  llvm::raw_fd_ostream dest(filename, ec, llvm::sys::fs::OF_None);

  if (ec) {
    llvm::errs() << "Could not open file: " << ec.message() << "\n";
    return false;
  }

  llvm::legacy::PassManager pass;
  if (target_machine_->addPassesToEmitFile(pass, dest, nullptr, file_type)) {
    llvm::errs() << "TargetMachine can't emit a file of this type\n";
    return false;
  }

  pass.run(*module_);
  dest.flush();

  return true;
}

bool LLVMModuleManager::emit_object_file(const std::string& filename) {
  return emit_to_file(filename, llvm::CodeGenFileType::ObjectFile);
}

bool LLVMModuleManager::emit_assembly(const std::string& filename) {
  return emit_to_file(filename, llvm::CodeGenFileType::AssemblyFile);
}

bool LLVMModuleManager::emit_llvm_ir(const std::string& filename) {
  std::error_code ec;
  llvm::raw_fd_ostream dest(filename, ec, llvm::sys::fs::OF_None);

  if (ec) {
    llvm::errs() << "Could not open file: " << ec.message() << "\n";
    return false;
  }

  module_->print(dest, nullptr);
  dest.flush();

  return true;
}

bool LLVMModuleManager::emit_llvm_bitcode(const std::string& filename) {
  std::error_code ec;
  llvm::raw_fd_ostream dest(filename, ec, llvm::sys::fs::OF_None);

  if (ec) {
    llvm::errs() << "Could not open file: " << ec.message() << "\n";
    return false;
  }

  llvm::WriteBitcodeToFile(*module_, dest);
  dest.flush();

  return true;
}

void LLVMModuleManager::optimize(unsigned opt_level) {
  run_optimization_passes(opt_level);
}

void LLVMModuleManager::run_optimization_passes(unsigned opt_level) {
  if (opt_level == 0)
    return;  // No optimization

  // Create pass builder
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;

  // Register analyses
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Build optimization pipeline based on level
  llvm::ModulePassManager MPM;

  switch (opt_level) {
    case 1:
      MPM = PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O1);
      break;
    case 2:
      MPM = PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O2);
      break;
    case 3:
      MPM = PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O3);
      break;
    default:
      MPM = PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O2);
      break;
  }

  // Run optimization passes
  MPM.run(*module_, MAM);
}

void LLVMModuleManager::enable_debug_info(const std::string& source_file) {
  if (!module_ || source_file.empty()) {
    return;
  }

  // Create DIBuilder for debug info generation
  llvm::DIBuilder di_builder(*module_);

  // Extract directory and filename from source path
  std::string directory = ".";
  std::string filename = source_file;

  size_t last_slash = source_file.find_last_of("/\\");
  if (last_slash != std::string::npos) {
    directory = source_file.substr(0, last_slash);
    filename = source_file.substr(last_slash + 1);
  }

  // Create compile unit (represents the source file)
  llvm::DIFile* di_file = di_builder.createFile(filename, directory);

  // Create compile unit with debug info
  llvm::DICompileUnit* cu = di_builder.createCompileUnit(
      llvm::dwarf::DW_LANG_C_plus_plus_14,  // Language (C++14 as base)
      di_file,                              // File
      "Sivert Compiler",                    // Producer
      false,  // isOptimized (will be set by opt level)
      "",     // Flags
      0,      // Runtime version
      "",     // SplitDebugFilename
      llvm::DICompileUnit::DebugEmissionKind::FullDebug,  // Emission kind
      0,                                                  // DWOId
      true,                                               // SplitDebugInlining
      false  // DebugInfoForProfiling
  );
  
  // Store compile unit for later use in debug info generation
  (void)cu;  // Suppress unused variable warning - will be used for debug info

  // Set module flags for debug info
  module_->addModuleFlag(llvm::Module::Warning, "Debug Info Version",
                         llvm::DEBUG_METADATA_VERSION);

  // Add Dwarf version
  module_->addModuleFlag(llvm::Module::Warning, "Dwarf Version", 4);

  // For Darwin/macOS compatibility
  std::string triple_str = module_->getTargetTriple().str();
  if (triple_str.find("darwin") != std::string::npos ||
      triple_str.find("macos") != std::string::npos) {
    module_->addModuleFlag(llvm::Module::Warning, "CodeView", uint32_t(0));
  }

  // Finalize debug info
  di_builder.finalize();
}

}  // namespace sivert::codegen
