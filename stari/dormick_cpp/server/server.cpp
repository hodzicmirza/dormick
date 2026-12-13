#include <arpa/inet.h>
#include <iostream>
#include <netdb.h>
#include <netinet/in.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

int main() {
  // 1. KREIRANJE SOCKET-A
  // AF_INET = IPv4, SOCK_STREAM = TCP, 0 = automatski protokol (TCP)
  int LISTENING = socket(AF_INET, SOCK_STREAM, 0);
  if (LISTENING == -1) {
    std::cerr << "Can't create a socket";
    return -1;
  }

  // 2. PRIPREMA ZA BIND - adresa i port
  sockaddr_in hint;             // struktura za IPv4 adresu
  hint.sin_family = AF_INET;    // IPv4
  hint.sin_port = htons(54000); // port 54000 (host to network short)

  // Konvertuje "0.0.0.0" u binarni oblik i smešta u hint.sin_addr
  inet_pton(AF_INET, "0.0.0.0", &hint.sin_addr);

  // 3. BIND - povezuje socket sa adresom i portom
  if (bind(LISTENING, (sockaddr *)&hint, sizeof(hint)) == -1) {
    std::cerr << "Can't bind to ip port";
    return -2;
  }

  // 4. LISTEN - socket počinje da osluškuje
  // SOMAXCONN = maksimalan broj konekcija u redu čekanja
  if (listen(LISTENING, SOMAXCONN) == -1) {
    std::cerr << "Can't listen";
    return -3;
  }

  // 5. PRIPREMA ZA ACCEPT - bufferi za informacije o klijentu
  sockaddr_in client;                    // struktura za klijentovu adresu
  socklen_t clientSize = sizeof(client); // veličina strukture
  char host[NI_MAXHOST];                 // buffer za ime hosta
  char svc[NI_MAXSERV];                  // buffer za ime servisa (port)

  // 6. ACCEPT - prihvata konekciju od klijenta
  // Ovo je BLOKIRAJUĆA funkcija - čeka dok se ne poveže klijent
  int clientSocket = accept(LISTENING, (sockaddr *)&client, &clientSize);

  if (clientSocket == -1) {
    std::cerr << "Problem with client connecting";
    return -4;
  }

  // 7. ČIŠĆENJE BUFFERA pre upotrebe
  memset(host, 0, NI_MAXHOST); // postavi sve bajtove na 0
  memset(svc, 0, NI_MAXSERV);  // postavi sve bajtove na 0

  // 8. DOBAVLJANJE INFORMACIJA O KLIJENTU
  // Pokušava da dobije ime hosta i servisa
  int result = getnameinfo((sockaddr *)&client, sizeof(client), host,
                           NI_MAXHOST, svc, NI_MAXSERV, 0);

  // ISPRAVKA: getnameinfo vraća 0 kada uspe
  if (result == 0) {
    // Uspešno dobijeno ime hosta
    std::cout << host << " connected on " << svc << std::endl;
  } else {
    // Ako ne može da dobije ime, prikaži IP adresu
    inet_ntop(AF_INET, &client.sin_addr, host, NI_MAXHOST);
    std::cout << host << " connected on " << ntohs(client.sin_port)
              << std::endl;
  }

  // 9. ZATVARANJE LISTENING SOCKET-A
  // Više ne primamo nove konekcije
  close(LISTENING);

  // 10. GLAVNA PETLJA ZA KOMUNIKACIJU
  char buf[4096]; // bafer za primljene podatke

  while (true) {
    // Očisti bafer pre primanja
    memset(buf, 0, 4096);

    // 11. PRIMANJE PORUKE OD KLIJENTA
    // recv vraća: broj primljenih bajtova, 0 ako je klijent zatvorio konekciju,
    // -1 ako je greška
    int bytesRecv = recv(clientSocket, buf, 4096, 0);

    if (bytesRecv == -1) {
      std::cerr << "There was a connection issue" << std::endl;
      break;
    }

    if (bytesRecv == 0) {
      std::cout << "The client disconnected" << std::endl;
      break;
    }

    // 12. PRIKAZ PRIMLJENE PORUKE
    // std::string(buf, bytesRecv) kreira string od prvih 'bytesRecv' karaktera
    std::cout << "Received: " << std::string(buf, bytesRecv) << std::endl;

    // 13. SLANJE PORUKE NAZAD KLIJENTU (ECHO)
    // ISPRAVKA: šaljemo tačno onoliko bajtova koliko smo primili
    send(clientSocket, buf, bytesRecv, 0);
  }

  // 14. ZATVARANJE KLIJENTSKOG SOCKET-A
  close(clientSocket);

  return 0;
}
