#include <iostream>

#include "config.h"
#include "server.h"

int main(int argc, char** argv) {
  dormick::ServerConfig cfg;
  std::string error;
  if (!dormick::parseArgs(argc, argv, cfg, error)) {
    if (!error.empty()) {
      std::cerr << "Greska: " << error << "\n\n";
      std::cerr << dormick::usageText();
      return 2;
    }
    std::cout << dormick::usageText();
    return 0;
  }

  dormick::Server server(cfg);
  if (!server.start()) {
    std::cerr << "Server se nije mogao pokrenuti na " << cfg.bindAddress << ":" << cfg.port
              << " (da li je port zauzet?)" << std::endl;
    return 1;
  }

  // Crow sam hvata Ctrl+C (SIGINT) i SIGTERM (systemctl stop) i uredno gasi server.
  server.wait();
  std::cout << "Server zaustavljen." << std::endl;
  return 0;
}
