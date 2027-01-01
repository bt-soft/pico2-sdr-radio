/** @file ui_menus.cpp
 * A rádió beállítómenüinek felépítése és működése.
 */
#include <hardware/flash.h>
#include <pico/multicore.h>
#include <pico/util/queue.h>

#include "fft_filter.h"
#include "fonts.h"
#include "settings.h"
#include "ui.h"

#include <algorithm>

/**
 * Megjeleníti és kezeli a hardverhez kapcsolódó beállítások almenüjét.
 * Több főcikluson át megőrzi a menü állapotát, és az egyes kiválasztásokat
 * a megfelelő beállításmódosító felületnek adja át.
 * @param ok Bemenetként a megerősítő gomb állapota, kimenetként a választás eredménye.
 * @return Igaz, ha a felhasználó bezárta az almenüt; egyébként hamis.
 */
bool ui::configuration_menu(bool &ok) {
    enum e_ui_state { select_menu_item, menu_item_active };
    static e_ui_state ui_state = select_menu_item;

    static uint32_t menu_selection = 0;

    // Menüelem kiválasztása.
    if (ui_state == select_menu_item) {
        if (menu_entry("HW Config",
                       "Display\nTimeout#Reverse\nEncoder#Encoder\nResolution#Encoder\nAccel#Swap IQ#Gain Cal#Freq Cal#Flip "
                       "OLED#Display\nContrast#TFT\nSettings#TFT\nColour#TFT\nInvert#Bands#IF Mode#IF\nFrequency#USB\nUpload#Watchdog\nTest#Beep#",
                       &menu_selection, ok)) {
            if (ok) {
                // A megerősítő gomb után a kiválasztott menüpont szerkesztése következik.
                ui_state = menu_item_active;
                return false;
            } else {
                // A visszalépés bezárja az almenüt, és alaphelyzetbe állítja a kijelölést.
                menu_selection = 0;
                ui_state = select_menu_item;
                return true;
            }
        }
    }

    // A kiválasztott menüpont szerkesztése.
    else if (ui_state == menu_item_active) {
        bool done = false;
        bool changed = false;
        const uint8_t menu_items[] = {1, 3, 4, 22, 5, 6, 7, 8, 10, 11, 12, 13, 15, 16, 17, 19, 20, 21};
        switch (menu_items[menu_selection]) {
            case 1:
                done = enumerate_entry("Display\nTimeout", "Never#5s#10s#15s#30s#1 min#2m#4m#", settings.global.display_timeout, ok, changed);
                display_time = time_us_32();
                display_timeout_max = timeout_lookup[settings.global.display_timeout];
                break;

            case 3:
                done = bit_entry("Reverse\nEncoder", "Off#On#", settings.global.reverse_encoder, ok);
                break;

            case 4: {
                static bool value = settings.global.encoder_resolution;
                done = bit_entry("Encoder\nResolution", "Low#High#", value, ok);
                if (done) {
                    if (ok) {
                        settings.global.encoder_resolution = value;
                    } else {
                        value = settings.global.encoder_resolution;
                    }
                }
                break;
            }

            case 22:
                done = bit_entry("Encoder\nAccel", "Off#On#", settings.global.encoder_acceleration, ok);
                break;

            case 5:
                done = bit_entry("Swap IQ", "Off#On#", settings.global.swap_iq, ok);
                break;

            case 6:
                done = number_entry("Gain Cal", "%idB", 1, 100, 1, settings.global.gain_cal, ok, changed);
                break;

            case 7: {
                done = number_entry("Freq Cal", "%ippm", -100, 100, 1, settings.global.ppm, ok, changed);
                receiver.access(false);
                const float tuning_offset_Hz = status.tuning_offset_Hz;
                receiver.release();
                oled_graphics_fill_rectangle(&disp, 0, 64 - 16, 12, 16, 0);
                oled_graphics_fill_rectangle(&disp, 128 - 12, 64 - 16, 12, 16, 0);
                if (tuning_offset_Hz > 0.5)
                    oled_graphics_draw_char_with_font(&disp, 0, 64 - 16, 1, font_16x12, '<', true);
                else if (tuning_offset_Hz < 0.5)
                    oled_graphics_draw_char_with_font(&disp, 128 - 12, 64 - 16, 1, font_16x12, '>', true);
                else {
                    oled_graphics_draw_char_with_font(&disp, 128 - 12, 64 - 16, 1, font_16x12, '=', true);
                    oled_graphics_draw_char_with_font(&disp, 0, 64 - 16, 1, font_16x12, '=', true);
                }
                display_show();
                if (changed)
                    apply_settings(false);
                break;
            }

            case 8:
                done = bit_entry("Flip OLED", "Off#On#", settings.global.flip_oled, ok);
                u8g2_SetFlipMode(&u8g2, settings.global.flip_oled);
                break;

            case 10:
                done = number_entry("Display\nContrast", "%i", 0, 15, 1, settings.global.display_contrast, ok, changed);
                u8g2_SetContrast(&u8g2, 17 * settings.global.display_contrast);
                break;

            case 11:
                done = enumerate_entry("TFT\nSettings", "Off#Rotation 1#Rotation 2#Rotation 3#Rotation 4#Rotation 5#Rotation 6#Rotation 7#Rotation 8#",
                                       settings.global.tft_rotation, ok, changed);
                if (changed)
                    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert,
                                                     settings.global.tft_driver);
                if (done && ok)
                    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert,
                                                     settings.global.tft_driver);
                break;

            case 12:
                done = enumerate_entry("TFT\nColour", "RGB#BGR#", settings.global.tft_colour, ok, changed);
                if (changed)
                    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert,
                                                     settings.global.tft_driver);
                if (done && ok)
                    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert,
                                                     settings.global.tft_driver);
                break;

            case 13:
                done = enumerate_entry("TFT\nInvert", "OFF#ON#", settings.global.tft_invert, ok, changed);
                if (changed)
                    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert,
                                                     settings.global.tft_driver);
                if (done && ok)
                    waterfall_inst.configure_display(settings.global.tft_rotation, settings.global.tft_colour, settings.global.tft_invert,
                                                     settings.global.tft_driver);
                break;

            case 15:
                done = bands_menu(ok);
                break;

            case 16:
                done = enumerate_entry("IF\nMode", "Lower#Upper#Auto upper#", settings.global.if_mode, ok, changed);
                if (changed)
                    apply_settings(false);
                break;

            case 17:
                done = number_entry("IF\nFrequency", "%i", 0, 120, 100, settings.global.if_frequency_hz_over_100, ok, changed);
                if (changed)
                    apply_settings(false);
                break;

            case 19: {
                static uint8_t usb_upload = 0;
                done = enumerate_entry("Ready?", "#No#Yes#", usb_upload, ok, changed);
                if (done && ok) {
                    if (usb_upload == 1) {
                        display_clear();
                        display_print_str("Ready for\nfirmware", 2, style_centered);
                        display_show();
                        reset_usb_boot(0, 0);
                    }
                }
                break;
            }
            case 20: {
                bool test = false;
                done = bit_entry("Watchdog\nTest", "Off#On#", test, ok);
                if (test) {
                    while (1) {
                    }
                }
                break;
            }
            case 21:
                done = bit_entry("Beep", "On#Off#", settings.global.beep_disabled, ok);
                break;
        }
        if (done) {
            ui_state = select_menu_item;
            if (handle_rotary_confirmation(ok)) {
                return false;
            }
            menu_selection = 0;
            return true;
        }
    }
    return false;
}

/**
 * Megjeleníti és kezeli a zajcsökkentés beállításait.
 * @param ok Bemenetként a megerősítő gomb állapota, kimenetként a választás eredménye.
 * @return Igaz, ha a felhasználó bezárta az almenüt; egyébként hamis.
 */
bool ui::noise_menu(bool &ok) {

    enum e_ui_state { select_menu_item, menu_item_active };
    static e_ui_state ui_state = select_menu_item;
    static uint32_t menu_selection = 0;

    // Menüelem kiválasztása.
    if (ui_state == select_menu_item) {
        if (menu_entry("Noise", "Enable#Noise\nEstimation#Noise\nThreshold#", &menu_selection, ok)) {
            if (ok) {
                // A megerősítő gomb után a kiválasztott beállítás szerkesztése következik.
                ui_state = menu_item_active;
                return false;
            } else {
                // A visszalépés bezárja az almenüt, és alaphelyzetbe állítja a kijelölést.
                menu_selection = 0;
                ui_state = select_menu_item;
                return true;
            }
        }
    }

    // A kiválasztott menüpont szerkesztése.
    else if (ui_state == menu_item_active) {
        bool done = false;
        bool changed = false;
        switch (menu_selection) {
            case 0:
                done = bit_entry("Noise\nReduction", "Off#On#", settings.global.enable_noise_reduction, ok);
                break;
            case 1:
                done = enumerate_entry("Noise\nEstimation", "Very Fast#Fast#Medium#Slow#Very Slow#", settings.global.noise_estimation, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 2:
                done = enumerate_entry("Noise\nThreshold", "Adaptive#Low#Normal#High#Very High#", settings.global.noise_threshold, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
        }
        if (done) {
            ui_state = select_menu_item;
            if (handle_rotary_confirmation(ok)) {
                return false;
            }
            menu_selection = 0;
            return true;
        }
    }

    return false;
}

/**
 * Megjeleníti és kezeli a rádió főmenüjét, beleértve a hangolási és vételi
 * beállításokat, valamint a további almenük megnyitását.
 * @param ok Bemenetként a megerősítő gomb állapota, kimenetként a választás eredménye.
 * @return Igaz, ha a főmenü bezárult; egyébként hamis.
 */
bool ui::main_menu(bool &ok) {

    enum e_ui_state { select_menu_item, menu_item_active };
    static e_ui_state ui_state = select_menu_item;
    static uint32_t menu_selection = 0;

    // Menüelem kiválasztása.
    if (ui_state == select_menu_item) {
        if (menu_entry("Menu",
                       "Frequency#Recall#Store#Volume#Mode#AGC#AGC Gain#Bandwidth#Squelch#Squelch\nTimeout#Noise\nReduction#Impulse\nBlanker#Auto "
                       "Notch#De-\nEmphasis#Bass#Treble#IQ\nCorrection#Spectrum#Aux\nDisplay#Band Start#Band Stop#Frequency\nStep#CW Tone\nFrequency#USB "
                       "Stream#HW Config#IQ Test#",
                       &menu_selection, ok)) {
            if (ok) {
                // A megerősítő gomb után a kiválasztott menüpont kezelése következik.
                ui_state = menu_item_active;
                return false;
            } else {
                // A visszalépés bezárja a menüt, és alaphelyzetbe állítja a kijelölést.
                menu_selection = 0;
                ui_state = select_menu_item;
                return true;
            }
        }
    }

    // A kiválasztott menüpont kezelése.
    else if (ui_state == menu_item_active) {
        bool done = false;
        bool changed = false;
        switch (menu_selection) {
            case 0:
                done = frequency_entry("frequency", settings.channel.frequency, ok);
                break;
            case 1:
                done = memory_recall(ok);
                break;
            case 2:
                done = memory_store(ok);
                break;
            case 3:
                done = number_entry("Volume", "%i", 0, 9, 1, settings.global.volume, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 4:
                done = enumerate_entry("Mode", "AM#AM-Sync#LSB#USB#FM#CW#", settings.channel.mode, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 5:
                done = enumerate_entry("AGC", "Fast#Normal#Slow#Very slow#Manual", settings.channel.agc_setting, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 6:
                done = enumerate_entry("AGC Gain", "0dB#6dB#12dB#18dB#24dB#30dB#36dB#42dB#48dB#54dB#60dB#", settings.channel.agc_gain, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 7:
                done = enumerate_entry("Bandwidth", "V Narrow#Narrow#Normal#Wide#Very Wide#", settings.channel.bandwidth, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 8:
                done = enumerate_entry("Squelch", "S0#S1#S2#S3#S4#S5#S6#S7#S8#S9#S9+10dB#S9+20dB#S9+30dB#", settings.global.squelch_threshold, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 9:
                done = enumerate_entry("Squelch\nTimeout", "50ms#100ms#200ms#500ms#1s#2s#3s#5s#", settings.global.squelch_timeout, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 10:
                done = noise_menu(ok);
                break;
            case 11:
                done = enumerate_entry("Impulse\nThreshold", "Off#3.0#2.8#2.6#2.4#2.2#2.0#", settings.global.impulse_threshold, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 12:
                done = bit_entry("Auto Notch", "Off#On#", settings.global.enable_auto_notch, ok);
                break;
            case 13:
                done = enumerate_entry("De-\nemphasis", "Off#50us#75us#", settings.global.deemphasis, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 14:
                done = enumerate_entry("Bass", "Off#+5dB#+10dB#+15dB#+20dB#", settings.global.bass, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 15:
                done = enumerate_entry("Treble", "Off#+5dB#+10dB#+15dB#+20dB#", settings.global.treble, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 16:
                done = bit_entry("IQ\nCorrection", "Off#On#", settings.global.iq_correction, ok);
                break;
            case 17:
                done = spectrum_menu(ok);
                break;
            case 18:
                done = enumerate_entry("Aux\nDisplay", "Waterfall#SSTV#", settings.global.aux_view, ok, changed);
                break;
            case 19:
                done = frequency_entry("Band Start", settings.channel.min_frequency, ok);
                break;
            case 20:
                done = frequency_entry("Band Stop", settings.channel.max_frequency, ok);
                break;
            case 21:
                done = enumerate_entry("Frequency\nStep", "10Hz#50Hz#100Hz#500Hz#1kHz#5kHz#6.25kHz#9kHz#10kHz#12.5kHz#25kHz#50kHz#100kHz#",
                                       settings.channel.step, ok, changed);
                settings.channel.frequency -= settings.channel.frequency % STEP_SIZES[settings.channel.step];
                break;
            case 22:
                done = number_entry("CW Tone\nFrequency", "%iHz", 1, 30, 100, settings.global.cw_sidetone, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
            case 23:
                done = bit_entry("USB\nStream", "Audio#Raw IQ#", settings.global.usb_stream, ok);
                break;
            case 24:
                done = configuration_menu(ok);
                break;
            case 25:
                done = bit_entry("IQ Test", "Off#On#", iq_test_enabled, ok);
                if (done && ok) {
                    receiver.access(true);
                    settings_to_apply.iq_test_enabled = iq_test_enabled;
                    receiver.release();
                }
                break;
        }
        if (done) {
            ui_state = select_menu_item;
            if (handle_rotary_confirmation(ok)) {
                return false;
            }
            menu_selection = 0;
            return true;
        }
    }

    return false;
}

/**
 * Megjeleníti és kezeli a spektrum nagyításának és simításának beállításait.
 * @param ok Bemenetként a megerősítő gomb állapota, kimenetként a választás eredménye.
 * @return Igaz, ha az almenü bezárult; egyébként hamis.
 */
bool ui::spectrum_menu(bool &ok) {

    enum e_ui_state { select_menu_item, menu_item_active };
    static e_ui_state ui_state = select_menu_item;
    static uint32_t menu_selection = 0;

    // Menüelem kiválasztása.
    if (ui_state == select_menu_item) {
        if (menu_entry("Menu", "Spectrum\nZoom#Spectrum\nSmoothing#", &menu_selection, ok)) {
            if (ok) {
                // A megerősítő gomb után a kiválasztott beállítás szerkesztése következik.
                ui_state = menu_item_active;
                return false;
            } else {
                // A visszalépés bezárja az almenüt, és alaphelyzetbe állítja a kijelölést.
                menu_selection = 0;
                ui_state = select_menu_item;
                return true;
            }
        }
    }

    // A kiválasztott menüpont szerkesztése.
    else if (ui_state == menu_item_active) {
        bool done = false;
        bool changed = false;
        switch (menu_selection) {
            case 0:
                done = number_entry("Spectrum\nZoom Level", "%i", 1, 4, 1, settings.global.spectrum_zoom, ok, changed);
                zoom = settings.global.spectrum_zoom;
                break;
            case 1:
                done = number_entry("Spectrum\nSmoothing", "%i", 1, 4, 1, settings.global.spectrum_smoothing, ok, changed);
                if (changed)
                    apply_settings(false);
                break;
        }
        if (done) {
            ui_state = select_menu_item;
            if (handle_rotary_confirmation(ok)) {
                return false;
            }
            menu_selection = 0;
            return true;
        }
    }

    return false;
}

/**
 * Megjeleníti és kezeli a hét sávhatár beállítását.
 * @param ok Bemenetként a megerősítő gomb állapota, kimenetként a választás eredménye.
 * @return Igaz, ha az almenü bezárult; egyébként hamis.
 */
bool ui::bands_menu(bool &ok) {
    enum e_ui_state { select_menu_item, menu_item_active };
    static e_ui_state ui_state = select_menu_item;
    static uint32_t menu_selection = 0;

    // Sáv kiválasztása.
    if (ui_state == select_menu_item) {
        if (menu_entry("Bands", "Band 1#Band 2#Band 3#Band 4#Band 5#Band 6#Band 7#", &menu_selection, ok)) {
            if (ok) {
                // A megerősítő gomb után a kiválasztott sávhatár szerkesztése következik.
                ui_state = menu_item_active;
                return false;
            } else {
                // A visszalépés bezárja az almenüt, és alaphelyzetbe állítja a kijelölést.
                menu_selection = 0;
                ui_state = select_menu_item;
                return true;
            }
        }
    }

    // A kiválasztott sávhatár szerkesztése.
    else if (ui_state == menu_item_active) {
        bool done = false;
        bool changed = false;
        switch (menu_selection) {
            case 0:
                done = number_entry("Band 1 <=", "%ikHz", 0, 255, 125, settings.global.band1, ok, changed);
                break;
            case 1:
                done = number_entry("Band 2 <=", "%ikHz", 0, 255, 125, settings.global.band2, ok, changed);
                break;
            case 2:
                done = number_entry("Band 3 <=", "%ikHz", 0, 255, 125, settings.global.band3, ok, changed);
                break;
            case 3:
                done = number_entry("Band 4 <=", "%ikHz", 0, 255, 125, settings.global.band4, ok, changed);
                break;
            case 4:
                done = number_entry("Band 5 <=", "%ikHz", 0, 255, 125, settings.global.band5, ok, changed);
                break;
            case 5:
                done = number_entry("Band 6 <=", "%ikHz", 0, 255, 125, settings.global.band6, ok, changed);
                break;
            case 6:
                done = number_entry("Band 7 <=", "%ikHz", 0, 255, 125, settings.global.band7, ok, changed);
                break;
        }
        if (done) {
            ui_state = select_menu_item;
            if (handle_rotary_confirmation(ok)) {
                return false;
            }
            menu_selection = 0;
            return true;
        }
    }

    return false;
}

////////////////////////////////////////////////////////////////////////////////
// Az indító animációhoz tartozó kód következik.
////////////////////////////////////////////////////////////////////////////////
