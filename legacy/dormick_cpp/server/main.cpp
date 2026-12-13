#include "../shared/Classes.h"
int main() {
  DormickServer server;

  if (server.startServer(45000) < 0) {
    return 1;
  }

  server.acceptUsers();

  return 0;
}
