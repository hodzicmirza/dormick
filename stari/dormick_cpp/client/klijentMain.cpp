#include "../shared/Klase.h"
#include "../shared/Objekti.h"
#include "klijentAudio.h"
#include <arpa/inet.h>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <ctime>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
DormickClient::DormickClient() : trenutniKanal(-1), povezan(false) {};

DormickClient::~DormickClient() {
  if (this->povezan) {
    std::cout << "Odspajanje Kijenta" << std::endl;
    odspojiSe();
  }
}

int DormickClient::spojiSe(const std::string &serverIP, int port) {
  this->serverSocket = socket(AF_INET, SOCK_STREAM, 0);
  if (this->serverSocket == -1) {
    std::cerr << "Greska prilikom kreiranja socket-a!" << std::endl;
    return -1;
  }

  int keepalive = 1;
  if (setsockopt(this->serverSocket, SOL_SOCKET, SO_KEEPALIVE, &keepalive,
                 sizeof(keepalive)) == -1) {
    std::cerr << "Upozorenje: Ne mogu postaviti keepalive za korisnika"
              << std::endl;
  }
  // bind port
  sockaddr_in serverAdresa;
  serverAdresa.sin_family = AF_INET;
  serverAdresa.sin_port = htons(port);

  if (inet_pton(AF_INET, serverIP.c_str(), &serverAdresa.sin_addr) <= 0) {
    std::cerr << "Neispravna ip adresa!" << std::endl;
    return -2;
  }

  // connect
  if (connect(this->serverSocket, (sockaddr *)&serverAdresa,
              sizeof(serverAdresa)) == -1) {

    std::cerr << "Greska prilikom spajanja na server!" << std::endl;
    return -3;
  }

  this->povezan = true;
  std::cout << "Podvezan na server!!" << std::endl;

  std::thread(&DormickClient::primiPoruke, this).detach();

  return 0;
}

void DormickClient::login(const std::string &korisnickoIme) {
  this->korisnickoIme = korisnickoIme;

  std::string paket;
  paket += static_cast<char>(CMD_LOGIN);
  paket += korisnickoIme;

  send(this->serverSocket, paket.c_str(), paket.length(), 0);
  std::cout << "Login kao " << korisnickoIme << std::endl;

  audioCapture.initAudio();
}

void DormickClient::udjiUKanal(int kanalId, const std::string &lozinka) {
  std::string paket;
  paket += static_cast<char>(CMD_JOIN_CHANNEL);
  paket += static_cast<char>(kanalId);
  paket += lozinka;

  send(serverSocket, paket.c_str(), paket.length(), 0);

  std::cout << "Šaljem zahtjev za ulazak u kanal " << kanalId << std::endl;
}

void DormickClient::izadjiIzKanala() {
  char paket[1] = {CMD_LEAVE_CHANNEL};

  send(this->serverSocket, paket, 1, 0);
}

void DormickClient::posaljiAudio(const char *audioData, int velicina) {
  std::string paket;
  paket += static_cast<char>(CMD_AUDIO_DATA);
  paket.append(audioData, velicina);

  send(this->serverSocket, paket.c_str(), paket.size(), 0);
}

void DormickClient::posaljiPoruku(const std::string &poruka) {
  if (!this->povezan || this->trenutniKanal == -1) {
    std::cerr << "Nisi u kanalu, prvo udji u kanal!" << std::endl;
    return;
  }

  std::string paket;
  paket += static_cast<char>(CMD_CHANNEL_MESSAGE);
  paket += poruka;

  send(serverSocket, paket.c_str(), paket.length(), 0);
}

void DormickClient::odspojiSe() {
  if (povezan) {
    char paket[1] = {CMD_DISCONNECT};
    send(this->serverSocket, paket, 1, 0);
    close(this->serverSocket);
    this->povezan = false;
  }
}

void DormickClient::ispisKanala() {
  char paket[1] = {CMD_CHANNEL_LIST};
  send(this->serverSocket, paket, 1, 0);
}

void DormickClient::ispisProfila() {
  std::cout << "MOJ PROFIL" << std::endl;
  std::cout << "Korisnicko Ime: " << this->korisnickoIme << std::endl;
  std::cout << "Status: " << (this->povezan ? "povezan" : "nije povezan")
            << std::endl;
  std::cout << "Socket: " << this->serverSocket << std::endl;
  std::cout << "trenutni Kanal: ";
  if (this->trenutniKanal == -1) {
    std::cout << "Niste u kanalu" << std::endl;
  } else {
    std::cout << "Kanal: " << this->trenutniKanal << std::endl;
  }
}

void DormickClient::primiPoruke() {
  char buffer[4096];

  while (povezan) {
    memset(buffer, 0, 4096);
    int bytesPrimljeno = recv(this->serverSocket, buffer, 4096, 0);

    if (bytesPrimljeno <= 0) {
      std::cerr << "Izgubljena veza sa serverom!!" << std::endl;
      break;
    }

    Komande cmd = static_cast<Komande>(buffer[0]);

    switch (cmd) {
    case CMD_LOGIN:
      if (buffer[1] == 1) {
        std::cout << "Uspješno logovanje!" << std::endl;
      }
      break;

    case CMD_JOIN_CHANNEL:
      if (buffer[1] == 1) {
        this->trenutniKanal = buffer[2];
        std::cout << "Ušao si u kanal " << this->trenutniKanal << std::endl;
      } else {
        std::cout << "Ne mogu ući u kanal!" << std::endl;
      }
      break;

    case CMD_CHANNEL_LIST:
      prikaziKanale(buffer, bytesPrimljeno);
      break;

    case CMD_USER_LIST:
      prikaziKorisnike(buffer, bytesPrimljeno);
      break;

    case 3:
      std::cout << "Neko je ušao u kanal!" << std::endl;
      break;

    case CMD_AUDIO_DATA: {
      int kanalId = buffer[1];
      char *audioData = buffer + 2;
      int audioVelicina = bytesPrimljeno - 2;

      if (this->trenutniKanal == kanalId) {
        audioCapture.dodajAudioZaReprodukciju(audioData, audioVelicina);
      }
      break;
    }

    case CMD_DISCONNECT:
      std::cout << "Server zatvara konekciju" << std::endl;
      this->povezan = false;
      break;

    case CMD_CHANNEL_MESSAGE: {
      std::string poruka(buffer + 1, bytesPrimljeno - 1);

      size_t pos = poruka.find(": ");
      if (pos != std::string::npos) {
        std::string posiljalac = poruka.substr(0, pos);
        std::string tekst = poruka.substr(pos + 2);

        ispisiPoruku(posiljalac, tekst);
      }
      break;
    }

    default:
      std::cout << "Nepoznata komanda: " << (int)cmd << std::endl;
      break;
    }
  }
}

void DormickClient::prikaziKanale(char *buffer, int velicina) {
  std::cout << std::endl << "KANALI:" << std::endl;

  int pos = 1;
  while (pos < velicina) {
    int kanalId = buffer[pos++];
    std::string nazivKanala;
    while (pos < velicina && buffer[pos] != '\0') {
      nazivKanala += buffer[pos++];
    }

    pos++; // preskoci null
    bool imaLozinku = buffer[pos++];
    int maxdKorisnika = buffer[pos++];

    std::cout << " " << kanalId << ". " << nazivKanala
              << (imaLozinku ? " lozinka" : "") << " max: " << maxdKorisnika
              << std::endl;
  }
  std::cout << std::endl;
}

void DormickClient::prikaziKorisnike(char *buffer, int velicina) {
  std::cout << "KORISNICI ONLINE:" << std::endl;

  int pos = 1;
  while (pos < velicina) {
    // Čitaj korisničko ime
    std::string imeKorisnika;
    while (pos < velicina && buffer[pos] != '\0') {
      imeKorisnika += buffer[pos++];
    }
    if (pos < velicina && buffer[pos] == '\0') {
      pos++; // ← OVO JE FALILO!
    }
    // Ispiši
    std::cout << " " << imeKorisnika << std::endl;
  }
}

void DormickClient::pokreniAudio() {
  if (!this->povezan) {
    std::cerr << "Nisi spojen na server" << std::endl;
    return;
  }
  if (this->trenutniKanal == -1) {
    std::cerr << "Nisi spojen na taj kanal" << std::endl;
    return;
  }

  audioCapture.pokreniSnimanje(this->serverSocket, this->trenutniKanal);
}

void DormickClient::zaustaviAudio() { audioCapture.zaustaviSnimanje(); }

void DormickClient::ispisiPoruku(const std::string &posiljalac,
                                 const std::string &poruka) {
  auto vrijemePoruke = std::chrono::system_clock::now();
  auto time = std::chrono::system_clock::to_time_t(vrijemePoruke);
  std::string vreme = std::ctime(&time);
  vreme.pop_back();
  std::cout << "\r\033[2K";
  std::cout << "[" << vreme.substr(11, 5) << "] " << posiljalac << ": "
            << poruka << std::endl;
}
