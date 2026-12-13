// Dormick protokol, verzija 2.
//
// Svaka poruka je JEDNA binarna WebSocket poruka. WebSocket sam cuva granice
// poruka, pa nam ne treba polje za duzinu cijele poruke.
//
//   [u8 tip][polja...]
//
// Svi brojevi su u "network byte order" (big-endian).
// Kratki stringovi (ime, lozinka, naziv kanala): [u8 duzina][bajtovi UTF-8]
// Dugi stringovi (chat poruka):                  [u16 duzina][bajtovi UTF-8]
// Opus podaci uvijek idu do kraja poruke, bez polja za duzinu.
//
// Detaljan opis svake poruke je u docs/protokol.md.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dormick {
namespace proto {

constexpr uint8_t kVersion = 2;

// Vrijednost pinga kad jos nije izmjeren.
constexpr uint16_t kNoPing = 0xFFFF;

// Ogranicenja. Server odbacuje sve sto je vece.
constexpr std::size_t kMaxMessage   = 4096;  // cijela poruka u bajtovima
constexpr std::size_t kMaxName      = 24;    // korisnicko ime
constexpr std::size_t kMaxPassword  = 32;
constexpr std::size_t kMaxChannelName = 32;
constexpr std::size_t kMaxChat      = 500;
constexpr std::size_t kMaxOpusFrame = 1275;  // najveci moguci Opus okvir

// Zvuk: 48 kHz, mono, okviri od 20 ms.
constexpr int kSampleRate   = 48000;
constexpr int kFrameSamples = 960;           // 48000 * 0.020

enum class Type : uint8_t {
  // Klijent -> server (0x01 - 0x3F)
  Hello  = 0x01,  // prijava: verzija + ime
  Join   = 0x02,  // ulazak u kanal
  Leave  = 0x03,  // izlazak iz kanala (nazad u predvorje)
  Audio  = 0x04,  // jedan Opus okvir
  Chat   = 0x05,  // tekstualna poruka u trenutni kanal
  Ping   = 0x06,  // mjerenje kasnjenja + odrzavanje veze
  Status = 0x07,  // mikrofon/zvucnici ugaseni ili upaljeni

  // Server -> klijent (0x80 - 0xBF)
  Welcome    = 0x81,  // prijava uspjela, dobijas svoj ID
  Error      = 0x82,  // greska (npr. ime zauzeto)
  State      = 0x83,  // kompletna lista kanala i korisnika
  JoinResult = 0x84,  // odgovor na Join
  AudioOut   = 0x85,  // Opus okvir od nekog drugog korisnika
  ChatOut    = 0x86,  // chat poruka
  Info       = 0x87,  // sistemska obavijest (npr. "X je usao u kanal")
  Pong       = 0x88,  // odgovor na Ping
  Pings      = 0x89,  // ping svih korisnika (svake 3 s)
};

enum class ErrorCode : uint8_t {
  BadPacket     = 1,  // poruka nije ispravno formirana
  BadVersion    = 2,  // klijent i server ne pricaju istu verziju protokola
  BadName       = 3,  // ime prazno, predugo ili ima nedozvoljene znakove
  NameTaken     = 4,  // neko vec koristi to ime
  NotLoggedIn   = 5,  // poslana komanda prije Hello
  NotInChannel  = 6,  // chat/zvuk bez kanala
  RateLimited   = 7,  // previse poruka u kratkom vremenu
  ServerFull    = 8,
};

enum class JoinCode : uint8_t {
  Ok            = 0,
  NoSuchChannel = 1,
  WrongPassword = 2,
  ChannelFull   = 3,
};

// Bitovi za polje "flags" kod korisnika.
constexpr uint8_t kFlagMicMuted  = 0x01;
constexpr uint8_t kFlagDeafened  = 0x02;

// ---------------------------------------------------------------------------
// Poruke
// ---------------------------------------------------------------------------

struct Hello      { uint8_t version = kVersion; std::string name; };
struct Join       { uint8_t channelId = 0; std::string password; };
struct Audio      { uint16_t seq = 0; std::string opus; };
struct Chat       { std::string text; };
// lastRttMs: ping koji je klijent izmjerio prosli put (kNoPing ako jos nije).
struct Ping       { uint32_t token = 0; uint16_t lastRttMs = kNoPing; };
struct Status     { uint8_t flags = 0; };

struct Welcome    { uint16_t userId = 0; std::string serverName; };
struct ErrorMsg   { ErrorCode code = ErrorCode::BadPacket; std::string text; };
struct JoinResult { JoinCode code = JoinCode::Ok; uint8_t channelId = 0; };
struct AudioOut   { uint16_t sender = 0; uint16_t seq = 0; std::string opus; };
struct ChatOut    { uint8_t channelId = 0; uint16_t sender = 0; std::string senderName; std::string text; };
struct Info       { std::string text; };
struct Pong       { uint32_t token = 0; };

struct PingEntry  { uint16_t userId = 0; uint16_t ms = kNoPing; };
struct Pings      { std::vector<PingEntry> entries; };

struct UserInfo {
  uint16_t id = 0;
  uint8_t flags = 0;
  std::string name;
};

struct ChannelInfo {
  uint8_t id = 0;
  bool hasPassword = false;
  uint8_t maxUsers = 0;
  std::string name;
  std::vector<UserInfo> users;
};

// Kanal 0 ne postoji: korisnici koji nisu ni u jednom kanalu su u "predvorju".
struct State {
  std::vector<ChannelInfo> channels;
  std::vector<UserInfo> lobby;
};

// ---------------------------------------------------------------------------
// Kodiranje (struct -> bajtovi)
// ---------------------------------------------------------------------------

std::string encode(const Hello& m);
std::string encode(const Join& m);
std::string encodeLeave();
std::string encode(const Audio& m);
std::string encode(const Chat& m);
std::string encode(const Ping& m);
std::string encode(const Status& m);

std::string encode(const Welcome& m);
std::string encode(const ErrorMsg& m);
std::string encode(const State& m);
std::string encode(const JoinResult& m);
std::string encode(const AudioOut& m);
std::string encode(const ChatOut& m);
std::string encode(const Info& m);
std::string encode(const Pong& m);
std::string encode(const Pings& m);

// ---------------------------------------------------------------------------
// Dekodiranje (bajtovi -> struct). Vraca false ako poruka nije ispravna.
// Nijedna funkcija nikad ne cita izvan granica poruke.
// ---------------------------------------------------------------------------

// Tip poruke (prvi bajt). Vraca false za praznu poruku.
bool peekType(const std::string& msg, Type& out);

bool decode(const std::string& msg, Hello& out);
bool decode(const std::string& msg, Join& out);
bool decode(const std::string& msg, Audio& out);
bool decode(const std::string& msg, Chat& out);
bool decode(const std::string& msg, Ping& out);
bool decode(const std::string& msg, Status& out);

bool decode(const std::string& msg, Welcome& out);
bool decode(const std::string& msg, ErrorMsg& out);
bool decode(const std::string& msg, State& out);
bool decode(const std::string& msg, JoinResult& out);
bool decode(const std::string& msg, AudioOut& out);
bool decode(const std::string& msg, ChatOut& out);
bool decode(const std::string& msg, Info& out);
bool decode(const std::string& msg, Pong& out);
bool decode(const std::string& msg, Pings& out);

// Pomocne funkcije
const char* typeName(Type t);
const char* errorText(ErrorCode c);  // poruka za korisnika (engleski)
const char* joinText(JoinCode c);

// Provjera imena: 1..kMaxName bajtova, bez kontrolnih znakova,
// bez razmaka na pocetku/kraju, ispravan UTF-8.
bool isValidName(const std::string& name);
bool isValidUtf8(const std::string& s);

}  // namespace proto
}  // namespace dormick
