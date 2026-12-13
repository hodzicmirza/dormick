#include "../shared/Klase.h"
int main() {
  DormickServer server;

  if (server.pokreniServer(45000) < 0) {
    return 1;
  }

  server.dopustiKorisnike();

  return 0;
}
