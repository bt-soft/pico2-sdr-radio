/**
 * SSTV dekóder.
 * A különböző SSTV-módokhoz tartozó minták képpontokká alakítását végzi.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "cordic.h"
#include "decode_sstv.h"

/**
 * A képen belüli mintasorszámot vízszintes és függőleges koordinátává,
 * valamint színcsatornává alakítja az aktuális SSTV-mód időzítése szerint.
 * @param x A kiszámított képoszlop kimenete.
 * @param y A kiszámított képsor kimenete.
 * @param colour A kiszámított színcsatorna kimenete.
 * @param image_sample A képsor elejétől számított mintapozíció.
 */
void c_sstv_decoder::sample_to_pixel(uint16_t &x, uint16_t &y, uint8_t &colour, int32_t image_sample) {
    // A Martin és Scottie módok G-B-R sorrendjét a belső R-G-B csatornasorrendhez igazítja.
    static const uint8_t colourmap[4] = {1, 2, 0, 4};

    if (decode_mode == martin_m1 || decode_mode == martin_m2) {

        y = image_sample / mean_samples_per_line;
        image_sample -= y * mean_samples_per_line;
        colour = image_sample / modes[decode_mode].samples_per_colour_line;
        image_sample -= colour * modes[decode_mode].samples_per_colour_line;
        colour = colourmap[colour];
        x = image_sample / modes[decode_mode].samples_per_pixel;

    }

    else if (decode_mode == scottie_s1 || decode_mode == scottie_s2) {

        // Scottie módban a szinkron a sor közepén, a kék és a piros csatorna között van.
        // A piros csatorna időtartamát levonva a következő teljes sor kezdetéhez igazít.
        image_sample -= modes[decode_mode].samples_per_colour_line;
        image_sample -= modes[decode_mode].samples_per_hsync;
        if (image_sample < 0) {
            // A 4-es színkód jelzi, hogy a szinkron alatti pozíció nem képpont.
            x = 0;
            y = 0;
            colour = 4;
            return;
        }

        y = image_sample / mean_samples_per_line;
        image_sample -= y * mean_samples_per_line;

        // A vízszintes szinkron a kék és piros csatorna között, nem a sor végén található.
        // A piros csatorna pozíciójának meghatározásához levonja a sor megfelelő részét.
        if (image_sample < 2 * (int32_t)modes[decode_mode].samples_per_colour_line) {
            colour = image_sample / modes[decode_mode].samples_per_colour_line;
            image_sample -= colour * modes[decode_mode].samples_per_colour_line;
        } else {
            image_sample -= 2 * modes[decode_mode].samples_per_colour_line;
            image_sample -= modes[decode_mode].samples_per_hsync;
            colour = 2 + (image_sample / modes[decode_mode].samples_per_colour_line);
        }
        if (image_sample < 0) {
            // A 4-es színkód jelzi, hogy a szinkron alatti pozíció nem képpont.
            x = 0;
            y = 0;
            colour = 4;
            return;
        }

        colour = colourmap[colour]; // A Scottie G-B-R sorrendjét R-G-B sorrendű csatornakóddá alakítja.
        x = image_sample / modes[decode_mode].samples_per_pixel;

    }

    else if (decode_mode == pd_50 || decode_mode == pd_90 || decode_mode == pd_120 || decode_mode == pd_180) {
        static const uint8_t colourmap[5] = {0, 1, 2, 3, 4};

        image_sample -= modes[decode_mode].samples_per_hsync;
        if (image_sample < 0) {
            // A 4-es színkód jelzi, hogy a szinkron alatti pozíció nem képpont.
            x = 0;
            y = 0;
            colour = 4;
            return;
        }
        y = image_sample / mean_samples_per_line;
        image_sample -= y * mean_samples_per_line;
        colour = image_sample / modes[decode_mode].samples_per_colour_line;
        image_sample -= colour * modes[decode_mode].samples_per_colour_line;
        colour = colourmap[colour];
        x = image_sample / modes[decode_mode].samples_per_pixel;
    }

    else if (decode_mode == sc2_120) {

        y = image_sample / mean_samples_per_line;
        image_sample -= y * mean_samples_per_line;

        if (image_sample < (int32_t)modes[decode_mode].samples_per_colour_line) {
            colour = 0;
            x = image_sample / modes[decode_mode].samples_per_pixel;
        } else if (image_sample < 2 * (int32_t)modes[decode_mode].samples_per_colour_line) {
            colour = 1;
            image_sample -= modes[decode_mode].samples_per_colour_line;
            x = image_sample / modes[decode_mode].samples_per_pixel;
        } else if (image_sample < 3 * (int32_t)modes[decode_mode].samples_per_colour_line) {
            colour = 2;
            image_sample -= 2 * modes[decode_mode].samples_per_colour_line;
            x = image_sample / modes[decode_mode].samples_per_pixel;
        } else {
            colour = 4;
            x = 0;
        }

        if (image_sample < 0) {
            // A 4-es színkód jelzi, hogy a szinkron alatti pozíció nem képpont.
            x = 0;
            y = 0;
            colour = 4;
            return;
        }
    }
}

/**
 * A dekódolt hangfrekvencia-mintát a megjeleníthető 0–255 fényességtartományra képezi.
 * @param x A dekódolt frekvenciaminta.
 * @return A képpont fényessége.
 */
uint8_t c_sstv_decoder::frequency_to_brightness(uint16_t x) {
    int16_t brightness = (256 * (x - 1500)) / (2300 - 1500);
    return std::min(std::max(brightness, (int16_t)0), (int16_t)255);
}

/**
 * Megvizsgálja a bájt paritását az adatbitjeinek XOR-összegével.
 * @param x A paritásvizsgálatra adott bájt.
 * @return Igaz, ha a bájt paritása páros.
 */
bool parity_check(uint8_t x) {
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return (~x) & 1;
}

/**
 * Létrehozza a dekódert, kiszámítja az egyes SSTV-módok mintaidőzítéseit,
 * és inicializálja a CORDIC-feldolgozást.
 * @param Fs A bemeneti I/Q-adatból előálló mintavételi frekvencia hertzben.
 */
c_sstv_decoder::c_sstv_decoder(float Fs) {

    m_Fs = Fs;
    static const uint32_t fraction_bits = 8;
    static const uint32_t scale = 1 << fraction_bits;
    m_scale = scale;

    m_auto_slant_correction = true;
    m_timeout = m_Fs * 30;

    // Martin M1: 320 képpont szélességű, 256 soros kép időzítése.
    {
        const uint16_t width = 320;
        const float hsync_pulse_ms = 4.862;
        const float colour_gap_ms = 0.572;
        const float colour_time_ms = 146.342;
        modes[martin_m1].width = width;
        modes[martin_m1].samples_per_line = scale * Fs * ((colour_time_ms * 3) + (colour_gap_ms * 4) + hsync_pulse_ms) / 1000.0;
        modes[martin_m1].samples_per_colour_line = scale * Fs * (colour_time_ms + colour_gap_ms) / 1000.0;
        modes[martin_m1].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[martin_m1].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[martin_m1].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[martin_m1].max_height = 256;
    }

    // Martin M2: 160 képpont szélességű, 256 soros kép időzítése.
    {
        const uint16_t width = 160;
        const float hsync_pulse_ms = 4.862;
        const float colour_gap_ms = 0.572;
        const float colour_time_ms = 73.216;
        modes[martin_m2].width = width;
        modes[martin_m2].samples_per_line = scale * Fs * ((colour_time_ms * 3) + (colour_gap_ms * 4) + hsync_pulse_ms) / 1000.0;
        modes[martin_m2].samples_per_colour_line = scale * Fs * (colour_time_ms + colour_gap_ms) / 1000.0;
        modes[martin_m2].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[martin_m2].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[martin_m2].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[martin_m2].max_height = 256;
    }

    // Scottie S1: 320 képpont szélességű, 256 soros kép időzítése.
    {
        const uint16_t width = 320;
        const float hsync_pulse_ms = 9;
        const float colour_gap_ms = 1.5;
        const float colour_time_ms = 138.240;
        modes[scottie_s1].width = width;
        modes[scottie_s1].samples_per_line = scale * Fs * ((colour_time_ms * 3) + (colour_gap_ms * 3) + hsync_pulse_ms) / 1000.0;
        modes[scottie_s1].samples_per_colour_line = scale * Fs * (colour_time_ms + colour_gap_ms) / 1000.0;
        modes[scottie_s1].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[scottie_s1].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[scottie_s1].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[scottie_s1].max_height = 256;
    }

    // Scottie S2: 160 képpont szélességű, 256 soros kép időzítése.
    {
        const uint16_t width = 160;
        const float hsync_pulse_ms = 9;
        const float colour_gap_ms = 1.5;
        const float colour_time_ms = 88.064;
        modes[scottie_s2].width = width;
        modes[scottie_s2].samples_per_line = scale * Fs * ((colour_time_ms * 3) + (colour_gap_ms * 3) + hsync_pulse_ms) / 1000.0;
        modes[scottie_s2].samples_per_colour_line = scale * Fs * (colour_time_ms + colour_gap_ms) / 1000.0;
        modes[scottie_s2].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[scottie_s2].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[scottie_s2].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[scottie_s2].max_height = 256;
    }

    // PD 50 mód időzítése.
    {
        const uint16_t width = 320;
        const float hsync_pulse_ms = 20;
        const float colour_gap_ms = 2.08;
        const float colour_time_ms = 91.520;
        modes[pd_50].width = width;
        modes[pd_50].samples_per_line = scale * Fs * ((colour_time_ms * 4) + (colour_gap_ms * 1) + hsync_pulse_ms) / 1000.0;
        modes[pd_50].samples_per_colour_line = scale * Fs * (colour_time_ms) / 1000.0;
        modes[pd_50].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[pd_50].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[pd_50].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[pd_50].max_height = 128;
    }

    // PD 90 mód időzítése.
    {
        const uint16_t width = 320;
        const float hsync_pulse_ms = 20;
        const float colour_gap_ms = 2.08;
        const float colour_time_ms = 170.240;
        modes[pd_90].width = width;
        modes[pd_90].samples_per_line = scale * Fs * ((colour_time_ms * 4) + (colour_gap_ms * 1) + hsync_pulse_ms) / 1000.0;
        modes[pd_90].samples_per_colour_line = scale * Fs * (colour_time_ms) / 1000.0;
        modes[pd_90].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[pd_90].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[pd_90].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[pd_90].max_height = 128;
    }

    // PD 120 mód időzítése.
    {
        const uint16_t width = 320; // A 640 képpontos képet 320-ra méretezi a kijelzőhöz.
        const float hsync_pulse_ms = 20;
        const float colour_gap_ms = 2.08;
        const float colour_time_ms = 121.600;
        modes[pd_120].width = width;
        modes[pd_120].samples_per_line = scale * Fs * ((colour_time_ms * 4) + (colour_gap_ms * 1) + hsync_pulse_ms) / 1000.0;
        modes[pd_120].samples_per_colour_line = scale * Fs * (colour_time_ms) / 1000.0;
        modes[pd_120].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[pd_120].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[pd_120].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[pd_120].max_height = 248;
    }

    // PD 180 mód időzítése.
    {
        const uint16_t width = 320; // A 640 képpontos képet 320-ra méretezi a kijelzőhöz.
        const float hsync_pulse_ms = 20;
        const float colour_gap_ms = 2.08;
        const float colour_time_ms = 183.040;
        modes[pd_180].width = width;
        modes[pd_180].samples_per_line = scale * Fs * ((colour_time_ms * 4) + (colour_gap_ms * 1) + hsync_pulse_ms) / 1000.0;
        modes[pd_180].samples_per_colour_line = scale * Fs * (colour_time_ms) / 1000.0;
        modes[pd_180].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[pd_180].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[pd_180].samples_per_hsync = scale * Fs * hsync_pulse_ms / 1000.0;
        modes[pd_180].max_height = 248;
    }

    // Scottie 2 120 mód időzítése.
    {
        const uint16_t width = 320;
        const float hsync_pulse_ms = 5;
        const float colour_gap_ms = 0;
        const float colour_time_ms = 156;
        modes[sc2_120].width = width;
        modes[sc2_120].samples_per_line = scale * Fs * ((colour_time_ms * 3) + hsync_pulse_ms) / 1000.0;
        modes[sc2_120].samples_per_colour_line = scale * Fs * (colour_time_ms) / 1000.0;
        modes[sc2_120].samples_per_colour_gap = scale * Fs * colour_gap_ms / 1000.0;
        modes[sc2_120].samples_per_pixel = scale * Fs * colour_time_ms / (1000.0 * width);
        modes[sc2_120].samples_per_hsync = m_scale * Fs * hsync_pulse_ms / 1000.0;
        modes[sc2_120].max_height = 256;
    }

    cordic_init();
}

/**
 * CORDIC segítségével frekvenciaeltéréssé alakítja az I/Q mintát,
 * simítja a jelet, majd átadja a képszinkronizáló dekódernek.
 * @param sample_i A bemeneti I komponens.
 * @param sample_q A bemeneti Q komponens.
 * @param pixel_y Az elkészült képsor kimenete.
 * @param pixel_x Az elkészült képoszlop kimenete.
 * @param pixel_colour Az elkészült színcsatorna kimenete.
 * @param pixel Az elkészült képpont fényessége.
 * @param smoothed_sample_16 A korlátozott és simított frekvenciaminta kimenete.
 * @return Igaz, ha a bemenet feldolgozásakor új képpont készült.
 */
bool c_sstv_decoder::decode_iq(int16_t sample_i, int16_t sample_q, uint16_t &pixel_y, uint16_t &pixel_x, uint8_t &pixel_colour, uint8_t &pixel,
                               int16_t &smoothed_sample_16) {

    uint16_t magnitude;
    int16_t phase;

    cordic_rectangular_to_polar(sample_i, sample_q, magnitude, phase);
    frequency = last_phase - phase;
    last_phase = phase;

    int16_t sample = (int32_t)frequency * 15000 >> 16;

    static uint32_t smoothed_sample = 0;
    smoothed_sample = ((smoothed_sample << 3) + sample - smoothed_sample) >> 3;
    smoothed_sample_16 = std::min(std::max(smoothed_sample, (uint32_t)1000u), (uint32_t)2500u);

    e_state debug_state;
    return decode(smoothed_sample_16, pixel_y, pixel_x, pixel_colour, pixel, debug_state);
}

/**
 * A frekvenciamintákból szinkront keres, sort dekódol és szükség esetén
 * egy elkészült képpont adatait adja vissza.
 * @param sample Az aktuális dekódolt frekvenciaminta.
 * @param pixel_y Az elkészült képpont sorának kimenete.
 * @param pixel_x Az elkészült képpont oszlopának kimenete.
 * @param pixel_colour Az elkészült képpont színcsatornájának kimenete.
 * @param pixel Az elkészült képpont fényességének kimenete.
 * @param debug_state A dekóder aktuális állapotának kimenete.
 * @return Igaz, ha az adott mintával elkészült egy képpont.
 */
bool c_sstv_decoder::decode(uint16_t sample, uint16_t &pixel_y, uint16_t &pixel_x, uint8_t &pixel_colour, uint8_t &pixel, e_state &debug_state) {

    // A mintákból megkeresi és megerősíti a vízszintes szinkronimpulzusokat.
    bool sync_found = false;
    uint32_t line_length = 0u;
    if (sync_state == detect) {
        if (sample < 1300 && last_sample >= 1300) {
            sync_state = confirm;
            sync_counter = 0;
        }
    } else if (sync_state == confirm) {
        if (sample < 1300) {
            sync_counter++;
        } else if (sync_counter > 0) {
            sync_counter--;
        }

        if (sync_counter == 10) {
            sync_found = true;
            line_length = sample_number - last_hsync_sample;
            last_hsync_sample = sample_number;
            sync_state = detect;
        }
    }

    bool pixel_complete = false;
    switch (state) {

        case detect_sync:

            if (sync_found) {
                uint32_t least_error = UINT32_MAX;
                for (uint8_t mode = 0; mode < num_modes; ++mode) {
                    if (line_length > (99 * modes[mode].samples_per_line) / (100 * m_scale) and
                        line_length < (101 * modes[mode].samples_per_line) / (100 * m_scale)) {
                        mean_samples_per_line = modes[mode].samples_per_line;
                        uint32_t error = abs(((int32_t)(line_length * m_scale)) - (int32_t)modes[mode].samples_per_line);
                        if (error < least_error) {
                            decode_mode = (e_sstv_mode)mode;
                            least_error = error;
                        }
                        confirm_count = 0;
                        state = confirm_sync;
                    }
                }
            }

            break;

        case confirm_sync:

            if (sync_found) {
                if (line_length > (99 * modes[decode_mode].samples_per_line) / (100 * m_scale) and
                    line_length < (101 * modes[decode_mode].samples_per_line) / (100 * m_scale)) {
                    state = decode_line;
                    confirmed_sync_sample = sample_number;
                    pixel_accumulator = 0;
                    pixel_n = 0;
                    last_x = 0;
                    image_sample = 0;
                    sync_timeout = m_timeout;
                } else {
                    confirm_count++;
                    if (confirm_count == 4) {
                        state = detect_sync;
                    }
                }
            }

            break;

        case decode_line: {

            uint16_t x, y;
            uint8_t colour;
            sample_to_pixel(x, y, colour, image_sample);

            if (x != last_x && colour < 4 && pixel_n) {
                // A mintákból átlagolt képpont eredményének kiadása.
                pixel_complete = true;
                pixel = pixel_accumulator / pixel_n;
                pixel_y = y;
                pixel_x = last_x;
                pixel_colour = colour;

                // A következő képpont mintáinak gyűjtése elölről indul.
                pixel_accumulator = 0;
                pixel_n = 0;
                last_x = x;
            }

            // A mód maximális képmagasságának elérésekor befejezi a dekódolást.
            if (y == 256 || y == modes[decode_mode].max_height) {
                state = detect_sync;
                sync_counter = 0;
                break;
            }

            // A sorhossz változásából szükség esetén korrigálja a kép ferdeségét.
            if (sync_found) {
                // Csak a várt sorhosszhoz közeli impulzust fogadja el szinkronként.
                if (line_length > (99 * modes[decode_mode].samples_per_line) / (100 * m_scale) &&
                    line_length < (101 * modes[decode_mode].samples_per_line) / (100 * m_scale)) {
                    sync_timeout = m_timeout; // Minden érvényes szinkron újraindítja az időkorlátot.
                    const uint32_t samples_since_confirmed = sample_number - confirmed_sync_sample;
                    const uint16_t num_lines = round(1.0 * m_scale * samples_since_confirmed / modes[decode_mode].samples_per_line);
                    if (m_auto_slant_correction) {
                        mean_samples_per_line = mean_samples_per_line - (mean_samples_per_line >> 2) + ((m_scale * samples_since_confirmed / num_lines) >> 2);
                    }
                }
            }

            // Hiányzó szinkron esetén az időkorlát lejártakor visszatér a keresőállapotba.
            else {
                sync_timeout--;
                if (!sync_timeout) {
                    state = detect_sync;
                    sync_counter = 0;
                    break;
                }
            }

            // A frekvenciamintát fényességgé alakítja és hozzáadja a képpont átlagához.
            pixel_accumulator += frequency_to_brightness(sample);
            pixel_n++;
            image_sample += m_scale;

            break;
        }
    }

    sample_number++;
    last_sample = sample;
    debug_state = state;
    return pixel_complete;
}

/**
 * Visszaadja az éppen dekódolt SSTV-módot.
 * @return Az aktuálisan felismert vagy feldolgozott mód azonosítója.
 */
e_sstv_mode c_sstv_decoder::get_mode() { return decode_mode; }

/**
 * Hozzáférést ad az SSTV-módok időzítési táblájához.
 * @return A dekóder által tárolt módleírók tömbjének címe.
 */
s_sstv_mode *c_sstv_decoder::get_modes() { return &modes[0]; }
/**
 * Beállítja a szinkronvesztés után engedélyezett keresési időt.
 * @param timeout Az időkorlát egész másodpercben.
 */
void c_sstv_decoder::set_timeout_seconds(uint8_t timeout) { m_timeout = timeout * m_Fs; }

/**
 * Be- vagy kikapcsolja a sorhosszon alapuló automatikus ferdeségkorrekciót.
 * @param enable Igaz esetén a dekóder igazítja a becsült sorhosszt.
 */
void c_sstv_decoder::set_auto_slant_correction(bool enable) { m_auto_slant_correction = enable; }

/**
 * Visszaadja, hogy az automatikus ferdeségkorrekció engedélyezve van-e.
 * @return Az automatikus ferdeségkorrekció engedélyezve van-e.
 */
bool c_sstv_decoder::get_auto_slant_correction() { return m_auto_slant_correction; }