# Desktop klijent

![Klasična tema](slike/klasicna-tema.png)

## Spajanje

1. Pokreni `dormick` (Windows: `dormick.exe`, macOS: `dormick.app`).
2. U polje **Server** upiši adresu, npr. `dormick.tvojadomena.com`.
3. U polje **Ime** upiši nadimak (1-24 znaka, slova č ć š đ ž su u redu).
4. Klikni **Spoji se** ili pritisni Enter.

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
| Veza  Postavke  Pomoc                                                  |
| [Mikrofon: UKLJ] [Zvucnici: UKLJ] [Izadji iz kanala]  # SALJEM  ||||||  |
+-------------------------+----------------------------------------------+
| Dormick                 | [15:51] *** Usao si u kanal 'Glavni kanal'.  |
| > Glavni kanal  (3/20)  | [15:51] <Ana> zdravo                         |
|   # Ana                 |                                              |
|   # Mirza (ti) [M]      |                                              |
|   Igrice  (1/10)        |                                              |
|   Sastanak *  (0/5)     |                                              |
|   Predvorje (1)         |                                              |
|   # Cedo                | [Poruka za kanal...                ] [Posalji]|
+-------------------------+----------------------------------------------+
| Spojen | wss://dormick.tvojadomena.com/ws | kanal: Glavni kanal | ping 31 ms |
+------------------------------------------------------------------------+
```

### Lijevo: kanali i korisnici

- **Dupli klik na kanal** = ulazak. Desni klik daje meni.
- `>` označava kanal u kojem si.
- `*` znači da kanal ima lozinku. Pri ulasku se otvori prozor za lozinku.
- `(3/20)` je broj korisnika i najveći dozvoljeni broj.
- Kvadratić ispred imena svijetli zeleno dok ta osoba priča.
- `[M]` ugašen mikrofon, `[Z]` ugašeni zvučnici.
- **Predvorje**: spojeni korisnici koji nisu ni u jednom kanalu. Oni ne čuju
  nikoga i niko ne čuje njih.

### Desno: chat

Poruke idu svima u tvom kanalu. Sistemske poruke (ko je ušao ili izašao,
greške) počinju sa `***`. Poruka se prikaže tek kad je server potvrdi, pa ono
što vidiš je ono što su vidjeli i ostali.

### Gore: alatna traka

- **Mikrofon** (F9): uključi/isključi slanje glasa.
- **Zvučnici** (F10): isključi sav zvuk. Tada se ni tvoj glas ne šalje, a
  server ti ne šalje zvuk drugih (štedi internet).
- **ŠALJEM**: lampica svijetli kad se tvoj glas zaista šalje na server.
- **Mjerač nivoa**: koliko je glasan mikrofon. Okomita crta je prag za slanje.

### Dolje: statusna traka

Stanje veze, adresa, trenutni kanal i ping (vrijeme tamo i nazad do servera).

## Postavke zvuka

Meni *Postavke -> Zvuk i mikrofon...*:

![Terminal tema i postavke](slike/terminal-tema.png)

| Postavka | Opis |
|---|---|
| Mikrofon / Zvučnici | izbor uređaja; "Podrazumijevani" prati sistem |
| Prag za slanje | glas tiši od ovoga se ne šalje (default -45 dB) |
| Pojačanje mikrofona | 0-4x, za tihe mikrofone |
| Glasnoća ostalih | 0-2x, glasnoća svih koji pričaju |

Kako podesiti prag: pričaj normalno i gledaj mjerač. Crta treba biti malo
desno od nivoa koji mjerač pokazuje kad šutiš (šum, ventilator), a lijevo od
nivoa kad pričaš. Ako te ostali ne čuju na početku rečenica, pomjeri prag
lijevo. Ako se čuje tastatura, pomjeri ga desno.

## Teme

*Postavke -> Tema*: **klasična** (siva, kao Windows 95 i stari TeamSpeak) ili
**terminal** (zeleno na crnom).

## Gdje se čuvaju postavke

Običan tekstualni fajl, može se i ručno mijenjati:

| Sistem | Putanja |
|---|---|
| Linux | `~/.config/dormick/postavke.txt` |
| Windows | `%APPDATA%\dormick\postavke.txt` |
| macOS | `~/Library/Application Support/dormick/postavke.txt` |

```
server=dormick.tvojadomena.com
ime=Mirza
mikrofon=
zvucnici=
vad_prag=-45
pojacanje=1
glasnoca=1
tema=0
mikrofon_ugasen=0
zvucnici_ugaseni=0
```

## Statistika

*Pomoć -> Statistika zvuka* prikazuje broj poslanih paketa i, za svakog ko je
pričao: primljene, puštene, izgubljene i zakasnjele pakete, broj prekida i
koliko paketa trenutno čeka u jitter bufferu. Objašnjenje je u `docs/zvuk.md`.

## Problemi

| Problem | Rješenje |
|---|---|
| "Neispravno ime" | 1-24 znaka, bez razmaka na početku i kraju |
| "To ime je vec zauzeto" | neko drugi je spojen sa tim imenom (velika/mala slova se ne razlikuju) |
| "Verzija klijenta nije podrzana" | server i klijent su različite verzije; ažuriraj oba |
| Niko me ne čuje | da li si u kanalu? Je li mikrofon uključen? Svijetli li ŠALJEM kad pričaš? Ako ne, spusti prag. |
| Ne čujem nikoga | zvučnici uključeni? Glasnoća ostalih iznad 0? Pravi izlazni uređaj u postavkama? |
| Statusna traka: "Mikrofon: ..." greška | uređaj zauzet ili ne postoji; izaberi drugi i klikni "Ponovo pokreni zvuk" |
| macOS: mikrofon daje tišinu | Sistemske postavke -> Privatnost -> Mikrofon -> dozvoli Dormick |
| Linux: puno poruka "jack server is not running" u terminalu | bezopasno: PortAudio provjerava sve zvučne sisteme pri pokretanju |
