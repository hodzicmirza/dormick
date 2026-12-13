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
  // 1. CREATING THE SOCKET
  // AF_INET = IPv4, SOCK_STREAM = TCP, 0 = automatic protocol (TCP)
  int LISTENING = socket(AF_INET, SOCK_STREAM, 0);
  if (LISTENING == -1) {
    std::cerr << "Can't create a socket";
    return -1;
  }

  // 2. PREPARING FOR BIND - address and port
  sockaddr_in hint;             // structure for an IPv4 address
  hint.sin_family = AF_INET;    // IPv4
  hint.sin_port = htons(54000); // port 54000 (host to network short)

  // Converts "0.0.0.0" to binary form and stores it in hint.sin_addr
  inet_pton(AF_INET, "0.0.0.0", &hint.sin_addr);

  // 3. BIND - ties the socket to the address and port
  if (bind(LISTENING, (sockaddr *)&hint, sizeof(hint)) == -1) {
    std::cerr << "Can't bind to ip port";
    return -2;
  }

  // 4. LISTEN - the socket starts listening
  // SOMAXCONN = maximum number of connections in the waiting queue
  if (listen(LISTENING, SOMAXCONN) == -1) {
    std::cerr << "Can't listen";
    return -3;
  }

  // 5. PREPARING FOR ACCEPT - buffers for information about the client
  sockaddr_in client;                    // structure for the client's address
  socklen_t clientSize = sizeof(client); // size of the structure
  char host[NI_MAXHOST];                 // buffer for the host name
  char svc[NI_MAXSERV];                  // buffer for the service name (port)

  // 6. ACCEPT - accepts a connection from a client
  // This is a BLOCKING function - it waits until a client connects
  int clientSocket = accept(LISTENING, (sockaddr *)&client, &clientSize);

  if (clientSocket == -1) {
    std::cerr << "Problem with client connecting";
    return -4;
  }

  // 7. CLEARING THE BUFFERS before use
  memset(host, 0, NI_MAXHOST); // set all bytes to 0
  memset(svc, 0, NI_MAXSERV);  // set all bytes to 0

  // 8. GETTING INFORMATION ABOUT THE CLIENT
  // Tries to get the host and service name
  int result = getnameinfo((sockaddr *)&client, sizeof(client), host,
                           NI_MAXHOST, svc, NI_MAXSERV, 0);

  // FIX: getnameinfo returns 0 on success
  if (result == 0) {
    // Got the host name
    std::cout << host << " connected on " << svc << std::endl;
  } else {
    // If it cannot get the name, show the IP address
    inet_ntop(AF_INET, &client.sin_addr, host, NI_MAXHOST);
    std::cout << host << " connected on " << ntohs(client.sin_port)
              << std::endl;
  }

  // 9. CLOSING THE LISTENING SOCKET
  // We no longer accept new connections
  close(LISTENING);

  // 10. MAIN COMMUNICATION LOOP
  char buf[4096]; // buffer for received data

  while (true) {
    // Clear the buffer before receiving
    memset(buf, 0, 4096);

    // 11. RECEIVING A MESSAGE FROM THE CLIENT
    // recv returns: the number of bytes received, 0 if the client closed the connection,
    // -1 on error
    int bytesRecv = recv(clientSocket, buf, 4096, 0);

    if (bytesRecv == -1) {
      std::cerr << "There was a connection issue" << std::endl;
      break;
    }

    if (bytesRecv == 0) {
      std::cout << "The client disconnected" << std::endl;
      break;
    }

    // 12. SHOWING THE RECEIVED MESSAGE
    // std::string(buf, bytesRecv) creates a string from the first 'bytesRecv' characters
    std::cout << "Received: " << std::string(buf, bytesRecv) << std::endl;

    // 13. SENDING THE MESSAGE BACK TO THE CLIENT (ECHO)
    // FIX: we send exactly as many bytes as we received
    send(clientSocket, buf, bytesRecv, 0);
  }

  // 14. CLOSING THE CLIENT SOCKET
  close(clientSocket);

  return 0;
}
