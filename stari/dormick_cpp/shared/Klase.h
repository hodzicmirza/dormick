#ifndef KLASE_H
#define KLASE_H

#include "Objekti.h"
#include "../client/klijentAudio.h"
#include "../server/serverAudio.h"
#include <map>
#include <string>

class DormickServer {
private:
  int listeningSocket;
  std::map<int, Korisnik> korisnici;
  std::map<int, Kanal> kanali;
  bool radi;

public:
  DormickServer();
  ~DormickServer();

  int pokreniServer(int port);
  void dopustiKorisnike();
  void zaustavi();

private:
  void handleKorisnika(int clientSocket);
  void handleLogin(int socket, char *buffer, int velicinaBuffera);
  void handleJoinChannel(int socket, char *buffer, int velicinaBuffer);
  void handleLeaveChannel(int socket);
  void handleChannelMessage(int socket, char *buffer, int velicinaBuffera);
  void handleAudioData(int socket, char *buffer, int velicinaBuffera);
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
  std::string korisnickoIme;
  int trenutniKanal;
  bool povezan;
  AudioCapture audioCapture;
  AudioPlayback audioPlayback;

public:
  DormickClient();
  ~DormickClient();

  int spojiSe(const std::string &serverIP, int port);
  void login(const std::string &korisnickoIme);
  void udjiUKanal(int kanalId, const std::string &lozinka);
  void izadjiIzKanala();
  void posaljiAudio(const char *audioData, int velicina);
  void posaljiPoruku(const std::string &poruka);
  void odspojiSe();
  void ispisKanala();
  void ispisProfila();

  void pokreniAudio();
  void zaustaviAudio();

private:
  void primiPoruke();
  void prikaziKanale(char *buffer, int velicina);
  void prikaziKorisnike(char *buffer, int velicina);
  void ispisiPoruku(const std::string &posiljalac, const std::string &poruka);
};

#endif // !KLASE
