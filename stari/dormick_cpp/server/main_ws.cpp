#include "deps/crow_all.h"
#include "deps/json.hpp"
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <string>
#include <iostream>

using json = nlohmann::json;

struct Korisnik {
    std::string username;
    int kanalId = -1;
};

int main() {
    crow::SimpleApp app;

    std::mutex mtx;
    std::unordered_map<crow::websocket::connection*, Korisnik> clients;
    
    // Mapiranje kanala na set korisnika
    std::unordered_map<int, std::unordered_set<crow::websocket::connection*>> channels;
    
    std::unordered_map<int, std::string> channelNames = {
        {1, "MAIN KANAL"},
        {2, "Igrice"}
    };

    auto broadcastChannelList = [&]() {
        json j;
        j["type"] = "channel_list";
        j["channels"] = json::array();
        
        for (const auto& kv : channelNames) {
            int cid = kv.first;
            json c;
            c["id"] = cid;
            c["name"] = kv.second;
            c["users"] = json::array();
            if (channels.count(cid)) {
                for (auto* conn : channels[cid]) {
                    c["users"].push_back(clients[conn].username);
                }
            }
            j["channels"].push_back(c);
        }
        
        std::string msg = j.dump();
        for (auto& kv : clients) {
            kv.first->send_text(msg);
        }
    };

    auto broadcastToChannel = [&](int channelId, const json& msg, crow::websocket::connection* exclude = nullptr) {
        if (!channels.count(channelId)) return;
        std::string msgStr = msg.dump();
        for (auto* conn : channels[channelId]) {
            if (conn != exclude) {
                conn->send_text(msgStr);
            }
        }
    };

    // WebSocket ruta (skretnica signala)
    CROW_WEBSOCKET_ROUTE(app, "/")
      .onopen([&](crow::websocket::connection& conn) {
          std::lock_guard<std::mutex> lock(mtx);
          clients[&conn] = Korisnik();
          
          json j;
          j["type"] = "channel_list";
          j["channels"] = json::array();
          for (const auto& kv : channelNames) {
              json c;
              c["id"] = kv.first;
              c["name"] = kv.second;
              c["users"] = json::array();
              if (channels.count(kv.first)) {
                  for (auto* cconn : channels[kv.first]) {
                      c["users"].push_back(clients[cconn].username);
                  }
              }
              j["channels"].push_back(c);
          }
          conn.send_text(j.dump());
      })
      .onclose([&](crow::websocket::connection& conn, const std::string& reason) {
          std::lock_guard<std::mutex> lock(mtx);
          auto it = clients.find(&conn);
          if (it != clients.end()) {
              int cid = it->second.kanalId;
              std::string uname = it->second.username;
              if (cid != -1 && channels.count(cid)) {
                  channels[cid].erase(&conn);
                  json msg = {{"type", "user_left"}, {"username", uname}};
                  broadcastToChannel(cid, msg, &conn);
              }
              clients.erase(it);
              broadcastChannelList();
          }
      })
      .onmessage([&](crow::websocket::connection& conn, const std::string& data, bool is_binary) {
          if (is_binary) return;
          
          json msg;
          try {
              msg = json::parse(data);
          } catch (...) {
              return;
          }
          
          std::lock_guard<std::mutex> lock(mtx);
          
          if (!msg.contains("type")) return;
          std::string type = msg["type"];
          
          if (type == "login") {
              clients[&conn].username = msg["username"];
              json res = {{"type", "login_success"}, {"username", clients[&conn].username}};
              conn.send_text(res.dump());
              broadcastChannelList();
          }
          else if (type == "join_channel") {
              int cid = msg["channelId"];
              int old_cid = clients[&conn].kanalId;
              
              if (old_cid != -1 && channels.count(old_cid)) {
                  channels[old_cid].erase(&conn);
              }
              
              clients[&conn].kanalId = cid;
              channels[cid].insert(&conn);
              
              json res = {{"type", "joined_channel"}, {"channelId", cid}, {"channelName", channelNames[cid]}};
              conn.send_text(res.dump());
              
              broadcastChannelList();
              
              json alert = {{"type", "user_joined"}, {"username", clients[&conn].username}};
              broadcastToChannel(cid, alert, &conn);
          }
          else if (type == "chat_message") {
              int cid = clients[&conn].kanalId;
              if (cid != -1) {
                  json chat = {
                      {"type", "chat_message"},
                      {"username", clients[&conn].username},
                      {"text", msg["text"]},
                      {"time", "Malo prije"}
                  };
                  broadcastToChannel(cid, chat);
              }
          }
          else if (type == "webrtc_offer" || type == "webrtc_answer" || type == "ice_candidate") {
              std::string target = msg["target"];
              int cid = clients[&conn].kanalId;
              
              crow::websocket::connection* targetConn = nullptr;
              for (auto* c : channels[cid]) {
                  if (clients[c].username == target) {
                      targetConn = c;
                      break;
                  }
              }
              
              if (targetConn) {
                  msg["sender"] = clients[&conn].username;
                  targetConn->send_text(msg.dump());
              }
          }
      });

    // HTTP Rute (Serviraju naš Web Interfejs)
    CROW_ROUTE(app, "/")
    ([](const crow::request&, crow::response& res) {
        res.set_static_file_info("../dormick_web/public/index.html");
        res.end();
    });
    
    CROW_ROUTE(app, "/app.js")
    ([](const crow::request&, crow::response& res) {
        res.set_static_file_info("../dormick_web/public/app.js");
        res.end();
    });

    std::cout << "🚀 Dormick C++ WebSocket Server pokrenut na portu 3000!" << std::endl;
    app.port(3000).multithreaded().run();
}
