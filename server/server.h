#pragma once

#include <memory>

#include "config.h"

namespace dormick {

// Dormick server. One port does two things:
//   GET /      -> web page (index.html)
//   GET /ws    -> WebSocket for desktop (and later web) clients
//   GET /health   -> short status (to check whether the server is running)
//
// Crow is hidden behind a "pimpl" pointer so the tests and main.cpp do not
// have to include the huge Crow headers.
class Server {
 public:
  explicit Server(ServerConfig cfg);
  ~Server();

  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  // Starts the server in the background and waits until it is up. Returns false if the port is not free.
  bool start();
  // Blocks until the server stops (for main.cpp).
  void wait();
  void stop();

  // The real port (matters when the configuration says 0).
  uint16_t port() const;
  std::size_t userCount() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace dormick
