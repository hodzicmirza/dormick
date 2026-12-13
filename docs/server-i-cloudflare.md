# Server na Debianu iza Cloudflare tunela

Ovaj vodič postavlja Dormick server na Debian računar kod kuće, bez otvaranja
portova na ruteru, tako da se klijenti spajaju na adresu kao
`dormick.tvojadomena.com`.

## Može li jedna adresa za web i za desktop?

Može, i baš tako je napravljeno. Cloudflare tunel šalje sav saobraćaj za
`dormick.tvojadomena.com` na jedan lokalni port (3000). Dormick server na tom
portu sam gleda putanju:

```
https://dormick.tvojadomena.com/          -> web stranica (preglednik)
wss://dormick.tvojadomena.com/ws          -> WebSocket (desktop klijent)
https://dormick.tvojadomena.com/zdravlje  -> status servera
```

U desktop klijent se upisuje samo `dormick.tvojadomena.com`. Klijent sam doda
`wss://` i `/ws`.

Ako jednog dana budeš pravio web verziju klijenta, ona bi koristila **isti**
`/ws` i isti binarni protokol (u JavaScriptu preko `ArrayBuffer`/`DataView`, a
Opus preko WebCodecs API-ja). Server ne bi trebalo mijenjati.

## Kako izgleda put podataka

```
Klijent ---TLS---> Cloudflare (najbliži data centar) <---tunel (izlazna veza)--- cloudflared na Debianu
                                                                                       |
                                                                         http://127.0.0.1:3000
                                                                                       |
                                                                               dormick_server
```

`cloudflared` na tvom serveru **sam otvara izlaznu vezu** prema Cloudflare-u.
Zato ne treba nikakav otvoren port na ruteru, a ISP-ova blokada
prosljeđivanja portova ne smeta. Dormick server sluša samo na `127.0.0.1`, pa
ga niko iz mreže ne može kontaktirati direktno, mimo tunela.

## 1. Izgradnja servera na Debianu

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build git pkg-config libssl-dev libopus-dev
git clone https://github.com/hodzicmirza/dormick.git
cd dormick
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDORMICK_BUILD_CLIENT=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

`-DDORMICK_BUILD_CLIENT=OFF` preskače GUI (na serveru ne treba). Testovi i
dalje koriste jezgro klijenta, zato treba `libssl-dev` i `libopus-dev`. Ako ni
testovi ne trebaju, dodaj `-DDORMICK_BUILD_TESTS=OFF`.

Brza provjera:

```bash
./build/dormick_server --pomoc
./build/dormick_server          # Ctrl+C za kraj
```

## 2. Instalacija kao servis

```bash
# korisnik bez prava za prijavu, samo za server
sudo useradd --system --no-create-home --shell /usr/sbin/nologin dormick

sudo mkdir -p /opt/dormick/web
sudo cp build/dormick_server /opt/dormick/
sudo cp deploy/kanali.txt /opt/dormick/
sudo cp web/index.html /opt/dormick/web/
sudo chown -R root:dormick /opt/dormick
sudo chmod 750 /opt/dormick
sudo chmod 640 /opt/dormick/kanali.txt   # lozinke kanala: čita samo dormick

sudo cp deploy/dormick.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now dormick
```

Provjera:

```bash
systemctl status dormick
journalctl -u dormick -f          # dnevnik uživo (prijave, ulasci u kanale)
curl http://127.0.0.1:3000/zdravlje
```

Servis (`deploy/dormick.service`) pokreće server kao korisnik `dormick`, sa
zabranom pisanja po disku i bez pristupa `/home`. Ako se server sruši,
systemd ga ponovo pokrene za 3 sekunde.

### Opcije servera

| Opcija | Default | Opis |
|---|---|---|
| `--port N` | 3000 | port |
| `--bind ADRESA` | 127.0.0.1 | `127.0.0.1` = samo lokalno (za tunel); `0.0.0.0` = i iz LAN-a |
| `--kanali FAJL` | ugrađena 3 kanala | lista kanala, format u `deploy/kanali.txt` |
| `--web FOLDER` | ugrađena stranica | folder sa `index.html` |
| `--ime NAZIV` | Dormick | naziv koji klijenti vide |
| `--max N` | 64 | najviše korisnika odjednom |
| `--timeout S` | 30 | zatvori vezu koja S sekundi ne pošalje ništa (klijent šalje ping svake 2 s) |
| `--tiho` | | bez dnevnika u konzoli |

### Kanali

`/opt/dormick/kanali.txt`, jedna linija po kanalu:

```
# id | naziv | lozinka | max_korisnika
1 | Glavni kanal |        | 20
2 | Igrice       |        | 10
4 | Sastanak     | tajna  | 5
```

Nakon izmjene: `sudo systemctl restart dormick`. Ako fajl ima grešku, server se
ne pokrene i u dnevniku piše tačno koja linija nije u redu, npr.
`linija 3: id 2 se ponavlja`.

## 3. Cloudflare tunel

Pretpostavka: domena (`tvojadomena.com`) je već na Cloudflare-u (DNS ide preko
Cloudflare-a). Ako već imaš tunel za nešto drugo, preskoči na korak 3c i samo
dodaj novi `hostname`.

### 3a. Instalacija cloudflared

Po uputstvu sa Cloudflare-ove stranice za Debian (njihov apt repozitorij), ili
preuzmi `.deb` paket sa GitHub-a (`cloudflare/cloudflared`, Releases) i
instaliraj ga sa `sudo dpkg -i`.

### 3b. Prijava i novi tunel

```bash
cloudflared tunnel login                 # otvori link u pregledniku i izaberi domenu
cloudflared tunnel create dormick        # ispiše ID tunela i napravi ~/.cloudflared/<ID>.json
cloudflared tunnel route dns dormick dormick.tvojadomena.com
```

Zadnja komanda napravi DNS zapis (CNAME) koji vodi poddomenu na tunel.

### 3c. Konfiguracija

Kopiraj `deploy/cloudflared-config.yml` u `/etc/cloudflared/config.yml`,
zamijeni `TUNEL_ID` i `dormick.tvojadomena.com`, i premjesti
`~/.cloudflared/<ID>.json` u `/etc/cloudflared/`. Suština konfiguracije:

```yaml
tunnel: TUNEL_ID
credentials-file: /etc/cloudflared/TUNEL_ID.json
ingress:
  - hostname: dormick.tvojadomena.com
    service: http://127.0.0.1:3000
  - service: http_status:404
```

WebSocket ne treba posebnu opciju: Cloudflare ga sam prepozna po zaglavlju
`Upgrade: websocket` i propusti.

### 3d. Pokretanje tunela kao servisa

```bash
sudo cloudflared service install
sudo systemctl enable --now cloudflared
journalctl -u cloudflared -f
```

### 3e. Provjera izvana

Sa bilo kojeg drugog računara (ili telefona preko mobilnih podataka):

1. Otvori `https://dormick.tvojadomena.com/` u pregledniku. Treba pisati
   "Status servera: radi".
2. `https://dormick.tvojadomena.com/zdravlje` vraća JSON.
3. Konzolni bot:

   ```bash
   ./build/dormick_bot --server dormick.tvojadomena.com --ime Test --kanal 1 --ton --trajanje 20
   ```

   Treba ispisati "Prijavljen na server", "Usao si u kanal" i svakih 5 s
   statistiku sa pingom. Ako je drugi korisnik u kanalu 1, čuće ton od 440 Hz.

## 4. Rješavanje problema

| Simptom | Uzrok i rješenje |
|---|---|
| Stranica radi, klijent piše "Veza prekinuta: ... 404" | Klijent ne ide na `/ws`. Upiši samo domenu, bez putanje. |
| Klijent piše "certificate verify failed" | Sat na klijentu nije tačan, ili antivirus presreće TLS. |
| `502 Bad Gateway` od Cloudflare-a | `dormick_server` ne radi ili ne sluša na portu iz `config.yml`. `systemctl status dormick`. |
| Veza pukne nakon tačno ~100 s | Stara verzija klijenta bez WebSocket pinga. Nova šalje ping svakih 20 s. |
| Server se ne pokreće: "port zauzet" | Nešto drugo već sluša na 3000 (npr. stari Node.js server iz `stari/`). `sudo ss -ltnp \| grep 3000`. |
| Glas isjeckan | Meni *Pomoć -> Statistika zvuka*: ako raste "Prekidi", mreža je nestabilna (Wi-Fi, upload kod kuće). Upload servera mora podnijeti ~60 kbit/s × broj slušalaca po govorniku. |
| Ime "zauzeto", a niko nije spojen | Klijent je ostao bez interneta bez urednog odjavljivanja, pa server još čeka. Nakon 30 s bez pinga server ga sam izbaci (`--timeout`). |

## 5. Alternative (ako jednog dana zatreba UDP)

Cloudflare tunel je najjednostavniji i besplatan, ali ne propušta UDP. Ako bi
trebalo još niže kašnjenje:

- **Provjeri IPv6.** Mnogi ISP-ovi koji blokiraju IPv4 portove (CGNAT) daju
  javnu IPv6 adresu. Tada port forwarding uopšte ne treba, samo pravilo u
  firewall-u.
- **Mali VPS kao posrednik.** VPS za par eura mjesečno sa javnom IP adresom,
  povezan sa kućnim serverom preko WireGuarda. VPS prosljeđuje UDP port na
  kućni server.

Za oboje bi trebao drugi transport u protokolu (npr. UDP za zvuk, WebSocket za
sve ostalo). Poruke `Audio` i `AudioOut` su već male i samostalne, pa bi za UDP
trebalo samo dodati identifikator sesije (da server zna od koga je datagram),
koji bi klijent dobio u `Welcome` poruci preko WebSocket-a.
