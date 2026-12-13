#include "../shared/Klase.h"
#include <chrono>
#include <iostream>
#include <thread>

int main() {
  DormickClient klijent;

  std::string serverIP;
  std::cout << "Unesi IP servera (Enter za localhost): ";
  std::getline(std::cin, serverIP);

  if (serverIP.empty()) {
    serverIP = "127.0.0.1";
    std::cout << "Koristim localhost (127.0.0.1)" << std::endl;
  }

  if (klijent.spojiSe(serverIP, 45000) != 0) {
    std::cerr << "Ne mogu se spojiti na server." << std::endl;
    return 1;
  }

  std::string username;
  std::cout << "Unesi korisničko ime: ";
  std::getline(std::cin, username);

  klijent.login(username);

  std::this_thread::sleep_for(std::chrono::milliseconds(500));

  std::cout << "\n" << std::string(50, '=') << std::endl;
  std::cout << "DOBRODOŠAO, " << username << "!" << std::endl;
  std::cout << "KOMANDE:" << std::endl;
  std::cout << "/kanali    - Prikaži kanale" << std::endl;
  std::cout << "/profil    - Prikaži licni profil" << std::endl;
  std::cout << "/udji X    - Udji u kanal X" << std::endl;
  std::cout << "/izadji    - Izadji iz kanala" << std::endl;
  std::cout << "/unmute    - Uključi mikrofon" << std::endl;
  std::cout << "/mute      - Isključi mikrofon" << std::endl;
  std::cout << "/exit      - Izlaz" << std::endl;
  std::cout << "(bilo šta drugo se šalje kao poruka u kanal)" << std::endl;
  std::cout << std::string(50, '=') << "\n" << std::endl;

  std::string unos;
  while (true) {
    std::cout << "> " << std::flush;
    std::getline(std::cin, unos);

    if (unos.empty())
      continue;

    // Komande počinju sa /
    if (unos[0] == '/') {
      if (unos == "/kanali" || unos == "/k") {
        klijent.ispisKanala();

      } else if (unos == "/profil" || unos == "/p") {
        klijent.ispisProfila();

      } else if (unos.substr(0, 5) == "/udji") {
        if (unos.length() > 6) {
          int kanalId = std::stoi(unos.substr(6));
          klijent.udjiUKanal(kanalId, "");
        } else {
          std::cout << "Koristi: /udji <broj_kanala>" << std::endl;
        }

      } else if (unos == "/izadji" || unos == "/i") {
        klijent.izadjiIzKanala();
        std::cout << "Izašao/la si iz kanala" << std::endl;

      } else if (unos == "/mute" || unos == "/m") {
        klijent.zaustaviAudio();
        std::cout << "Audio isključen" << std::endl;
      } else if (unos == "/unmute" || unos == "/u") {
        klijent.pokreniAudio();
        std::cout << "Audio uključen" << std::endl;
      } else if (unos == "/exit" || unos == "/q") {
        klijent.odspojiSe();
        std::cout << "Doviđenja!" << std::endl;
        break;

      } else if (unos == "/help" || unos == "/h") {
        std::cout << "\nKOMANDE:" << std::endl;
        std::cout << "/kanali (/k)    - Prikaži kanale" << std::endl;
        std::cout << "/profil (/p)    - Prikaži profil" << std::endl;
        std::cout << "/udji X         - Udji u kanal X" << std::endl;
        std::cout << "/izadji (/i)    - Izadji iz kanala" << std::endl;
        std::cout << "/mute (/m)      - Isključi mikrofon"
                  << std::endl; // ← DODAJ
        std::cout << "/unmute (/u)    - Uključi mikrofon"
                  << std::endl; // ← DODAJ
        std::cout << "/exit (/q)      - Izlaz" << std::endl;
        std::cout << "/help (/h)      - Ova pomoć" << std::endl;

      } else {
        std::cout << "Nepoznata komanda. Koristi /help" << std::endl;
      }
    } else {
      // Sve što nije komanda šalje se kao poruka u kanal
      klijent.posaljiPoruku(unos);
    }
  }

  return 0;
}
