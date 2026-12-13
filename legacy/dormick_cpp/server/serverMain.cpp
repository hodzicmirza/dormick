#include "../shared/Classes.h"
#include "../shared/Objects.h"
#include <algorithm>
#include <iostream>
#include <netinet/in.h>
#include <ostream>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

DormickServer::DormickServer() : running(true) {
  // CHANNEL INITIALIZATION

  Channel mainChannel; // main channel for DormickServer

  mainChannel.channelId = 1;
  mainChannel.channelName = "MAIN CHANNEL";
  mainChannel.channelPassword = "";
  mainChannel.maxUsers = 10;
  this->channels[1] = mainChannel;

  Channel games;
  games.channelId = 2;
  games.channelName = "Games";
  games.channelPassword = "";
  games.maxUsers = 10;
  this->channels[2] = games;
}

DormickServer::~DormickServer() { stop(); }

int DormickServer::startServer(int port) {
  // create the socket
  this->listeningSocket = socket(AF_INET, SOCK_STREAM, 0);
  if (listeningSocket == -1) {
    std::cerr << " Error creating the socket!" << std::endl;
    return -1;
  }

  int keepalive = 1;
  if (setsockopt(this->listeningSocket, SOL_SOCKET, SO_KEEPALIVE, &keepalive,
                 sizeof(keepalive)) == -1) {
    std::cerr << "Warning: cannot set keepalive on the listening socket"
              << std::endl;
  }

  // bind the port
  sockaddr_in hint;
  hint.sin_family = AF_INET;
  hint.sin_port = htons(port);
  hint.sin_addr.s_addr = INADDR_ANY; // listen on any, 0.0.0.0

  // try to bind
  if (bind(listeningSocket, (sockaddr *)&hint, sizeof(hint)) == -1) {
    std::cerr << "Error binding the port!" << std::endl;
    close(this->listeningSocket);
    return -2;
  }

  // LISTEN ON THE PORT
  if (listen(listeningSocket, SOMAXCONN) == -1) {
    std::cerr << "Error listening!" << std::endl;
    close(this->listeningSocket);
    return -3;
  }

  std::cout << "DormickServer started on port " << port << std::endl;
  std::cout << "Channels:" << std::endl;
  for (auto &channel : channels) {
    std::cout << " " << channel.second.channelId << ". " << channel.second.channelName
              << std::endl;
  }

  return 0;
}

void DormickServer::acceptUsers() {
  while (running) {
    sockaddr_in user;
    socklen_t userLength = sizeof(user);

    int userSocket =
        accept(listeningSocket, (sockaddr *)&user, &userLength);

    if (userSocket == -1) {
      std::cerr << "Error accepting a user!" << std::endl;
      continue;
    }

    // SEND THEM THE CHANNEL LIST
    // sendChannelList(userSocket);
    int keepalive = 1;
    if (setsockopt(userSocket, SOL_SOCKET, SO_KEEPALIVE, &keepalive,
                   sizeof(keepalive)) == -1) {
      std::cerr << "Warning: cannot set keepalive for the user"
                << std::endl;
    }
    // START A THREAD FOR THE USER
    std::thread(&DormickServer::handleUser, this, userSocket).detach();
  }
}

void DormickServer::handleUser(int userSocket) {
  char buffer[4096];
  User newUser;
  newUser.socket = userSocket;
  newUser.channelId = -1;
  newUser.isSpeaking = false;

  // get the address
  sockaddr_in address;
  socklen_t addressSize = sizeof(address);
  getpeername(userSocket, (sockaddr *)&address, &addressSize);
  newUser.address = address;

  this->users[userSocket] = newUser;

  std::cout << "New user connected: " << inet_ntoa(address.sin_addr)
            << std::endl;
  while (running) {
    memset(buffer, 0, 4096);
    int bytesReceived = recv(userSocket, buffer, 4096, 0);
    if (bytesReceived <= 0) {
      handleDisconnect(userSocket);
      break;
    }

    Commands command = static_cast<Commands>(buffer[0]);

    switch (command) {
    case CMD_LOGIN:
      handleLogin(userSocket, buffer, bytesReceived);
      break;

    case CMD_JOIN_CHANNEL:
      handleJoinChannel(userSocket, buffer, bytesReceived);
      break;

    case CMD_LEAVE_CHANNEL:
      handleLeaveChannel(userSocket);
      break;

    case CMD_AUDIO_DATA:
      handleAudioData(userSocket, buffer, bytesReceived);
      break;

    case CMD_CHANNEL_LIST:
      sendChannelList(userSocket);
      break;

    case CMD_CHANNEL_MESSAGE:
      handleChannelMessage(userSocket, buffer, bytesReceived);
      break;

    case CMD_DISCONNECT:
      handleDisconnect(userSocket);
      break;

    default:
      std::cout << "Unknown command from: "
                << this->users.at(userSocket).username
                << std::endl;
    }
  }
}

void DormickServer::handleLogin(int userSocket, char *buffer, int length) {
  if (length < 2) {
    return;
  }

  std::string username(buffer + 1, length - 1);
  this->users[userSocket].username = username;

  std::cout << "A user logged in with the name: " << username << std::endl;

  char response[2] = {CMD_LOGIN, 1};
  send(userSocket, response, 2, 0);

  // sendChannelList(userSocket);
  broadcastUserList();
}

void DormickServer::handleJoinChannel(int userSocket, char *buffer,
                                      int size) {
  if (size < 2) {
    std::cout << "EXIT because the size is less than 3" << std::endl;
    return;
  }

  int channelId = buffer[1];
  std::string channelPassword(buffer + 2, size - 2);
  if (this->channels.find(channelId) == this->channels.end()) {
    char response[2] = {CMD_JOIN_CHANNEL, 0};
    send(userSocket, response, 2, 0);
    return;
  }

  Channel &channel = this->channels.at(channelId);

  if (channel.channelPassword != channelPassword) {
    std::cout << "Wrong password: " << channelPassword << std::endl;
    char response[2] = {CMD_JOIN_CHANNEL, 0};
    send(userSocket, response, 2, 0);
    return;
  }

  if (channel.userSockets.size() >= channel.maxUsers) {
    char response[2] = {CMD_JOIN_CHANNEL, 0};
    send(userSocket, response, 2, 0);
    return;
  }

  if (this->users[userSocket].channelId != -1) {
    handleLeaveChannel(userSocket);
  }

  this->users[userSocket].channelId = channelId;
  channel.userSockets.push_back(userSocket);
  char response[3] = {CMD_JOIN_CHANNEL, 1, static_cast<char>(channelId)};
  send(userSocket, response, 3, 0);

  std::cout << "User: " << this->users.at(userSocket).username
            << " joined channel " << channel.channelName << std::endl;

  broadcastToChannel(channelId, (char *)"\x03", 1, userSocket);
  broadcastUserList();
}

void DormickServer::handleLeaveChannel(int userSocket) {
  if (this->users.find(userSocket) == this->users.end()) {
    return;
  }

  User &user = this->users.at(userSocket);
  if (user.channelId == -1) {
    return;
  }

  int oldChannel = user.channelId;

  Channel &channel = this->channels.at(oldChannel);
  auto it = std::find(channel.userSockets.begin(),
                      channel.userSockets.end(), userSocket);
  if (it != channel.userSockets.end()) {
    channel.userSockets.erase(it);
  }

  user.channelId = -1;

  std::cout << "User " << user.username << " left channel "
            << oldChannel << std::endl;

  broadcastToChannel(oldChannel, (char *)"\x04", 1, userSocket);
  broadcastUserList();
}

void DormickServer::handleChannelMessage(int userSocket, char *buffer,
                                         int size) {
  if (size < 2) {
    return;
  }

  if (this->users.find(userSocket) == this->users.end()) {
    return;
  }
  User &user = this->users.at(userSocket);

  if (user.channelId == -1) {
    std::cout << "User " << user.username
              << " tried to send a message, but is not in a channel" << std::endl;
    return;
  }

  std::string message(buffer + 1, size - 1);
  std::string messageText = user.username + ": " + message;
  std::string packetToSend;
  packetToSend += static_cast<char>(CMD_CHANNEL_MESSAGE);
  packetToSend += messageText;

  auto messageTime = std::chrono::system_clock::now();
  auto time = std::chrono::system_clock::to_time_t(messageTime);
  std::string timeStr = std::ctime(&time);
  timeStr.pop_back();

  std::cout << "\r\033[2K";
  std::cout << "[" << timeStr.substr(11, 5) << "] " << user.username
            << ": " << message << std::endl;

  broadcastToChannel(user.channelId, (char *)packetToSend.c_str(),
                     packetToSend.length(), -1);
}

void DormickServer::handleAudioData(int userSocket, char *buffer,
                                    int size) {
  if (size < 2) {
    return;
  }
  int channelId = buffer[1];
  char *audioData = buffer + 2;
  int audioSize = size - 2;

  broadcastToChannel(channelId, buffer, size, userSocket);
}

void DormickServer::handleDisconnect(int userSocket) {
  if (this->users.find(userSocket) == this->users.end()) {
    return;
  }

  User &user = this->users.at(userSocket);
  // Safe print - check whether they were in a channel
  if (user.channelId != -1 &&
      this->channels.find(user.channelId) != this->channels.end()) {
    std::cout << "User " << user.username << " left channel "
              << this->channels.at(user.channelId).channelName << std::endl;
  } else {
    std::cout << "User " << user.username
              << " disconnected (was not in a channel)" << std::endl;
  }

  handleLeaveChannel(userSocket);
  this->users.erase(userSocket);
  close(userSocket);
  broadcastUserList();
}

void DormickServer::broadcastToChannel(int channelId, char *data, int size,
                                       int socket) {
  if (this->channels.find(channelId) == this->channels.end()) {
    return;
  }

  Channel &channel = this->channels.at(channelId);

  for (int userSocket : channel.userSockets) {
    if (userSocket != socket || socket == -1) {
      send(userSocket, data, size, 0);
    }
  }
}

void DormickServer::broadcastToAll(char *data, int size, int socket) {
  for (auto &user : this->users) {
    if (user.first != socket) {
      send(user.first, data, size, 0);
    }
  }
}

void DormickServer::sendChannelList(int userSocket) {
  std::string response;
  response += static_cast<char>(CMD_CHANNEL_LIST);

  for (auto &channel : this->channels) {
    response += static_cast<char>(channel.first);
    response += channel.second.channelName;
    response += '\0';
    response += channel.second.channelPassword.empty() ? 0 : 1;
    response += static_cast<char>(channel.second.maxUsers);
  }

  send(userSocket, response.c_str(), response.length(), 0);
}

void DormickServer::broadcastUserList() {
  std::string response;
  response += static_cast<char>(CMD_USER_LIST);

  for (auto &user : this->users) {
    response += user.second.username;
    response += '\0';
    // response += static_cast<char>(user.second.channelId);
    // response += user.second.isSpeaking ? 1 : 0;
  }

  broadcastToAll((char *)response.c_str(), response.length());
}

void DormickServer::stop() {
  running = false;
  close(listeningSocket);
}
