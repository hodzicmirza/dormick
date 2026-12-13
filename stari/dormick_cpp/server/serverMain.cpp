#include "../shared/Klase.h"
#include "../shared/Objekti.h"
#include <algorithm>
#include <iostream>
#include <netinet/in.h>
#include <ostream>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

DormickServer::DormickServer() : radi(true) {
  // INICJALIZACIJA KANALA

  Kanal glavniKanal; // glavniKanal za DormickServer

  glavniKanal.kanalId = 1;
  glavniKanal.nazivKanala = "MAIN KANAL";
  glavniKanal.lozinkaKanala = "";
  glavniKanal.maxKorisnika = 10;
  this->kanali[1] = glavniKanal;

  Kanal igrice;
  igrice.kanalId = 2;
  igrice.nazivKanala = "Igrice";
  igrice.lozinkaKanala = "";
  igrice.maxKorisnika = 10;
  this->kanali[2] = igrice;
}

DormickServer::~DormickServer() { zaustavi(); }

int DormickServer::pokreniServer(int port) {
  // kreiramo socket
  this->listeningSocket = socket(AF_INET, SOCK_STREAM, 0);
  if (listeningSocket == -1) {
    std::cerr << " Greska pri kreiranju socketa!" << std::endl;
    return -1;
  }

  int keepalive = 1;
  if (setsockopt(this->listeningSocket, SOL_SOCKET, SO_KEEPALIVE, &keepalive,
                 sizeof(keepalive)) == -1) {
    std::cerr << "Upozorenje: Ne mogu postaviti keepalive na listening socket"
              << std::endl;
  }

  // bindamo port
  sockaddr_in hint;
  hint.sin_family = AF_INET;
  hint.sin_port = htons(port);
  hint.sin_addr.s_addr = INADDR_ANY; // bilo koji listen 0.0.0.0

  // pokusaj binda
  if (bind(listeningSocket, (sockaddr *)&hint, sizeof(hint)) == -1) {
    std::cerr << "Greska pri bind-anju porta!" << std::endl;
    close(this->listeningSocket);
    return -2;
  }

  // SLUSAJ PORT
  if (listen(listeningSocket, SOMAXCONN) == -1) {
    std::cerr << "Greska pri slusanju!" << std::endl;
    close(this->listeningSocket);
    return -3;
  }

  std::cout << "DormickServer pokrenut na portu " << port << std::endl;
  std::cout << "Kanali:" << std::endl;
  for (auto &kanal : kanali) {
    std::cout << " " << kanal.second.kanalId << ". " << kanal.second.nazivKanala
              << std::endl;
  }

  return 0;
}

void DormickServer::dopustiKorisnike() {
  while (radi) {
    sockaddr_in korisnik;
    socklen_t korisnikDuzina = sizeof(korisnik);

    int korisnikSocket =
        accept(listeningSocket, (sockaddr *)&korisnik, &korisnikDuzina);

    if (korisnikSocket == -1) {
      std::cerr << "Greska sa prihvatanjem korisnika!" << std::endl;
      continue;
    }

    // POSALJI MU LISTU KANALA
    // sendChannelList(korisnikSocket);
    int keepalive = 1;
    if (setsockopt(korisnikSocket, SOL_SOCKET, SO_KEEPALIVE, &keepalive,
                   sizeof(keepalive)) == -1) {
      std::cerr << "Upozorenje: Ne mogu postaviti keepalive za korisnika"
                << std::endl;
    }
    // POKRENI THERAD ZA KORNSIKA
    std::thread(&DormickServer::handleKorisnika, this, korisnikSocket).detach();
  }
}

void DormickServer::handleKorisnika(int korisnikSocket) {
  char buffer[4096];
  Korisnik noviKorisnik;
  noviKorisnik.socket = korisnikSocket;
  noviKorisnik.kanalId = -1;
  noviKorisnik.daLiPrica = false;

  // dobavi adresu
  sockaddr_in adresa;
  socklen_t adresaVelcina = sizeof(adresa);
  getpeername(korisnikSocket, (sockaddr *)&adresa, &adresaVelcina);
  noviKorisnik.adresa = adresa;

  this->korisnici[korisnikSocket] = noviKorisnik;

  std::cout << "Novi korinik spojen: " << inet_ntoa(adresa.sin_addr)
            << std::endl;
  while (radi) {
    memset(buffer, 0, 4096);
    int bytesPrimljeno = recv(korisnikSocket, buffer, 4096, 0);
    if (bytesPrimljeno <= 0) {
      handleDisconnect(korisnikSocket);
      break;
    }

    Komande komanda = static_cast<Komande>(buffer[0]);

    switch (komanda) {
    case CMD_LOGIN:
      handleLogin(korisnikSocket, buffer, bytesPrimljeno);
      break;

    case CMD_JOIN_CHANNEL:
      handleJoinChannel(korisnikSocket, buffer, bytesPrimljeno);
      break;

    case CMD_LEAVE_CHANNEL:
      handleLeaveChannel(korisnikSocket);
      break;

    case CMD_AUDIO_DATA:
      handleAudioData(korisnikSocket, buffer, bytesPrimljeno);
      break;

    case CMD_CHANNEL_LIST:
      sendChannelList(korisnikSocket);
      break;

    case CMD_CHANNEL_MESSAGE:
      handleChannelMessage(korisnikSocket, buffer, bytesPrimljeno);
      break;

    case CMD_DISCONNECT:
      handleDisconnect(korisnikSocket);
      break;

    default:
      std::cout << "Komanda nepoznata od: "
                << this->korisnici.at(korisnikSocket).korisnickoIme
                << std::endl;
    }
  }
}

void DormickServer::handleLogin(int korisnikSocket, char *buffer, int velicna) {
  if (velicna < 2) {
    return;
  }

  std::string korisnickoIme(buffer + 1, velicna - 1);
  this->korisnici[korisnikSocket].korisnickoIme = korisnickoIme;

  std::cout << "Korisnik se ulogovao sa imenom: " << korisnickoIme << std::endl;

  char odgovor[2] = {CMD_LOGIN, 1};
  send(korisnikSocket, odgovor, 2, 0);

  // sendChannelList(korisnikSocket);
  broadcastUserList();
}

void DormickServer::handleJoinChannel(int korisnikSocket, char *buffer,
                                      int velicina) {
  if (velicina < 2) {
    std::cout << "EXIT jer je vel manje od 3" << std::endl;
    return;
  }

  int kanalId = buffer[1];
  std::string lozinkaKanala(buffer + 2, velicina - 2);
  if (this->kanali.find(kanalId) == this->kanali.end()) {
    char odgovor[2] = {CMD_JOIN_CHANNEL, 0};
    send(korisnikSocket, odgovor, 2, 0);
    return;
  }

  Kanal &kanal = this->kanali.at(kanalId);

  if (kanal.lozinkaKanala != lozinkaKanala) {
    std::cout << "Netacna lozinka: " << lozinkaKanala << std::endl;
    char odgovor[2] = {CMD_JOIN_CHANNEL, 0};
    send(korisnikSocket, odgovor, 2, 0);
    return;
  }

  if (kanal.korisniciSocketi.size() >= kanal.maxKorisnika) {
    char odgovor[2] = {CMD_JOIN_CHANNEL, 0};
    send(korisnikSocket, odgovor, 2, 0);
    return;
  }

  if (this->korisnici[korisnikSocket].kanalId != -1) {
    handleLeaveChannel(korisnikSocket);
  }

  this->korisnici[korisnikSocket].kanalId = kanalId;
  kanal.korisniciSocketi.push_back(korisnikSocket);
  char odgovor[3] = {CMD_JOIN_CHANNEL, 1, static_cast<char>(kanalId)};
  send(korisnikSocket, odgovor, 3, 0);

  std::cout << "Korisnik: " << this->korisnici.at(korisnikSocket).korisnickoIme
            << " usao u kanal " << kanal.nazivKanala << std::endl;

  broadcastToChannel(kanalId, (char *)"\x03", 1, korisnikSocket);
  broadcastUserList();
}

void DormickServer::handleLeaveChannel(int korisnikSocket) {
  if (this->korisnici.find(korisnikSocket) == this->korisnici.end()) {
    return;
  }

  Korisnik &korisnik = this->korisnici.at(korisnikSocket);
  if (korisnik.kanalId == -1) {
    return;
  }

  int stariKanal = korisnik.kanalId;

  Kanal &kanal = this->kanali.at(stariKanal);
  auto it = std::find(kanal.korisniciSocketi.begin(),
                      kanal.korisniciSocketi.end(), korisnikSocket);
  if (it != kanal.korisniciSocketi.end()) {
    kanal.korisniciSocketi.erase(it);
  }

  korisnik.kanalId = -1;

  std::cout << "Korisnik " << korisnik.korisnickoIme << " je napustio kanal "
            << stariKanal << std::endl;

  broadcastToChannel(stariKanal, (char *)"\x04", 1, korisnikSocket);
  broadcastUserList();
}

void DormickServer::handleChannelMessage(int korisnikSocket, char *buffer,
                                         int velicina) {
  if (velicina < 2) {
    return;
  }

  if (this->korisnici.find(korisnikSocket) == this->korisnici.end()) {
    return;
  }
  Korisnik &korisnik = this->korisnici.at(korisnikSocket);

  if (korisnik.kanalId == -1) {
    std::cout << "Korisnik " << korisnik.korisnickoIme
              << " je pokusao poslati poruku, ali nije u kanalu" << std::endl;
    return;
  }

  std::string poruka(buffer + 1, velicina - 1);
  std::string tekstPoruke = korisnik.korisnickoIme + ": " + poruka;
  std::string paketZaSlanje;
  paketZaSlanje += static_cast<char>(CMD_CHANNEL_MESSAGE);
  paketZaSlanje += tekstPoruke;

  auto vrijemePoruke = std::chrono::system_clock::now();
  auto time = std::chrono::system_clock::to_time_t(vrijemePoruke);
  std::string vreme = std::ctime(&time);
  vreme.pop_back();

  std::cout << "\r\033[2K";
  std::cout << "[" << vreme.substr(11, 5) << "] " << korisnik.korisnickoIme
            << ": " << poruka << std::endl;

  broadcastToChannel(korisnik.kanalId, (char *)paketZaSlanje.c_str(),
                     paketZaSlanje.length(), -1);
}

void DormickServer::handleAudioData(int korisnikSocket, char *buffer,
                                    int velicina) {
  if (velicina < 2) {
    return;
  }
  int kanalId = buffer[1];
  char *audioData = buffer + 2;
  int audioVelicina = velicina - 2;

  broadcastToChannel(kanalId, buffer, velicina, korisnikSocket);
}

void DormickServer::handleDisconnect(int korisnikSocket) {
  if (this->korisnici.find(korisnikSocket) == this->korisnici.end()) {
    return;
  }

  Korisnik &korisnik = this->korisnici.at(korisnikSocket);
  // Bezbedan ispis - provjeri da li je bio u kanalu
  if (korisnik.kanalId != -1 &&
      this->kanali.find(korisnik.kanalId) != this->kanali.end()) {
    std::cout << "Korisnik " << korisnik.korisnickoIme << " je napustio kanal "
              << this->kanali.at(korisnik.kanalId).nazivKanala << std::endl;
  } else {
    std::cout << "Korisnik " << korisnik.korisnickoIme
              << " se odspojio (nije bio u kanalu)" << std::endl;
  }

  handleLeaveChannel(korisnikSocket);
  this->korisnici.erase(korisnikSocket);
  close(korisnikSocket);
  broadcastUserList();
}

void DormickServer::broadcastToChannel(int kanalId, char *podaci, int velicina,
                                       int socket) {
  if (this->kanali.find(kanalId) == this->kanali.end()) {
    return;
  }

  Kanal &kanal = this->kanali.at(kanalId);

  for (int korisnikSocket : kanal.korisniciSocketi) {
    if (korisnikSocket != socket || socket == -1) {
      send(korisnikSocket, podaci, velicina, 0);
    }
  }
}

void DormickServer::broadcastToAll(char *podaci, int velicina, int socket) {
  for (auto &korisnik : this->korisnici) {
    if (korisnik.first != socket) {
      send(korisnik.first, podaci, velicina, 0);
    }
  }
}

void DormickServer::sendChannelList(int korisnikSocket) {
  std::string odgovor;
  odgovor += static_cast<char>(CMD_CHANNEL_LIST);

  for (auto &kanal : this->kanali) {
    odgovor += static_cast<char>(kanal.first);
    odgovor += kanal.second.nazivKanala;
    odgovor += '\0';
    odgovor += kanal.second.lozinkaKanala.empty() ? 0 : 1;
    odgovor += static_cast<char>(kanal.second.maxKorisnika);
  }

  send(korisnikSocket, odgovor.c_str(), odgovor.length(), 0);
}

void DormickServer::broadcastUserList() {
  std::string odgovor;
  odgovor += static_cast<char>(CMD_USER_LIST);

  for (auto &korisnik : this->korisnici) {
    odgovor += korisnik.second.korisnickoIme;
    odgovor += '\0';
    // odgovor += static_cast<char>(korisnik.second.kanalId);
    // odgovor += korisnik.second.daLiPrica ? 1 : 0;
  }

  broadcastToAll((char *)odgovor.c_str(), odgovor.length());
}

void DormickServer::zaustavi() {
  radi = false;
  close(listeningSocket);
}
