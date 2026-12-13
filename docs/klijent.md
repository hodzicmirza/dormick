# Desktop klijent

Klijent je na engleskom jeziku. Ovaj dokument objašnjava svaki dio prozora.

![Svijetla tema](slike/light.png)

## Spajanje

![Ekran za spajanje](slike/connect.png)

1. Pokreni `dormick` (Windows: `dormick.exe`, macOS: `dormick.app`).
2. U polje **SERVER ADDRESS** upiši adresu, npr. `dormick.tvojadomena.com`.
3. U polje **YOUR NAME** upiši nadimak (1-24 znaka, slova č ć š đ ž su u redu).
4. Klikni **Connect** ili pritisni Enter.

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

Raspored je kao u Discordu, a gornja traka kao na prvom Facebooku.

```
+--------------------------------------------------------------------------+
| dormick  Dormick  wss://...                       [stat][set][tema][i][x] |  gornja traka
+--------------------------+-----------------------------------------------+
| Dormick              6   | (zvuk) General                  5 in channel  |
|--------------------------|-----------------------------------------------|
| v VOICE CHANNELS         |  ->  You joined 'General'.            16:30   |
| (zvuk) General     5/20  |                                               |
|    (A) Ana          2 ms |  (T) Tarik  Today at 16:30                    |
|    (D) Đorđe        0 ms |      Evo me, čujem vas sve.                   |
|    (M) Mirza   [m]  1 ms |                                               |
| (zvuk) Gaming      1/10  |                                               |
| (lokot) Meeting     0/5  |                                               |
|--------------------------|                                               |
| Voice Connected      [x] |                                               |
| General / Dormick        |                                               |
|--------------------------| +-------------------------------------------+ |
| (M) Mirza  [mik][sl][set]| | Message General                    [>]    | |
+--------------------------+-----------------------------------------------+
```

### Gornja traka

Lijevo je logo, naziv servera i adresa. Desno su ikonice (kad se mišem stane
na ikonicu, pokaže se opis):

| Ikonica | Šta radi |
|---|---|
| grafikon | prozor sa statistikom zvuka |
| zupčanik | postavke (zvuk, tema, prečice) |
| mjesec / sunce | prebacivanje na tamnu / svijetlu temu |
| "i" u krugu | o programu |
| strelica iz vrata | prekid veze sa serverom |

### Lijevo: kanali i korisnici

- **Klik na kanal** = ulazak, kao u Discordu. Desni klik daje meni (Join /
  Leave).
- Kanal u kojem si je istaknut i podebljan.
- Ikonica lokota umjesto zvučnika znači da kanal ima lozinku. Pri ulasku se
  otvori prozor za lozinku.
- `5/20` je broj korisnika i najveći dozvoljeni broj.
- Ispod svakog kanala su korisnici: krug sa početnim slovom (avatar), ime i
  **ping** desno. Ping je zelen ispod 80 ms, žut do 160 ms, a crven iznad.
  `- ms` znači da ping još nije izmjeren (prvih par sekundi nakon spajanja).
- **Zeleni prsten oko avatara** znači da ta osoba upravo priča.
- Crvena precrtana ikonica mikrofona: ta osoba je ugasila mikrofon. Crvene
  precrtane slušalice: ugasila je zvučnike (ne čuje ništa).
- Kad se mišem stane na korisnika, pokaže se ime, ping i stanje.
- **NOT IN A CHANNEL**: spojeni korisnici koji nisu ni u jednom kanalu. Oni ne
  čuju nikoga i niko ne čuje njih.

Svoj ping klijent mjeri sam (svake 2 s), a ping ostalih dobija od servera
svake 3 s. Detalji su u `docs/protokol.md` (poruke `Ping` i `Pings`).

### Dolje lijevo: govorni panel

Vidi se samo kad si u kanalu.

- **Voice Connected** i ikonica signala obojena po pingu. Ispod: kanal i
  server. Kad se mišem stane na panel, pokaže se tačan ping.
- Ikonica slušalice sa crtom: izlazak iz kanala (nazad u listu "not in a
  channel").

### Dolje lijevo: tvoj panel

Tvoj avatar (zeleni prsten dok tvoj glas zaista ide na server), ime i stanje
(`Online`, `Speaking`, `Muted`, `Deafened` ili `Audio problem`). Desno tri
ikonice:

| Ikonica | Šta radi | Prečica |
|---|---|---|
| mikrofon | uključi / isključi mikrofon; kad je isključen, ikonica je crvena | F9 |
| slušalice | isključi sav zvuk; ikonica postane crvena i precrtana | F10 |
| zupčanik | postavke zvuka | |

Kad isključiš zvučnike, ne šalje se ni tvoj glas, a server ti prestane slati
zvuk drugih (štedi internet).

### Desno: chat

Poruke idu svima u tvom kanalu. Kao u Discordu, uz prvu poruku je avatar, ime
i vrijeme, a sljedeće poruke iste osobe u istoj minuti idu ispod bez
ponavljanja imena. Sistemske poruke (ko je ušao, greške) su sive sa malom
ikonicom, a greške crvene. Poruka se prikaže tek kad je server potvrdi, pa ono
što vidiš je ono što su vidjeli i ostali.

Polje za poruku je dolje. Enter ili ikonica papirnog aviona šalje poruku.

## Postavke

Zupčanik u gornjoj traci ili u tvom panelu.

![Tamna tema](slike/dark.png)

### Voice & Audio

| Postavka | Opis |
|---|---|
| INPUT DEVICE / OUTPUT DEVICE | izbor mikrofona i zvučnika; "System default" prati sistem |
| INPUT SENSITIVITY | mjerač nivoa mikrofona i prag za slanje (default -45 dB) |
| MICROPHONE GAIN | 0-4x, za tihe mikrofone |
| OUTPUT VOLUME | 0-2x, glasnoća svih koji pričaju |
| Restart audio | ponovo pokreni zvuk (npr. nakon priključivanja slušalica) |

Kako podesiti prag: pričaj normalno i gledaj traku. Traka je žuta dok je
zvuk ispod praga (ne šalje se) i zelena kad je iznad (šalje se). Bijela
oznaka je prag. Postavi ga malo desno od nivoa kad šutiš (šum, ventilator), a
lijevo od nivoa kad pričaš. Ako te ostali ne čuju na početku rečenica, pomjeri
prag lijevo. Ako se čuje tastatura, pomjeri ga desno.

### Appearance

Svijetla (Light) ili tamna (Dark) tema, i spisak prečica.

## Statistika zvuka

Ikonica grafikona u gornjoj traci. Prikazuje broj poslanih paketa, tvoj ping i,
za svakog ko je pričao: ping, primljene, puštene, izgubljene i zakasnjele
pakete, broj prekida (underruns) i koliko paketa trenutno čeka u jitter
bufferu. Objašnjenje je u `docs/zvuk.md`.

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

`theme=0` je svijetla, `theme=1` tamna tema.

## Problemi

| Poruka ili problem | Rješenje |
|---|---|
| "Invalid name" | 1-24 znaka, bez razmaka na početku i kraju |
| "That name is already taken" | neko drugi je spojen sa tim imenom (velika/mala slova se ne razlikuju) |
| "This client version is not supported" | server i klijent su različite verzije protokola; ažuriraj oba |
| "Connection lost: ..." | server ne radi, pogrešna adresa, ili nema interneta |
| Niko me ne čuje | jesi li u kanalu? Je li mikrofon uključen? Dobijaš li zeleni prsten kad pričaš? Ako ne, spusti prag u postavkama. |
| Ne čujem nikoga | zvučnici uključeni? OUTPUT VOLUME iznad 0? Pravi izlazni uređaj u postavkama? |
| U panelu piše "Audio problem" | stani mišem na panel za detalje; uređaj je zauzet ili ne postoji, izaberi drugi pa "Restart audio" |
| macOS: mikrofon daje tišinu | Sistemske postavke -> Privatnost -> Mikrofon -> dozvoli Dormick |
| Linux: puno poruka "jack server is not running" u terminalu | bezopasno: PortAudio provjerava sve zvučne sisteme pri pokretanju |
