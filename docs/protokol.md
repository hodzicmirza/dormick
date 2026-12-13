# Dormick protokol (verzija 2)

Ovaj dokument opisuje svaku poruku koju klijent i server razmjenjuju, bajt po
bajt. Implementacija je u `common/protocol.h` i `common/protocol.cpp`, a
testovi u `tests/test_protocol.cpp`.

## 1. Transport: zašto WebSocket

Protokol radi preko **WebSocket-a** (RFC 6455), u produkciji šifrovanog (`wss://`).

Razlozi:

1. **Cloudflare tunel.** Besplatni tunel propušta HTTP, HTTPS i WebSocket. Čisti
   TCP prolazi samo ako svaki klijent pokrene `cloudflared access tcp`, a UDP
   uopšte ne prolazi. Pošto ISP blokira prosljeđivanje portova, tunel je jedini
   put do servera, a WebSocket je jedini praktičan protokol kroz njega.
2. **Granice poruka.** TCP je neprekidan tok bajtova. Ako pošiljalac pošalje
   dvije poruke, primalac ih može dobiti spojene ili prepolovljene. Prva verzija
   projekta (`stari/`) je zbog toga čitala bajtove zvuka kao komande. WebSocket
   dijeli tok na poruke, pa jedna `send` poruka uvijek stigne kao tačno jedna
   poruka.
3. **TLS bez dodatnog posla.** Šifrovanje radi Cloudflare na svojoj strani i
   IXWebSocket na strani klijenta.
4. **Isti port i ista domena za web i desktop.** HTTP zahtjev na `/` dobije web
   stranicu, a zahtjev za WebSocket na `/ws` postaje veza za glas.

Cijena: WebSocket radi preko TCP-a. Ako se jedan paket izgubi, TCP zadrži sve
pakete iza njega dok izgubljeni ne stigne ponovo (head-of-line blocking). Za
manju grupu i normalnu vezu to se jedva primijeti. Detalji su u `docs/zvuk.md`.

### Pravila transporta

- Adresa: `wss://<domena>/ws` (ili `ws://<ip>:<port>/ws` u lokalnoj mreži).
- Svaka Dormick poruka je **jedna binarna WebSocket poruka** (opcode 0x2).
  Tekstualne poruke (opcode 0x1) su greška i server zatvara vezu.
- Najveća dozvoljena poruka je **4096 bajta**. Veće poruke server odbija i
  zatvara vezu.
- Server ima uključen `TCP_NODELAY`, a klijent šalje WebSocket "ping" okvir
  svakih 20 s da Cloudflare ne zatvori neaktivnu vezu (on to radi nakon oko
  100 s bez saobraćaja).

## 2. Opšti oblik poruke

```
+--------+--------------------------------+
| tip    | polja (zavisno od tipa)        |
| 1 bajt | 0 ili više bajtova             |
+--------+--------------------------------+
```

Nema polja za ukupnu dužinu poruke: tu informaciju već nosi WebSocket.

### Tipovi podataka

| Oznaka | Veličina | Opis |
|---|---|---|
| `u8` | 1 bajt | neoznačen broj 0-255 |
| `u16` | 2 bajta | neoznačen broj, **big-endian** (prvo viši bajt) |
| `u32` | 4 bajta | neoznačen broj, big-endian |
| `str8` | 1 + n | `u8` dužina, pa n bajtova UTF-8 teksta (najviše 255) |
| `str16` | 2 + n | `u16` dužina, pa n bajtova UTF-8 teksta |
| `ostatak` | n | svi bajtovi do kraja poruke (koristi se za Opus) |

Big-endian je dogovor za mrežne protokole ("network byte order"). Broj 1000
(`0x03E8`) kao `u16` je bajtovi `03 E8`.

### Pravila čitanja (važno za sigurnost)

- Dekoder **nikad ne čita izvan poruke**. Ako polje kaže da string ima 200
  bajta, a ostalo je 10, poruka je neispravna.
- Poruka mora biti potrošena **tačno do kraja**. Višak bajtova je greška
  (osim kod poruka sa poljem `ostatak`).
- Neispravna poruka od klijenta: server pošalje `Error(BadPacket)` i zatvori vezu.
- Neispravna poruka od servera: klijent je tiho ignoriše.

Test `nasumicni_bajtovi_ne_ruse_dekoder` šalje 20000 nasumičnih poruka svakom
dekoderu, a `skracene_poruke_odbijene` provjerava svako moguće skraćenje.

## 3. Raspored tipova

| Opseg | Smjer |
|---|---|
| `0x01` - `0x3F` | klijent -> server |
| `0x80` - `0xBF` | server -> klijent |

Već po prvom bajtu se vidi u kojem smjeru poruka smije ići. Ako klijent pošalje
tip iz serverskog opsega, server to tretira kao neispravnu poruku.

| Tip | Ime | Smjer | Kratko |
|---|---|---|---|
| `0x01` | Hello | K -> S | prijava (verzija + ime) |
| `0x02` | Join | K -> S | ulazak u kanal |
| `0x03` | Leave | K -> S | izlazak iz kanala |
| `0x04` | Audio | K -> S | jedan Opus okvir |
| `0x05` | Chat | K -> S | tekstualna poruka |
| `0x06` | Ping | K -> S | mjerenje kašnjenja |
| `0x07` | Status | K -> S | ugašen mikrofon / zvučnici |
| `0x81` | Welcome | S -> K | prijava uspjela |
| `0x82` | Error | S -> K | greška |
| `0x83` | State | S -> K | svi kanali i korisnici |
| `0x84` | JoinResult | S -> K | odgovor na Join |
| `0x85` | AudioOut | S -> K | Opus okvir drugog korisnika |
| `0x86` | ChatOut | S -> K | chat poruka |
| `0x87` | Info | S -> K | sistemska obavijest |
| `0x88` | Pong | S -> K | odgovor na Ping |
| `0x89` | Pings | S -> K | ping svih korisnika, svake 3 s |

## 4. Poruke klijent -> server

### 0x01 Hello

Prva poruka nakon otvaranja veze. Prije nje server prihvata samo `Ping`.

| Polje | Tip | Opis |
|---|---|---|
| version | `u8` | verzija protokola, trenutno `2` |
| name | `str8` | korisničko ime |

Pravila za ime: 1-24 bajta UTF-8, bez kontrolnih znakova, bez razmaka na
početku i kraju. Imena moraju biti jedinstvena; poređenje ne razlikuje velika i
mala slova (`Mirza` i `mirza` su isto ime).

Primjer, `Hello(2, "Ana")`:

```
01 02 03 41 6E 61
|  |  |  +------- "Ana"
|  |  +---------- dužina imena: 3
|  +------------- verzija: 2
+---------------- tip: Hello
```

Odgovor: `Welcome` pa `State` svima, ili `Error` (`BadVersion`, `BadName`,
`NameTaken`, `ServerFull`) i zatvaranje veze.

### 0x02 Join

| Polje | Tip | Opis |
|---|---|---|
| channelId | `u8` | ID kanala (1-255) |
| password | `str8` | lozinka, prazno ako kanal nema lozinku |

Primjer, `Join(4, "tajna")`: `02 04 05 74 61 6A 6E 61`

Odgovor: `JoinResult`. Ako je uspješan, svi dobiju novi `State`, a ostali u
kanalu dobiju `Info("X je usao u kanal")`. Ako je korisnik već bio u drugom
kanalu, prvo se izbaci iz njega.

### 0x03 Leave

Nema polja. Korisnik se vraća u predvorje. Poruka: `03`

### 0x04 Audio

| Polje | Tip | Opis |
|---|---|---|
| seq | `u16` | redni broj paketa |
| opus | `ostatak` | jedan Opus okvir (20 ms), 1-1275 bajta |

Primjer, `Audio(seq=258, opus=AA BB CC)`: `04 01 02 AA BB CC`

Pravila:

- `seq` se povećava za 1 sa **svakim poslanim** paketom, a nakon 65535 kreće
  od 0. Kad korisnik ne priča, paketi se ne šalju, pa se ni `seq` ne mijenja.
  Zato primalac nakon pauze ne misli da su se izgubile stotine paketa.
- Ako korisnik nije u kanalu, server paket tiho baci (bez greške), jer je
  klijent možda upravo izašao, a paketi su još bili na putu.
- Server dozvoljava najviše 60 paketa u sekundi (uz kratki višak do 100).
  Višak tiho baca. Normalno je 50 paketa u sekundi.

### 0x05 Chat

| Polje | Tip | Opis |
|---|---|---|
| text | `str16` | poruka, UTF-8 |

Primjer, `Chat("zdravo")`: `05 00 06 7A 64 72 61 76 6F`

Server poruke duže od 500 bajta skrati (ne siječe UTF-8 znak napola), a prazne
ignoriše. Ograničenje brzine: 5 poruka odjednom, zatim 1 u sekundi. Višak
dobija `Error(RateLimited)`, ali veza ostaje otvorena.

### 0x06 Ping

| Polje | Tip | Opis |
|---|---|---|
| token | `u32` | bilo koji broj; server ga vrati nepromijenjenog |
| lastRttMs | `u16` | ping koji je klijent izmjerio prošli put, u ms; `0xFFFF` = još nije izmjeren |

Klijent stavlja trenutno vrijeme u milisekundama. Kad stigne `Pong`, razlika
između sadašnjeg vremena i tokena je kašnjenje tamo i nazad (RTT). Klijent
šalje ping svake 2 sekunde, i u svakom javi prošli izmjereni RTT. Server tu
vrijednost zapamti i šalje je ostalima u poruci `Pings` (vrijednosti veće od
60000 ms tretira kao "nije izmjeren").

Zašto ovako, a ne da server sam mjeri ping: server bi morao slati svoje ping
poruke i pratiti odgovore za svakog korisnika. Ovako klijent već mjeri svoj
ping za statusnu traku, a server samo prenese broj, što je jedno polje od 2
bajta.

Primjer, `Ping(1000, 34)`: `06 00 00 03 E8 00 22`

Prvi ping nakon prijave: `Ping(1000, nema)`: `06 00 00 03 E8 FF FF`

### 0x07 Status

| Polje | Tip | Opis |
|---|---|---|
| flags | `u8` | bit 0 (`0x01`): mikrofon ugašen; bit 1 (`0x02`): zvučnici ugašeni |

Ostali bitovi se ignorišu. Kad se zastavice promijene, svi dobiju novi `State`.
Korisniku sa ugašenim zvučnicima server **ne šalje zvuk**, što štedi njegov
internet.

## 5. Poruke server -> klijent

### 0x81 Welcome

| Polje | Tip | Opis |
|---|---|---|
| userId | `u16` | ID koji je server dodijelio ovom korisniku (nikad 0) |
| serverName | `str8` | naziv servera |

Primjer, `Welcome(5, "Dormick")`: `81 00 05 07 44 6F 72 6D 69 63 6B`

### 0x82 Error

| Polje | Tip | Opis |
|---|---|---|
| code | `u8` | kod greške (tabela ispod) |
| text | `str16` | opis na engleskom, za prikaz korisniku |

| Kod | Ime | Kada | Veza se zatvara? |
|---|---|---|---|
| 1 | BadPacket | neispravna poruka | da |
| 2 | BadVersion | Hello sa nepoznatom verzijom | da |
| 3 | BadName | neispravno ime | da |
| 4 | NameTaken | ime zauzeto | da |
| 5 | NotLoggedIn | komanda prije Hello | da |
| 6 | NotInChannel | chat izvan kanala | ne |
| 7 | RateLimited | previše poruka | ne |
| 8 | ServerFull | server pun | da |

Primjer, `Error(NameTaken, "That name is already taken")`:

```
82 04 00 1A 54 68 61 74 20 6E 61 6D 65 20 69 73 20 61 6C 72 65 61 64 79 20 74 61 6B 65 6E
```

Kad server zatvara vezu, uvijek **prvo** pošalje `Error`, pa tek onda WebSocket
"close". Ovaj redoslijed nije bio automatski: Crow je slao "close" prije poruke
(vidi `docs/testiranje.md`), pa server zatvaranje radi iz posebne niti.

### 0x83 State

Kompletno stanje servera. Šalje se svim prijavljenim korisnicima nakon svake
promjene: prijava, odjava, ulazak ili izlazak iz kanala, promjena zastavica.

```
u8   broj kanala
  ponovi za svaki kanal:
  u8   channelId
  u8   hasPassword (0 ili 1)
  u8   maxUsers
  str8 naziv kanala
  u8   broj korisnika u kanalu
    ponovi za svakog korisnika:
    u16  userId
    u8   flags
    str8 ime
u16  broj korisnika u predvorju
  ponovi: u16 userId, u8 flags, str8 ime
```

Lozinke kanala se nikad ne šalju, samo informacija da lozinka postoji.

Primjer: kanal 1 "Glavni" (max 20) sa korisnikom Ana (ID 5), a u predvorju Bob
(ID 6, ugašen mikrofon):

```
83                          tip: State
01                          1 kanal
  01 00 14                  id 1, bez lozinke, max 20
  06 47 6C 61 76 6E 69      "Glavni"
  01                        1 korisnik
    00 05 00 03 41 6E 61    id 5, flags 0, "Ana"
00 01                       1 korisnik u predvorju
  00 06 01 03 42 6F 62      id 6, flags 1 (mikrofon ugašen), "Bob"
```

Klijent iz ove poruke saznaje i u kojem je kanalu: traži svoj `userId`.

Zašto cijelo stanje, a ne samo promjene? Jednostavnije je i ne može se
"razići": ako klijent propusti jednu poruku, sljedeća ga opet dovede u ispravno
stanje. Za desetine korisnika poruka ima par stotina bajta i šalje se rijetko.

### 0x84 JoinResult

| Polje | Tip | Opis |
|---|---|---|
| code | `u8` | 0 Ok, 1 NoSuchChannel, 2 WrongPassword, 3 ChannelFull |
| channelId | `u8` | kanal na koji se odnosi |

Primjer, uspješan ulazak u kanal 4: `84 00 04`

### 0x85 AudioOut

| Polje | Tip | Opis |
|---|---|---|
| sender | `u16` | ID korisnika koji priča (upisuje ga **server**) |
| seq | `u16` | redni broj, nepromijenjen od pošiljaoca |
| opus | `ostatak` | Opus okvir, nepromijenjen |

Primjer: `85 00 05 01 02 AA BB CC`

ID pošiljaoca dodaje server, pa ga klijent ne može lažirati. Klijent na osnovu
njega pravi poseban jitter buffer i Opus dekoder za svakog govornika.
Pošiljalac nikad ne dobija svoj zvuk nazad.

### 0x86 ChatOut

| Polje | Tip | Opis |
|---|---|---|
| channelId | `u8` | kanal |
| sender | `u16` | ID pošiljaoca |
| senderName | `str8` | ime pošiljaoca |
| text | `str16` | poruka |

Primjer: `86 01 00 05 03 41 6E 61 00 06 7A 64 72 61 76 6F`

Šalje se svima u kanalu, **uključujući pošiljaoca**. Klijent poruku prikaže tek
kad je dobije od servera, pa poruka koju server odbije (npr. zbog brzine)
nikad ne izgleda kao poslana.

### 0x87 Info

| Polje | Tip | Opis |
|---|---|---|
| text | `str16` | obavijest za prikaz |

Primjer, `Info("Ana joined the channel")`:
`87 00 16 41 6E 61 20 6A 6F 69 6E 65 64 20 74 68 65 20 63 68 61 6E 6E 65 6C`

### 0x88 Pong

| Polje | Tip | Opis |
|---|---|---|
| token | `u32` | isti broj koji je bio u Ping |

### 0x89 Pings

Server je svake 3 sekunde šalje svim prijavljenim korisnicima.

```
u16  broj korisnika (N)
N x:
  u16  ID korisnika
  u16  ping u ms (0xFFFF = još nije izmjeren)
```

Lista uvijek sadrži sve prijavljene korisnike, pa klijent staru listu samo
zamijeni novom. Korisnik koji je otišao jednostavno više nije u listi.

Primjer: Ana (ID 5) ima 34 ms, Bob (ID 7) još nema izmjeren ping:

```
89 00 02 00 05 00 22 00 07 FF FF
|  |     |     |     |     +---- Bob: nije izmjeren
|  |     |     |     +---------- ID 7
|  |     |     +---------------- Ana: 34 ms
|  |     +---------------------- ID 5
|  +---------------------------- 2 korisnika
+------------------------------- tip: Pings
```

Veličina je 3 + 4 x N bajta: za 64 korisnika 259 bajta svake 3 sekunde, što
je oko 0.7 kbit/s po korisniku.

## 6. Tok jedne sesije

```
Klijent (Ana)                       Server                         Klijent (Bob, već u kanalu 1)
     |--- WebSocket otvoren -------->|
     |--- Hello(2, "Ana") ---------->|
     |<-- Welcome(5, "Dormick") -----|
     |<-- State -------------------- |---- State -------------------------->|
     |--- Join(1, "") -------------->|
     |<-- JoinResult(Ok, 1) ---------|
     |                               |---- Info("Ana joined the channel") ->|
     |<-- State -------------------- |---- State -------------------------->|
     |--- Audio(seq 0, opus) ------->|---- AudioOut(5, seq 0, opus) ------->|
     |--- Audio(seq 1, opus) ------->|---- AudioOut(5, seq 1, opus) ------->|
     |         ...  50 u sekundi dok Ana priča ...                          |
     |--- Chat("zdravo") ----------->|---- ChatOut(1, 5, "Ana", "zdravo") ->|
     |<-- ChatOut(1, 5, "Ana", ...) -|
     |--- Ping(t, 34) -------------->|
     |<-- Pong(t) -------------------|
     |<-- Pings([5: 34, 7: 41]) -----|---- Pings([5: 34, 7: 41]) --------->|
     |--- WebSocket zatvoren ------->|---- State (Ane više nema) ---------->|
```

## 7. Stanja klijenta

```
Disconnected --connect()--> Connecting --veza otvorena, poslan Hello--> LoggingIn
     ^                           |                                        |
     |                     greška veze                              Welcome
     |                           v                                        v
     +----------------------- (zatvoreno) <---Error / prekid veze---- Connected
```

U `Connected` stanju klijent je u predvorju (kanal 0) ili u nekom kanalu.

## 8. Sigurnost i ograničenja

| Šta | Kako server reaguje |
|---|---|
| Poruka veća od 4096 bajta | zatvara vezu (Crow odbije okvir) |
| Tekstualna WebSocket poruka | `Error(BadPacket)`, zatvara |
| Neispravna ili skraćena poruka | `Error(BadPacket)`, zatvara |
| Komanda prije Hello | `Error(NotLoggedIn)`, zatvara |
| Neispravan UTF-8 u chatu | `Error(BadPacket)`, zatvara |
| Previše chat poruka | `Error(RateLimited)`, poruka odbačena |
| Previše komandi (join, status, ping...) | više od 20 odjednom, pa 5 u sekundi: `Error(RateLimited)` |
| Previše zvučnih paketa | višak tiho bačen |
| Previše korisnika | `Error(ServerFull)`, zatvara (`--max`, default 64) |
| Veza 30 s bez ijedne poruke | zatvara (`--timeout`); klijent zato šalje `Ping` svake 2 s |

Šta protokol **ne** radi (namjerno, da ostane jednostavan):

- Nema korisničkih naloga ni lozinki za korisnike. Ime je samo nadimak dok si
  spojen.
- Zvuk nije šifrovan od kraja do kraja. Šifrovan je na putu (TLS do
  Cloudflare-a, pa tunel do servera), ali server i Cloudflare tehnički mogu
  vidjeti Opus pakete.
- Lozinke kanala su u običnom tekstu u `channels.txt` na serveru.

## 9. Kako dodati novu poruku

1. Dodaj tip u `enum class Type` u `common/protocol.h` (u opseg za smjer
   poruke) i strukturu sa poljima.
2. Napiši `encode()` i `decode()` u `common/protocol.cpp` koristeći `Writer` i
   `Reader`. `Reader` sam pazi na granice.
3. Dodaj test "tam i nazad" u `tests/test_protocol.cpp`.
4. Obradi poruku na serveru (`Server::Impl::onMessage`) ili klijentu
   (`ClientCore::handleMessage`).
5. Ako se mijenja značenje postojeće poruke, povećaj `kVersion`. Stari
   klijenti tada dobiju jasnu grešku `BadVersion` umjesto čudnog ponašanja.

Primjer iz prakse je prelaz sa verzije 1 na 2: `Ping` je dobio polje
`lastRttMs` (poruka je sa 5 narasla na 7 bajta), a dodata je nova poruka
`Pings`. Stari klijent bi slao `Ping` od 5 bajta, koji novi server odbija kao
skraćen, zato je povećan `kVersion` i stari klijent odmah dobije `BadVersion`.
