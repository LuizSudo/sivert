#include <iostream>
#include "debugger.hpp"

using namespace sivert::debugger;

int main(int argc, char* argv[]) {
  auto debugger =
      DebuggerFactory::create_debugger(DebuggerFactory::detect_best_debugger());
  if (!debugger) {
    std::cerr << "Failed to create debugger" << std::endl;
    return 1;
  }

  DebuggerCLI cli(debugger);
  return cli.run(argc, argv);
}
