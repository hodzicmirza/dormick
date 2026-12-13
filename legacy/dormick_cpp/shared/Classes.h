#ifndef CLASSES_H
#define CLASSES_H

#include "Objects.h"
#include "../client/clientAudio.h"
#include "../server/serverAudio.h"
#include <map>
#include <string>

class DormickServer {
private:
  int listeningSocket;
  std::map<int, User> users;
  std::map<int, Channel> channels;
  bool running;

public:
  DormickServer();
  ~DormickServer();

  int startServer(int port);
  void acceptUsers();
  void stop();

private:
  void handleUser(int clientSocket);
  void handleLogin(int socket, char *buffer, int bufferSize);
  void handleJoinChannel(int socket, char *buffer, int bufferSizeVar);
  void handleLeaveChannel(int socket);
  void handleChannelMessage(int socket, char *buffer, int bufferSize);
  void handleAudioData(int socket, char *buffer, int bufferSize);
  void handleDisconnect(int socket);

  void broadcastToChannel(int channelId, char *data, int size,
                          int excludeSocket = -1);
  void broadcastToAll(char *data, int size, int excludeSocket = -1);
  void sendChannelList(int socket);
  void broadcastUserList();
};

class DormickClient {
private:
  int serverSocket;
  std::string username;
  int currentChannel;
  bool connected;
  AudioCapture audioCapture;
  AudioPlayback audioPlayback;

public:
  DormickClient();
  ~DormickClient();

  int connectToServer(const std::string &serverIP, int port);
  void login(const std::string &username);
  void joinChannel(int channelId, const std::string &password);
  void leaveChannel();
  void sendAudio(const char *audioData, int size);
  void sendMessage(const std::string &message);
  void disconnect();
  void printChannels();
  void printProfile();

  void startAudio();
  void stopAudio();

private:
  void receiveMessages();
  void showChannels(char *buffer, int size);
  void showUsers(char *buffer, int size);
  void printMessage(const std::string &sender, const std::string &message);
};

#endif // !CLASSES
