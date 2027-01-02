# Pico 2 SDR – Arduino firmware

A firmware a PicoRX átdolgozása a projekt kapcsolásához. Arduino-Pico
környezetben fut: az Arduino `setup()` és `loop()` függvényei kezelik az első
magot, a jelfeldolgozás a `setup1()` útján a második magon indul. A pontos
ADC–DMA-mintavételezéshez, a forgójeladó időzítéséhez és a flash-kezeléshez a
Pico SDK megfelelő alacsony szintű függvényeit is használja.

Az Arduino belépési pontjai szándékosan rövidek: a `RadioApplication`
osztály fogja össze az inicializálást és az első mag feladatait, míg a
második magon elindítja a vevő folyamatos ciklusát. A hardveres objektumok
az Arduino `setup()` hívásakor jönnek létre. Az osztály külön fájlba
szervezése nem változtat azon, hogy a projekt Arduino-alapú.

## Projektfelépítés

| Könyvtár | Feladat |
|---|---|
| `src/main.cpp`, `src/RadioApplication.cpp` | Arduino belépési pontok, kétmagos indítás és ütemezés |
| `src/radio`, `include/radio` | ADC–DMA, vevő, Si5351, hangkimenet és lábkiosztás |
| `src/dsp`, `include/dsp` | FFT, szűrés, demoduláció és zajcsökkentés |
| `src/display`, `include/display` | OLED, TFT és felhasználói felület |
| `src/input`, `include/input` | Gombok és forgójeladó |
| `src/settings`, `include/settings` | Csatornák, mentés és helyreállítás |
| `src/usb`, `include/usb` | TinyUSB-audió, CAT-parancsok és adatpufferek |
| `src/codecs`, `include/codecs` | SSTV-dekódolás |
| `test` | Fordítási idejű frekvencia- és CAT-tesztek |

Az önálló komponensek saját PlatformIO-könyvtárba kerültek:

| Könyvtár | Feladat |
|---|---|
| `lib/RingBuffer` | Kétmagos körpuffer az USB-mintákhoz |
| `lib/UsbAudio` | A projekthez igazított USB-audió és kompozit USB-leírók |
| `lib/IliDisplay` | SPI-s TFT-illesztő |
| `lib/FixedFft` | Fixpontos Fourier-transzformáció |
| `lib/Cordic` | Komplex minta CORDIC amplitúdó- és fázisszámítása |

## Pico 2-es DSP-gyorsítás

A `rpipico2` PlatformIO-cél a Cortex-M33 magot, annak egypontosságú FPU-ját és
DSP-kiterjesztését választja ki; a firmware fordításakor ezek a képességek
engedélyezve vannak. A fixpontos I/Q-komplex szorzás a frekvenciaeltolásban,
az AM-szinkron demodulátor fázisdetektorában és a CW-oldaltónusnál az ARM ACLE
`__smlsd` és `__smladx` utasításait használja, ha a célfordító jelzi a DSP
kiterjesztést. Más célprocesszoron ugyanaz a számítás skaláris egész
műveletekre esik vissza. A Q15-visszaskálázás kerekítési korrekciója és a
demoduláció meglévő fixpontos formátuma változatlan marad.

Az USB konfigurációját továbbra is az `include/usb/tusb_config.h` adja:
a TinyUSB saját forrásainak ezt és a `lib/UsbAudio/src` alatt található
USB-leírófejlécet is el kell érniük, ezért mindkettő szerepel a fordítási
keresési útvonalak között. A `lib/UsbAudio` közvetlenül
linkelődik, nem statikus archívumként, mert a TinyUSB több visszahívása
gyenge alapértelmezéssel rendelkezik; különben a saját leírók és visszahívások
kimaradhatnának a végeredményből. A külső eredetű kódrészek eredeti
licencszövege a forrásokban megmaradt.

Az SH1106 OLED vezérlését az U8g2 végzi; a `src/display/oled_graphics.c`
vezérlőfüggetlen rajzolósegédei az U8g2 képpufferét használják.
Az OLED-felület megvalósítása külön fájlokban tartalmazza a rajzolást,
adatbevitelt, memóriakezelést és menüket. Az `include` könyvtár osztályfejlécei
magyar nyelvű leírásokat tartalmaznak. Az átvett algoritmusok megjegyzéseinek
teljes magyarítása és további szerkezeti finomítása még folyamatban van.

A körpuffer `peek` függvényei a kért és a ténylegesen tárolt adatmennyiség
közül a kisebbnek megfelelő bájtot másolnak, az adatok eltávolítása nélkül.
Az alkalmazás jelenleg nem használja ezeket a függvényeket.

Az FFT-szűrés, a frekvenciatartománybeli zajcsökkentés és a bemeneti kezelők
felületét és megvalósítását részletes magyar megjegyzések írják le. A zajcsökkentő
nulla skálázott zajszint esetén nem számít osztással jel/zaj arányt; az adaptív
üzemmód ilyenkor a legkisebb küszöböt használja.

Az SSTV által is használt I/Q-mintasor üres kiolvasáskor hamis értéket ad;
ilyenkor a kimeneti I/Q változók értéke változatlan marad.

A fordítás nem használja a `vendor` könyvtárat. A források a PicoRX MIT
licencű változatából származnak; a szerzői és licencfeltételek a
[`PicoRX-licence.txt`](./PicoRX-licence.txt) fájlban és az érintett forrásokban
találhatók.

## Hardver

| Funkció | GPIO |
|---|---|
| TFT háttérvilágítás, DC, SCK, MOSI | 0, 1, 2, 3 |
| Érintő MISO, TFT reset, TFT CS, érintő CS | 4, 5, 6, 7 |
| OLED és Si5351 SDA, SCL | 8, 9 |
| Sávválasztás | 11, 12, 13 |
| PWM hang, buzzer | 16, 18 |
| Forgójeladó A, B, nyomógomb | 19, 20, 21 |
| Menü, vissza | 15, 14 |
| I, Q ADC | 26, 27 |

A GPIO18-ra kötött PWM-es hangjelző bekapcsoláskor egyszer, a három kezelőgomb
lenyomásakor röviden csippan. A hangjelzés nem blokkolja a főciklust, és a
rádió hangkimenetétől külön PWM-szeletet használ.

Az I²C-címeket a `include/pinouts.h` hétbites alakban tartalmazza: az Si5351
címe `0x60`, az SH1106-é `0x3C` (a panelen ennek nyolcbites írási címe,
`0x78` szerepel). Az OLED illesztője az U8g2 által elvárt alakra, majd a Pico
I²C-függvénye számára ismét hétbites címre alakítja a kijelző címét.

Az érintés kezelése még nincs megvalósítva. A TFT háttérvilágításának bemeneti
áramát és aktív szintjét a konkrét modulon ellenőrizni kell; nem feltételezhető,
hogy egy LED közvetlenül GPIO-ról meghajtható. Az I²C-buszon ellenőrizni kell a
3,3 V-os felhúzókat és a 400 kHz-es kommunikációt; a modulokon lévő párhuzamos
felhúzókat is figyelembe kell venni.

## Hangolás és kijelzés

A forgójeladó két fázisát egy 1 ms-os időzítő mintavételezi. A menüben
beállítható az irány és a lépésenkénti 2 vagy 4 fázisátmenetes felbontás;
a megfelelő érték az alkalmazott jeladótól függ. A `HW Config` menü
`Encoder Accel` pontja kapcsolja a hangolási gyorsítást, amely
alapértelmezésben ki van kapcsolva. A beállítás a többi beállítással együtt
mentődik; a menüben, a pásztázásnál és a nyomva tartott forgójeladóval
állított hangerőnél, üzemmódnál vagy zajzárnál nincs gyorsítás.
A jeladó nyomógombját
külön gombkezelő figyeli, így a rövid és a 250 ms-os hosszú nyomás a korábbi
módon működik. Az irányt és a felbontást a tényleges hardveren kell ellenőrizni.
Menüértéknek a forgójeladó gombjával történő elfogadása után ugyanaz a
menüpont marad kijelölve, ahonnan az értékszerkesztőt megnyitottuk.
Az időzítő megszakítása más megszakítások és flashműveletek miatt késhet,
ezért gyors forgatásnál a lépésérzékelést is szükséges a hardveren kipróbálni.

A gyorsítás a teljes enkóderlépések közötti időből számol: legalább 120 ms
esetén 1×, 50–120 ms között 5×, 20–50 ms között 20×, 20 ms alatt 100× a
hangolási lépés. A pontos 120, 50 és 20 ms a lassabb kategóriába tartozik.
Az első lépés és az irányváltás utáni első lépés 1× szorzót kap. A
sebességhatárok és szorzók a `src/input/RotaryEncoder.cpp` elején lévő
`ENCODER_ACCEL_*` konstansokban hangolhatók. A nyomva tartott menü- és
vissza gomb meglévő hangolási szorzói továbbra is érvényesek, és a
gyorsítással összeszorzódnak. A sávhatárok meglévő átfordulási viselkedése
változatlan. A tényleges kezelhetőséget hardveren kell ellenőrizni.

### Belső I/Q-tesztjel

A főmenü **IQ Test** pontjában kapcsolható be és ki a belső tesztjel.
Bekapcsolva az OLED főképernyőjén `IQ TEST` látható; újraindításkor a teszt
mindig kikapcsolt állapotból indul. A megerősítés alkalmazza a választást,
a visszalépés megtartja a korábbi állapotot.

A generátor a CIC-decimátor után, a további I/Q-feldolgozás és FFT-szűrés előtt
1500 Hz-es komplex vivőt és arra 1000 Hz-es amplitúdómodulációt ad. A teszt
vivőszintje a korábbi érték nyolcada: így a fixpontos FFT a tesztjelen nem
csordul túl. A moduláció mélysége változatlan. Az általános FFT más, nagyobb
bemenő jeleknél továbbra is túlcsordulhat; a tesztjel szintjének csökkentése
ezt a korlátot nem szünteti meg.

Az IQ-teszt az Si5351 frekvenciaeltolását megkerüli, ezért a jel a helyi
oszcillátor nélkül is használható; az Si5351 hiányát jelző hibaüzenet ettől még
megmarad.
AM módban, normál vagy szélesebb sávszélességgel és nyitott zajzárral
1000 Hz-es hang várható a PWM- és USB-hangkimeneten. Az automatikus
bevágószűrő vagy a zajcsökkentés gyengítheti a tesztjelet.
Az ADC, az analóg bemenet, a keverő és maga a CIC-decimátor ezzel nem
ellenőrizhető; a vétel visszaállításához kapcsoljuk ki az **IQ Test** pontot.
A tesztjel és a kimenetek működését valódi hardveren még ellenőrizni kell.

Az **IQ Correction** az I/Q-egyensúlyt adaptívan korrigálja. A becslés
kezdetéig egységnyi erősítést alkalmaz, és túl gyenge vagy érvénytelen
becslésnél megtartja az előző érvényes együtthatókat. A korrigált mintákat
a 16 bites tartományra korlátozza. A tükörjel-elnyomást és a beállás
viselkedését még valódi hardveren ellenőrizni kell.

Az LO-t kizárólag a 25 MHz-es kvarccal működő Si5351A szolgáltatja. Az elfogadott
**LO-frekvencia** 50 kHz és 30,020 MHz között van, beleértve a határokat. Ez
nem azonos a kijelzett vételi frekvenciával: az IF-eltolás és a ppm-korrekció is
beleszámít. Érvénytelen értéknél az OLED `SI5351 LO RANGE ERROR` üzenetet mutat,
és a firmware megpróbálja letiltani az LO-t; érvényes frekvenciára visszatérve
újrahangol.

I²C-hibánál `SI5351 I2C ERROR` jelenik meg, és a firmware másodpercenként
újrapróbálja az inicializálást. Ha a kommunikáció megszakad, a firmware nem tudja
garantálni a korábban beállított Si5351-kimenetek kikapcsolását. Az alsó és felső
IF-mód választható; az örökölt automatikus mód jelenleg a felsőt választja.

Az 5 MHz-en és az alatta használt késleltetéses fázisállítás, különösen a
PLL újraindítása és a fázistartás, valós hardveren mérendő. A CLK0 és CLK1
frekvenciáját, közel 90°-os fáziskülönbségét és a kapcsolófa működését több
sávban, az 5 MHz-es átmenet két oldalán is ellenőrizni kell. A 480 × 320-as TFT teljes területét
törli a program, de az eredeti megjelenítés egyelőre 320 × 240-es területre
korlátozódik. A forgatás, színek és képfrissítés nincsenek hardveresen igazolva.

## Számítógépes vezérlés

A CAT a számítógépről történő rádióvezérlésre szolgál: az USB CDC soros
kapcsolaton például a frekvencia és az üzemmód állítható vagy kérdezhető le.
Az USB-hang ettől külön audióinterfészen érkezik; a CAT önmagában nem
hangátvitel. A megvalósítás az örökölt parancsok egy részét támogatja, ezért
egy adott számítógépes programmal való kompatibilitását külön tesztelni kell.
Az adásállapotot kezelő parancs csak jelképes állapotot változtat: a készülék
vevő, nem indít adást.

## Diagnosztikai napló

Az USB-kompozit eszköz a CAT mellett egy második CDC soros interfészt is
kínál `Diagnostic Log` néven. A hozzá tartozó COM-portot soros terminállal
lehet megnyitni; a COM-számot az operációs rendszer osztja ki. A portnak
megnyitott állapotot (DTR) kell jeleznie. Az USB-soros kapcsolatnál a
terminálban választott baudráta nem szabja meg az USB átviteli sebességét.
Az ékezetes üzenetekhez UTF-8-as terminál szükséges; a port naplókimenet,
az ide beírt adatokat a firmware nem dolgozza fel.
Az új USB-összeállítás az előzőtől eltérő termékazonosítót használ, ezért
az operációs rendszer más COM-számot is rendelhet a CAT-porthoz.
A két CDC-port bármelyikén a 1200 bps-es portnyitás és -bezárás BOOTSEL
módba indítja a Pico 2-t, így a PlatformIO a szokásos USB-s feltöltési
folyamatot használhatja.

A `DiagnosticLog` osztály a C szabványos kimenetét és hibakimenetét is
összegyűjti, így a meglévő `printf()` üzenetek erre a portra kerülnek,
nem a CAT-adatfolyamba. A két magból érkező bájtok rövid ideig zárolt,
1024 bájtos pufferbe kerülnek, a továbbítás az első mag feladata. Ha a
terminál nincs megnyitva vagy nem olvas elég gyorsan, a puffer megtelhet:
az új adat egy része elveszhet, és a puffer későbbi kiürülésekor a rendszer
kiírja az elveszett bájtok számát. Az átvitel megszakadásakor már USB-nek
átadott bájtok kézbesítése nem garantálható. A formázás és a magok közötti
zárolás miatt időkritikus megszakításból ne használjuk a naplózást.

A második port, a `printf()` útvonala és az USB-audióval együttes működés
még nincs hardveren igazolva.

## Fordítás és tesztelés

A PlatformIO környezete `rpipico2-sdr`. Windows PowerShellben:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e rpipico2-sdr
& "$env:USERPROFILE\.platformio\packages\toolchain-rp2040-earlephilhower\bin\arm-none-eabi-g++.exe" -std=c++14 -Wall -Wextra -Werror -I include\radio -I include\usb -fsyntax-only test\si5351_tuning_static.cpp test\cat_protocol_static.cpp test\diagnostic_log_buffer_static.cpp
```

Az UF2 a `.pio\build\rpipico2-sdr\firmware.uf2` fájlban keletkezik. A statikus
tesztek az LO-határokat, az IF-eltolást, az alacsony frekvenciás osztót és a CAT
hexadecimális és decimális mezőinek ellenőrzését, valamint a naplópuffer
sorrendjét és túlcsordulását vizsgálják. A túl hosszú
CAT-parancsok végét a firmware a pontosvesszőig eldobja. A tesztek nem
helyettesítik a készülék,
az USB-audió, a CAT és a flashmemória hardveres tesztelését.

### Előre beállított rádiócsatornák generálása

Az előre beállított csatornák olvasható forrása a
[`data/memory_channels.csv`](../data/memory_channels.csv). A PlatformIO a
[`platformio.ini`](../platformio.ini) `extra_scripts` beállítása alapján a
fordítás előtt lefuttatja a
[`scripts/generate_memory.py`](../scripts/generate_memory.py) szkriptet.
Ez a CSV-ből előállítja a flashbe kerülő nyers adatokat tartalmazó
[`src/settings/memory-generated.cpp`](../src/settings/memory-generated.cpp) fájlt.
**A generált fájlt ne szerkeszd kézzel:** a következő build felülírja; a
csatornákat a CSV-ben módosítsd.

A CSV fejlécét és 512 sorát meg kell tartani; az `index` értékei egyedileg
fedjék le a 0–511 tartományt. A mezők jelentése:

| Mező | Jelentés |
|---|---|
| `index` | Memóriahely száma |
| `frequency` | Vételi frekvencia Hz-ben |
| `max_frequency`, `min_frequency` | Felső és alsó sávhatár Hz-ben |
| `mode` | Üzemmód: `AM`, `AMS`, `LSB`, `USB`, `FM` vagy `CW` |
| `agc_setting`, `agc_gain` | AGC-beállítás és kézi erősítés numerikus értéke |
| `step` | Hangolási lépés indexe az [`STEP_SIZES`](../include/settings/settings.h) táblázatban, nem a lépés mérete Hz-ben |
| `bandwidth` | Sávszélesség numerikus beállítása |
| `label` | Csatornanév; legfeljebb 16 Latin-1 bájt |

Például az első adatsor a 198 kHz-es, AM üzemmódú `All Bands` memóriahelyet
írja le. Az üres memóriahelyeket is a CSV tartalmazza; ezeknél a frekvencia
nulla. A szkript ellenőrzi többek között az indexeket, az üzemmódot és a
címke hosszát, majd csatornánként 16 darab 32 bites szót generál.

Az új beállítások a generált firmware-be kerülnek. A készüléken, használat
közben mentett csatornák a flashben tárolódnak, nem íródnak vissza a CSV-be.

Az enkóder sebességhatárainak, irányváltásának, összevont lépéseinek és
gyorsításkapcsolójának regressziós tesztje natív C++ fordítóval futtatható:

```powershell
g++ -std=c++14 -Wall -Wextra -I test\support\rotary -I include\input test\rotary_encoder.cpp src\input\RotaryEncoder.cpp -o .pio\rotary_encoder_test.exe
if ($LASTEXITCODE -eq 0) { .\.pio\rotary_encoder_test.exe }
```

Az I/Q-korrekció együtthatóinak és mintakorlátozásának regressziós tesztje:

```powershell
g++ -std=c++14 -Wall -Wextra -I include\dsp test\iq_balance.cpp -o .pio\iq_balance_test.exe
if ($LASTEXITCODE -eq 0) { .\.pio\iq_balance_test.exe }
```

A belső I/Q-tesztjel és az FFT-szűrés regressziós tesztje natív C++17-es
GCC-fordítóval külön futtatható. A teszt a CORDIC amplitúdóbecslést és az
AM-demoduláció egyenkomponens-eltávolításának képletét is használja; a második
és harmadik felharmonikus legalább 40 dB-es elnyomását ellenőrzi. Nem teszteli
az AGC-t vagy a fizikai hangkimeneteket.

```powershell
g++ -std=c++17 -O2 -DSIMULATION -I test\support -I lib\FixedFft\src -I include\dsp -I include\util -I include\radio test\iq_test_audio.cpp lib\FixedFft\src\fft.cpp src\dsp\fft_filter.cpp src\dsp\cic_corrections.cpp src\dsp\noise_reduction.cpp src\util\utils.cpp -o .pio\iq_test_audio.exe
if ($LASTEXITCODE -eq 0) { .\.pio\iq_test_audio.exe }
```

## Függőségek és korlátok

- Arduino-Pico keretrendszer, PlatformIO `raspberrypi` platform.
- U8g2 2.36.18 a PlatformIO könyvtárkezelőjéből.
- TinyUSB 0.19.0 a projekt PlatformIO-függőségeként, USB-audióhoz és CAT-hoz.
- PicoRX kiindulási commit: `caf98e06dfddb9408fcc2228befbe2462b74885b`.

Az Arduino mag saját USB-indítása ki van kapcsolva, mert a rádió külön TinyUSB
USB-audió- és CDC-kompozit eszközt használ. A TinyUSB 0.19 audió-visszahívása
be van kötve.


