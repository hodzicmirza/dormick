# Dormick

Dormick je jednostavan glasovni chat sa kanalima, nešto kao vrlo mala verzija
Discorda ili starog TeamSpeaka. Napisan je u C++-u kao studentski projekat:
kod je namjerno jednostavan i detaljno komentarisan, a najviše pažnje je
posvećeno **protokolu za prenos glasa**.

![Klasična tema](docs/slike/klasicna-tema.png)

## Šta zna

- Kanali (sa lozinkom ili bez nje, sa ograničenjem broja korisnika) i predvorje
  za korisnike koji nisu ni u jednom kanalu.
- Glas u stvarnom vremenu: Opus kodek, 48 kHz, okviri od 20 ms, oko 32 kbit/s
  po osobi koja priča.
- Tekstualni chat u kanalu.
- Lampica uz ime osobe koja trenutno priča, oznake za ugašen mikrofon `[M]` i
  ugašene zvučnike `[Z]`.
- Automatsko otkrivanje govora (VAD): tišina se ne šalje.
- Jitter buffer i prikrivanje izgubljenih paketa (Opus PLC).
- Minimalistički "old school" interfejs sa dvije teme (klasična siva i
  terminal), prečice F9 (mikrofon) i F10 (zvučnici).
- Isti server na jednoj adresi služi web stranicu (`/`) i WebSocket za
  klijente (`/ws`), pa radi iza Cloudflare tunela bez otvaranja portova.

## Kako radi, ukratko

```
 [klijent]  --wss://dormick.tvojadomena.com/ws-->  [Cloudflare]  --tunel-->  [Debian server :3000]
  mikrofon -> VAD -> Opus -> poruka Audio                                     doda ID pošiljaoca i
  zvučnici <- mikser <- jitter buffer <- poruka AudioOut  <-----------------  proslijedi ostalima u kanalu
```

Server **ne dekodira zvuk**. On samo zna ko je u kojem kanalu, upiše ID
pošiljaoca u svaki zvučni paket i proslijedi ga ostalima. Sav posao sa
zvukom (kodiranje, dekodiranje, miješanje) radi klijent.

## Brzi početak (Linux)

```bash
sudo apt install build-essential cmake ninja-build pkg-config git \
     libssl-dev libopus-dev portaudio19-dev \
     libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev
git clone https://github.com/hodzicmirza/dormick.git
cd dormick
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Pokretanje na jednom računaru:

```bash
./build/dormick_server            # u jednom terminalu
./build/dormick                   # u drugom; server: localhost:3000
```

Provjera bez GUI-ja, uz bota koji "priča" tonom od 440 Hz:

```bash
./build/dormick_bot --server localhost:3000 --ime Bot --kanal 1 --ton
```

Testovi:

```bash
cd build && ctest --output-on-failure
```

## Dokumentacija

| Dokument | Sadržaj |
|---|---|
| [docs/protokol.md](docs/protokol.md) | Kompletna specifikacija protokola, bajt po bajt |
| [docs/zvuk.md](docs/zvuk.md) | Opus, VAD, jitter buffer, PLC, miješanje, potrošnja interneta |
| [docs/arhitektura.md](docs/arhitektura.md) | Dijelovi programa, niti, tok podataka, zašto WebSocket |
| [docs/server-i-cloudflare.md](docs/server-i-cloudflare.md) | Postavljanje na Debian, systemd, Cloudflare tunel, jedna domena za web i desktop |
| [docs/izgradnja.md](docs/izgradnja.md) | Izgradnja na Linuxu, Windowsu i macOS-u |
| [docs/klijent.md](docs/klijent.md) | Upotreba klijenta, postavke, rješavanje problema |
| [docs/testiranje.md](docs/testiranje.md) | Testovi, sanitizeri, šta je testiranjem pronađeno |

## Struktura repozitorija

```
common/      protokol (protocol.h/.cpp) i jitter buffer - dijele ih server i klijent
server/      server (Crow: HTTP + WebSocket), čitanje konfiguracije
client/      desktop klijent: mreža, Opus, mikser, PortAudio, ImGui interfejs
tools/       dormick_bot - konzolni klijent za provjeru servera
tests/       testovi (protokol, jitter buffer, Opus/mikser, konfiguracija, integracija)
deploy/      systemd servis, primjer Cloudflare konfiguracije, lista kanala
web/         stranica koju server prikazuje na https://tvoja-adresa/
cmake/       CMake pomoćni fajlovi (biblioteke, ugrađivanje fonta)
docs/        dokumentacija
stari/       prva verzija projekta (čisti TCP i Node.js), čuva se radi poređenja
```

## Korištene biblioteke

Sve biblioteke CMake sam preuzme pri prvoj izgradnji (osim onih koje Linux već
ima instalirane):

- [Crow](https://github.com/CrowCpp/Crow) i [Asio](https://think-async.com/Asio/): HTTP i WebSocket server
- [IXWebSocket](https://github.com/machinezone/IXWebSocket): WebSocket klijent sa TLS-om
- [Opus](https://opus-codec.org/): kodek za glas
- [PortAudio](https://www.portaudio.com/): zvučna kartica na svim sistemima
- [Dear ImGui](https://github.com/ocornut/imgui) i [GLFW](https://www.glfw.org/): interfejs
- Font [DejaVu Sans Mono](https://dejavu-fonts.github.io/) (licenca u `client/assets/LICENSE-DejaVu.txt`)
