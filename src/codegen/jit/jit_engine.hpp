#pragma once
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/IR/Module.h>
#include <functional>
#include <memory>
#include <string>

namespace sivert::codegen {

class JITEngine {
 public:
  JITEngine();
  ~JITEngine();

  bool initialize();
  bool add_module(std::unique_ptr<llvm::Module> module);

  void* lookup_symbol(const std::string& name);

  template <typename FuncType>
  FuncType get_function(const std::string& name) {
    void* addr = lookup_symbol(name);
    return reinterpret_cast<FuncType>(addr);
  }

  bool execute_function(const std::string& name);

  void enable_optimization(bool enable) { optimize_ = enable; }
  void set_optimization_level(unsigned level) { opt_level_ = level; }

  const std::string& get_error() const { return error_; }
  bool has_error() const { return !error_.empty(); }

 private:
  std::unique_ptr<llvm::orc::LLJIT> jit_;
  bool optimize_{false};
  unsigned opt_level_{2};
  std::string error_;

  void optimize_module(llvm::Module* module);
};

using JITCompiledFunction = std::function<int()>;

class JITCompiler {
 public:
  static JITCompiledFunction compile_function(llvm::Module* module,
                                              const std::string& func_name);
  static bool execute_entry(llvm::Module* module, const std::string& func_name,
                            unsigned opt_level = 2);
  static bool execute_main(llvm::Module* module);
};

}  // namespace sivert::codegen
