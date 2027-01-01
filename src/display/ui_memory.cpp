/** @file ui_memory.cpp
 * A memóriahelyek kezelése, az automatikus mentés és a pásztázás.
 */
#include <float.h>
#include <hardware/flash.h>
#include <math.h>
#include <pico/multicore.h>
#include <pico/util/queue.h>
#include <string.h>

#include "fft_filter.h"
#include "fonts.h"
#include "settings.h"
#include "ui.h"

#include <algorithm>

/**
 * Eltávolítja a 16 bájtos csatornanév végéről a szóközöket, majd lezárja a szöveget.
 * @param x A rögzített hosszúságú, szóközökkel kitöltött forrásnév.
 * @param y A legalább 17 bájtos célpuffer.
 */
void strip_trailing_space(const char *x, char *y) {

    uint8_t stripped_len = 0;
    for (uint8_t i = 0; i < 16; i++) {
        if (x[15 - i] != ' ') {
            stripped_len = 15 - i + 1;
            break;
        }
    }

    memcpy(y, x, stripped_len);
    y[stripped_len] = 0;
}

////////////////////////////////////////////////////////////////////////////////
// Kijelző és memóriahelyek
////////////////////////////////////////////////////////////////////////////////
/** A vevő és a kezelőfelület módosított beállításait nem felejtő tárba menti. */
void ui::autosave() { autosave_store_settings(settings, receiver, settings_to_apply); }

/**
 * Visszaállítja a tartós tárból a rádió- és kijelzőbeállításokat, majd alkalmazza őket.
 */
void ui::autorestore() {
    autosave_restore_settings(settings);
    apply_settings(false);

    // Újraindítja a kijelző elsötétítéséig hátralévő idő mérését.
    display_timeout_max = timeout_lookup[settings.global.display_timeout];
    display_time = time_us_32();

    // Alkalmazza a visszaállított OLED- és TFT-beállításokat.
    u8g2_SetFlipMode(&u8g2, settings.global.flip_oled);
    u8g2_SetContrast(&u8g2, 17 * settings.global.display_contrast);
    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert, settings.global.tft_driver);

    // Visszaállítja a spektrum nagyítását.
    zoom = settings.global.spectrum_zoom;
}

/**
 * A felületen módosított vevőbeállításokat továbbítja a rádió vevőjének.
 * @param suspend Igaz esetén a mintavételezés felfüggesztését kéri az alkalmazáskor.
 * @param settings_changed Jelzi, hogy a beállításcsomag tartalma megváltozott-e.
 */
void ui::apply_settings(bool suspend, bool settings_changed) { apply_settings_to_rx(receiver, settings_to_apply, settings, suspend, settings_changed); }

/**
 * Memóriahelyet választ, nevet kér, majd elmenti az aktuális csatornabeállításokat.
 * @param ok A felhasználó megerősítésének eredménye.
 * @return Igaz, ha a mentési folyamat befejeződött.
 */
bool ui::memory_store(bool &ok) {

    // A forgójeladóval a mentési memóriahelyek között lehet lépkedni.
    const int32_t min = 0;
    const int32_t max = num_chans - 1;
    static int32_t select = 0;
    static char name[17];

    enum e_frequency_state { select_channel, enter_name, delete_channel, save_channel };
    static e_frequency_state state = select_channel;

    if (state == select_channel) {
        control_encoder(select, min, max);
        s_memory_channel memory_channel = get_channel(select);

        display_clear();
        display_print_str("Store");
        display_print_num(" %03i ", select, 1, style_centered);
        display_print_str("\n", 1);
        strip_trailing_space(memory_channel.label, name);
        if (12 * strlen(name) > 128) {
            display_add_xy(0, 4);
            display_print_str(name, 1, style_nowrap | style_centered);
        } else {
            display_print_str(name, 2, style_nowrap | style_centered);
        }
        display_show();

        if (encoder_button.is_pressed() || menu_button.is_pressed()) {
            memcpy(name, memory_channel.label, 16);
            name[16] = 0;
            state = enter_name;
        }

        // A visszalépés megszakítja a mentést.
        if (back_button.is_pressed()) {
            ok = false;
            state = select_channel;
            return true;
        }

    } else if (state == enter_name) {
        // A kiválasztott csatorna nevének szerkesztése.
        bool del = false;
        if (string_entry(name, ok, del)) {
            if (ok) {
                if (del)
                    state = delete_channel;
                else
                    state = save_channel;
            } else {
                state = select_channel;
                return true;
            }
        }
    } else if (state == delete_channel) {
        name[12] = 0xffu;
        name[13] = 0xffu;
        name[14] = 0xffu;
        name[15] = 0xffu;
        state = save_channel;
    } else if (state == save_channel) {
        s_memory_channel memory_channel;
        memory_channel.channel = settings.channel;
        memcpy(memory_channel.label, name, 16);
        memory_store_channel(memory_channel, select, settings, receiver, settings_to_apply);

        ok = true;
        state = select_channel;
        return true;
    }
    return false;
}

/**
 * Memóriahelyet választ, és betölti a kiválasztott csatorna beállításait.
 * Kilépéskor megszakítás esetén visszaállítja a művelet előtti csatornát.
 * @param ok A felhasználó megerősítésének eredménye.
 * @return Igaz, ha a betöltési vagy megszakítási folyamat befejeződött.
 */
bool ui::memory_recall(bool &ok) {
    // A forgójeladóval a memóriahelyek között lehet lépkedni.
    const int32_t min = 0;
    const int32_t max = num_chans - 1;
    static int32_t select = 0;
    static s_channel_settings stored_settings;
    bool load_and_update_display = false;
    enum e_frequency_state { idle, active };
    static e_frequency_state state = idle;
    s_memory_channel memory_channel;

    if (state == idle) {
        // Megőrzi az eredeti csatornát, hogy megszakításkor visszaállíthassa.
        stored_settings = settings.channel;

        // Üres memóriahelyeket átugorva keres érvényes csatornát.
        load_and_update_display = true;
        for (uint16_t i = 0; i < num_chans; i++) {
            memory_channel = get_channel(select);
            if (memory_channel.channel.frequency != 0)
                break;
            select++;
            if (select > max)
                select = min;
        }

        state = active;
    } else if (state == active) {

        int32_t encoder_position = control_encoder(select, min, max);
        load_and_update_display = encoder_position != 0;

        // A forgójeladó irányába haladva átugorja az üres memóriahelyeket.
        for (uint16_t i = 0; i < num_chans; i++) {
            memory_channel = get_channel(select);
            if (memory_channel.channel.frequency != 0)
                break;
            select += encoder_position > 0 ? 1 : -1;
            if (select < min)
                select = max;
            if (select > max)
                select = min;
        }

        // A megerősítés elfogadja a kiválasztott memóriahelyet.
        const bool encoder_confirmed = encoder_button.is_pressed();
        const bool menu_confirmed = menu_button.is_pressed();
        if (encoder_confirmed || menu_confirmed) {
            rotary_confirmation_pending = encoder_confirmed && !menu_confirmed;
            ok = true;
            state = idle;
            return true;
        }

        // A visszalépés visszaállítja a művelet előtti csatornát.
        if (back_button.is_pressed()) {
            // Visszaállítja az eredeti csatornabeállításokat.
            settings.channel = stored_settings;
            apply_settings(false);
            ok = false;
            state = idle;
            return true;
        }
    }

    if (load_and_update_display) {
        // Kompatibilis AM-mód esetén megtartja az eredeti AM-változatot.
        if ((stored_settings.mode == MODE_AM) || (stored_settings.mode == MODE_AMS)) {
            if ((memory_channel.channel.mode == MODE_AM) || (memory_channel.channel.mode == MODE_AMS)) {
                memory_channel.channel.mode = stored_settings.mode;
            }
        }

        // Átmenetileg alkalmazza a betöltött beállításokat a vevőre.
        settings.channel = memory_channel.channel;
        apply_settings(false);

        // Kiírja a kiválasztott memóriahely adatait.
        display_clear();
        display_print_str("Recall");
        display_print_num(" %03i ", select, 1, style_centered);
        const char *mode_ptr = modes[settings.channel.mode];
        display_set_xy(128 - 6 * strlen(mode_ptr) - 8, display_get_y());
        display_print_str(mode_ptr, 1);
        display_print_str("\n", 1);

        char name[17];
        strip_trailing_space(memory_channel.label, name);
        if (12 * strlen(name) > 128) {
            // Hosszú névhez kisebb betűméretet választ.
            display_add_xy(0, 4);
            display_print_str(name, 1, style_nowrap | style_centered);
        } else {
            // Rövid névhez nagyobb betűméretet választ.
            display_print_str(name, 2, style_nowrap | style_centered);
        }

        // Megjeleníti a csatorna frekvenciáját és sávhatárait.
        display_set_xy(0, 27);
        display_print_freq('.', settings.channel.frequency, 2);
        display_print_str("\n", 2);
        display_print_str("from: ", 1);
        display_print_freq(',', settings.channel.min_frequency, 1);
        display_print_str(" Hz\n", 1);
        display_print_str("  To: ", 1);
        display_print_freq(',', settings.channel.max_frequency, 1);
        display_print_str(" Hz\n", 1);
        display_show();
    }

    // Lekéri a vevő jelszintjét a kijelzett teljesítménymérőhöz.
    receiver.access(false);
    int8_t power_dBm = status.signal_strength_dBm;
    receiver.release();
    static float last_power_dBm = FLT_MAX;
    if (abs(power_dBm - last_power_dBm) > 1.0f) {
        // Csak észrevehető jelszintváltozáskor rajzolja újra a műszert.
        draw_vertical_dBm(124, power_dBm, S_to_dBm(settings.global.squelch_threshold));
        display_show();
    }

    return false;
}

/**
 * Végigléptet a mentett csatornákon, és a zajzár alapján megáll a foglaltakon.
 * A forgójeladóval a sebesség és az irány, a menüvel a csatorna beállítása módosítható.
 * @param ok A megnyitott menüben végrehajtott megerősítés eredménye.
 * @return Igaz, ha a pásztázás bezárult vagy a felhasználó megszakította.
 */
bool ui::memory_scan(bool &ok) {
    const int32_t min = 0;
    const int32_t max = num_chans - 1;
    static int32_t select = 0;
    static s_channel_settings stored_settings;
    bool load = false;
    bool update_display = false;
    bool listen = false;
    bool wait = false;
    uint32_t time_since_last_listen = 0;
    enum e_frequency_state { idle, active, menu_active };
    static e_frequency_state state = idle;
    static int32_t scan_speed = 0;
    float power_dBm = 0;

    if (state == idle) {
        // Megőrzi az eredeti csatornát, hogy megszakításkor visszaállíthassa.
        stored_settings = settings.channel;

        // Üres memóriahelyeket átugorva keres érvényes csatornát.
        for (uint16_t i = 0; i < num_chans; i++) {
            if (get_channel(select).channel.frequency != 0)
                break;
            select++;
            if (select > max)
                select = min;
        }

        load = true;
        update_display = true;
        scan_speed = 0;
        state = active;
    } else if (state == active) {

        static float last_power_dBm = FLT_MAX;
        receiver.access(false);
        power_dBm = status.signal_strength_dBm;
        receiver.release();
        update_display = abs(power_dBm - last_power_dBm) > 1.0f;
        listen = (power_dBm >= S_to_dBm(settings.global.squelch_threshold));

        // A zajzár felengedése után még legfeljebb három másodpercig az állomáson marad.
        static uint32_t last_listen_time = 0u;
        if (listen)
            last_listen_time = to_ms_since_boot(get_absolute_time());
        time_since_last_listen = to_ms_since_boot(get_absolute_time()) - last_listen_time;
        wait = time_since_last_listen < 3000u;

        int32_t pos_change = get_encoder_change();
        if (listen || wait) {
            // Vétel közben a forgójeladóval kézzel léptethető a pásztázás iránya.
            if (pos_change > 0) {
                if (scan_speed < 0)
                    scan_speed *= -1;
                last_listen_time = 0u; // Megszünteti a jelvesztés utáni várakozást.
                wait = false;
            }
            if (pos_change < 0) {
                if (scan_speed > 0)
                    scan_speed *= -1;
                last_listen_time = 0u; // Megszünteti a jelvesztés utáni várakozást.
                wait = false;
            }
        } else {
            if (pos_change > 0) {
                if (++scan_speed > 4)
                    scan_speed = 4;
            }
            if (pos_change < 0) {
                if (--scan_speed < -4)
                    scan_speed = -4;
            }
        }

        static uint32_t last_time = 0u;
        uint32_t now_time = to_ms_since_boot(get_absolute_time());
        if ((scan_speed && !(listen || wait) && (now_time - last_time) > (uint32_t)1000 / abs(scan_speed)) || pos_change) {
            int8_t direction = 1;
            if (scan_speed == 0)
                direction = pos_change > 0 ? 1 : -1;
            else
                direction = scan_speed > 0 ? 1 : -1;

            // A kiválasztott irányban átugorja az üres memóriahelyeket.
            for (uint16_t i = 0; i < num_chans; i++) {
                select += direction;
                if (select < min)
                    select = max;
                if (select > max)
                    select = min;
                if (get_channel(select).channel.frequency != 0)
                    break;
            }
            update_display = true;
            load = true;
        }

        // A megerősítő gombbal megnyitja az állomás főmenüjét.
        if (menu_button.is_pressed()) {
            state = menu_active;
        }

        // A visszalépés megszakítja a pásztázást.
        if (back_button.is_pressed()) {
            // Visszaállítja a pásztázás előtti csatornát.
            settings.channel = stored_settings;
            apply_settings(false);
            ok = false;
            state = idle;
            return true;
        }
    } else if (state == menu_active) {
        bool ok = false;
        if (main_menu(ok)) {
            update_display = true;
            load = true;
            scan_speed = 0;
            state = active;
            if (ok) {
                apply_settings(false);
                autosave();
            }
        }
    }

    if (load) {
        s_memory_channel memory_channel = get_channel(select);

        // Átmenetileg alkalmazza a menüben módosított beállításokat a vevőre.
        settings.channel = memory_channel.channel;
        apply_settings(false);
    }

    if (update_display) {
        s_memory_channel memory_channel = get_channel(select);

        // Újrarajzolja a pásztázási képernyőt.
        display_clear();
        display_print_str("Scanner");
        display_print_num(" %03i ", select, 1, style_centered);

        const char *mode_ptr = modes[settings.channel.mode];
        display_set_xy(128 - 6 * strlen(mode_ptr) - 8, display_get_y());
        display_print_str(mode_ptr, 1);

        display_print_str("\n", 1);
        char name[17];
        strip_trailing_space(memory_channel.label, name);
        if (12 * strlen(name) > 128) {
            display_add_xy(0, 4);
            display_print_str(name, 1, style_nowrap);
        } else {
            display_print_str(name, 2, style_nowrap);
        }

        // Megjeleníti a csatorna frekvenciáját és sávhatárait.
        display_set_xy(0, 27);
        display_print_freq('.', settings.channel.frequency, 2);
        display_print_str("\n", 2);

        if (listen) {
            display_set_xy(0, 48);
            display_print_str("Listen", 2);
            display_set_xy(91 - 6, 48);
            display_print_char(CHAR_SPEAKER, 2);
        } else if (wait) {
            display_set_xy(0, 48);
            display_print_str("Listen", 2);
            display_set_xy(91 - 6, 48);
            display_print_char(CHAR_SPEAKER, 2);
            uint32_t width = time_since_last_listen * display_get_x() / 3000u;
            int32_t x = display_get_x() - width;
            oled_graphics_fill_rectangle(&disp, x, display_get_y(), width, 16, 0);
        } else {
            display_set_xy(0, 48);
            display_print_str("Speed", 2);
            display_print_speed(91, display_get_y(), 2, scan_speed);
        }
        draw_vertical_dBm(124, power_dBm, S_to_dBm(settings.global.squelch_threshold));
        display_show();
    }

    return false;
}

/**
 * A pásztázási sebességnek megfelelő lejátszás-, szünet- vagy visszajátszásjelet rajzol.
 * Gyorsabb léptetésnél a nyilak száma jelzi a sebességet.
 * @param x A grafikus jel középpontjának vízszintes koordinátája.
 * @param y A grafikus jel függőleges koordinátája.
 * @param scale A rajz méretezési tényezője.
 * @param speed A pásztázási sebesség előjeles értéke; nulla esetén szünet látható.
 */
void ui::display_print_speed(int16_t x, int16_t y, uint32_t scale, int speed) {
    display_set_xy(x - 3 * scale, y);
    if (speed >= 1) {
        display_print_char(CHAR_PLAY, scale);
        if (speed >= 2) {
            for (int i = 1; i < speed; i++) {
                display_add_xy(-3 * scale, 0);
                display_print_char('>', scale, style_xor);
            }
        }
    }
    if (speed == 0) {
        display_print_char(CHAR_PAUSE, scale);
    }
    if (speed <= -1) {
        if (scale == 1)
            display_add_xy(1, 0); // Az eltérő betűkészlet igazítása.
        display_print_char(CHAR_REVPLAY, scale);
        if (scale == 1)
            display_add_xy(-1, 0); // Az eltérő betűkészlet igazítása.
        if (speed <= -2) {
            for (int i = -1; i > speed; i--) {
                display_add_xy(-9 * scale, 0);
                display_print_char('<', scale, style_xor);
            }
        }
    }
}

/**
 * Végigpásztázza az aktuális sávot, a zajzár alapján megáll az állomásokon.
 * A forgójeladóval módosítható a pásztázási sebesség és irány.
 * @param ok A megnyitott menüben végrehajtott megerősítés eredménye.
 * @return Igaz, ha a pásztázás bezárult vagy a felhasználó megszakította.
 */
bool ui::frequency_scan(bool &ok) {
    bool update_display = false;
    bool listen = false;
    enum e_frequency_state { idle, active, menu_active };
    static e_frequency_state state = idle;
    static int32_t scan_speed = 0;
    float power_dBm = 0;
    bool wait = false;
    uint32_t time_since_last_listen = 0;

    if (state == idle) {
        update_display = true;
        scan_speed = 0;
        state = active;
    } else if (state == active) {

        static float last_power_dBm = FLT_MAX;
        receiver.access(false);
        power_dBm = status.signal_strength_dBm;
        receiver.release();
        update_display = abs(power_dBm - last_power_dBm) > 1.0f;
        listen = (power_dBm >= S_to_dBm(settings.global.squelch_threshold));

        // A zajzár felengedése után még legfeljebb három másodpercig az állomáson marad.
        static uint32_t last_listen_time = 0u;
        if (listen)
            last_listen_time = to_ms_since_boot(get_absolute_time());
        time_since_last_listen = to_ms_since_boot(get_absolute_time()) - last_listen_time;
        wait = time_since_last_listen < 3000u;

        int32_t pos_change = get_encoder_change();
        if (listen) {
            // Vétel közben a forgójeladóval kézzel módosítható a pásztázás iránya.
            if (pos_change > 0) {
                if (scan_speed < 0)
                    scan_speed *= -1;
                last_listen_time = 0u; // Megszünteti a jelvesztés utáni várakozást.
                wait = false;
            }
            if (pos_change < 0) {
                if (scan_speed > 0)
                    scan_speed *= -1;
                last_listen_time = 0u; // Megszünteti a jelvesztés utáni várakozást.
                wait = false;
            }
        } else {
            if (pos_change > 0) {
                if (++scan_speed > 4)
                    scan_speed = 4;
            }
            if (pos_change < 0) {
                if (--scan_speed < -4)
                    scan_speed = -4;
            }
        }

        static uint32_t last_time = 0u;
        uint32_t now_time = to_ms_since_boot(get_absolute_time());
        if ((scan_speed && !(listen || wait) && (now_time - last_time) > (uint32_t)1000 / abs(scan_speed)) || pos_change) {
            int8_t direction = 1;
            if (scan_speed == 0)
                direction = pos_change > 0 ? 1 : -1;
            else
                direction = scan_speed > 0 ? 1 : -1;

            // A frekvenciát a beállított lépésközzel módosítja.
            settings.channel.frequency += direction * step_sizes[settings.channel.step];

            if (settings.channel.frequency > settings.channel.max_frequency)
                settings.channel.frequency = settings.channel.min_frequency;
            if (settings.channel.frequency < settings.channel.min_frequency)
                settings.channel.frequency = settings.channel.max_frequency;

            update_display = true;
            apply_settings(false);
        }

        // A megerősítő gombbal megnyitja az állomás főmenüjét.
        if (menu_button.is_pressed()) {
            state = menu_active;
        }

        // A visszalépés megszakítja a pásztázást.
        if (back_button.is_pressed()) {
            ok = false;
            state = idle;
            return true;
        }
    } else if (state == menu_active) {
        bool ok = false;
        if (main_menu(ok)) {
            update_display = true;
            scan_speed = 0;
            state = active;
            if (ok) {
                apply_settings(false);
                autosave();
            }
        }
    }

    if (update_display) {
        display_clear();
        display_print_str("Scanner");

        const char *p = steps[settings.channel.step];
        uint16_t x_center = (display_get_x() + 120 - 24) / 2;
        display_set_xy(x_center - 6 * strlen(p) / 2, 0);
        display_print_str(p, 1);

        // Megjeleníti a demodulációs módot.
        const char *mode_ptr = modes[settings.channel.mode];
        display_set_xy(120 - 6 * strlen(mode_ptr), display_get_y());
        display_print_str(mode_ptr);
        display_print_str("\n");

        // Megjeleníti az aktuális frekvenciát és sávhatárokat.
        display_print_freq('.', settings.channel.frequency, 2);
        display_print_str("\n", 2);

        display_print_str("From:  ", 1);
        display_print_freq(',', settings.channel.min_frequency, 1);
        display_print_str(" Hz\n", 1);

        display_print_str("  To:  ", 1);
        display_print_freq(',', settings.channel.max_frequency, 1);
        display_print_str(" Hz\n", 1);

        // A vételi állapot vagy a pásztázási sebesség kijelzése.
        if (listen) {
            display_set_xy(0, 48);
            display_print_str("Listen", 2);
            display_set_xy(91 - 6, 48);
            display_print_char(CHAR_SPEAKER, 2);
        } else if (wait) {
            display_set_xy(0, 48);
            display_print_str("Listen", 2);
            display_set_xy(91 - 6, 48);
            display_print_char(CHAR_SPEAKER, 2);
            uint32_t width = time_since_last_listen * display_get_x() / 3000u;
            int32_t x = display_get_x() - width;
            oled_graphics_fill_rectangle(&disp, x, display_get_y(), width, 16, 0);
        } else {
            display_set_xy(0, 48);
            display_print_str("Speed", 2);
            display_print_speed(91, display_get_y(), 2, scan_speed);
        }

        draw_vertical_dBm(124, power_dBm, S_to_dBm(settings.global.squelch_threshold));
        display_show();
    }

    return false;
}

////////////////////////////////////////////////////////////////////////////////
// A memórianév szerkesztése karakterenként.
////////////////////////////////////////////////////////////////////////////////
