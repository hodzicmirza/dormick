# Zvuk: od mikrofona do zvučnika

Ovaj dokument prati jedan komadić glasa kroz cijeli sistem i objašnjava zašto
je svaki korak urađen baš tako. Kod je u `client/audio_engine.*`,
`client/opus_codec.*`, `client/voice_mixer.*` i `common/jitter_buffer.h`.

```
MIKROFON                                                           ZVUČNICI
   |                                                                   ^
   v                                                                   |
[PortAudio ulazni callback]                         [PortAudio izlazni callback]
   | skuplja uzorke do 960 (20 ms)                                     |
   v                                                                   |
[red okvira] --> [nit za slanje]                             [VoiceMixer.mix]
                   | pojačanje, ograničenje -1..1               | za svakog govornika:
                   | VAD: da li neko priča?                     |   jitter buffer -> Opus dekoder
                   | Opus koder (~80 bajta)                     | saberi, glasnoća, ograniči -1..1
                   v                                            ^
             Audio(seq, opus) --> SERVER --> AudioOut(id, seq, opus) --> VoiceMixer.push
```

## 1. Format: 48 kHz, mono, 20 ms

| Parametar | Vrijednost | Zašto |
|---|---|---|
| Frekvencija uzorkovanja | 48000 Hz | Opusu prirodna frekvencija, sve zvučne kartice je podržavaju |
| Kanali | 1 (mono) | glas ne treba stereo, a stereo duplo troši |
| Veličina okvira | 960 uzoraka = 20 ms | standard za VoIP: dovoljno malo za nisko kašnjenje, dovoljno veliko da zaglavlja paketa ne pojedu internet |
| Format uzorka | `float`, -1.0 do 1.0 | PortAudio i Opus ga direktno podržavaju |

## 2. Snimanje (PortAudio ulazni callback)

PortAudio poziva `AudioEngine::inputCallback` iz posebne "real-time" niti
zvučne kartice, svaki put sa onoliko uzoraka koliko kartica želi (npr. 256 ili
441, ne nužno 960). Ta nit **ne smije čekati**: ako zakasni, čuje se
pucketanje.

Zato callback radi samo jednu jednostavnu stvar: dodaje uzorke u bafer i, kad
skupi 960, premjesti taj okvir u red i probudi nit za slanje. Kodiranje i slanje
preko mreže nikad se ne rade u callback-u.

Ako se red napuni preko 25 okvira (pola sekunde), na primjer zato što mreža
zapne, najstariji okviri se bacaju. Bolje izgubiti pola sekunde starog zvuka
nego da kašnjenje raste bez kraja.

## 3. VAD: šalje se samo govor

Nit za slanje (`AudioEngine::senderLoop`) za svaki okvir izračuna glasnoću
u decibelima:

```
RMS = sqrt( (x1^2 + x2^2 + ... + x960^2) / 960 )
dB  = 20 * log10(RMS)
```

Tišina je oko -90 dB, normalan govor u mikrofon oko -30 do -15 dB, a maksimum
je 0 dB.

- Ako je okvir glasniji od praga (default **-45 dB**, mijenja se u
  postavkama), okvir se šalje i postavi se "hang" brojač na 20 okvira.
- Ako je tiši, ali hang još nije istekao, okvir se i dalje šalje. Tako se ne
  odsijecaju krajevi riječi i kratke pauze između riječi (400 ms).
- Inače se okvir ne šalje uopšte.

Zbog ovoga server i internet rade samo dok neko priča. U kanalu sa 10 ljudi
obično priča jedan ili dvojica.

Okvir se ne šalje ni kad je mikrofon ugašen (F9) ni kad su ugašeni zvučnici
(F10). Ko ne sluša, ne treba ni da priča u prazno.

## 4. Opus koder

`OpusEnc` koristi `OPUS_APPLICATION_VOIP` i `OPUS_SIGNAL_VOICE` (kodek se
podešava za govor) na **32 kbit/s** i složenosti 8 od 10. Jedan okvir od 20 ms
postaje paket od oko 70-90 bajta.

Poređenje sa prvom verzijom projekta:

| | Prva verzija (`stari/`) | Dormick 0.2 |
|---|---|---|
| Format | sirovi float32, 44.1 kHz | Opus, 48 kHz |
| Podaci po sekundi | 176400 bajta (1.4 Mbit/s) | ~4000 bajta (32 kbit/s) |
| Kad se šalje | stalno, i tišina | samo kad neko priča |

Test `opus_koder_pravi_male_pakete` mjeri ovo na stvarnom kodiranju: jedna
sekunda tona je ispod 6000 bajta.

### Ukupna potrošnja interneta

Na svaki Opus paket dolaze zaglavlja:

| Dio | Bajta |
|---|---|
| Opus podaci | ~80 |
| Dormick zaglavlje (tip + seq, odnosno + ID) | 3 ili 5 |
| WebSocket okvir (+ maska od klijenta) | 2-8 |
| TLS zapis | ~22 |
| TCP + IP | 40 |
| **Ukupno** | **~150** |

50 paketa u sekundi × 150 bajta = **oko 7.5 KB/s (60 kbit/s)** po govorniku,
u svakom smjeru. Server za svakog govornika šalje po jednu kopiju svakom
slušaocu u kanalu. U kanalu sa 10 ljudi, dok jedan priča, server šalje
9 × 60 kbit/s = 540 kbit/s. To je za kućni upload sasvim podnošljivo.

## 5. Server

Server Opus podatke ne dira. Primi `Audio(seq, opus)`, napravi
`AudioOut(id_pošiljaoca, seq, opus)` i pošalje ga svima ostalima u kanalu,
osim onima koji su ugasili zvučnike. Zato server troši vrlo malo procesora i
radi i na slabom računaru.

## 6. Jitter buffer

Paketi kreću ravnomjerno, svakih 20 ms, ali preko interneta stižu
neravnomjerno: nekad dva odjednom, nekad nijedan 50 ms. Zvučna kartica sa druge
strane treba tačno jedan okvir svakih 20 ms. Jitter buffer (`common/jitter_buffer.h`)
je mali red između ta dva svijeta.

### Algoritam

Stanje: mapa `seq -> paket`, sljedeći očekivani `seq` (`next`) i zastavica
`buffering`.

**Kad stigne paket** (`push`):

1. 16-bitni `seq` se pretvara u 64-bitni broj koji samo raste
   ("proširivanje"), pa poslije 65535 dolazi 65536, a ne 0. Razlika se računa
   kao `int16_t(seq - zadnji)`, što ispravno radi preko granice.
2. Ako je `seq < next`, paket je zakasnio (njegovo vrijeme je prošlo) i baca se.
3. Duplikat se ignoriše.
4. Ako u baferu ima više od 25 paketa (500 ms), najstariji se bacaju dok ne
   ostanu 3. Tako se kašnjenje vrati na normalu nakon zastoja na mreži.

**Kad zvučna kartica traži okvir** (`pop`):

1. Ako je `buffering` uključen, čeka se da se skupi **3 paketa (60 ms)**. Do
   tada se vraća `Empty` (tišina).
2. Ako postoji paket sa `seq == next`: vrati ga (`Packet`).
3. Ako ne postoji, ali ima kasnijih paketa: taj paket se izgubio. Vrati
   `Lost`, a mikser će zamoliti Opus da izmisli zamjenu.
4. Ako je bafer prazan: govornik je prestao pričati (ili mreža kasni). Vrati
   `Empty` i ponovo uključi `buffering`.

Tri paketa (60 ms) je kompromis: manje znači kraće kašnjenje, ali češće
prekide; više znači obrnuto. Pošto ispod svega radi TCP, paketi se ne gube
nego kasne, pa jitter buffer uglavnom upija upravo to kašnjenje.

Testovi u `tests/test_jitter.cpp` pokrivaju: čekanje na početak, pakete u
pogrešnom redoslijedu, izgubljene, zakasnjele i duple pakete, prelaz preko
65535, prepun bafer, ponovno punjenje i nastavak nakon duge tišine.

## 7. PLC: prikrivanje izgubljenih paketa

Kad jitter buffer vrati `Lost`, mikser poziva `opus_decode_float(dec, NULL, ...)`.
Opus tada na osnovu prethodnog zvuka napravi okvir koji "liči" na nastavak, pa
se umjesto rupe čuje blago produženje glasa. Test
`mikser_izgubljen_paket_ne_pravi_rupu` provjerava da okvir na mjestu
izgubljenog paketa nije tišina.

Najviše 5 izmišljenih okvira zaredom (100 ms). Nakon toga mikser pušta
tišinu, jer duže izmišljanje zvuči kao robot.

## 8. Mikser

`VoiceMixer` drži za svakog govornika (po ID-u iz `AudioOut`):

- svoj jitter buffer,
- svoj Opus dekoder (dekoder pamti stanje između paketa, pa ga dva govornika
  ne smiju dijeliti),
- ostatak dekodiranog okvira koji još nije pušten.

Izlazni callback zvučne kartice traži proizvoljan broj uzoraka (npr. 256).
`mix()` za svakog govornika uzima uzorke iz dekodiranog okvira; kad ih
ponestane, uzme sljedeći paket iz jitter buffera i dekodira ga. Uzorci svih
govornika se **saberu**, pomnože glasnoćom i ograniče na -1..1 (kad dvojica
pričaju glasno, zbir može preći 1, a to bi bez ograničenja krčalo).

Kad neko izađe iz kanala, server pošalje novi `State`, klijent izračuna ko je
još u kanalu i `keepOnly()` izbaci ostale govornike iz miksera.

Mikser pamti i kada je od kog govornika zadnji put pušten pravi paket. Ko je
pričao u zadnjih 300 ms dobije zelenu lampicu u interfejsu.

## 9. Kašnjenje, ukupno

| Dio | Približno |
|---|---|
| Bafer zvučne kartice (ulaz) | 5-20 ms |
| Skupljanje okvira | 20 ms |
| Kodiranje | < 1 ms |
| Mreža: klijent -> Cloudflare -> server -> Cloudflare -> klijent | 20-80 ms |
| Jitter buffer | 60 ms |
| Bafer zvučne kartice (izlaz) | 5-20 ms |
| **Ukupno** | **oko 110-200 ms** |

Za razgovor je sve ispod 200 ms prihvatljivo. Discord je u sličnom opsegu.

`TCP_NODELAY` je ovdje bitan: bez njega bi TCP (Nagle-ov algoritam) zadržavao
male pakete do 40 ms. Prije zakrpe je ping na localhostu bio 45 ms, poslije
0 ms (vidi `docs/testiranje.md`).

## 10. Statistika

U klijentu, meni *Pomoć -> Statistika zvuka* prikazuje za svakog govornika:
primljene, puštene, izgubljene i zakasnjele pakete, prekide (koliko puta se
bafer ispraznio usred govora) i trenutnu veličinu bafera. Mnogo prekida znači
nestabilnu mrežu.
