#include <iostream>

#include "config.h"
#include "server.h"

int main(int argc, char** argv) {
  dormick::ServerConfig cfg;
  std::string error;
  if (!dormick::parseArgs(argc, argv, cfg, error)) {
    if (!error.empty()) {
      std::cerr << "Error: " << error << "\n\n";
      std::cerr << dormick::usageText();
      return 2;
    }
    std::cout << dormick::usageText();
    return 0;
  }

  dormick::Server server(cfg);
  if (!server.start()) {
    std::cerr << "Could not start the server on " << cfg.bindAddress << ":" << cfg.port
              << " (is the port already in use?)" << std::endl;
    return 1;
  }

  // Crow catches Ctrl+C (SIGINT) and SIGTERM (systemctl stop) itself and shuts the server down cleanly.
  server.wait();
  std::cout << "Server stopped." << std::endl;
  return 0;
}
