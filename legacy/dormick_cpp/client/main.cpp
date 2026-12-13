#include "../shared/Classes.h"
#include <chrono>
#include <iostream>
#include <thread>

int main() {
  DormickClient client;

  std::string serverIP;
  std::cout << "Enter the server IP (Enter for localhost): ";
  std::getline(std::cin, serverIP);

  if (serverIP.empty()) {
    serverIP = "127.0.0.1";
    std::cout << "Using localhost (127.0.0.1)" << std::endl;
  }

  if (client.connectToServer(serverIP, 45000) != 0) {
    std::cerr << "Cannot connect to the server." << std::endl;
    return 1;
  }

  std::string username;
  std::cout << "Enter a user name: ";
  std::getline(std::cin, username);

  client.login(username);

  std::this_thread::sleep_for(std::chrono::milliseconds(500));

  std::cout << "\n" << std::string(50, '=') << std::endl;
  std::cout << "WELCOME, " << username << "!" << std::endl;
  std::cout << "COMMANDS:" << std::endl;
  std::cout << "/channels  - Show channels" << std::endl;
  std::cout << "/profile   - Show your profile" << std::endl;
  std::cout << "/join X    - Join channel X" << std::endl;
  std::cout << "/leave     - Leave the channel" << std::endl;
  std::cout << "/unmute    - Unmute the microphone" << std::endl;
  std::cout << "/mute      - Mute the microphone" << std::endl;
  std::cout << "/exit      - Quit" << std::endl;
  std::cout << "(anything else is sent as a message to the channel)" << std::endl;
  std::cout << std::string(50, '=') << "\n" << std::endl;

  std::string input;
  while (true) {
    std::cout << "> " << std::flush;
    std::getline(std::cin, input);

    if (input.empty())
      continue;

    // Commands start with /
    if (input[0] == '/') {
      if (input == "/channels" || input == "/c") {
        client.printChannels();

      } else if (input == "/profile" || input == "/p") {
        client.printProfile();

      } else if (input.substr(0, 5) == "/join") {
        if (input.length() > 6) {
          int channelId = std::stoi(input.substr(6));
          client.joinChannel(channelId, "");
        } else {
          std::cout << "Usage: /join <channel_number>" << std::endl;
        }

      } else if (input == "/leave" || input == "/l") {
        client.leaveChannel();
        std::cout << "You left the channel" << std::endl;

      } else if (input == "/mute" || input == "/m") {
        client.stopAudio();
        std::cout << "Audio off" << std::endl;
      } else if (input == "/unmute" || input == "/u") {
        client.startAudio();
        std::cout << "Audio on" << std::endl;
      } else if (input == "/exit" || input == "/q") {
        client.disconnect();
        std::cout << "Goodbye!" << std::endl;
        break;

      } else if (input == "/help" || input == "/h") {
        std::cout << "\nCOMMANDS:" << std::endl;
        std::cout << "/channels (/c)  - Show channels" << std::endl;
        std::cout << "/profile (/p)   - Show profile" << std::endl;
        std::cout << "/join X         - Join channel X" << std::endl;
        std::cout << "/leave (/l)     - Leave the channel" << std::endl;
        std::cout << "/mute (/m)      - Mute the microphone"
                  << std::endl; // ← ADDED
        std::cout << "/unmute (/u)    - Unmute the microphone"
                  << std::endl; // ← ADDED
        std::cout << "/exit (/q)      - Quit" << std::endl;
        std::cout << "/help (/h)      - This help" << std::endl;

      } else {
        std::cout << "Unknown command. Use /help" << std::endl;
      }
    } else {
      // Anything that is not a command is sent as a message to the channel
      client.sendMessage(input);
    }
  }

  return 0;
}
