#ifndef OBJECTS_H
#define OBJECTS_H

#include <arpa/inet.h>
#include <iostream>
#include <map>
#include <netdb.h>
#include <netinet/in.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <thread>
#include <unistd.h>
#include <vector>

// PROTOCOL FOR COMMANDS

enum Commands {
  CMD_LOGIN = 1,
  CMD_JOIN_CHANNEL = 2,
  CMD_LEAVE_CHANNEL = 3,
  CMD_AUDIO_DATA = 4,
  CMD_USER_LIST = 5,
  CMD_CHANNEL_LIST = 6,
  CMD_CHANNEL_MESSAGE = 7,
  CMD_DISCONNECT = 8,
  CMD_AUDIO_START = 9,
  CMD_AUDIO_STOP = 10
};

// STRUCTURE FOR A USER

struct User {
  int socket;
  std::string username;
  int channelId;
  sockaddr_in address;
  bool isSpeaking;
};

// STRUCTURE FOR A CHANNEL

struct Channel {
  int channelId;
  std::string channelName;
  std::string channelPassword;
  int maxUsers;
  std::vector<int> userSockets; // the users' sockets
};

// STRUCTURE FOR AN AUDIO PACKET

struct AudioPacket {
  int userId;
  int channelId;
  int dataSize;
  char data[1024];
};

#endif
