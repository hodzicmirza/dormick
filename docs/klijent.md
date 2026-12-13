# Desktop klijent

Klijent je na engleskom jeziku. Izgled je kao kod klasičnih glasovnih
programa iz 2000-ih (meni, traka sa alatima, stablo kanala), ali u svijetlo
crvenim bojama. Ovaj dokument objašnjava svaki dio prozora.

![Svijetlo crvena tema](slike/light.png)

## Spajanje

![Prozor za spajanje](slike/connect.png)

Pri pokretanju se otvori prozor **Connect to server**. Kasnije se otvara iz
menija *Connection -> Connect...* ili dugmetom sa utikačem na traci.

1. Preuzmi aplikaciju sa stranice [Releases](https://github.com/hodzicmirza/dormick/releases/latest) (ili dugmetom
   "Download" na web stranici servera), raspakuj je i pokreni `dormick`
   (Windows: `dormick.exe`, macOS: `dormick.app`). Aplikacija nije potpisana:
   na Windowsu klikni *More info -> Run anyway*, na macOS-u prvi put desni
   klik -> *Open*. Na Linuxu prvo
   `sudo apt install libopus0 libportaudio2 libgl1`.
2. U polje **Server address** upiši adresu, npr. `dormick.tvojadomena.com`.
3. U polje **Nickname** upiši nadimak (1-24 znaka, slova č ć š đ ž su u redu).
4. Klikni **Connect** ili pritisni Enter.

Kad se spojiš, prozor se sam zatvori. Ako veza pukne, sam se ponovo otvori.

Kako klijent pretvara upisanu adresu:

| Upišeš | Klijent se spaja na |
|---|---|
| `dormick.tvojadomena.com` | `wss://dormick.tvojadomena.com/ws` (šifrovano) |
| `localhost:3000` | `ws://localhost:3000/ws` |
| `192.168.1.10:3000` | `ws://192.168.1.10:3000/ws` |
| `https://...` / `http://...` | isto, ali sa `wss://` / `ws://` |
| `ws://...` ili `wss://...` | tačno to |

Pravilo: domena bez porta znači šifrovanu vezu (preko Cloudflare-a), a
lokalna adresa ili adresa sa portom znači običnu.

## Glavni prozor

```
+------------------------------------------------------------------------+
| Connection  Self  Settings  Help                                       |  meni
| [plug][x] | [mic][slušalice][izlaz] | [postavke][stat] | [tema][i]  (o) |  traka sa alatima
+-------------------------------+----------------------------------------+
| Dormick (8 online)            | dormick                        Dormick |
|  +- General (6/20)            | voice chat           ws://.../ws       |
|  |   +- (o) Ana        1 ms   |----------------------------------------|
|  |   +- (o) Lejla      0 ms   | General  voice channel                 |
|  |   +- (o) Mirza (you) [m]   | Users:      6 / 20                     |
|  +- Gaming (1/10)             | Password:   no                         |
|  +- Meeting (0/5)  (lokot)    | [Leave channel]                        |
|  +- Not in a channel (1)      |                                        |
+-------------------------------+----------------------------------------+
| [16:44] Selma joined the channel                                       |  log i chat
| [16:44] Selma: Zdravo svima, čujete li me?                             |
| [Message to General (Enter to send)                      ] [Send]      |
+------------------------------------------------------------------------+
| Connected to Dormick as Mirza | Channel: General | Ping: 1 ms | Mic on |  statusna traka
+------------------------------------------------------------------------+
```

### Meni

| Meni | Stavke |
|---|---|
| Connection | Connect..., Disconnect, Quit |
| Self | Mute microphone (F9), Deafen (F10), Leave channel |
| Settings | Voice & audio..., Theme (Light red / Dark) |
| Help | Voice statistics, About Dormick |

### Traka sa alatima

Samo ikonice. Kad se mišem stane na ikonicu, pokaže se opis. Dugme koje je
uključeno (npr. ugašen mikrofon) ostane utisnuto.

| Ikonica | Šta radi |
|---|---|
| utikač | otvori prozor za spajanje |
| strelica iz vrata | prekid veze |
| mikrofon | ugasi / upali mikrofon (F9); kad je ugašen, ikonica je crvena i precrtana |
| slušalice | ugasi / upali sav zvuk (F10) |
| slušalica sa crtom | izlazak iz kanala |
| zupčanik | postavke zvuka |
| grafikon | statistika zvuka |
| mjesec / sunce | tamna / svijetlo crvena tema |
| "i" u krugu | o programu |

Skroz desno je lampica: zelena dok tvoj glas zaista ide na server
("Transmitting"), inače siva ("Voice ready", "Not in a channel", "Offline").

Kad ugasiš zvučnike, ne šalje se ni tvoj glas, a server ti prestane slati
zvuk drugih (štedi internet).

### Lijevo: stablo kanala i korisnika

- Na vrhu je server, ispod njega kanali, a ispod svakog kanala korisnici u
  njemu. Na dnu je grupa **Not in a channel**: spojeni korisnici koji nisu ni
  u jednom kanalu (ne čuju nikoga i niko ne čuje njih).
- **Jedan klik** označi stavku (crvena pozadina), a desno se pokažu detalji.
- **Dupli klik na kanal** = ulazak u kanal. Desni klik daje meni (Join
  channel / Leave channel).
- Kanal u kojem si je podebljan, sa crvenom ikonicom zvučnika. Ikonica lokota
  znači da kanal ima lozinku; pri ulasku se otvori prozor za lozinku.
- `(6/20)` je broj korisnika i najveći dozvoljeni broj.
- Kod svakog korisnika: lampica, ime i **ping** desno. Ping je zelen ispod
  80 ms, žut do 160 ms, a crven iznad. `- ms` znači da ping još nije izmjeren
  (prvih par sekundi nakon spajanja).
- **Zelena lampica** znači da ta osoba upravo priča. Crvena lampica i crvena
  precrtana ikonica mikrofona: ugasila je mikrofon. Crvene precrtane
  slušalice: ugasila je zvučnike.
- Kad se mišem stane na korisnika, pokaže se ime, ping i stanje. Desni klik na
  sebe daje meni sa mute, deafen i izlaskom iz kanala.

Svoj ping klijent mjeri sam (svake 2 s), a ping ostalih dobija od servera
svake 3 s. Detalji su u `docs/protokol.md` (poruke `Ping` i `Pings`).

### Desno: detalji

Gore je crveno zaglavlje sa logom, nazivom servera i adresom. Ispod su
detalji o onome što je označeno u stablu:

| Označeno | Šta se vidi |
|---|---|
| server | adresa, broj korisnika i kanala, verzija protokola, tvoje ime, tvoj ping, tvoj kanal |
| kanal | broj korisnika, ima li lozinku, ko je unutra, dugme **Join channel** ili **Leave channel** |
| korisnik | ID, kanal, ping, mikrofon, zvučnici, priča li sada; za sebe i dugmad Mute / Deafen |

### Dolje: log i chat

U logu su sistemske poruke (zeleno: spajanje, ko je ušao ili izašao) i
greške (crveno), a između njih chat poruke iz tvog kanala, svaka sa vremenom.
Poruka se prikaže tek kad je server potvrdi, pa ono što vidiš je ono što su
vidjeli i ostali.

Polje za poruku je ispod loga. Enter ili dugme **Send** šalje poruku svima u
tvom kanalu. Dok nisi u kanalu, polje je sivo.

### Statusna traka

Stanje veze i tvoje ime, kanal u kojem si, ping (u boji) i stanje mikrofona
(`Mic on`, `Mic muted`, `Deafened` ili `Audio problem`). Kad piše "Audio
problem", stani mišem na to polje za detalje.

## Postavke

Meni *Settings -> Voice & audio...* ili zupčanik na traci.

![Tamna tema](slike/dark.png)

### Voice & Audio

| Postavka | Opis |
|---|---|
| Input device / Output device | izbor mikrofona i zvučnika; "System default" prati sistem |
| Voice activation level | mjerač nivoa mikrofona i prag za slanje (default -45 dB) |
| Microphone gain | 0-4x, za tihe mikrofone |
| Output volume | 0-2x, glasnoća svih koji pričaju |
| Restart audio | ponovo pokreni zvuk (npr. nakon priključivanja slušalica) |

Kako podesiti prag: pričaj normalno i gledaj traku. Traka je žuta dok je
zvuk ispod praga (ne šalje se) i zelena kad je iznad (šalje se). Okomita
crtica je prag. Postavi ga malo desno od nivoa kad šutiš (šum, ventilator), a
lijevo od nivoa kad pričaš. Ako te ostali ne čuju na početku rečenica, pomjeri
prag lijevo. Ako se čuje tastatura, pomjeri ga desno.

### Appearance

Svijetlo crvena (Light red) ili tamna (Dark) tema, i spisak prečica.

## Lozinka kanala

![Prozor za lozinku](slike/password.png)

Dupli klik na kanal sa lokotom (ili dugme **Join channel**) otvori prozor za
lozinku. Pogrešna lozinka daje poruku "Wrong password" u logu.

## Statistika zvuka

Meni *Help -> Voice statistics* ili ikonica grafikona. Prikazuje broj poslanih
paketa, tvoj ping i, za svakog ko je pričao: ping, primljene, puštene,
izgubljene i zakasnjele pakete, broj prekida (underruns) i koliko paketa
trenutno čeka u jitter bufferu. Objašnjenje je u `docs/zvuk.md`.

## Gdje se čuvaju postavke

Običan tekstualni fajl, može se i ručno mijenjati:

| Sistem | Putanja |
|---|---|
| Linux | `~/.config/dormick/settings.txt` |
| Windows | `%APPDATA%\dormick\settings.txt` |
| macOS | `~/Library/Application Support/dormick/settings.txt` |

```
server=dormick.tvojadomena.com
name=Mirza
input_device=
output_device=
vad_threshold=-45
mic_gain=1
volume=1
theme=0
mic_muted=0
deafened=0
```

`theme=0` je svijetlo crvena, `theme=1` tamna tema.

## Problemi

| Poruka ili problem | Rješenje |
|---|---|
| "Invalid name" | 1-24 znaka, bez razmaka na početku i kraju |
| "That name is already taken" | neko drugi je spojen sa tim imenom (velika/mala slova se ne razlikuju) |
| "This client version is not supported" | server i klijent su različite verzije protokola; ažuriraj oba |
| "Connection lost: ..." | server ne radi, pogrešna adresa, ili nema interneta |
| Niko me ne čuje | jesi li u kanalu? Je li mikrofon uključen? Svijetli li lampica "Transmitting" kad pričaš? Ako ne, spusti prag u postavkama. |
| Ne čujem nikoga | zvučnici uključeni? Output volume iznad 0? Pravi izlazni uređaj u postavkama? |
| U statusnoj traci piše "Audio problem" | stani mišem na to polje; uređaj je zauzet ili ne postoji, izaberi drugi pa "Restart audio" |
| macOS: mikrofon daje tišinu | Sistemske postavke -> Privatnost -> Mikrofon -> dozvoli Dormick |
| Linux: puno poruka "jack server is not running" u terminalu | bezopasno: PortAudio provjerava sve zvučne sisteme pri pokretanju |
