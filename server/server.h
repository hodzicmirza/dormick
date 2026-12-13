#pragma once

#include <memory>

#include "config.h"

namespace dormick {

// Dormick server. Na jednom portu radi dvije stvari:
//   GET /      -> web stranica (index.html)
//   GET /ws    -> WebSocket za desktop (i kasnije web) klijente
//   GET /health   -> kratak status (za provjeru da li server radi)
//
// Crow je sakriven iza "pimpl" pokazivaca da testovi i main.cpp ne moraju
// ukljucivati ogromna Crow zaglavlja.
class Server {
 public:
  explicit Server(ServerConfig cfg);
  ~Server();

  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  // Pokrece server u pozadini i ceka da proradi. Vraca false ako port nije slobodan.
  bool start();
  // Blokira dok server ne stane (za main.cpp).
  void wait();
  void stop();

  // Stvarni port (bitno kad je u konfiguraciji 0).
  uint16_t port() const;
  std::size_t userCount() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace dormick
