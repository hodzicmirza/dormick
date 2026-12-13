#include "connection.h"

#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>

namespace dormick {

Connection::Connection() = default;

Connection::~Connection() { close(); }

void Connection::setHandlers(OpenFn onOpen, MessageFn onMessage, CloseFn onClose) {
  onOpen_ = std::move(onOpen);
  onMessage_ = std::move(onMessage);
  onClose_ = std::move(onClose);
}

void Connection::open(const std::string& url) {
  close();
  ws_.reset(new ix::WebSocket());
  ws_->setUrl(url);
  // Ponovno spajanje radimo rucno (dugme "Connect"), ne automatski.
  ws_->disableAutomaticReconnection();
  // WebSocket "ping" okvir svakih 20 s drzi vezu zivom kroz Cloudflare
  // (on zatvara veze koje su ~100 s bez ikakvog saobracaja).
  ws_->setPingInterval(20);
  ws_->setHandshakeTimeout(10);

  ix::SocketTLSOptions tls;
#ifdef DORMICK_CA_FILE
  tls.caFile = DORMICK_CA_FILE;  // mbedTLS na Linuxu ne zna sam naci sistemske certifikate
#else
  tls.caFile = "SYSTEM";  // provjeri certifikat preko sistemskih CA certifikata
#endif
  ws_->setTLSOptions(tls);

  ws_->setOnMessageCallback([this](const ix::WebSocketMessagePtr& msg) {
    switch (msg->type) {
      case ix::WebSocketMessageType::Open:
        if (onOpen_) onOpen_();
        break;
      case ix::WebSocketMessageType::Message:
        if (onMessage_) onMessage_(msg->str, msg->binary);
        break;
      case ix::WebSocketMessageType::Close:
        if (onClose_) onClose_(msg->closeInfo.reason.empty() ? "connection closed" : msg->closeInfo.reason);
        break;
      case ix::WebSocketMessageType::Error:
        if (onClose_) onClose_(msg->errorInfo.reason);
        break;
      default:
        break;
    }
  });
  ws_->start();
}

void Connection::close() {
  if (ws_) {
    ws_->stop();
    ws_.reset();
  }
}

bool Connection::send(const std::string& binary) {
  if (!ws_) return false;
  return ws_->sendBinary(binary).success;
}

bool Connection::isOpen() const { return ws_ && ws_->getReadyState() == ix::ReadyState::Open; }

void initNetworking() { ix::initNetSystem(); }
void shutdownNetworking() { ix::uninitNetSystem(); }

}  // namespace dormick
