#pragma once

#include <functional>
#include <memory>
#include <string>

namespace ix {
class WebSocket;
}

namespace dormick {

// Tanak omotac oko IXWebSocket-a. Sve povratne funkcije se pozivaju iz
// IXWebSocket-ove pozadinske niti, ne iz GUI niti.
class Connection {
 public:
  using OpenFn = std::function<void()>;
  using MessageFn = std::function<void(const std::string& data, bool binary)>;
  using CloseFn = std::function<void(const std::string& reason)>;

  Connection();
  ~Connection();

  void setHandlers(OpenFn onOpen, MessageFn onMessage, CloseFn onClose);

  // Pokrece spajanje u pozadini i odmah se vraca.
  void open(const std::string& url);
  // Zatvara vezu i ceka da se pozadinska nit zavrsi.
  // Ne smije se zvati iz povratne funkcije!
  void close();

  bool send(const std::string& binary);
  bool isOpen() const;

 private:
  std::unique_ptr<ix::WebSocket> ws_;
  OpenFn onOpen_;
  MessageFn onMessage_;
  CloseFn onClose_;
};

// Mrezni podsistem (bitno samo na Windowsu, ali je bezopasno svugdje).
void initNetworking();
void shutdownNetworking();

}  // namespace dormick
