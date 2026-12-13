# Arhitektura

## Dijelovi

```
+------------------------- common/ ---------------------------+
|  protocol.h/.cpp   poruke, kodiranje/dekodiranje (bez zavisnosti)
|  jitter_buffer.h   red za zvučne pakete jednog govornika
+-------------------------------------------------------------+
          ^                                   ^
          |                                   |
+------ server/ ---------+        +--------- client/ ---------------------------+
| config.*  argumenti,   |        | jezgro (biblioteka dormick_client_core):    |
|           channels.txt |        |   connection.*    IXWebSocket omotač        |
| server.*  Crow: HTTP + |        |   client_state.*  ClientCore: stanje + logika|
|           WebSocket,   |        |   opus_codec.*    Opus koder/dekoder        |
|           kanali,      |        |   voice_mixer.*   jitter buffer + miješanje |
|           prosljeđ.    |        | GUI (program dormick):                      |
| main.cpp               |        |   audio_engine.*  PortAudio, VAD, slanje    |
+------------------------+        |   gui.*           Dear ImGui prozor, teme   |
                                  |   settings.*      settings.txt              |
                                  |   main.cpp        GLFW + OpenGL             |
                                  +---------------------------------------------+
                                       ^                       ^
                              tools/dormick_bot          tests/test_*
                              (koristi jezgro)           (koriste jezgro i server)
```

Jezgro klijenta namjerno nema ni GUI ni zvučnu karticu. Zato ga mogu koristiti
testovi i `dormick_bot`, i zato integracioni testovi testiraju **isti kod**
koji koristi pravi klijent, a ne neku kopiju.

## Server

### Jedan port, tri putanje

`Server` (u `server/server.cpp`) koristi Crow. Na jednom portu (default 3000):

| Putanja | Šta |
|---|---|
| `GET /` | web stranica (`web/index.html`, ili ugrađena ako `--web` nije zadan) |
| `GET /<fajl>` | ostali fajlovi iz web foldera (samo slova, brojevi, `.`, `-`, `_`) |
| `GET /health` | JSON status: `{"status":"ok","users":3,"channels":5,"protocol":2}` |
| `GET /ws` + Upgrade | WebSocket za klijente |

Zato jedna adresa, npr. `dormick.tvojadomena.com`, radi i u pregledniku i u
desktop klijentu.

### Stanje i zaključavanje

Sve stanje servera je u `Server::Impl`:

- `users`: mapa `konekcija -> User` (ID, ime, kanal, zastavice, brojači za
  ograničenje brzine),
- `channels`: mapa `ID kanala -> Channel` (konfiguracija + lista konekcija u
  kanalu).

Crow obrađuje poruke u više niti istovremeno (po jedna `io_context` nit po
jezgru procesora). Zato je **cijelo stanje zaštićeno jednim mutexom**. To je
najjednostavnije ispravno rješenje: svaka poruka se obradi do kraja dok drži
mutex, pa nema poluizmijenjenog stanja. Obrada jedne poruke traje mikrosekunde,
pa jedan mutex nije usko grlo za desetine korisnika.

Prva verzija servera (`stari/`) je mijenjala `std::map` iz više niti bez
zaključavanja, što je race condition i prije ili kasnije ruši program.
ThreadSanitizer na novoj verziji ne prijavljuje nijedan problem (vidi
`docs/testiranje.md`).

### Slanje dok se drži mutex

`send_binary` u Crow-u ne šalje odmah. On stavi poruku u red niti te
konekcije (`asio::post`) i vrati se. Zato je sigurno slati iz obrade poruke dok
se drži mutex: niko ne čeka mrežu.

### Zatvaranje konekcije: nit "domar"

Kad server odbije klijenta (npr. ime zauzeto), mora prvo poslati `Error`, pa
zatvoriti vezu. Crow-ov `close()` koristi `asio::dispatch`, koji se u niti te
konekcije izvrši **odmah**, dok `send_binary` koristi `post`, koji se izvrši
**kasnije**. Rezultat: "close" je odlazio prije poruke o grešci, i klijent
nikad nije saznao zašto je izbačen.

Rješenje: obrada poruke samo zabilježi da konekciju treba zatvoriti
(`requestClose`). Posebna nit (`janitorLoop`) je zatim zatvori. Iz druge niti
i `dispatch` radi kao `post`, pa se sve šalje redom: prvo greška, pa close.

Pokazivač na konekciju je siguran jer ga domar koristi samo dok drži mutex, a
Crow konekciju briše tek nakon što pozove naš `onClose`, koji čeka isti mutex.

### Ping svih korisnika

Ista nit "domar" se budi svakih 250 ms. Osim zatvaranja veza i provjere
neaktivnosti, svake 3 sekunde (`pingBroadcastMs`) napravi poruku `Pings` sa
pingom svih prijavljenih korisnika i pošalje je svima. Ping svakog korisnika
server ne mjeri sam: klijent ga izmjeri porukama `Ping`/`Pong` i javi ga u
sljedećem `Ping` (polje `lastRttMs`), a server ga samo zapamti u `User::pingMs`.

### Gašenje

Crow sam hvata `SIGINT` (Ctrl+C) i `SIGTERM` (`systemctl stop`). `Server::stop()`
prvo uredno zatvori sve veze (klijenti dobiju "server se gasi"), sačeka da se
zatvore, pa ugasi Crow.

### Zakrpe za Crow

`cmake/Dependencies.cmake` nakon preuzimanja Crow-a ubaci tri male izmjene:

1. **TCP_NODELAY** na svakoj primljenoj konekciji. Bez toga TCP zadržava male
   pakete (glas) do 40 ms.
2. **Curenje memorije**: kad klijent pošalje okvir veći od dozvoljenog, Crow
   zatvori vezu, ali nikad ne obriše objekat konekcije. Svaki takav pokušaj bi
   ostavio oko 4.5 KB u memoriji servera.
3. **Race pri gašenju**: zastavica `shutting_down_` se piše iz niti koja gasi
   server, a čita iz niti koja prima konekcije. Bila je običan `bool`, sada je
   `std::atomic<bool>`.

Ako se Crow ažurira i kod se promijeni, CMake prekine sa jasnom porukom umjesto
da tiho preskoči zakrpu.

## Klijent

### Niti

| Nit | Šta radi |
|---|---|
| Glavna (GUI) | GLFW događaji, crtanje ImGui-ja 30 puta u sekundi, `ClientCore::tick()` (ping) |
| IXWebSocket | prima poruke sa mreže, poziva `ClientCore::handleMessage` |
| PortAudio ulaz | skuplja uzorke mikrofona u okvire od 960 |
| PortAudio izlaz | `VoiceMixer::mix` |
| Slanje zvuka | VAD, Opus kodiranje, `ClientCore::sendAudio` |

### Kako niti dijele podatke

- `ClientCore` drži stanje (`Snapshot`) pod mutexom. GUI svaki frame uzme
  **kopiju** (`snapshot()`) i crta iz nje, pa ne drži mutex dok crta. Chat se
  kopira samo kad se promijeni broj verzije (`chatVersion()`).
- Zvučni paketi idu mimo stanja: mrežna nit ih predaje direktno mikseru
  (`onAudio` -> `VoiceMixer::push`), da GUI ne usporava zvuk.
- `VoiceMixer` ima svoj mutex, koji drže mrežna nit (kratko, dodaje paket) i
  izlazni callback (dekodira i miješa).
- Podešavanja koja GUI mijenja dok zvuk radi (mikrofon ugašen, prag, pojačanje)
  su `std::atomic`.

### Izgled

Cijeli interfejs je u `client/gui.cpp`. Izgled je kao kod klasičnih
glasovnih programa iz 2000-ih, ali u svijetlo crvenim bojama. Odozgo prema
dolje: meni (`drawMenuBar`), traka sa ikonicama (`drawToolbar`), lijevo
stablo kanala i korisnika (`drawTree`), desno panel sa detaljima o onome što
je označeno u stablu (`drawInfo`), ispod log sa chatom (`drawLog`) i skroz
dolje statusna traka (`drawStatusBar`).

- Boje su u strukturi `Palette` (svijetlo crvena i tamna tema,
  `lightPalette()` i `darkPalette()`), a `applyTheme()` ih prenese u ImGui
  stil: bez zaobljenih uglova, sa tankim ivicama.
- 3D efekat (ispupcena dugmad, udubljeni paneli) crta funkcija `bevel()` sa
  dvije linije: svijetlom gore-lijevo i tamnom dolje-desno, ili obrnuto.
- Ikonice su iz fonta Font Awesome. Font se ugradi u program, a svaka ikonica
  je običan UTF-8 tekst iz `client/icons.h` (npr. `ICON_MIC`), pa se može
  staviti u bilo koji tekst ili dugme.
- Redovi stabla se crtaju ručno preko `ImDrawList` (`drawTreeRow`: linije
  stabla, ikonica, ime, ikonice za mute/deafen, ping desno), a ispod njih je
  nevidljivo dugme (`InvisibleButton`) koje prima klik, dupli klik i hover.
- Šta je označeno pamte `sel_` (server, kanal ili korisnik) i `selId_`. Ako
  označeni kanal ili korisnik nestane, oznaka se vrati na server.

### Zašto ImGui

Dear ImGui je "immediate mode" biblioteka: nema objekata za dugmad i prozore,
nego se svaki frame pozovu funkcije koje crtaju (`if (ImGui::Button("Connect")) ...`).
Za mali program sa par ekrana to je najkraći kod, radi isto na sva tri sistema
(preko GLFW-a i OpenGL-a), a uz malo crtanja preko `ImDrawList` može izgledati
kako god hoćemo: ovdje kao stari desktop program sa stablom i 3D ivicama.

## Zašto ovakav dizajn, ukratko

| Odluka | Razlog | Cijena |
|---|---|---|
| WebSocket umjesto UDP-a | jedino što prolazi kroz besplatni Cloudflare tunel; poruke imaju granice | TCP head-of-line blocking pri gubitku paketa |
| Server ne dekodira zvuk | jednostavan i brz server | svaki slušalac prima N-1 tokova (nema miješanja na serveru) |
| Cijelo stanje u svakoj `State` poruci | ne može se "razići", jednostavno | nekoliko stotina bajta po promjeni |
| Jedan mutex na serveru | lako dokazivo ispravno | ne bi skaliralo na hiljade korisnika |
| VAD na klijentu | tišina se ne šalje uopšte | prag treba podesiti po mikrofonu |
| Binarni format umjesto JSON-a | mali paketi zvuka, poučno | manje čitljivo pri otklanjanju grešaka (zato postoji `dormick_bot`) |
