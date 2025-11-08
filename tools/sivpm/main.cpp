#include <iostream>
#include "package_manager.hpp"

using namespace sivert::package;

int main(int argc, char* argv[]) {
  return PackageManagerCLI::run(argc, argv);
}
