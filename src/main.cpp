/**
 * Core-0, Core-1 Arduino setup és fő ciklus.
 */
#include <Arduino.h>
#include <hardware/watchdog.h>
#include <pico/time.h>

#include "DiagnosticLog.h"
#include "buzzer.h"
#include "cat.h"
#include "pinouts.h"
#include "rx.h"
#include "ui.h"
#include "waterfall.h"

namespace {
// A főciklus feladatainak ütemezési időközei; a hangolás minden körben lefut.
constexpr uint32_t UI_INTERVAL_US = 100000;       // Felület, spektrum és hang: 100 ms.
constexpr uint32_t CAT_INTERVAL_US = 1000;        // CAT-parancsok feldolgozása: 1 ms.
constexpr uint32_t BUTTONS_INTERVAL_US = 50000;   // Gombok lekérdezése: 50 ms.
constexpr uint32_t WATERFALL_INTERVAL_US = 50000; // Vízesésdiagram frissítése: 50 ms.
constexpr uint32_t WATCHDOG_TIMEOUT_MS = 2000;    // Ennyi időn belüli frissítés szükséges.
constexpr uint ALARM_POOL_NUMBER = 0;             // Az alarm pool hardveres időzítőjének sorszáma.
constexpr uint ALARM_POOL_COUNT = 16;             // A poolban lefoglalható időzítők maximális száma.
} // namespace

namespace {
rx_settings settings_{}; ///< A két mag között átadott vevőbeállítások.
rx_status status_{};     ///< A felületen is megjelenített vevőállapot.
// Az objektumokat a begin() helyi statikus példányai birtokolják.
rx *receiver_ = nullptr;
ui *user_interface_ = nullptr;
waterfall *display_ = nullptr;
std::atomic<bool> ready_{false}; ///< Az első mag befejezte az inicializálást.
uint8_t spectrum_[256]{};        ///< A kijelzéshez átvett spektrumminták.
uint8_t audio_[128]{};           ///< A kijelzéshez átvett hangminták.
uint8_t db_per_division_ = 10;   ///< A spektrum függőleges skálája.
uint8_t zoom_ = 1;               ///< A spektrum megjelenítési nagyítása.
// A legutóbbi futások időpontjai mikroszekundumban, körbeforduló számlálóval.
uint32_t last_ui_update_ = 0;
uint32_t last_cat_update_ = 0;
uint32_t last_buttons_update_ = 0;
uint32_t last_waterfall_update_ = 0;
repeating_timer_t encoder_timer_{};

/**
 * Időzítő-megszakításban mintavételezi a rotary enkódert.
 * @param timer Az enkódert birtokló felületet tartalmazó időzítő.
 * @return Igaz, hogy az ismétlődő időzítés folytatódjon.
 */
bool encoder_timer_callback(repeating_timer_t *timer) {
    static_cast<ui *>(timer->user_data)->service_encoder();
    return true;
}
} // namespace

/**
 * Core-0 Arduino setup.
 *
 * Az első magon elindítja a diagnosztikát, létrehozza a hardverobjektumokat,
 * beállítja a vevő időzítőjét és visszaállítja a mentett rádióbeállításokat.
 * Bekapcsolja a watchdogot, végül release művelettel jelzi a második magnak,
 * hogy az objektumok inicializálása befejeződött.
 *
 * Sikertelen napló- vagy időzítő-inicializáláskor a programot a panic() állítja
 * meg; a ready_ jelzés ilyenkor nem történik meg.*
 */
void setup() {

    // Inicializáljuk a diagnosztikai naplózót.
    DiagnosticLog::instance().begin();

    // Konfiguráljuk a szabványos kimenetet és hibakimenetet pufferelés nélkül.
    if (!DiagnosticLog::configureStandardStreams()) {
        // Ha a konfiguráció sikertelen, Pico-SDK oldalról panic-et váltunk ki.
        panic("Nem állítható be a diagnosztikai kimenet");
    }
    DiagnosticLog::instance().write(F("Pico SDR: diagnosztikai napló elindult.\r\n"));

    // Az Arduino indulása után, statikus élettartammal jönnek létre az objektumok.
    // A felület a már létrehozott vevőre és vízesésdiagramra kap hivatkozást.
    static rx receiver(settings_, status_);
    static waterfall display;
    static ui user_interface(settings_, status_, receiver, spectrum_, audio_, db_per_division_, zoom_, display);
    buzzer_init();
    receiver_ = &receiver;
    display_ = &display;
    user_interface_ = &user_interface;

    // A beépített LED-et bekapcsoljuk.
    pinMode(PIN_LED_MODULE, OUTPUT);
    digitalWrite(PIN_LED_MODULE, HIGH);

    // A vevő időzített feladataihoz külön Pico SDK alarm poolt foglal.
    alarm_pool_t *pool = alarm_pool_create(ALARM_POOL_NUMBER, ALARM_POOL_COUNT);
    if (pool == nullptr) {
        panic("Nem hozható létre a Pico SDK alarm pool");
    }

    // Visszaállítjuk a felület állapotát.
    user_interface_->autorestore();
    if (!user_interface_->get_settings().global.beep_disabled) {
        buzzer_startup();
    }

    // A főciklustól függetlenül, az első mag időzítőjével történik a mintavételezés.
    if (!alarm_pool_add_repeating_timer_ms(pool, -ROTARY_ENCODER_RECOMMENDED_SERVICE_INTERVAL_MSEC, encoder_timer_callback, user_interface_, &encoder_timer_)) {
        panic("Nem indítható az enkóder időzítője");
    }

    // A TinyUSB megszakítása és kiszolgáló időzítője ugyanazon a magon fusson.
    if (!receiver_->initialize_usb(pool)) {
        panic("Nem indítható az USB vagy annak időzítője");
    }

    // Engedélyezzük a watchdogot.
    watchdog_enable(WATCHDOG_TIMEOUT_MS, true);

    // A release–acquire kapcsolat a létrehozott objektumokat is láthatóvá teszi.
    ready_.store(true, std::memory_order_release);
}

/**
 * Core-0 Arduino fő ciklusa
 *
 * Az első mag egy ciklusában frissíti a watchdogot és a naplót, majd minden
 * alkalommal ellenőrzi a hangolást. Az időzítési határértékek letelte után
 * kiszolgálja a gombokat, a felületet, a CAT-parancsokat és a vízesésdiagramot.
 *
 * A begin() sikeres befejezése után hívható; a ciklus rendszeres futása
 * szükséges ahhoz, hogy a watchdog ne indítsa újra a mikrokontrollert.
 */
void loop() {

    // Frissítjük a watchdogot.
    watchdog_update();

    // Bekapcsoláskor pittyen a buzzer.
    buzzer_update();

    // Frissítjük a diagnosztikai naplót.
    DiagnosticLog::instance().update();

    // Lekérdezzük az aktuális időt mikroszekundumban.
    const uint32_t now = time_us_32();

    // Az előjel nélküli kivonás a 32 bites mikroszekundumos számláló
    // körbefordulásakor is helyes eltelt időt ad.
    if (now - last_buttons_update_ > BUTTONS_INTERVAL_US) {
        last_buttons_update_ = now;
        user_interface_->update_buttons();
    }

    // Minden főciklusban ellenőrzi az LO frekvenciáját.
    receiver_->tune();

    // Frissítjük a felhasználói felületet az időzítési intervallum alapján.
    if (now - last_ui_update_ > UI_INTERVAL_US) {
        last_ui_update_ = now;
        user_interface_->do_ui();
        receiver_->get_spectrum(spectrum_, db_per_division_, zoom_);
        receiver_->get_audio(audio_);
    }

    // Frissítjük a CAT-parancsokat az időzítési intervallum alapján.
    if (now - last_cat_update_ > CAT_INTERVAL_US) {
        last_cat_update_ = now;
        process_cat_control(settings_, status_, *receiver_, user_interface_->get_settings());
    }

    // Frissítjük a vízesésdiagramot az időzítési intervallum alapján.
    if (now - last_waterfall_update_ > WATERFALL_INTERVAL_US) {
        last_waterfall_update_ = now;
        display_->update_spectrum(*receiver_, user_interface_->get_settings(), settings_, status_, spectrum_, db_per_division_, zoom_);
    }
}

/**
 * Core-1 Arduino setup.
 *
 * A második mag inicializálása.
 * A második magon acquire művelettel megvárja az első mag inicializálását.
 * Ezután beállítja a mag diagnosztikai kimenetét és elindítja a vevő folyamatos
 * DSP-ciklusát, amely normál működés esetén nem tér vissza.
 *
 */
void setup1() {

    // Megvárjuk, amíg az első mag inicializálja az objektumokat.
    while (!ready_.load(std::memory_order_acquire)) {
        tight_loop_contents();
    }
    // Beállítjuk a második mag diagnosztikai kimenetét.
    if (!DiagnosticLog::configureStandardStreams()) {
        panic("Nem állítható be a második mag diagnosztikai kimenete");
    }

    // Elindítjuk a vevő folyamatos DSP-ciklusát.
    receiver_->run();
}

/**
 * Core-1 Arduino fő ciklusa.
 *
 * A második mag ciklikusan végrehajtandó feladatai.
 */
void loop1() {}