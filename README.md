# Pico 2 SDR rádió

Arduino-Pico alapú SDR-vevő Raspberry Pi Pico 2-höz, OLED kezelőfelülettel,
TFT-kijelzővel és USB-audióval. A hardverről, a firmware-ről, a fordításról és
az ismert korlátokról részletesen a [firmware dokumentációja](docs/firmware.md)
szól.

## Menükezelés

- A főképernyőn a **menügomb** nyitja meg a főmenüt. A forgójeladóval lehet
  választani; a menügomb vagy a forgójeladó gombja nyitja meg a kijelölt pontot.
- A beállításokat a forgójeladóval módosíthatjuk. A forgójeladó gombjával
  elfogadott értéket a készülék alkalmazza és menti, majd ugyanarra a menüpontra
  tér vissza. A menügombos elfogadás után a menü bezárul.
- A **vissza gomb** a legtöbb értékszerkesztőben megszakítja a módosítást és
  visszaállítja az eredeti értéket; a menülistában kilép a menüből.
- Frekvenciabevitelkor a forgójeladóval számjegyet választunk, gombnyomással
  annak szerkesztésére váltunk, majd ismételt gombnyomással visszatérünk a
  számjegyválasztáshoz. Az `OK` elfogadja, az `EXIT` elveti a bevitt értéket.
- A menünevek a kijelzőn látható angol feliratokat követik. Az egyes beállítások
  hatása és a hardveres működés nem minden esetben igazolt valódi készüléken.

## Teljes menütérkép

### Főmenü

| Menüpont | Értékek / művelet | Jelentés |
|---|---|---|
| Frequency | Számjegyenként megadott frekvencia | Az aktuális vételi frekvencia beállítása Hz-ben. |
| Recall | Memóriahely kiválasztása | Mentett csatorna behívása. A forgatással kiválasztott csatorna átmenetileg megszólal; megerősítés elfogadja, a vissza gomb az eredeti csatornát állítja vissza. Az üres helyeket átugorja. |
| Store | Memóriahely és név kiválasztása | Az aktuális csatornabeállítások mentése. A névszerkesztő `OK`, `CLEAR`, `DELETE` és `EXIT` művelete rendre elfogad, nevet ürít, törlést kér vagy mentés nélkül kilép. 512 memóriahely áll rendelkezésre. |
| Volume | 0–9 | Hangerő. |
| Mode | AM, AM-Sync, LSB, USB, FM, CW | Demodulációs üzemmód: amplitúdómoduláció, szinkron AM, alsó vagy felső oldalsáv, keskenysávú FM, illetve távíró. |
| AGC | Fast, Normal, Slow, Very slow, Manual | Az automatikus erősítésszabályozás sebessége vagy kézi erősítés. |
| AGC Gain | 0–60 dB, 6 dB-es lépésekben | Kézi erősítés a `Manual` AGC-módban. |
| Bandwidth | V Narrow, Narrow, Normal, Wide, Very Wide | A vételi szűrő sávszélessége a nagyon keskenytől a nagyon szélesig; a tényleges sáv az üzemmódtól is függ. |
| Squelch | S0–S9, S9+10 dB, S9+20 dB, S9+30 dB | A zajzár jelszintküszöbe; a pásztázás is ezt használja. |
| Squelch Timeout | 50, 100, 200, 500 ms; 1, 2, 3, 5 s | A zajzár késleltetése a jel küszöb alá esése után. |
| Noise Reduction | [Almenü](#noise-reduction-almenü) | Zajcsökkentés és paraméterei. |
| Impulse Blanker | Off, 3.0, 2.8, 2.6, 2.4, 2.2, 2.0 | Impulzuszavarok szűrésének kikapcsolása vagy érzékelési küszöbe. |
| Auto Notch | Off, On | Automatikus bevágószűrő ki- vagy bekapcsolása. |
| De-Emphasis | Off, 50 µs, 75 µs | FM-hang de-emfázisának kikapcsolása vagy időállandója. |
| Bass | Off, +5, +10, +15, +20 dB | Mély hangok kiemelése. |
| Treble | Off, +5, +10, +15, +20 dB | Magas hangok kiemelése. |
| IQ Correction | Off, On | Az I/Q-jelek korrekciójának ki- vagy bekapcsolása. |
| Spectrum | [Almenü](#spectrum-almenü) | A spektrum nagyítása és simítása. |
| Aux Display | Waterfall, SSTV | A TFT segédnézetében vízesés vagy SSTV-dekóder kiválasztása. |
| Band Start | Számjegyenként megadott frekvencia | Az aktuális csatorna hangolási tartományának alsó határa Hz-ben. |
| Band Stop | Számjegyenként megadott frekvencia | Az aktuális csatorna hangolási tartományának felső határa Hz-ben. |
| Frequency Step | 10, 50, 100, 500 Hz; 1, 5, 6,25, 9, 10, 12,5, 25, 50, 100 kHz | A forgójeladós hangolás lépésköze; módosításakor a frekvencia az új lépésközhöz igazodik. |
| CW Tone Frequency | 100–3000 Hz, 100 Hz-es lépésekben | A CW-vételhez használt hangfrekvencia. |
| USB Stream | Audio, Raw IQ | Az USB-hangfolyamban demodulált hangot vagy nyers I/Q-adatokat választ. |
| HW Config | [Almenü](#hw-config-almenü) | Kijelző-, forgójeladó-, kalibrációs és egyéb hardverbeállítások. |
| IQ Test | Off, On | Belső I/Q-tesztjel ki- vagy bekapcsolása; újraindításkor mindig kikapcsolt. A tesztjel és korlátai a [firmware dokumentációjában](docs/firmware.md#belső-iq-tesztjel) szerepelnek. |

### Noise Reduction almenü

| Menüpont | Értékek | Jelentés |
|---|---|---|
| Enable | Off, On | A zajcsökkentés ki- vagy bekapcsolása. |
| Noise Estimation | Very Fast, Fast, Medium, Slow, Very Slow | A zajszint becslésének követési sebessége. |
| Noise Threshold | Adaptive, Low, Normal, High, Very High | Adaptív vagy előre beállított zajcsökkentési küszöb. |

### Spectrum almenü

| Menüpont | Értékek | Jelentés |
|---|---|---|
| Spectrum Zoom | 1–4 | A megjelenített spektrum nagyításának beállítása. |
| Spectrum Smoothing | 1–4 | A spektrum időbeli simításának beállítása. |

A TFT spektrumképének vízszintes segédvonalai rögzített helyen vannak. A spektrum
továbbra is automatikusan skálázódik, ezért a vonalak nem állandó dB-osztásokat jelölnek.

### HW Config almenü

| Menüpont | Értékek / művelet | Jelentés |
|---|---|---|
| Display Timeout | Never, 5 s, 10 s, 15 s, 30 s, 1 min, 2 m, 4 m | Inaktivitás után ennyi idővel alszik el a kijelző; `Never` esetén nem időzítetten alszik el. |
| Reverse Encoder | Off, On | A forgójeladó irányának megfordítása. |
| Encoder Resolution | Low, High | A jeladó felbontása: `Low` esetén 4, `High` esetén 2 fázisátmenet számít egy lépésnek. |
| Encoder Accel | Off, On | A forgási sebességtől függő hangolási gyorsítás ki- vagy bekapcsolása. A menükben nincs gyorsítás; a küszöböket és szorzókat a [firmware dokumentációja](docs/firmware.md#hangolás-és-kijelzés) ismerteti. |
| Swap IQ | Off, On | Az I és Q bemeneti jelek felcserélése. |
| Gain Cal | 1–100 dB | A bemeneti erősítés kalibrációja a jelszint számításához. |
| Freq Cal | −100–100 ppm | Az oszcillátor frekvenciahibájának korrekciója. |
| Flip OLED | Off, On | Az OLED képének megfordítása. |
| Display Contrast | 0–15 | Az OLED kontrasztja. |
| TFT Settings | Off, Rotation 1–8 | A TFT kikapcsolása vagy tájolásának kiválasztása. Az 1–8 sorrend: 0°, 180°, tükrözött 0°, tükrözött 180°, 90°, 270°, tükrözött 90°, tükrözött 270°. |
| TFT Colour | RGB, BGR | A TFT színsorrendje. |
| TFT Invert | OFF, ON | A TFT színeinek invertálása. |
| Bands | [Almenü](#bands-almenü) | A hardveres sávválasztó frekvenciahatárai. |
| IF Mode | Lower, Upper, Auto upper | Alsó vagy felső középfrekvenciás mód; az `Auto upper` jelenleg a felsőt választja. |
| IF Frequency | 0–12 000 Hz, 100 Hz-es lépésekben | A középfrekvencia beállítása. |
| USB Upload | Ready? → No, Yes | `Yes` esetén USB BOOTSEL módba indítja a készüléket firmware-feltöltéshez. |
| Watchdog Test | Off, On | **Tesztfunkció:** bekapcsolva szándékosan végtelen ciklusba lép a watchdog teszteléséhez. |
| Beep | On, Off | A gombok hangjelzésének engedélyezése vagy tiltása. |

### Bands almenü

| Menüpont | Értékek | Jelentés |
|---|---|---|
| Band 1–Band 7 | 0–31 875 kHz, 125 kHz-es lépésekben | A hét egymást követő sáv felső frekvenciahatára. A vevő e határok alapján állítja a három sávválasztó GPIO-t; a határokat növekvő sorrendben célszerű megadni. |

## További kezelőszervek

- A főképernyőn a forgójeladó hangol. Nyomva tartott forgójeladó-gomb mellett
  a hangerő, azzal együtt a menügombot nyomva az üzemmód, a vissza gombot
  nyomva a zajzár küszöbe állítható.
- Hangolás közben a menügomb tízszeres, a menü és vissza gomb együtt
  százszoros lépést választ; csak a vissza gombot nyomva a lépésköz tizede
  használatos.
- A főképernyőn a forgójeladó gombja közvetlenül a memória-visszahívást nyitja
  meg. A vissza gomb a nézeteket váltja, majd a memória- és frekvenciapásztázás
  következik. Pásztázáskor a forgójeladó állítja az irányt és a sebességet,
  a menügomb megnyitja a menüt, a vissza gomb kilép a pásztázásból.
