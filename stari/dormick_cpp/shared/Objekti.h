#ifndef OBJEKTI_H
#define OBJEKTI_H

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

// PROTOKOL ZA KOMANDE

enum Komande {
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

// STRUKTURA ZA KORISNIKA

struct Korisnik {
  int socket;
  std::string korisnickoIme;
  int kanalId;
  sockaddr_in adresa;
  bool daLiPrica;
};

// STRUKTURA ZA KANAL

struct Kanal {
  int kanalId;
  std::string nazivKanala;
  std::string lozinkaKanala;
  int maxKorisnika;
  std::vector<int> korisniciSocketi; // socketi korisnika
};

// STRUKTURA ZA AUDIO PAKET

struct AudioPaket {
  int korisnikId;
  int kanalId;
  int dataVelicina;
  char data[1024];
};

#endif
