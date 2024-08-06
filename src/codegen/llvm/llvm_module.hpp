#pragma once
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/Target/TargetMachine.h>
#include <memory>
#include <string>
#include <vector>

namespace sivert::codegen {

class LLVMModuleManager {
 public:
  explicit LLVMModuleManager(llvm::LLVMContext& context,
                             const std::string& module_name);
  ~LLVMModuleManager() = default;

  llvm::Module* get_module() { return module_.get(); }
  const llvm::Module* get_module() const { return module_.get(); }

  // Target configuration
  bool configure_target(const std::string& triple, const std::string& cpu,
                        const std::vector<std::string>& features);
  llvm::TargetMachine* get_target_machine() { return target_machine_.get(); }

  // Module operations
  bool verify_module(std::string& error_msg);
  void print_module(llvm::raw_ostream& os);
  std::string get_module_ir();

  // Output generation
  bool emit_object_file(const std::string& filename);
  bool emit_assembly(const std::string& filename);
  bool emit_llvm_ir(const std::string& filename);
  bool emit_llvm_bitcode(const std::string& filename);

  // Optimization
  void optimize(unsigned opt_level);

  // Debug info
  void enable_debug_info(const std::string& source_file);

 private:
  llvm::LLVMContext& context_;
  std::unique_ptr<llvm::Module> module_;
  std::unique_ptr<llvm::TargetMachine> target_machine_;
  std::string module_name_;

  bool emit_to_file(const std::string& filename,
                    llvm::CodeGenFileType file_type);
  void run_optimization_passes(unsigned opt_level);
};

}  // namespace sivert::codegen
