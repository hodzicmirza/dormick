# Testiranje

## Pokretanje

```bash
cmake --build build
cd build && ctest --output-on-failure
```

Pojedinačni test program sa ispisom svakog testa:

```bash
./build/test_integration
TEST_FILTER=zvuk ./build/test_integration     # samo testovi čije ime sadrži "zvuk"
```

Testovi ne trebaju zvučnu karticu ni ekran, pa rade i na serveru i u
GitHub Actions. Okvir za testove je mali i napisan u projektu
(`tests/check.h`): `TEST(ime)`, `CHECK(uslov)`, `CHECK_EQ(a, b)`, `REQUIRE(uslov)`.

## Šta se testira (63 testa)

### `test_protocol`: protokol (13)

- Svaka poruka "tam i nazad": kodiranje pa dekodiranje daje isti sadržaj.
- Brojevi su zaista big-endian (`Ping(0x01020304, 0x0A0B)` daje bajtove `01 02 03 04 0A 0B`).
- `Pings` tam i nazad, prazna lista, skraćena lista, `Ping` bez izmjerenog pinga (`0xFFFF`).
- `State` sa više kanala, korisnika i slovima č, ć, đ.
- Svako moguće skraćenje poruke je odbijeno.
- Višak bajtova na kraju je odbijen.
- Pogrešan tip i prazna poruka su odbijeni.
- **Fuzz**: 20000 nasumičnih poruka kroz sve dekodere, bez pada.
- Provjera imena i UTF-8 (prekinuti znakovi, "predugi" zapisi, surrogate).

### `test_jitter`: jitter buffer (10)

Čekanje na početak reprodukcije, slaganje paketa koji stignu pogrešnim
redoslijedom, izgubljen paket (`Lost`), zakasnio paket, duplikat, prelaz
`seq` preko 65535, prepun bafer, ponovno punjenje nakon pražnjenja, nastavak
nakon duge tišine bez lažnih gubitaka, preskakanje velike rupe.

### `test_audio`: Opus i mikser (11)

- Opus: 1 sekunda zvuka je ispod 6000 bajta (sirovi float32 bi bio 192000).
- Opus tam i nazad čuva nivo zvuka (sinus 0.5 -> oko -9 dB).
- Dekoder ne pada na prazan paket ni na PLC bez prethodnog paketa.
- Mikser sa jednim govornikom, sa nepravilnim veličinama bafera zvučne kartice
  (256, 512, 100, 960, 2000).
- Dva glasna govornika: zbir je ograničen na 1.0 (nema krčanja).
- Izgubljen paket: na njegovom mjestu nije tišina (PLC radi).
- `keepOnly`, glasnoća 0, tišina bez paketa.
- Pretvaranje adrese servera (`dormick.primjer.com` -> `wss://.../ws` itd.).

### `test_config`: konfiguracija servera (3)

Ispravan fajl kanala, 8 vrsta neispravnih fajlova (sa brojem linije u
poruci o grešci), argumenti komandne linije.

### `test_integration`: pravi server + pravi klijenti (26)

Svaki test pokrene pravi server na slučajnom slobodnom portu i spaja prave
klijente (`ClientCore`, isti kod kao u GUI-ju) preko pravog WebSocket-a.

| Test | Provjerava |
|---|---|
| `prijava_i_stanje` | Welcome, ID, State, predvorje |
| `ime_zauzeto_bez_obzira_na_velika_slova` | `Mirza` i `mirza`; klijent dobije tačan razlog |
| `neispravno_ime_odbija_vec_klijent` | klijent ne šalje ni zahtjev |
| `server_odbija_neispravno_ime` | sirovi WebSocket sa predugim imenom |
| `pogresna_verzija_protokola` | `BadVersion` |
| `ulazak_u_kanal_i_chat` | chat stiže svima u kanalu, sa imenom, a nikome u drugom kanalu |
| `chat_bez_kanala_se_ne_salje` | |
| `zvuk_ide_samo_drugima_u_istom_kanalu` | ID pošiljaoca upisuje server, seq i podaci nepromijenjeni, pošiljalac ne dobija svoj glas |
| `zvuk_bez_kanala_se_ne_salje` | |
| `ugaseni_zvucnici_ne_dobijaju_zvuk` | i ostali vide zastavicu "deafened" |
| `kanal_sa_lozinkom` | pogrešna i ispravna lozinka |
| `pun_kanal_i_nepostojeci_kanal` | |
| `prelazak_iz_kanala_u_kanal_i_izlazak` | obavijest "napustio kanal", tačni brojevi u State |
| `roster_javlja_ko_je_u_mom_kanalu` | mikser dobije tačnu listu govornika |
| `odspajanje_azurira_ostale` | nestanak klijenta, ime ponovo slobodno |
| `ping_mjeri_kasnjenje` | |
| `komanda_prije_prijave` | `NotLoggedIn` |
| `smece_ne_srusi_server` | tekstualna poruka, lažni State od klijenta, 10000 bajta, skraćen Hello; server i dalje radi |
| `previse_chat_poruka` | od 20 brzih poruka prođe 5, veza ostaje |
| `server_pun` | `ServerFull` sa tačnim razlogom |
| `neaktivna_veza_se_zatvara` | "duh" bez pinga izbačen; klijent koji pinga ostaje |
| `port_zauzet` | drugi server na istom portu se ne pokrene |
| `ping_svakog_korisnika` | svaki klijent dobije ping drugog preko `Pings`; kad neko ode, nestane i njegov ping |
| `http_stranica_i_health` | `/`, `/health`, 404 |
| `mnogo_klijenata_istovremeno` | 15 klijenata šalje istovremeno; svaki dobije tačno 14 × 40 paketa |
| `cijeli_put_zvuka_opus_kroz_server` | ton -> Opus -> server -> jitter buffer -> dekoder -> mikser; nivo na kraju oko -9 dB |

## Sanitizeri

Sanitizeri su alati kompajlera koji pri izvršavanju hvataju greške koje
inače prođu neprimijećeno.

```bash
# AddressSanitizer + UndefinedBehaviorSanitizer: memorija i nedefinisano ponašanje
cmake -S . -B build-asan -G Ninja -DDORMICK_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan && (cd build-asan && ctest --output-on-failure)

# ThreadSanitizer: race conditions između niti
cmake -S . -B build-tsan -G Ninja -DDORMICK_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_CXX_FLAGS="-fsanitize=thread -g" -DCMAKE_C_FLAGS="-fsanitize=thread" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan && ./build-tsan/test_integration
```

Trenutno stanje: svi testovi prolaze pod ASan + UBSan bez ijedne greške ili
curenja memorije, a ThreadSanitizer ne prijavljuje nijedan problem.

## `dormick_bot`: ručna provjera

Konzolni klijent bez GUI-ja i bez zvučne kartice. Spoji se, uđe u kanal,
pošalje poruku i, sa `--tone`, "priča" tonom od 440 Hz (2 s ton, 2 s tišina).
Ispisuje chat i svakih 5 s svoj ping, ping ostalih te broj poslanih i
primljenih paketa.

```bash
./build/dormick_bot --server dormick.tvojadomena.com --name Bot --channel 1 --tone --message "test"
```

Korisno za:

- provjeru da server i tunel rade, sa bilo kojeg računara,
- testiranje GUI-ja sa više "korisnika" na jednom računaru (pokreni par botova,
  pa klijent),
- slušanje: uđi u isti kanal sa klijentom i treba da čuješ ton.

## Šta je testiranje pronašlo

Tokom razvoja testovi i sanitizeri su pronašli ove stvarne greške. Sve su
popravljene.

1. **Poruka o grešci nije stizala do klijenta.** Kad je server odbio ime,
   klijent je pisao "veza prekinuta" umjesto "ime zauzeto". Uzrok: Crow
   `close()` izvršava odmah (`asio::dispatch`), a `send_binary()` kasnije
   (`asio::post`), pa je "close" odlazio prije poruke. Rješenje: zatvaranje iz
   posebne niti (vidi `docs/arhitektura.md`).
2. **Ping 45 ms na istom računaru.** Crow ne uključuje `TCP_NODELAY`, pa je
   Nagle-ov algoritam zadržavao male pakete dok ne stigne potvrda (TCP delayed
   ACK, do 40 ms). Za glas je to direktno kašnjenje. Nakon zakrpe: 0 ms.
3. **Curenje memorije u Crow-u.** AddressSanitizer: kad klijent pošalje okvir
   veći od dozvoljenog, Crow nikad ne obriše objekat konekcije (~4.5 KB po
   pokušaju). Napadač bi mogao polako trošiti memoriju servera. Popravljeno
   zakrpom u `cmake/Dependencies.cmake`.
4. **"Duhovi" u kanalima.** Klijent koji ostane bez interneta bez urednog
   zatvaranja ostajao bi u kanalu dok TCP ne odustane (satima). Dodan je
   timeout od 30 s bez ijedne poruke.
5. **Race u Crow-u pri gašenju.** ThreadSanitizer (ne svaki put, zavisi od
   tajminga): `stop()` piše zastavicu `shutting_down_`, a nit koja prima nove
   konekcije je čita istovremeno. Zastavica je bila običan `bool`; zakrpa u
   `cmake/Dependencies.cmake` je pretvara u `std::atomic<bool>`. Zato je
   ThreadSanitizer test korisno pustiti više puta zaredom.
6. **Greška u testu** (ne u programu): pokazivač u privremenu kopiju stanja;
   pronašao ga je AddressSanitizer.
7. **Velika/mala slova u adresi.** `WSS://...` nije bio prepoznat kao šema.

## Provjera interfejsa

Interfejs nema automatske testove; provjeren je ručno sa lokalnim serverom i
nekoliko botova u istom kanalu (jedan "priča" tonom, ostali šalju poruke):
ulazak u kanal duplim klikom u stablu, info panel za server, kanal i
korisnika, zelena lampica dok neko priča, ping pored svakog imena, mute i
deafen (dugme ostane utisnuto, ikonice postanu crvene, a ostali vide iste
ikonice), prozor za lozinku, postavke, meniji, obje teme i slova č ć š đ ž.

Da se ne bi pomjerao miš na radnoj površini, klijent se može pokrenuti u
posebnom X serveru (Xephyr) i voditi preko `xdotool`-a:

```bash
Xephyr :7 -screen 1100x700 &
DISPLAY=:7 ./build/dormick &
DISPLAY=:7 xdotool mousemove 589 420 click 1     # dugme "Connect"
DISPLAY=:7 import -window root slika.png         # screenshot (ImageMagick)
```

## Greške iz prve verzije (`stari/`) koje nova verzija nema

| Prva verzija | Posljedica | Sada |
|---|---|---|
| Jedan `recv()` = jedna poruka na TCP-u | spojeni ili prepolovljeni paketi, zvuk čitan kao komanda | WebSocket čuva granice poruka |
| Sirovi float32 zvuk | 1.4 Mbit/s po govorniku | Opus, ~32 kbit/s, samo dok se priča |
| Server ne šalje ko priča | glasovi dvojice se miješaju u jedan red i sijeku | `AudioOut` nosi ID, svaki govornik ima svoj bafer i dekoder |
| `std::map` iz više niti bez mutexa | pad servera | jedan mutex, provjereno ThreadSanitizer-om |
| `send()` na zatvoren socket | SIGPIPE gasi cijeli server | Crow/Asio to rješavaju |
| Obavještenje "ušao" je bajt `0x03` = `CMD_LEAVE_CHANNEL` | klijent pogrešno tumači poruke | posebni tipovi za svaki smjer |
| Petlja `i <= min(...)` | čitanje izvan niza | mikser testiran sa nepravilnim veličinama |
| Samo IP adresa | nema spajanja na domenu | bilo koja adresa, `wss://` |
