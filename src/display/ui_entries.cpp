/** @file ui_entries.cpp
 * A menü-, szám-, frekvencia- és szövegbevitel állapotgépei.
 */
#include <hardware/flash.h>
#include <pico/multicore.h>
#include <pico/util/queue.h>
#include <string.h>

#include "RotaryEncoder.h"
#include "fft_filter.h"
#include "fonts.h"
#include "settings.h"
#include "ui.h"

/**
 * Elfogadja a szerkesztett értéket, és megkülönbözteti a rotary gombját a menügombtól.
 * @param ok A megerősítés eredménye.
 * @return Igaz, ha valamelyik megerősítő gombot megnyomták.
 */
bool ui::confirm_entry(bool &ok) {
    const bool menu_confirmed = menu_button.is_pressed();
    const bool encoder_confirmed = encoder_button.is_pressed();
    if (!menu_confirmed && !encoder_confirmed) {
        return false;
    }

    rotary_confirmation_pending = encoder_confirmed && !menu_confirmed;
    ok = true;
    return true;
}

/**
 * Lekérdezi és törli a rotary gombos értékelfogadás jelzőjét.
 * @return Igaz, ha a rotary gombja fogadta el az értéket.
 */
bool ui::consume_rotary_confirmation() {
    const bool confirmed = rotary_confirmation_pending;
    rotary_confirmation_pending = false;
    return confirmed;
}

/**
 * Rotary-gombos megerősítéskor alkalmazza és elmenti az elfogadott értéket.
 * @param accepted Igaz, ha az értéket elfogadták, nem pedig megszakították.
 * @return Igaz, ha a rotary gombjával történt megerősítés.
 */
bool ui::handle_rotary_confirmation(bool accepted) {
    if (!consume_rotary_confirmation()) {
        return false;
    }

    if (accepted) {
        apply_settings(false);
        autosave();
    }
    return true;
}

/**
 * Kirajzolja a # jellel elválasztott lehetőségek közül a kiválasztott elemet.
 * Két rövid opciónál egymás mellett jeleníti meg őket.
 * @param options A # jellel elválasztott feliratok nullával lezárt szövege.
 * @param option A kijelölt lehetőség nullaalapú indexe.
 */
void ui::print_enum_option(const char options[], uint8_t option) {
    const uint8_t MAX_OPTS = 32;
    char *splits[MAX_OPTS];
    int num_splits;
    char *new_options;

    new_options = (char *)malloc(strlen(options) + 1);
    strcpy(new_options, options);

    splits[0] = strtok(new_options, "#");
    for (num_splits = 1; num_splits < MAX_OPTS; num_splits++) {
        splits[num_splits] = strtok(NULL, "#");
        if (!splits[num_splits])
            break;
    }

    if ((num_splits == 2) && (strlen(splits[0]) + strlen(splits[1])) * 12 < 128) {
        display_print_str(splits[0], 2, (option == 0) ? style_reverse : 0);
        display_print_str(" ");
        display_print_str(splits[1], 2, style_right | ((option == 1) ? style_reverse : 0));
    } else {
        // Érvénytelen index esetén az első lehetőséget választja.
        if (option > num_splits)
            option = 0;
        display_print_str(splits[option], 2, style_centered);
    }
}

/**
 * Logikai értéket szerkeszt a felsorolásos beviteli felület felhasználásával.
 * @param title A szerkesztő címe.
 * @param options A hamis és igaz állapot felirata, # jellel elválasztva.
 * @param value A szerkesztett logikai érték.
 * @param ok A felhasználói megerősítés vagy visszalépés eredménye.
 * @return Igaz, ha a szerkesztés befejeződött.
 */
bool ui::bit_entry(const char title[], const char options[], bool &value, bool &ok) {
    bool changed = false;
    uint8_t input = (uint8_t)value;
    bool done = enumerate_entry(title, options, input, ok, changed);
    value = input;
    return done;
}

/**
 * Egy menüpont-lista kijelölését és megerősítését kezeli.
 * @param title A menü címe.
 * @param options A # jellel elválasztott menüpontok.
 * @param value A kijelölt menüpont indexe; megerősítéskor ez frissül.
 * @param ok A felhasználói megerősítés kimenete.
 * @return Igaz, ha a választás megerősítéssel vagy visszalépéssel lezárult.
 */
bool ui::menu_entry(const char title[], const char options[], uint32_t *value, bool &ok) {
    enum e_state { idle, active };
    static e_state state = idle;
    static int32_t select = 0;
    bool draw_display = false;

    if (state == idle) {
        draw_display = true;
        select = *value;
        state = active;
    } else if (state == active) {
        uint32_t max = 0;
        for (size_t i = 0; i < strlen(options); i++) {
            if (options[i] == '#')
                max++;
        }
        // A záró # hiánya esetén is beleszámítja az utolsó menüpontot.
        if (options[strlen(options) - 1] != '#')
            max++;
        if (max > 0)
            max--;

        draw_display = control_encoder(select, 0, max) != 0;

        // A megerősítő gomb elfogadja a kijelölt menüpontot.
        if (menu_button.is_pressed() || encoder_button.is_pressed()) {
            *value = select;
            ok = true;
            state = idle;
            return true;
        }

        // A visszalépés megerősítés nélkül zárja le a választást.
        if (back_button.is_pressed()) {
            ok = false;
            state = idle;
            return true;
        }
    }

    if (draw_display) {
        display_clear();
        display_print_str(title, 2, style_centered);
        display_draw_separator(18, 3);
        display_linen(4);
        print_enum_option(options, select);
        display_show();
    }

    return false;
}

/**
 * Egy felsorolt beállításérték szerkesztését kezeli, és visszalépéskor visszaállítja.
 * @param title A szerkesztő címe.
 * @param options A # jellel elválasztott értékfeliratok.
 * @param value A szerkesztett érték indexe.
 * @param ok A megerősítés vagy visszalépés eredménye.
 * @param changed Igazra áll, ha a forgójeladó megváltoztatta az értéket.
 * @return Igaz, ha a szerkesztés befejeződött.
 */
bool ui::enumerate_entry(const char title[], const char options[], uint8_t &value, bool &ok, bool &changed) {
    enum e_state { idle, active };
    static e_state state = idle;
    static uint32_t original_value = 0;
    bool draw_display = false;

    if (state == idle) {
        draw_display = true;
        original_value = value;
        state = active;
    } else if (state == active) {
        uint32_t max = 0;
        for (size_t i = 0; i < strlen(options); i++) {
            if (options[i] == '#')
                max++;
        }
        // A záró # hiánya esetén is beleszámítja az utolsó lehetőséget.
        if (options[strlen(options) - 1] != '#')
            max++;
        if (max > 0)
            max--;

        int32_t encoder_position = value;
        draw_display = changed = control_encoder(encoder_position, 0, max) != 0;
        value = encoder_position;

        // A megerősítő gomb elfogadja a kijelölt értéket.
        if (confirm_entry(ok)) {
            state = idle;
            return true;
        }

        // A visszalépés visszaállítja az eredeti értéket.
        if (back_button.is_pressed()) {
            value = original_value;
            changed = true;
            ok = false;
            state = idle;
            return true;
        }
    }

    if (draw_display) {
        display_clear();
        display_print_str(title, 2, style_centered);
        display_draw_separator(40, 1);
        display_linen(6);
        print_enum_option(options, value);
        display_show();
    }

    return false;
}

/**
 * Előjel nélküli 8 bites változóhoz továbbítja a számbevitelt a 32 bites kezelőnek.
 * @param title A szerkesztő címe.
 * @param format A kijelzett szám printf-szintaxisú formátuma.
 * @param min A megengedett legkisebb szerkesztési érték.
 * @param max A megengedett legnagyobb szerkesztési érték.
 * @param multiple A kijelzés előtt alkalmazott szorzó.
 * @param value A szerkesztett érték.
 * @param ok A felhasználói megerősítés vagy visszalépés eredménye.
 * @param changed Igazra áll, ha az érték megváltozott.
 * @return Igaz, ha a szerkesztés befejeződött.
 */
bool ui::number_entry(const char title[], const char format[], int16_t min, int16_t max, int16_t multiple, uint8_t &value, bool &ok, bool &changed) {
    int32_t extended_value = value;
    bool return_value = number_entry(title, format, min, max, multiple, extended_value, ok, changed);
    value = (uint8_t)extended_value;
    return return_value;
}
/**
 * Előjeles 8 bites változóhoz továbbítja a számbevitelt a 32 bites kezelőnek.
 * @param title A szerkesztő címe.
 * @param format A kijelzett szám printf-szintaxisú formátuma.
 * @param min A megengedett legkisebb szerkesztési érték.
 * @param max A megengedett legnagyobb szerkesztési érték.
 * @param multiple A kijelzés előtt alkalmazott szorzó.
 * @param value A szerkesztett érték.
 * @param ok A felhasználói megerősítés vagy visszalépés eredménye.
 * @param changed Igazra áll, ha az érték megváltozott.
 * @return Igaz, ha a szerkesztés befejeződött.
 */
bool ui::number_entry(const char title[], const char format[], int16_t min, int16_t max, int16_t multiple, int8_t &value, bool &ok, bool &changed) {
    int32_t extended_value = value;
    bool return_value = number_entry(title, format, min, max, multiple, extended_value, ok, changed);
    value = (int8_t)extended_value;
    return return_value;
}
/**
 * A forgójeladóval határok közé szorított 32 bites számértéket szerkeszt.
 * @param title A szerkesztő címe.
 * @param format A kijelzett szám printf-szintaxisú formátuma.
 * @param min A megengedett legkisebb érték.
 * @param max A megengedett legnagyobb érték.
 * @param multiple A kijelzés előtt alkalmazott szorzó.
 * @param value A szerkesztett érték.
 * @param ok A felhasználói megerősítés vagy visszalépés eredménye.
 * @param changed Igazra áll, ha a forgójeladó megváltoztatta az értéket.
 * @return Igaz, ha a szerkesztés befejeződött.
 */
bool ui::number_entry(const char title[], const char format[], int16_t min, int16_t max, int16_t multiple, int32_t &value, bool &ok, bool &changed) {
    enum e_state { idle, active };
    static e_state state = idle;
    static int32_t old_value = 0;
    bool draw_display = false;

    if (state == idle) {
        draw_display = true;
        old_value = value;
        state = active;
    } else if (state == active) {
        int32_t encoder = value;
        draw_display = changed = control_encoder(encoder, min, max) != 0;
        value = encoder;

        // A megerősítő gomb elfogadja az új értéket.
        if (confirm_entry(ok)) {
            state = idle;
            return true;
        }

        // A visszalépés visszaállítja a szerkesztés előtti értéket.
        if (back_button.is_pressed()) {
            value = old_value;
            changed = true;
            ok = false;
            state = idle;
            return true;
        }
    }

    if (draw_display) {
        display_clear();
        display_print_str(title, 2, style_centered);
        display_draw_separator(40, 1);
        display_linen(6);
        display_print_num(format, value * multiple, 2, style_centered);
        display_show();
    }

    return false;
}

/**
 * Karakterenként szerkeszti a memóriahely nevét; a felhasználó menthet,
 * üríthet, törlést kérhet vagy megszakíthatja a szerkesztést.
 * @param string A módosítható, nullával lezárt memórianév-puffer.
 * @param ok A megerősítés vagy kilépés eredménye.
 * @param del Igazra áll, ha a felhasználó a memóriahely törlését kérte.
 * @return Igaz, ha a szerkesztési művelet befejeződött.
 */
int ui::string_entry(char string[], bool &ok, bool &del) {

    static int32_t position = 0;
    del = false;

    enum e_state { idle, select_position, select_char };
    static e_state state = idle;
    int32_t encoder_position = 0;
    bool draw_display = false;
    const char letters[] = " abcdefghijklmnopqrstuvwxyz 0129356789 ABCDEFGHIJKLMNOPQRSTUVWXYZ 0129456789";
    static int32_t val;

    if (state == idle) {
        draw_display = true;
        state = select_position;
    } else if (state == select_position) {
        // A forgójeladóval a karakterpozíciók és a műveletgombok között lép.
        encoder_position = control_encoder(position, 0, 19);
        if (encoder_position)
            draw_display = true;

        const bool menu_confirmed = menu_button.is_pressed();
        const bool encoder_confirmed = encoder_button.is_pressed();
        if (menu_confirmed || encoder_confirmed) {
            if (encoder_confirmed && !menu_confirmed && (position == 16 || position == 18 || position == 19)) {
                rotary_confirmation_pending = true;
            }
            if (position == 16) // A név elfogadása.
            {
                ok = true;
                state = idle;
                return true;
            } else if (position == 17) // A név kiürítése.
            {
                memset(string, ' ', strlen(string));
                position = 0;
            } else if (position == 18) // A memóriahely törlésének kérése.
            {
                del = true;
                ok = true;
                state = idle;
                return true;
            } else if (position == 19) // Kilépés a mentés nélkül.
            {
                ok = false;
                state = idle;
                return true;
            } else {
                val = strchr(letters, string[position]) - letters;
                state = select_char;
            }
        }

        if (back_button.is_pressed()) {
            ok = false;
            state = idle;
            return true;
        }
    } else if (state == select_char) {
        // A kiválasztott karakter módosítása.
        encoder_position = control_encoder(val, 0, 75);
        if (encoder_position)
            draw_display = true;
        string[position] = letters[val];
        if (menu_button.is_pressed() || encoder_button.is_pressed()) {
            state = select_position;
        }
    }

    if (draw_display) {
        display_set_xy(0, 9);
        display_clear_str(2, false);

        // Meghatározza a görgetett nézet kezdő karakterét.
        const uint8_t screen_width = 10;
        const uint8_t buffer_width = 16;
        uint8_t start = 0;
        if (position < screen_width)
            start = 0;
        else if (position < buffer_width)
            start = position - (screen_width - 1);
        else
            start = (encoder_position > 0) ? (buffer_width - screen_width) : 0;

        // Kirajzolja a memóriahely nevét, a kijelölt karaktert kiemelve.
        for (int i = start; i < 16; i++) {
            if (state == select_position && (i == position)) {
                display_print_char(string[i], 2, style_nowrap | style_reverse);
            } else {
                display_print_char(string[i], 2, style_nowrap);
            }
        }

        // A görgetés helyzetét jelző sáv kirajzolása.
        const uint8_t yp = 25;
        const uint8_t len = screen_width * 128 / buffer_width;
        oled_graphics_draw_line(&disp, 0, yp + 1, 127, yp + 1, false);
        oled_graphics_draw_line(&disp, start * 8, yp + 1, len + start * 8, yp + 1, true);
        oled_graphics_draw_line(&disp, 0, yp, 0, yp + 2, true);
        oled_graphics_draw_line(&disp, 127, yp, 127, yp + 2, true);

        display_draw_separator(40, 1);
        display_linen(6);
        display_clear_str(2, false);
        if (position >= 16) {
            display_set_xy(0, display_get_y());
            display_print_str(">", 2, style_reverse);
            display_print_str("<", 2, style_reverse | style_right);
            print_enum_option("OK#CLEAR#DELETE#EXIT#", position - 16);
        }
        display_set_xy(0, display_get_y());

        display_show();
    }
    return false;
}

/**
 * A frekvenciát számjegyenként szerkeszti, majd elfogadáskor visszaírja a változóba.
 * @param title A szerkesztő címe.
 * @param which_setting A módosítható frekvencia hertzben.
 * @param ok A felhasználói megerősítés vagy visszalépés eredménye.
 * @return Igaz, ha a szerkesztés befejeződött.
 */
bool ui::frequency_entry(const char title[], uint32_t &which_setting, bool &ok) {

    static int32_t digit = 0;
    static int32_t digits[8];
    enum e_frequency_state { idle, digit_select, digit_change };
    static e_frequency_state state = idle;

    if (state == idle) {
        // A frekvenciát külön szerkeszthető decimális számjegyekre bontja.
        uint32_t frequency = which_setting;
        uint32_t digit_val = 10000000;
        for (uint8_t i = 0; i < 8; i++) {
            digits[i] = frequency / digit_val;
            frequency %= digit_val;
            digit_val /= 10;
        }
        state = digit_select;
    }

    else if (state == digit_select) {
        // A kijelölt számjegy pozícióját lépteti.
        control_encoder(digit, 0, 9);

        const bool menu_confirmed = menu_button.is_pressed();
        const bool encoder_confirmed = encoder_button.is_pressed();
        if (menu_confirmed || encoder_confirmed) {
            if (digit == 8) // A frekvencia elfogadása.
            {
                rotary_confirmation_pending = encoder_confirmed && !menu_confirmed;

                // A számjegyekből újra egész hertzértéket állít össze.
                uint32_t digit_val = 10000000;
                which_setting = 0;
                for (uint8_t i = 0; i < 8; i++) {
                    which_setting += (digits[i] * digit_val);
                    digit_val /= 10;
                }

                if ((settings.channel.frequency > settings.channel.max_frequency) || (settings.channel.frequency < settings.channel.max_frequency)) {
                    settings.channel.min_frequency = 0;
                    settings.channel.max_frequency = 30000000;
                }

                state = idle;
                ok = true;
                return true;
            }

            // A mentés nélküli kilépés választása.
            else if (digit == 9) {
                rotary_confirmation_pending = encoder_confirmed && !menu_confirmed;
                state = idle;
                ok = false;
                return true;
            }

            else {
                state = digit_change;
            }
        }

        if (back_button.is_pressed()) {
            state = idle;
            ok = false;
            return true;
        }

    } else if (state == digit_change) {
        // A kijelölt számjegy értékét módosítja.
        control_encoder(digits[digit], 0, 9);

        if (menu_button.is_pressed() || encoder_button.is_pressed()) {
            state = digit_select;
        }
    }

    // Kirajzolja a frekvenciaszerkesztőt és az aktuális kijelölést.
    display_clear();
    display_print_str(title, 1);
    display_set_xy(4, 9);
    for (uint8_t i = 0; i < 8; i++) {
        if (state == digit_select && (i == digit)) {
            display_print_char(digits[i] + '0', 2, style_reverse);
        } else {
            display_print_char(digits[i] + '0', 2);
        }
        if (i == 1 || i == 4)
            display_print_char('.', 2);
    }
    display_draw_separator(40, 1);
    display_linen(6);
    print_enum_option(" OK #EXIT#", digit - 8);
    display_show();

    return false;
}
