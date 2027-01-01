/** @file ui.cpp
 * Az SH1106 OLED kezelőfelületének állapotgépe és hardveres inicializálása.
 */
#include <hardware/flash.h>
#include <pico/multicore.h>
#include <pico/util/queue.h>

#include "RotaryEncoder.h"
#include "buzzer.h"
#include "fft_filter.h"
#include "fonts.h"
#include "oled_graphics.h"
#include "settings.h"
#include "ui.h"

namespace {
constexpr uint8_t ENCODER_HIGH_RESOLUTION_TRANSITIONS = 2; // Nagy felbontás: két fázisátmenet egy lépés.
constexpr uint8_t ENCODER_LOW_RESOLUTION_TRANSITIONS = 4;  // Kis felbontás: négy fázisátmenet egy lépés.
constexpr int32_t MODE_COUNT = 6;
constexpr int32_t SQUELCH_THRESHOLD_COUNT = 13;
constexpr int32_t VOLUME_COUNT = 10;
} // namespace

/**
 * Körkörösen módosít egy előjel nélküli kezelőfelületi beállítást.
 * @param value Az eredeti érték.
 * @param change Az előjeles elmozdulás.
 * @param count A lehetséges értékek száma.
 * @return A nulla és count - 1 közötti új érték.
 */
static uint8_t wrap_setting(uint8_t value, int32_t change, int32_t count) {
    int32_t result = (static_cast<int32_t>(value) + change) % count;
    if (result < 0) {
        result += count;
    }
    return static_cast<uint8_t>(result);
}

/**
 * Kiolvassa és a mentett irány- és felbontásbeállításokhoz igazítja az elmozdulást.
 * @return Az előjeles jeladóváltozás.
 */
int32_t ui::get_encoder_change() {

    const uint8_t transitions = settings.global.encoder_resolution ? ENCODER_HIGH_RESOLUTION_TRANSITIONS : ENCODER_LOW_RESOLUTION_TRANSITIONS;

    // Beállítjuk az enkóder lépésenkénti átmeneteinek számát a felbontásnak megfelelően.
    if (!main_encoder.setStepsPerNotch(transitions)) {
        panic("Érvénytelen enkóderfelbontás");
    }

    // A PIO-s elődhöz viszonyított előjel megtartja a korábbi alapirányt.
    const int32_t change = -static_cast<int32_t>(main_encoder.read().value);
    return settings.global.reverse_encoder ? -change : change;
}

/**
 * A jeladóval módosít egy egész értéket, a két határ között átfordulva.
 * @param value A módosítandó érték.
 * @param min A megengedett legkisebb érték.
 * @param max A megengedett legnagyobb érték.
 * @return Az előjeles jeladóváltozás, a határkezelés előtt.
 */
int32_t ui::control_encoder(int32_t &value, int32_t min, int32_t max) {
    const int32_t change = get_encoder_change();
    value += change;
    if (value > max) {
        value = min;
    }
    if (value < min) {
        value = max;
    }
    return change;
}

/**
 * Megjeleníti az indítóképernyőt és kezeli az animáció lépéseit.
 * @return Igaz, ha az indítóanimáció befejeződött.
 */
bool ui::do_splash() {
    static int step = 0;
    if (step++ >= 20) { // Az indítóanimáció befejeződött.
        step = 0;
        return true;
    }

    display_clear();
    oled_graphics_bmp_show_image(&disp, crystal, sizeof(crystal));

    int i = -1;

    // Kicsinyítő animáció.
    if (step <= 6) {
        i = 10 - step;
    } else if (step <= 11) {
        i = 3;
    } else if (step <= 13) {
        i = 14 - step;
    } else if (step <= 18) {
        i = 0;
    }

    if (i == 0) {
        // A bitképet változatlanul hagyjuk.
    } else if (i > 0) {
        display_set_xy(0, (64 - i * 8) / 2); // Függőlegesen középre igazított felirat.
        display_print_str("PicoRX", i, style_centered | style_nowrap | style_bordered);
    } else if (i == -1) {
        display_clear();
    }
    display_show();
    return false;
}

////////////////////////////////////////////////////////////////////////////////
// A kezelőfelület állapotgépét másodpercenként körülbelül tízszer kell futtatni.
////////////////////////////////////////////////////////////////////////////////
void ui::do_ui() {

    display_updates_deferred = true;
    display_update_pending = false;

    // A kezelőfelület állapotai.
    enum e_ui_state { SPLASH, IDLE, MENU, RECALL, SLEEP, MEMORY_SCANNER, FREQUENCY_SCANNER };
    static e_ui_state ui_state = SPLASH;

    main_encoder.setAccelerationEnabled(ui_state == IDLE && !encoder_button.is_held() && settings.global.encoder_acceleration);

    bool update_settings = false;
    static bool view_changed = false;

    // A kijelzőn megjeleníthető opciók száma.
    const uint8_t NUM_DISPLAY_OPTIONS = 8;

    if (ui_state != IDLE) {
        view_changed = true;
    }

    // Az indítóképernyő gombnyomással is átugorható.
    if (ui_state == SPLASH) {
        if (do_splash()) {
            ui_state = IDLE;
        }
        if (menu_button.is_pressed() || encoder_button.is_pressed() || back_button.is_pressed()) {
            ui_state = IDLE;
        }
    }

    // Alapállapotban a kezelőszerveket és az aktuális nézetet frissítjük.
    else if (ui_state == IDLE) {

        // Menü, memória-visszahívás vagy következő nézet.
        if (menu_button.is_pressed()) {
            ui_state = MENU;
            display_time = time_us_32();
        } else if (encoder_button.is_pressed()) {
            ui_state = RECALL;
            display_time = time_us_32();
        } else if (back_button.is_pressed()) {
            view_changed = true;
            settings.global.view++;
            if (settings.global.view == NUM_DISPLAY_OPTIONS) {
                settings.global.view = 0;
                ui_state = MEMORY_SCANNER;
            }
            autosave();
        }

        // A rotary-val frekvencia vagy gombkombinációval beállítás módosítható.
        main_encoder.setAccelerationEnabled(ui_state == IDLE && !encoder_button.is_held() && settings.global.encoder_acceleration);
        int32_t encoder_change = get_encoder_change();
        if (encoder_change != 0) {
            display_time = time_us_32();

            if (encoder_button.is_held()) {
                if (menu_button.is_held()) {
                    settings.channel.mode = wrap_setting(settings.channel.mode, encoder_change, MODE_COUNT);
                } else if (back_button.is_held()) {
                    settings.global.squelch_threshold = wrap_setting(settings.global.squelch_threshold, encoder_change, SQUELCH_THRESHOLD_COUNT);
                } else {
                    settings.global.volume = wrap_setting(settings.global.volume, encoder_change, VOLUME_COUNT);
                }
                update_settings = true;
            } else {
                // A nyomva tartott gombok választják ki a hangolási sebességet.
                int64_t change_hz = static_cast<int64_t>(encoder_change) * STEP_SIZES[settings.channel.step];
                if (menu_button.is_held() && back_button.is_held()) {
                    change_hz *= 100;
                } else if (menu_button.is_held()) {
                    change_hz *= 10;
                } else if (back_button.is_held()) {
                    change_hz = static_cast<int64_t>(encoder_change) * (STEP_SIZES[settings.channel.step] / 10);
                }

                // Sávhatár elérésekor a másik határon folytatódik a hangolás.
                const int64_t frequency = static_cast<int64_t>(settings.channel.frequency) + change_hz;
                if (frequency > settings.channel.max_frequency) {
                    settings.channel.frequency = settings.channel.min_frequency;
                } else if (frequency < settings.channel.min_frequency) {
                    settings.channel.frequency = settings.channel.max_frequency;
                } else {
                    settings.channel.frequency = static_cast<uint32_t>(frequency);
                }

                // A vevő beállítását azonnal, a flash mentését késleltetve kérjük.
                update_settings = true;
            }
        }

        switch (settings.global.view) {
            case 0:
                renderpage_original(status, receiver);
                break;
            case 1:
                renderpage_bigspectrum(status, receiver);
                break;
            case 2:
                renderpage_combinedspectrum(view_changed, status, receiver);
                break;
            case 3:
                renderpage_waterfall(view_changed, status, receiver);
                break;
            case 4:
                renderpage_oscilloscope(status, receiver);
                break;
            case 5:
                renderpage_status(status, receiver);
                break;
            case 6:
                renderpage_smeter(view_changed, status, receiver);
                break;
            case 7:
                renderpage_fun(view_changed, status, receiver);
                break;
        }
        view_changed = false;
    }

    // A menü bezárásakor az elfogadott beállításokat alkalmazzuk.
    else if (ui_state == MENU) {
        bool ok = false;
        if (main_menu(ok)) {
            ui_state = IDLE;
            update_settings = ok;
            display_time = time_us_32();
        }
    }

    // A forgójeladó gombjával közvetlenül elérhető a memória-visszahívás.
    else if (ui_state == RECALL) {
        bool ok = false;
        if (ui::memory_recall(ok)) {
            consume_rotary_confirmation();
            ui_state = IDLE;
            update_settings = ok;
            display_time = time_us_32();
        }
    }

    // A memóriapásztázást a frekvenciapásztázás követi.
    else if (ui_state == MEMORY_SCANNER) {
        bool ok = false;
        if (memory_scan(ok)) {
            ui_state = FREQUENCY_SCANNER;
            display_time = time_us_32();
        }
    }

    // A frekvenciapásztázás végén visszatérünk az alapképernyőre.
    else if (ui_state == FREQUENCY_SCANNER) {
        bool ok = false;
        if (frequency_scan(ok)) {
            ui_state = IDLE;
            display_time = time_us_32();
        }
    }

    // Bármely kezelőszerv felébreszti az elsötétített kijelzőket.
    else if (ui_state == SLEEP) {
        if (menu_button.is_pressed() || encoder_button.is_pressed() || back_button.is_pressed() || get_encoder_change()) {
            display_time = time_us_32();
            u8g2_SetPowerSave(&u8g2, 0);
            waterfall_inst.powerOn(1);
            ui_state = IDLE;
        }
    }

    // Inaktivitás esetén az OLED-et és a TFT-t is elsötétítjük.
    if (ui_state == IDLE && display_timeout_max && (time_us_32() - display_time) > display_timeout_max) {
        ui_state = SLEEP;
        u8g2_SetPowerSave(&u8g2, 1);
        waterfall_inst.powerOn(0);
    }

    // Az új beállításokat átadjuk a vevőnek, majd ütemezzük a mentést.
    if (update_settings) {
        apply_settings(false);
        autosave();
    }

    receiver.access(false); // Hozzáférés a vevőhöz írási módban.
    const bool lo_out_of_range = status.lo_out_of_range;
    const bool lo_i2c_error = status.lo_i2c_error;
    receiver.release(); // Hozzáférés feloldása a vevőhöz.

    bool overlay_changed = false;
    if (iq_test_enabled && ui_state == IDLE) {
        constexpr uint8_t TEST_LABEL_X = 83;
        constexpr uint8_t TEST_LABEL_WIDTH = 45;
        constexpr uint8_t TEST_LABEL_HEIGHT = 10;
        constexpr uint8_t TEST_LABEL_BASELINE = 8;
        u8g2_SetDrawColor(&u8g2, 0);
        u8g2_DrawBox(&u8g2, TEST_LABEL_X, 0, TEST_LABEL_WIDTH, TEST_LABEL_HEIGHT);
        u8g2_SetDrawColor(&u8g2, 1);
        u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
        u8g2_DrawStr(&u8g2, TEST_LABEL_X, TEST_LABEL_BASELINE, "IQ TEST");
        overlay_changed = true;
    }
    if ((lo_out_of_range || lo_i2c_error) && ui_state != SLEEP) {
        u8g2_SetDrawColor(&u8g2, 0);
        u8g2_DrawBox(&u8g2, 0, 54, 128, 10);
        u8g2_SetDrawColor(&u8g2, 1);
        u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
        u8g2_DrawStr(&u8g2, 0, 63, lo_i2c_error ? "SI5351 I2C ERROR" : "SI5351 LO RANGE ERROR");
        overlay_changed = true;
    }
    const bool should_update_display = display_update_pending || overlay_changed;
    display_updates_deferred = false;
    display_update_pending = false;
    if (should_update_display) {
        display_show();
    }
}

#define OLED_I2C_SDA_PIN (PIN_DISPLAY_SDA)
#define OLED_I2C_SCL_PIN (PIN_DISPLAY_SCL)
#define OLED_I2C_SPEED (400UL)
#define OLED_I2C_INST (i2c0)

/**
 * Az U8g2 GPIO- és késleltetéskéréseit illeszti a Pico SDK-hoz.
 * @param u8x8 Az U8g2 kijelzőleírója.
 * @param msg A végrehajtandó művelet azonosítója.
 * @param arg_int Az üzenet egész típusú paramétere.
 * @param arg_ptr Az üzenet mutató típusú paramétere.
 * @return Az U8g2 számára jelzett sikeres végrehajtás.
 */
static uint8_t u8x8_gpio_and_delay_pico(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    switch (msg) {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            break;
        // A hardveres I²C-hez a rövid szoftveres késleltetések nincsenek megvalósítva.
        case U8X8_MSG_DELAY_NANO:
            break;
        case U8X8_MSG_DELAY_100NANO:
            break;
        case U8X8_MSG_DELAY_10MICRO:
            break;
        case U8X8_MSG_DELAY_MILLI: // arg_int milliszekundum.
            sleep_ms(arg_int);
            break;
        case U8X8_MSG_DELAY_I2C:
            /* 100 kHz esetén 5 µs, 400 kHz esetén közel 1,25 µs. */
            sleep_us(arg_int <= 2 ? 5 : 1);
            break;

        default:
            u8x8_SetGPIOResult(u8x8, 1); // Az U8g2 alapértelmezett GPIO-eredménye.
            break;
    }
    return 1;
}

/**
 * Az U8g2 bájtküldési kéréseit a hardveres I²C-buszon hajtja végre.
 * @param u8x8 Az U8g2 kijelzőleírója.
 * @param msg A végrehajtandó átviteli művelet azonosítója.
 * @param arg_int A küldendő bájtok száma.
 * @param arg_ptr A küldendő adatok címe, ha az üzenet használja.
 * @return Sikeres műveletnél 1, átviteli hiba esetén 0.
 */
static uint8_t u8x8_byte_pico_hw_i2c(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    uint8_t *data;
    static uint8_t buffer[132];
    static uint8_t buf_idx;

    switch (msg) {
        case U8X8_MSG_BYTE_SEND:
            data = (uint8_t *)arg_ptr;
            while (arg_int > 0) {
                assert(buf_idx < 132);
                buffer[buf_idx++] = *data;
                data++;
                arg_int--;
            }
            break;

        case U8X8_MSG_BYTE_INIT:
            i2c_init(OLED_I2C_INST, OLED_I2C_SPEED * 1000);
            gpio_set_function(OLED_I2C_SDA_PIN, GPIO_FUNC_I2C);
            gpio_set_function(OLED_I2C_SCL_PIN, GPIO_FUNC_I2C);
            gpio_pull_up(OLED_I2C_SDA_PIN);
            gpio_pull_up(OLED_I2C_SCL_PIN);
            break;

        case U8X8_MSG_BYTE_SET_DC:
            break;

        case U8X8_MSG_BYTE_START_TRANSFER:
            buf_idx = 0;
            break;

        case U8X8_MSG_BYTE_END_TRANSFER: {
            uint8_t addr = u8x8_GetI2CAddress(u8x8) >> 1;
            int ret = i2c_write_timeout_us(OLED_I2C_INST, addr, buffer, buf_idx, false, 100000);
            if ((ret == PICO_ERROR_GENERIC) || (ret == PICO_ERROR_TIMEOUT)) {
                return 0;
            }
        } break;

        default:
            return 0;
    }
    return 1;
}

/**
 * Frissíti a kezelőfelület gombjainak állapotát és szükség esetén aktiválja a hangjelzést.
 */
void ui::update_buttons(void) {
    if (menu_button.update_state()) {
        if (!settings.global.beep_disabled) {
            buzzer_button();
        }
    }
    if (back_button.update_state()) {
        if (!settings.global.beep_disabled) {
            buzzer_button();
        }
    }
    if (encoder_button.update_state()) {
        if (!settings.global.beep_disabled) {
            buzzer_button();
        }
    }
}

/** Időzítő-megszakításból frissíti a rotary enkóder fázisainak állapotát. */
void ui::service_encoder() { main_encoder.service(); }

/** Konstruktor a kezelőfelület inicializálásához.
 * @param settings_to_apply A vevőbeállításokat tartalmazó struktúra.
 * @param status A vevő állapotát tartalmazó struktúra.
 * @param receiver A vevőt reprezentáló objektum.
 * @param spectrum A spektrum adatait tartalmazó tömb.
 * @param audio A hangmintákat tartalmazó tömb.
 * @param dB10 A spektrum függőleges skálája.
 * @param zoom A spektrum megjelenítési nagyítása.
 * @param waterfall_inst A vízesésdiagramot reprezentáló objektum.
 */
ui::ui(rx_settings &settings_to_apply, rx_status &status, rx &receiver, uint8_t *spectrum, uint8_t *audio, uint8_t &dB10, uint8_t &zoom,
       waterfall &waterfall_inst)
    : settings(DEFAULT_SETTINGS), main_encoder(PIN_AB, PIN_B), menu_button(PIN_MENU), back_button(PIN_BACK), encoder_button(PIN_ENCODER_PUSH),
      settings_to_apply(settings_to_apply), status(status), receiver(receiver), spectrum(spectrum), audio(audio), dB10(dB10), zoom(zoom),
      waterfall_inst(waterfall_inst) {

    // A gyorsítás csak a hangolási állapotban engedélyezhető.
    main_encoder.setAccelerationEnabled(false);

    // Inicializáljuk az OLED kijelzőt I2C-n keresztül.
    u8g2_Setup_sh1106_i2c_128x64_noname_f(&u8g2, U8G2_R0, u8x8_byte_pico_hw_i2c, u8x8_gpio_and_delay_pico);

    // Beállítjuk a kijelzőt.
    setup_display();

    // Az U8g2 az I2C-címet az írási bittel együtt tárolja.
    u8g2_SetI2CAddress(&u8g2, I2C_ADDRESS_SH1106 << 1);
    u8g2_InitDisplay(&u8g2);
    u8g2_SetPowerSave(&u8g2, 0);

    // Töröljük a kijelző puffert, hogy az indítóképernyő tiszta legyen.
    u8g2_ClearBuffer(&u8g2);
}
