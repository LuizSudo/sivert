#include "optimizer.hpp"
#include <llvm/Analysis/AliasAnalysis.h>
#include <llvm/Analysis/AssumptionCache.h>
#include <llvm/Analysis/CGSCCPassManager.h>
#include <llvm/Analysis/LoopAnalysisManager.h>
#include <llvm/Analysis/TargetLibraryInfo.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Passes/StandardInstrumentations.h>
#include <llvm/Transforms/IPO/FunctionAttrs.h>
#include <llvm/Transforms/IPO/Inliner.h>
#include <llvm/Transforms/InstCombine/InstCombine.h>
#include <llvm/Transforms/Scalar/DCE.h>
#include <llvm/Transforms/Scalar/GVN.h>
#include <llvm/Transforms/Scalar/LoopUnrollPass.h>
#include <llvm/Transforms/Scalar/Reassociate.h>
#include <llvm/Transforms/Scalar/SCCP.h>
#include <llvm/Transforms/Scalar/SimplifyCFG.h>
#include <llvm/Transforms/Utils/Mem2Reg.h>
#include <sstream>
#include "constant_folding.hpp"
#include "dead_code_elimination.hpp"

namespace sivert::codegen {

std::string OptimizationStats::to_string() const {
  std::ostringstream oss;
  oss << "Optimization Statistics:\n";
  oss << "  Constants folded: " << constants_folded << "\n";
  oss << "  Dead code removed: " << dead_code_removed << "\n";
  oss << "  Functions inlined: " << functions_inlined << "\n";
  oss << "  Loops unrolled: " << loops_unrolled << "\n";
  oss << "  Tail calls optimized: " << tail_calls_optimized << "\n";
  return oss.str();
}

Optimizer::Optimizer(llvm::Module* module) : module_(module) {
  // Enable all passes by default
  enabled_passes_ = {OptimizationPass::CONSTANT_FOLDING,
                     OptimizationPass::DEAD_CODE_ELIMINATION,
                     OptimizationPass::INLINE_FUNCTIONS,
                     OptimizationPass::MEMORY_TO_REGISTER,
                     OptimizationPass::INSTRUCTION_COMBINING};
}

void Optimizer::run_optimization_passes(unsigned opt_level) {
  if (opt_level == 0)
    return;

  // New Pass Manager Implementation
  // Create analysis managers for different levels of IR
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  // Create pass builder for constructing optimization pipelines
  llvm::PassBuilder PB;

  // Register all analysis passes with their respective managers
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);

  // Cross-register analysis managers to enable inter-level analysis
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Create module pass manager for the optimization pipeline
  llvm::ModulePassManager MPM;

  // Build optimization pipeline based on optimization level
  llvm::OptimizationLevel llvm_opt_level;
  switch (opt_level) {
    case 1:
      llvm_opt_level = llvm::OptimizationLevel::O1;
      break;
    case 2:
      llvm_opt_level = llvm::OptimizationLevel::O2;
      break;
    case 3:
    default:
      llvm_opt_level = llvm::OptimizationLevel::O3;
      break;
  }

  // Build the complete optimization pipeline using PassBuilder
  // This handles all pass types (Module, CGSCC, Function, Loop) correctly
  if (llvm_opt_level != llvm::OptimizationLevel::O0) {
    MPM = PB.buildPerModuleDefaultPipeline(llvm_opt_level);
  }

  // Run our custom constant folding and dead code elimination
  // These are always beneficial regardless of optimization level
  run_constant_folding();
  run_dead_code_elimination();

  // Run the complete optimization pipeline
  MPM.run(*module_, MAM);
}

void Optimizer::run_custom_passes(const std::vector<OptimizationPass>& passes) {
  for (auto pass : passes) {
    run_pass(pass);
  }
}

void Optimizer::enable_pass(OptimizationPass pass) {
  if (std::find(enabled_passes_.begin(), enabled_passes_.end(), pass) ==
      enabled_passes_.end()) {
    enabled_passes_.push_back(pass);
  }
}

void Optimizer::disable_pass(OptimizationPass pass) {
  auto it = std::find(enabled_passes_.begin(), enabled_passes_.end(), pass);
  if (it != enabled_passes_.end()) {
    enabled_passes_.erase(it);
  }
}

void Optimizer::run_pass(OptimizationPass pass) {
  switch (pass) {
    case OptimizationPass::CONSTANT_FOLDING:
      run_constant_folding();
      break;
    case OptimizationPass::DEAD_CODE_ELIMINATION:
      run_dead_code_elimination();
      break;
    case OptimizationPass::INLINE_FUNCTIONS:
      run_function_inlining();
      break;
    case OptimizationPass::LOOP_UNROLLING:
      run_loop_unrolling();
      break;
    case OptimizationPass::TAIL_CALL_OPTIMIZATION:
      run_tail_call_optimization();
      break;
    case OptimizationPass::MEMORY_TO_REGISTER:
      run_mem2reg();
      break;
    case OptimizationPass::GLOBAL_VALUE_NUMBERING:
      run_gvn();
      break;
    case OptimizationPass::SCALAR_REPLACEMENT:
      run_scalarrepl();
      break;
    case OptimizationPass::INSTRUCTION_COMBINING:
      run_instcombine();
      break;
    case OptimizationPass::REASSOCIATE:
      run_reassociate();
      break;
    default:
      break;
  }
}

void Optimizer::run_constant_folding() {
  ConstantFolder folder(module_);
  stats_.constants_folded += folder.fold_constants();
}

void Optimizer::run_dead_code_elimination() {
  DeadCodeEliminator eliminator(module_);
  stats_.dead_code_removed += eliminator.eliminate();
}

void Optimizer::run_function_inlining() {
  // New Pass Manager: Function inlining
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM =
      PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O2);
  MPM.run(*module_, MAM);

  stats_.functions_inlined++;
}

void Optimizer::run_loop_unrolling() {
  // New Pass Manager: Loop Unrolling
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM;
  llvm::FunctionPassManager FPM;

  FPM.addPass(llvm::LoopUnrollPass());
  MPM.addPass(llvm::createModuleToFunctionPassAdaptor(std::move(FPM)));

  MPM.run(*module_, MAM);
  stats_.loops_unrolled++;
}

void Optimizer::run_tail_call_optimization() {
  // Tail Call Elimination
  // Note: TailCallElim is now part of the standard optimization pipeline
  // and is typically handled automatically in O2/O3 levels
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Use a standard O2 pipeline which includes tail call elimination
  llvm::ModulePassManager MPM =
      PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O2);

  MPM.run(*module_, MAM);
  stats_.tail_calls_optimized++;
}

void Optimizer::run_mem2reg() {
  // New Pass Manager: Promote Memory to Register
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM;
  llvm::FunctionPassManager FPM;
  FPM.addPass(llvm::PromotePass());
  MPM.addPass(llvm::createModuleToFunctionPassAdaptor(std::move(FPM)));

  MPM.run(*module_, MAM);
}

void Optimizer::run_gvn() {
  // New Pass Manager: Global Value Numbering
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM;
  llvm::FunctionPassManager FPM;
  FPM.addPass(llvm::GVNPass());
  MPM.addPass(llvm::createModuleToFunctionPassAdaptor(std::move(FPM)));

  MPM.run(*module_, MAM);
}

void Optimizer::run_scalarrepl() {
  // New Pass Manager: Scalar Replacement of Aggregates
  // Note: SROA is now integrated into the standard pipeline
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Use O1 pipeline which includes SROA
  llvm::ModulePassManager MPM =
      PB.buildPerModuleDefaultPipeline(llvm::OptimizationLevel::O1);

  MPM.run(*module_, MAM);
}

void Optimizer::run_instcombine() {
  // New Pass Manager: Instruction Combining
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM;
  llvm::FunctionPassManager FPM;
  FPM.addPass(llvm::InstCombinePass());
  MPM.addPass(llvm::createModuleToFunctionPassAdaptor(std::move(FPM)));

  MPM.run(*module_, MAM);
}

void Optimizer::run_reassociate() {
  // New Pass Manager: Reassociate Expressions
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;

  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM;
  llvm::FunctionPassManager FPM;
  FPM.addPass(llvm::ReassociatePass());
  MPM.addPass(llvm::createModuleToFunctionPassAdaptor(std::move(FPM)));

  MPM.run(*module_, MAM);
}

}  // namespace sivert::codegen
