#pragma once

#include <clib/u8g2.h>
#include <cstdint>
#include <hardware/i2c.h>
#include <pico/bootrom.h>

#include "RotaryEncoder.h"
#include "autosave_memory.h"
#include "button.h"
#include "font_16x12.h"
#include "font_8x5.h"
#include "logo.h"
#include "memory.h"
#include "oled_graphics.h"
#include "pinouts.h"
#include "rx.h"
#include "settings.h"
#include "waterfall.h"

// A körívek rajzolásához használt pi értéke, ha a környezet még nem adta meg.
#ifndef M_PI
#define M_PI 3.14159265
#endif

// Várakozási segédmakrók 10, illetve 100 milliszekundumos késleltetéshez.
#define WAIT_10MS sleep_us(10000);
#define WAIT_100MS sleep_us(100000);

// A korábbi gombvezérlés állapotai.
enum e_button_state { idle, slow_mode, fast_mode, very_fast_mode, menu, volume, mode };

// A pásztázás zajzárhoz kapcsolódó állapotai.
enum e_scanner_squelch { no_squelch, no_signal, signal_found, count_down };

// A betűstílusok bitenként összefűzhető jelzők.
#define style_normal 0          // Alapértelmezett megjelenítés.
#define style_reverse (1 << 0)  // Fordított előtérszín.
#define style_centered (1 << 1) // Középre igazított szöveg.
#define style_right (1 << 2)    // Jobbra igazított szöveg.
#define style_nowrap (1 << 3)   // Automatikus sortörés nélkül.
#define style_bordered (1 << 4) // A szöveg körüli kerettel.
#define style_xor (1 << 5)      // Kizáró vagy művelettel rajzolt karakter.

/**
 * Kezeli az OLED főképernyőit, a menüket, a memóriákat és a kezelőszerveket.
 *
 * A megvalósítás a kijelzés, adatbevitel, memóriakezelés és menük szerint
 * külön forrásfájlokra van bontva; a vevővel szinkronizált állapotot használ.
 */
class ui {

  private:
    // Kezelőfelületi beállítások és a megjelenítéshez használt táblázatok.
    s_settings settings;

    // A kijelző időtúllépési értékei mikroszekundumban; a nulla kikapcsolja az időzítést.
    const uint32_t timeout_lookup[8] = {0, 5000000, 10000000, 15000000, 30000000, 60000000, 120000000, 240000000};

    // A vételi üzemmódok megjelenített rövidítései.
    const char modes[6][4] = {" AM", "AMS", "LSB", "USB", " FM", " CW"};

    // Örökölt S-mérő-feliratok; a jelenlegi megjelenítő külön táblázatot használ.
    const char smeter[13][12] = {"S0",        "S1|",        "S2-|",        "S3--|",       "S4---|",      "S5----|",    "S6-----|",
                                 "S7------|", "S8-------|", "S9--------|", "S9+10dB---|", "S9+20dB---|", "S9+30dB---|"};

    // Kezelőszervek.
    RotaryEncoder main_encoder; // A hangolást és a menük léptetését végző rotary.
    button encoder_button;      // A rotary nyomógombja.
    button menu_button;         // Menü- és megerősítő gomb.
    button back_button;         // Visszalépő gomb.

    // Az OLED rajzolási állapota és inaktivitási időzítése.
    oled_graphics_t disp;             // Az U8g2 képpufferét használó grafikus felület.
    uint16_t cursor_x = 0;            // A szövegkurzor vízszintes pozíciója pixelben.
    uint16_t cursor_y = 0;            // A szövegkurzor függőleges pozíciója pixelben.
    uint32_t display_time = 0;        // A kijelző időtúllépésének kezdete, mikroszekundumban.
    uint32_t display_timeout_max = 0; // A megengedett inaktivitás mikroszekundumban; nulla esetén nincs időtúllépés.
    bool display_updates_deferred = false; // Igaz esetén a képernyőfrissítést a főciklus végéig halasztjuk.
    bool display_update_pending = false;   // Jelzi, hogy a rajzolási ciklus módosította a képpuffert.
    bool rotary_confirmation_pending = false; // Jelzi, hogy a rotary gombja elfogadott egy menüértéket.

    // Örökölt, jelenleg nem használt automatikus frekvenciamentési állapot.
    bool frequency_autosave_pending = false;
    uint8_t frequency_autosave_timer = 10u;

    // A tesztjel csak az aktuális működés során aktív.
    bool iq_test_enabled = false; // A belső I/Q-tesztjel csak az aktuális működés során aktív.

    // Vevővel és kiegészítő megjelenítővel megosztott objektumok.
    uint32_t regmode = 1;           // Örökölt, jelenleg nem használt regmode állapot.
    rx_settings &settings_to_apply; // A vevőnek továbbítandó beállítások.
    rx_status &status;              // A vevő megosztott állapota.
    rx &receiver;                   // A vevő.
    uint8_t const *const spectrum;  // A kijelzett spektrum mintái.
    uint8_t const *const audio;     // A kijelzett hanghullámforma mintái.
    uint8_t &dB10;                  // A spektrum függőleges skálája.
    uint8_t &zoom;                  // A spektrum nagyítása.
    waterfall &waterfall_inst;      // A kiegészítő TFT megjelenítője.
    u8g2_t u8g2;                    // Az OLED vezérlője és képpufferének tulajdonosa.

    // Rotary.
    /**
     * Elfogadja az értéket, és megjegyzi, ha az elfogadás a rotary gombjával történt.
     * @param ok A megerősítés eredménye.
     * @return Igaz, ha valamelyik megerősítő gombot megnyomták.
     */
    bool confirm_entry(bool &ok);

    /**
     * Lekérdezi és törli a rotary gombos értékelfogadás jelzőjét.
     * @return Igaz, ha a rotary gombja fogadta el az értéket.
     */
    bool consume_rotary_confirmation();

    /**
     * Rotary-gombos megerősítéskor alkalmazza és elmenti az elfogadott értéket.
     * @param accepted Igaz, ha az értéket elfogadták, nem pedig megszakították.
     * @return Igaz, ha a rotary gombjával történt megerősítés.
     */
    bool handle_rotary_confirmation(bool accepted);

    /**
     * Kiolvassa az összegyűlt elmozdulást a rotary beállított felbontásával és irányával.
     * @return Az előjeles lépésszám.
     */
    int32_t get_encoder_change();

    /**
     * A rotaryval módosít egy értéket, a határokon a másik oldalra lépve.
     * @param value A módosítandó érték.
     * @param min A legkisebb megengedett érték.
     * @param max A legnagyobb megengedett érték.
     * @return Az előjeles jeladóváltozás a határkezelés előtt.
     */
    int32_t control_encoder(int32_t &value, int32_t min, int32_t max);

    // Kijelzőkezelés.
    /** Inicializálja a közös OLED-pufferhez tartozó kijelzőleírót. */
    void setup_display();

    /**
     * Törli az OLED képpufferét, és a kurzort a bal felső sarokba állítja.
     * @param colour A törléshez használt pixelszín.
     */
    void display_clear(bool colour = 0);

    /**
     * A megadott szövegsor elejére állítja a kurzort.
     * @param line Az új kurzorsor egytől számozva.
     */
    void display_linen(uint8_t line);

    /**
     * A megadott pixelkoordinátákra állítja a szövegkurzort.
     * @param x Az új vízszintes pozíció pixelben.
     * @param y Az új függőleges pozíció pixelben.
     */
    void display_set_xy(int16_t x, int16_t y);

    /**
     * A jelenlegi pozícióhoz képest eltolja a szövegkurzort.
     * @param x A vízszintes eltolás pixelben.
     * @param y A függőleges eltolás pixelben.
     */
    void display_add_xy(int16_t x, int16_t y);

    /**
     * Lekérdezi a szövegkurzor vízszintes pozícióját.
     * @return A vízszintes pozíció pixelben.
     */
    uint16_t display_get_x();

    /**
     * Lekérdezi a szövegkurzor függőleges pozícióját.
     * @return A függőleges pozíció pixelben.
     */
    uint16_t display_get_y();

    /**
     * Kirajzol egy karaktert és továbbmozgatja a kurzort.
     * @param x A karakter.
     * @param scale A betűméret szorzója.
     * @param style A rajzolási stílusjelzők.
     */
    void display_print_char(char x, uint32_t scale = 1, uint32_t style = 0);

    /**
     * Törli a kurzor aktuális szövegsorát.
     * @param scale A sor magasságát meghatározó méretszorzó.
     * @param colour A törlés színe.
     */
    void display_clear_str(uint32_t scale, bool colour = 0);

    /**
     * A megadott stílusban szöveget rajzol az aktuális kurzorpozícióba.
     * @param str A nullával lezárt szöveg.
     * @param scale A betűméret szorzója.
     * @param style A rajzolási stílusjelzők.
     */
    void display_print_str(const char str[], uint32_t scale = 1, uint32_t style = 0);

    /**
     * Formázott egész értéket rajzol.
     * @param format A printf-szintaxisú formátum.
     * @param num A megjelenítendő szám.
     * @param scale A betűméret szorzója.
     * @param style A rajzolási stílusjelzők.
     */
    void display_print_num(const char format[], int16_t num, uint32_t scale = 1, uint32_t style = 0);

    /**
     * Tagolt frekvenciát rajzol.
     * @param separator A frekvenciacsoportok közötti karakter.
     * @param frequency A frekvencia hertzben.
     * @param scale A betűméret szorzója.
     * @param style A rajzolási stílusjelzők.
     */
    void display_print_freq(char separator, uint32_t frequency, uint32_t scale = 1, uint32_t style = 0);

    /**
     * Megjeleníti a pásztázás sebességét.
     * @param x A vízszintes pozíció.
     * @param y A függőleges pozíció.
     * @param scale A rajzolás méretszorzója.
     * @param speed A megjelenítendő sebesség beállítása.
     */
    void display_print_speed(int16_t x, int16_t y, uint32_t scale, int speed);

    /**
     * Egyszínű ikont rajzol a képpufferbe.
     * @param x Az ikon bal széle.
     * @param y Az ikon felső széle.
     * @param w Az ikon szélessége.
     * @param h Az ikon magassága.
     * @param pixels Az ikon soronkénti bitmintái.
     */
    void display_draw_icon(uint8_t x, uint8_t y, uint8_t w, uint8_t h, const uint16_t pixels[]);

    /**
     * Hangerőjelzést vagy némítási ikont rajzol a kijelző felső sorába.
     * @param v A hangerő értéke; nulla esetén némítási ikon jelenik meg.
     * @param x A jelzés vízszintes pozíciója pixelben.
     */
    void display_draw_volume(uint8_t v, uint8_t x);

    /**
     * Vízszintes elválasztót rajzol.
     * @param y A függőleges pozíció.
     * @param scale A rajzolás méretszorzója.
     * @param colour A vonal színe.
     */
    void display_draw_separator(uint16_t y, uint32_t scale = 1, bool colour = 1);

    /** Az OLED képpufferét elküldi a kijelzőnek. */
    void display_show();

    /**
     * Megkeresi egy karakter első előfordulását.
     * @param str A vizsgált nullával lezárt szöveg.
     * @param c A keresett karakter.
     * @return Az index, vagy negatív érték, ha nincs találat.
     */
    int strchr_idx(const char str[], uint8_t c);

    /**
     * Megjeleníti az indítóképernyőt.
     * @return Igaz, ha az indítóképernyő megjelenítése befejeződött.
     */
    bool do_splash();

    // Állapotképernyők és grafikus elemeik.
    /**
     * Kirajzolja az eredeti frekvencia- és állapotképernyőt.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_original(rx_status &status, rx &receiver);

    /**
     * Kirajzolja a nagyított spektrumnézetet.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_bigspectrum(rx_status &status, rx &receiver);

    /**
     * Kirajzolja a hanghullámforma-nézetet.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_oscilloscope(rx_status &status, rx &receiver);

    /**
     * Kirajzolja az összevont frekvencia- és spektrumnézetet.
     * @param view_changed Igaz, ha a nézetet teljesen újra kell rajzolni.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_combinedspectrum(bool view_changed, rx_status &status, rx &receiver);

    /**
     * Kirajzolja az OLED vízesésnézetét.
     * @param view_changed Igaz, ha a nézet megváltozott.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_waterfall(bool view_changed, rx_status &status, rx &receiver);

    /**
     * Kirajzolja a diagnosztikai állapotképernyőt.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_status(rx_status &status, rx &receiver);

    /**
     * Kirajzolja az alternatív szórakoztató nézetet.
     * @param view_changed Igaz, ha a nézet megváltozott.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_fun(bool view_changed, rx_status &status, rx &receiver);

    /**
     * Kirajzolja az analóg S-mérő nézetét.
     * @param view_changed Igaz, ha a nézet megváltozott.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void renderpage_smeter(bool view_changed, rx_status &status, rx &receiver);

    /**
     * A jelszintet S-mérő értékre konvertálja.
     * @param power_dBm A jelszint dBm-ben.
     * @return A megfelelő S-mérő érték.
     */
    int dBm_to_S(float power_dBm);

    /**
     * Az S-mérő értéket jelszintre konvertálja.
     * @param S Az S-mérő értéke.
     * @return A megfelelő jelszint dBm-ben.
     */
    float S_to_dBm(int S);

    /**
     * A jelszintet 63 pixeles skálára konvertálja.
     * @param power_dBm A jelszint dBm-ben.
     * @return A 63 pixeles skála értéke.
     */
    int32_t dBm_to_63px(float power_dBm);

    /**
     * Az osztásjelek kezdőmagasságát rajzolja ki.
     * @param startY Az osztásjelek kezdőmagassága.
     */
    void draw_h_tick_marks(uint16_t startY);

    /**
     * A spektrumot rajzolja ki a megadott tartományban.
     * @param startY A spektrum felső széle.
     * @param endY Az alsó széle.
     */
    void draw_spectrum(uint16_t startY, uint16_t endY);

    /**
     * A vízesést rajzolja ki a megadott kezdőmagasságtól.
     * @param startY A vízesés felső széle a kijelzőn.
     */
    void draw_waterfall(uint16_t startY);

    /**
     * A tömör állapotsort rajzolja ki.
     * @param y Az állapotsor függőleges pozíciója.
     * @param status A vevő megosztott állapota.
     * @param receiver A hozzáférést szinkronizáló vevő.
     */
    void draw_slim_status(uint16_t y, rx_status &status, rx &receiver);

    /**
     * Függőleges jelszint- és zajzárjelzést rajzol.
     * @param x A jelzés vízszintes pozíciója.
     * @param power_dBm A jelszint dBm-ben.
     * @param squelch A zajzár küszöbe.
     */
    void draw_vertical_dBm(uint16_t x, float power_dBm, float squelch);

    /**
     * Analóg műszer körívét, osztásait és mutatóját rajzolja ki.
     * @param startx A műszer bal széle.
     * @param starty A műszer felső széle.
     * @param width A műszer szélessége.
     * @param height A műszer magassága.
     * @param needle_pct A mutató pozíciója százalékban.
     * @param numticks Az osztásjelek nem negatív száma; egyetlen osztás a skála elejére kerül.
     * @param legend A műszer nullával lezárt felirata, vagy nullmutató felirat nélkül.
     * @param labels Az osztások szövegei, vagy nullmutató; megadásakor legalább numticks sor szükséges.
     */
    void draw_analogmeter(uint16_t startx, uint16_t starty, uint16_t width, int16_t height, float needle_pct, int numticks = 0, const char *legend = 0,
                          const char labels[][5] = NULL);

    /**
     * Egy lépést végrehajt a frekvenciapásztázás állapotgépéből.
     * @param ok A felhasználói megerősítés kimenete.
     * @return Igaz, ha a pásztázás befejeződött.
     */
    bool frequency_scan(bool &ok);

    // Menük.
    /**
     * A főmenüt jeleníti meg és kezeli a felhasználói interakciót.
     * @param ok A kiválasztás megerősítése.
     * @return Igaz, ha a menü bezárult.
     */
    bool main_menu(bool &ok);

    /**
     * A zaj menüt jeleníti meg és kezeli a felhasználói interakciót.
     * @param ok A kiválasztás megerősítése.
     * @return Igaz, ha a menü bezárult.
     */
    bool noise_menu(bool &ok);

    /**
     * A konfigurációs menüt jeleníti meg és kezeli a felhasználói interakciót.
     * @param ok A kiválasztás megerősítése.
     * @return Igaz, ha a menü bezárult.
     */
    bool configuration_menu(bool &ok);

    /**
     * A sávok menüt jeleníti meg és kezeli a felhasználói interakciót.
     * @param ok A kiválasztás megerősítése.
     * @return Igaz, ha a menü bezárult.
     */
    bool bands_menu(bool &ok);

    /**
     * A spektrum menüt jeleníti meg és kezeli a felhasználói interakciót.
     * @param ok A kiválasztás megerősítése.
     * @return Igaz, ha a menü bezárult.
     */
    bool spectrum_menu(bool &ok);

    // Menüelemek szerkesztése.
    /**
     * Megjelenít egy elválasztókkal tárolt választási lehetőséget.
     * @param options A lehetőségeket # jellel elválasztva tartalmazó szöveg.
     * @param option A kiválasztott lehetőség indexe.
     */
    void print_enum_option(const char options[], uint8_t option);

    /**
     * Egy lépést végrehajt egy menüválasztásból.
     * @param title A menü címe.
     * @param options Az elválasztott menüpontok.
     * @param value A kiválasztott menüpont indexe.
     * @param ok A felhasználói megerősítés kimenete.
     * @return Igaz, ha a választás befejeződött.
     */
    bool menu_entry(const char title[], const char options[], uint32_t *value, bool &ok);

    /**
     * Egy lépést végrehajt egy felsorolásérték szerkesztéséből.
     * @param title A szerkesztő címe.
     * @param options Az elválasztott értékfeliratok.
     * @param value A szerkesztett érték.
     * @param ok A felhasználói megerősítés kimenete.
     * @param changed Jelzi, ha az érték időközben változott.
     * @return Igaz, ha a szerkesztés befejeződött.
     */
    bool enumerate_entry(const char title[], const char options[], uint8_t &value, bool &ok, bool &changed);

    /**
     * Egy lépést végrehajt egy logikai érték szerkesztéséből.
     * @param title A szerkesztő címe.
     * @param options A két állapot felirata.
     * @param value A szerkesztett logikai érték.
     * @param ok A felhasználói megerősítés kimenete.
     * @return Igaz, ha a szerkesztés befejeződött.
     */
    bool bit_entry(const char title[], const char options[], bool &value, bool &ok);

    /**
     * Egy előjeles, 32 bites érték szerkesztését végzi.
     * @param title A szerkesztő címe.
     * @param format Az érték printf-szintaxisú formátuma.
     * @param min A megengedett legkisebb érték.
     * @param max A megengedett legnagyobb érték.
     * @param multiple A megjelenítés szorzója.
     * @param value A szerkesztett érték.
     * @param ok A felhasználói megerősítés kimenete.
     * @param changed Jelzi, ha az érték időközben változott.
     * @return Igaz, ha a szerkesztés befejeződött.
     */
    bool number_entry(const char title[], const char format[], int16_t min, int16_t max, int16_t multiple, int32_t &value, bool &ok, bool &changed);

    /**
     * Egy előjel nélküli, 8 bites érték szerkesztését végzi.
     * @param title A szerkesztő címe.
     * @param format Az érték printf-szintaxisú formátuma.
     * @param min A megengedett legkisebb érték.
     * @param max A megengedett legnagyobb érték.
     * @param multiple A megjelenítés szorzója.
     * @param value A szerkesztett érték.
     * @param ok A felhasználói megerősítés kimenete.
     * @param changed Jelzi, ha az érték időközben változott.
     * @return Igaz, ha a szerkesztés befejeződött.
     */
    bool number_entry(const char title[], const char format[], int16_t min, int16_t max, int16_t multiple, uint8_t &value, bool &ok, bool &changed);

    /**
     * Egy előjeles, 8 bites érték szerkesztését végzi.
     * @param title A szerkesztő címe.
     * @param format Az érték printf-szintaxisú formátuma.
     * @param min A megengedett legkisebb érték.
     * @param max A megengedett legnagyobb érték.
     * @param multiple A megjelenítés szorzója.
     * @param value A szerkesztett érték.
     * @param ok A felhasználói megerősítés kimenete.
     * @param changed Jelzi, ha az érték időközben változott.
     * @return Igaz, ha a szerkesztés befejeződött.
     */
    bool number_entry(const char title[], const char format[], int16_t min, int16_t max, int16_t multiple, int8_t &value, bool &ok, bool &changed);

    /**
     * Frekvenciát szerkeszt számjegyenként.
     * @param title A szerkesztő címe.
     * @param which_setting A módosítandó frekvencia hertzben.
     * @param ok A felhasználói megerősítés kimenete.
     * @return Igaz, ha a szerkesztés befejeződött.
     */
    bool frequency_entry(const char title[], uint32_t &which_setting, bool &ok);

    /**
     * Egy lépést végrehajt a memórianév szerkesztéséből.
     * @param string A szerkesztett szövegpuffer.
     * @param ok A felhasználói megerősítés kimenete.
     * @param del A törlési kérés kimenete.
     * @return A szerkesztő aktuális állapotkódja.
     */
    int string_entry(char string[], bool &ok, bool &del);

    /**
     * A memória visszahívását kezeli.
     * @param ok A felhasználói megerősítés.
     * @return Igaz, ha a művelet véget ért.
     */
    bool memory_recall(bool &ok);

    /**
     * A memória tárolását kezeli.
     * @param ok A felhasználói megerősítés.
     * @return Igaz, ha a művelet véget ért.
     */
    bool memory_store(bool &ok);

    /**
     * A memória pásztázását kezeli.
     * @param ok A felhasználói megerősítés.
     * @return Igaz, ha a pásztázás véget ért.
     */
    bool memory_scan(bool &ok);

    /**
     * A kezelőfelület beállításait az automatikus mentés flashterületére írja.
     */
    void autosave();

    /**
     * A vevőhöz továbbítja a felületen beállított értékeket.
     * @param suspend Igaz esetén kéri a mintavételezés felfüggesztését.
     * @param settings_changed Jelzi, hogy módosultak-e a vevőbeállítások.
     */
    void apply_settings(bool suspend, bool settings_changed = true);

  public:
    /**
     * Visszaadja a felület aktuális beállításait.
     * @return A felület aktuális, módosítható beállításai.
     */
    s_settings &get_settings() { return settings; };

    /**
     * Visszaállítja a mentett beállításokat, és alkalmazza a kijelzőkre.
     */
    void autorestore();

    /**
     * Egyszer végrehajtja a felület állapotgépét és az esedékes rajzolást.
     */
    void do_ui();

    /**
     * Inicializálja a kezelőszerveket, az OLED-et és a vevővel megosztott adatokat.
     * @param settings_to_apply A vevőnek továbbítandó beállítások.
     * @param status A vevő megosztott állapota.
     * @param receiver A vezérelt vevő.
     * @param spectrum A kijelzett spektrum mintái.
     * @param audio A kijelzett hanghullámforma mintái.
     * @param dB10 A spektrum függőleges skálája.
     * @param zoom A spektrum nagyítása.
     * @param waterfall_inst A kiegészítő TFT megjelenítője.
     */
    ui(rx_settings &settings_to_apply, rx_status &status, rx &receiver, uint8_t *spectrum, uint8_t *audio, uint8_t &dB10, uint8_t &zoom,
       waterfall &waterfall_inst);

    /** Frissíti a nyomógombok állapotát. */
    void update_buttons();

    /** Időzítő-megszakításból mintavételezi a forgójeladó két bemenetét. */
    void service_encoder();
};
