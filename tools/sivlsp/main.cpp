#include <signal.h>
#include <iostream>
#include "lsp_server.hpp"

using namespace sivert::lsp;

std::unique_ptr<LSPServer> server;

void signal_handler(int signal) {
  if (server) {
    server->stop();
  }
  exit(0);
}

int main(int argc, char* argv[]) {
  // Set up signal handling
  signal(SIGINT, signal_handler);
  signal(SIGTERM, signal_handler);

  try {
    // Create and start LSP server
    server = std::make_unique<LSPServer>();
    server->start();

    // Keep the main thread alive
    server->run();

  } catch (const std::exception& e) {
    std::cerr << "LSP Server error: " << e.what() << std::endl;
    return 1;
  }

  return 0;
}
