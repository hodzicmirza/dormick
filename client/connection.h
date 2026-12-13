#pragma once

#include <functional>
#include <memory>
#include <string>

namespace ix {
class WebSocket;
}

namespace dormick {

// A thin wrapper around IXWebSocket. All callbacks are called from
// IXWebSocket's background thread, not from the GUI thread.
class Connection {
 public:
  using OpenFn = std::function<void()>;
  using MessageFn = std::function<void(const std::string& data, bool binary)>;
  using CloseFn = std::function<void(const std::string& reason)>;

  Connection();
  ~Connection();

  void setHandlers(OpenFn onOpen, MessageFn onMessage, CloseFn onClose);

  // Starts connecting in the background and returns right away.
  void open(const std::string& url);
  // Closes the connection and waits for the background thread to finish.
  // Must not be called from a callback!
  void close();

  bool send(const std::string& binary);
  bool isOpen() const;

 private:
  std::unique_ptr<ix::WebSocket> ws_;
  OpenFn onOpen_;
  MessageFn onMessage_;
  CloseFn onClose_;
};

// Network subsystem (matters only on Windows, but harmless everywhere).
void initNetworking();
void shutdownNetworking();

}  // namespace dormick
