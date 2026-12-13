#include "../shared/Classes.h"
#include "../shared/Objects.h"
#include "clientAudio.h"
#include <arpa/inet.h>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <ctime>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
DormickClient::DormickClient() : currentChannel(-1), connected(false) {};

DormickClient::~DormickClient() {
  if (this->connected) {
    std::cout << "Disconnecting the client" << std::endl;
    disconnect();
  }
}

int DormickClient::connectToServer(const std::string &serverIP, int port) {
  this->serverSocket = socket(AF_INET, SOCK_STREAM, 0);
  if (this->serverSocket == -1) {
    std::cerr << "Error creating the socket!" << std::endl;
    return -1;
  }

  int keepalive = 1;
  if (setsockopt(this->serverSocket, SOL_SOCKET, SO_KEEPALIVE, &keepalive,
                 sizeof(keepalive)) == -1) {
    std::cerr << "Warning: cannot set keepalive for the user"
              << std::endl;
  }
  // bind port
  sockaddr_in serverAddress;
  serverAddress.sin_family = AF_INET;
  serverAddress.sin_port = htons(port);

  if (inet_pton(AF_INET, serverIP.c_str(), &serverAddress.sin_addr) <= 0) {
    std::cerr << "Invalid IP address!" << std::endl;
    return -2;
  }

  // connect
  if (connect(this->serverSocket, (sockaddr *)&serverAddress,
              sizeof(serverAddress)) == -1) {

    std::cerr << "Error connecting to the server!" << std::endl;
    return -3;
  }

  this->connected = true;
  std::cout << "Connected to the server!!" << std::endl;

  std::thread(&DormickClient::receiveMessages, this).detach();

  return 0;
}

void DormickClient::login(const std::string &username) {
  this->username = username;

  std::string packet;
  packet += static_cast<char>(CMD_LOGIN);
  packet += username;

  send(this->serverSocket, packet.c_str(), packet.length(), 0);
  std::cout << "Logging in as " << username << std::endl;

  audioCapture.initAudio();
}

void DormickClient::joinChannel(int channelId, const std::string &password) {
  std::string packet;
  packet += static_cast<char>(CMD_JOIN_CHANNEL);
  packet += static_cast<char>(channelId);
  packet += password;

  send(serverSocket, packet.c_str(), packet.length(), 0);

  std::cout << "Sending a request to join channel " << channelId << std::endl;
}

void DormickClient::leaveChannel() {
  char packet[1] = {CMD_LEAVE_CHANNEL};

  send(this->serverSocket, packet, 1, 0);
}

void DormickClient::sendAudio(const char *audioData, int size) {
  std::string packet;
  packet += static_cast<char>(CMD_AUDIO_DATA);
  packet.append(audioData, size);

  send(this->serverSocket, packet.c_str(), packet.size(), 0);
}

void DormickClient::sendMessage(const std::string &message) {
  if (!this->connected || this->currentChannel == -1) {
    std::cerr << "You are not in a channel, join a channel first!" << std::endl;
    return;
  }

  std::string packet;
  packet += static_cast<char>(CMD_CHANNEL_MESSAGE);
  packet += message;

  send(serverSocket, packet.c_str(), packet.length(), 0);
}

void DormickClient::disconnect() {
  if (connected) {
    char packet[1] = {CMD_DISCONNECT};
    send(this->serverSocket, packet, 1, 0);
    close(this->serverSocket);
    this->connected = false;
  }
}

void DormickClient::printChannels() {
  char packet[1] = {CMD_CHANNEL_LIST};
  send(this->serverSocket, packet, 1, 0);
}

void DormickClient::printProfile() {
  std::cout << "MY PROFILE" << std::endl;
  std::cout << "User name: " << this->username << std::endl;
  std::cout << "Status: " << (this->connected ? "connected" : "not connected")
            << std::endl;
  std::cout << "Socket: " << this->serverSocket << std::endl;
  std::cout << "current channel: ";
  if (this->currentChannel == -1) {
    std::cout << "You are not in a channel" << std::endl;
  } else {
    std::cout << "Channel: " << this->currentChannel << std::endl;
  }
}

void DormickClient::receiveMessages() {
  char buffer[4096];

  while (connected) {
    memset(buffer, 0, 4096);
    int bytesReceived = recv(this->serverSocket, buffer, 4096, 0);

    if (bytesReceived <= 0) {
      std::cerr << "Lost the connection to the server!!" << std::endl;
      break;
    }

    Commands cmd = static_cast<Commands>(buffer[0]);

    switch (cmd) {
    case CMD_LOGIN:
      if (buffer[1] == 1) {
        std::cout << "Logged in!" << std::endl;
      }
      break;

    case CMD_JOIN_CHANNEL:
      if (buffer[1] == 1) {
        this->currentChannel = buffer[2];
        std::cout << "You joined channel " << this->currentChannel << std::endl;
      } else {
        std::cout << "Cannot join the channel!" << std::endl;
      }
      break;

    case CMD_CHANNEL_LIST:
      showChannels(buffer, bytesReceived);
      break;

    case CMD_USER_LIST:
      showUsers(buffer, bytesReceived);
      break;

    case 3:
      std::cout << "Someone joined the channel!" << std::endl;
      break;

    case CMD_AUDIO_DATA: {
      int channelId = buffer[1];
      char *audioData = buffer + 2;
      int audioSize = bytesReceived - 2;

      if (this->currentChannel == channelId) {
        audioCapture.addAudioForPlayback(audioData, audioSize);
      }
      break;
    }

    case CMD_DISCONNECT:
      std::cout << "The server is closing the connection" << std::endl;
      this->connected = false;
      break;

    case CMD_CHANNEL_MESSAGE: {
      std::string message(buffer + 1, bytesReceived - 1);

      size_t pos = message.find(": ");
      if (pos != std::string::npos) {
        std::string sender = message.substr(0, pos);
        std::string text = message.substr(pos + 2);

        printMessage(sender, text);
      }
      break;
    }

    default:
      std::cout << "Unknown command: " << (int)cmd << std::endl;
      break;
    }
  }
}

void DormickClient::showChannels(char *buffer, int size) {
  std::cout << std::endl << "CHANNELS:" << std::endl;

  int pos = 1;
  while (pos < size) {
    int channelId = buffer[pos++];
    std::string channelName;
    while (pos < size && buffer[pos] != '\0') {
      channelName += buffer[pos++];
    }

    pos++; // skip null
    bool hasPassword = buffer[pos++];
    int maxUsersInChannel = buffer[pos++];

    std::cout << " " << channelId << ". " << channelName
              << (hasPassword ? " password" : "") << " max: " << maxUsersInChannel
              << std::endl;
  }
  std::cout << std::endl;
}

void DormickClient::showUsers(char *buffer, int size) {
  std::cout << "USERS ONLINE:" << std::endl;

  int pos = 1;
  while (pos < size) {
    // Read the user name
    std::string userName;
    while (pos < size && buffer[pos] != '\0') {
      userName += buffer[pos++];
    }
    if (pos < size && buffer[pos] == '\0') {
      pos++; // ← THIS WAS MISSING!
    }
    // Print
    std::cout << " " << userName << std::endl;
  }
}

void DormickClient::startAudio() {
  if (!this->connected) {
    std::cerr << "You are not connected to the server" << std::endl;
    return;
  }
  if (this->currentChannel == -1) {
    std::cerr << "You are not connected to that channel" << std::endl;
    return;
  }

  audioCapture.startRecording(this->serverSocket, this->currentChannel);
}

void DormickClient::stopAudio() { audioCapture.stopRecording(); }

void DormickClient::printMessage(const std::string &sender,
                                 const std::string &message) {
  auto messageTime = std::chrono::system_clock::now();
  auto time = std::chrono::system_clock::to_time_t(messageTime);
  std::string timeStr = std::ctime(&time);
  timeStr.pop_back();
  std::cout << "\r\033[2K";
  std::cout << "[" << timeStr.substr(11, 5) << "] " << sender << ": "
            << message << std::endl;
}
