/** @file ui_display.cpp
 * Az OLED képernyőinek, szövegeinek és grafikus elemeinek rajzolása.
 */
#include <float.h>
#include <hardware/flash.h>
#include <math.h>
#include <pico/multicore.h>
#include <pico/util/queue.h>
#include <string.h>

#include "RotaryEncoder.h"
#include "fft_filter.h"
#include "fonts.h"
#include "settings.h"
#include "ui.h"

#include <algorithm>

constexpr uint16_t WATERFALL_WIDTH = 128;

void ui::setup_display() {
    // A rajzolósegédek az U8g2 tulajdonában lévő, fejlécek nélküli puffert használják.
    disp.width = u8g2_GetDisplayWidth(&u8g2);
    disp.height = u8g2_GetDisplayHeight(&u8g2);
    disp.pages = u8g2_GetBufferTileHeight(&u8g2);
    disp.buffer = u8g2_GetBufferPtr(&u8g2);
    disp.bufsize = static_cast<size_t>(disp.width) * disp.pages;
}

void ui::display_clear(bool colour) {
    cursor_x = 0;
    cursor_y = 0;
    oled_graphics_clear(&disp, colour);
}

void ui::display_clear_str(uint32_t scale, bool colour) { oled_graphics_fill_rectangle(&disp, 0, cursor_y, 128, 9 * scale, colour); }

void ui::display_linen(uint8_t line) {
    cursor_y = 9 * (line - 1);
    cursor_x = 0;
}

void ui::display_set_xy(int16_t x, int16_t y) {
    cursor_x = x;
    cursor_y = y;
}

void ui::display_add_xy(int16_t x, int16_t y) {
    cursor_x += x;
    cursor_y += y;
}

uint16_t ui::display_get_x() { return cursor_x; }
uint16_t ui::display_get_y() { return cursor_y; }

void ui::display_draw_separator(uint16_t y, uint32_t scale, bool colour) {
    // Az első vonal minden vastagságnál szükséges.
    oled_graphics_draw_line(&disp, 0, y, 127, y, colour);
    // Két pixel vastagságnál egy második vonal kerül alá.
    if (scale == 2) {
        oled_graphics_draw_line(&disp, 0, y + 1, 127, y + 1, colour);
    }
    // Három pixelnél a középső sor üres marad.
    if (scale == 3) {
        oled_graphics_draw_line(&disp, 0, y + 2, 127, y + 2, colour);
    }
}

void ui::display_print_char(char x, uint32_t scale, uint32_t style) {
    if (!(style & style_nowrap) && (cursor_x > 128 - 6 * (signed)scale)) {
        cursor_x = 0;
        cursor_y += 9 * scale;
    }
    int colour = 1;
    if (style & style_reverse) {
        colour = 0;
    }
    if (style & style_xor) {
        colour = 2;
    }
    if (scale & 0x01) { // Páratlan méretnél a kisebb betűkészletet használjuk.
        oled_graphics_draw_char_with_font(&disp, cursor_x, cursor_y, scale, font_8x5, x, colour);
    } else { // Páros méretnél a nagyobb betűkészletet használjuk.
        oled_graphics_draw_char_with_font(&disp, cursor_x, cursor_y, scale / 2, font_16x12, x, colour);
    }
    cursor_x += (6 * scale);
}

int ui::strchr_idx(const char str[], uint8_t c) {
    for (unsigned int i = 0; i < strlen(str); i++) {
        if (str[i] == c) {
            return i;
        }
    }
    return -1;
}

void ui::display_print_str(const char str[], uint32_t scale, uint32_t style) {
    int16_t box_x1 = INT16_MAX;
    int16_t box_y1 = INT16_MAX;
    int16_t box_x2 = INT16_MIN;
    int16_t box_y2 = INT16_MIN;

    bool colour = !(style & style_reverse);
    int next_ln;
    unsigned int length;

    // Az igazításhoz csak az aktuális sor hosszát vesszük figyelembe.
    next_ln = strchr_idx(str, '\n');
    length = (next_ln < 0) ? strlen(str) : (unsigned)next_ln;

    if (style & style_centered) {
        cursor_x = (128 - 6 * scale * length) / 2;
    }
    if (style & style_right) {
        cursor_x = (128 - 6 * scale * length);
    }

    for (size_t i = 0; i < strlen(str); i++) {
        if (str[i] == '\a') {
            colour = !colour;
            continue;
        }
        if (str[i] == '\n') {
            next_ln = strchr_idx(&str[i + 1], '\n');
            length = (next_ln < 0) ? strlen(str) - (i + 1) : (unsigned)next_ln;

            if (style & style_centered) {
                cursor_x = (128 - 6 * scale * length) / 2;
            } else if (style & style_right) {
                cursor_x = (128 - 6 * scale * length);
            } else {
                cursor_x = 0;
            }
            cursor_y += 9 * scale;
            continue;
        }
        if (!(style & style_nowrap) && (cursor_x > 128 - 6 * (signed)scale)) {
            cursor_x = 0;
            cursor_y += 9 * scale;
        }
        if (scale & 0x01) { // Páratlan méretnél a kisebb betűkészletet használjuk.
            oled_graphics_draw_char_with_font(&disp, cursor_x, cursor_y, scale, font_8x5, str[i], colour);
        } else { // Páros méretnél a nagyobb betűkészletet használjuk.
            oled_graphics_draw_char_with_font(&disp, cursor_x, cursor_y, scale / 2, font_16x12, str[i], colour);
        }
        if (style & style_bordered) {
            if (cursor_x < box_x1) {
                box_x1 = cursor_x;
            }
            if (cursor_y < box_y1) {
                box_y1 = cursor_y;
            }
            if ((signed)(cursor_x + 5 * scale) > box_x2) {
                box_x2 = (cursor_x + 5 * scale);
            }
            if ((signed)(cursor_y + 8 * scale) > box_y2) {
                box_y2 = (cursor_y + 8 * scale);
            }
        }
        cursor_x += 6 * scale;
    }
    if (style & style_bordered) {
        // A szöveg körüli három vonal színe váltakozik.
        oled_graphics_draw_rectangle(&disp, box_x1 - 1, box_y1 - 1, box_x2 - box_x1 + 1, box_y2 - box_y1 + 1, 1 - colour);
        oled_graphics_draw_rectangle(&disp, box_x1 - 2, box_y1 - 2, box_x2 - box_x1 + 3, box_y2 - box_y1 + 3, colour);
        oled_graphics_draw_rectangle(&disp, box_x1 - 3, box_y1 - 3, box_x2 - box_x1 + 5, box_y2 - box_y1 + 5, 1 - colour);
    }
}

void ui::display_print_num(const char format[], int16_t num, uint32_t scale, uint32_t style) {
    char buff[16];
    snprintf(buff, 16, format, num);
    display_print_str(buff, scale, style);
}

void ui::display_print_freq(char separator, uint32_t frequency, uint32_t scale, uint32_t style) {
    char buff[16];
    const int32_t MHz = frequency / 1000000;
    frequency %= 1000000;
    const int32_t kHz = frequency / 1000;
    frequency %= 1000;
    const int32_t Hz = frequency;
    snprintf(buff, 16, "%2ld%c%03ld%c%03ld", MHz, separator, kHz, separator, Hz);
    display_print_str(buff, scale, style);
}

void ui::display_draw_icon(uint8_t x, uint8_t y, uint8_t w, uint8_t h, const uint16_t pixels[]) {
    for (uint8_t yy = 0; yy < h; ++yy) {
        for (uint8_t xx = 0; xx < w; ++xx) {
            oled_graphics_draw_pixel(&disp, x + h - xx - 1, y + yy, (pixels[yy] >> xx) & 1);
        }
    }
}

void ui::display_draw_volume(uint8_t v, uint8_t x) {
    const uint16_t mute_icon[15] = {0x0, 0xa, 0x1a, 0x38, 0x78, 0x6f8, 0x6f8, 0x6f8, 0x7f8, 0x6f8, 0x478, 0x838, 0x1018, 0x8, 0x0};
    const uint8_t scaled_volume = (v + 5) * 12 / 9;
    if (v == 0) {
        display_draw_icon(x, 0, 16, 15, mute_icon);
    } else {
        for (uint8_t i = 0; i < 16; i++) {
            uint8_t h = i * 12 / 16;
            if (scaled_volume >= i) {
                u8g2_DrawVLine(&u8g2, x + i, 13 - h, h);
            }
        }
    }
}

void ui::display_show() {
    if (display_updates_deferred) {
        display_update_pending = true;
        return;
    }

// Hibakereséshez a képpuffer soros kimenetre is kiíratható.
#if 0
  const uint16_t w = u8g2_GetDisplayWidth(&u8g2);
  const uint16_t h = u8g2_GetDisplayHeight(&u8g2);
  const uint16_t p = u8g2_GetBufferTileHeight(&u8g2);

  for (size_t j = 0; j < h / p; j++)
  {
    for (size_t i = 0; i < w; i++)
    {
      printf("%02x,", *(u8g2.tile_buf_ptr + i + j * (w)));
    }
    printf("\n");
  }
  printf("\n");
#endif

    u8g2_SendBuffer(&u8g2);
}

////////////////////////////////////////////////////////////////////////////////
// Eredeti frekvencia- és állapotképernyő
////////////////////////////////////////////////////////////////////////////////
void ui::renderpage_original(rx_status &status, rx &receiver) {

    receiver.access(false);
    const float power_dBm = status.signal_strength_dBm;
    receiver.release();

    const uint8_t buffer_size = 21;
    char buff[buffer_size];
    display_clear();

    // Frekvencia
    uint32_t remainder, MHz, kHz, Hz;
    MHz = settings.channel.frequency / 1000000u;
    remainder = settings.channel.frequency % 1000000u;
    kHz = remainder / 1000u;
    remainder = remainder % 1000u;
    Hz = remainder;

    u8g2_SetFont(&u8g2, font_seg_big);
    snprintf(buff, buffer_size, "%2lu", MHz);
    u8g2_DrawStr(&u8g2, 0, 42, buff);
    snprintf(buff, buffer_size, "%03lu", kHz);
    u8g2_DrawStr(&u8g2, 39, 42, buff);
    u8g2_DrawBox(&u8g2, 35, 39, 3, 3);
    u8g2_SetFont(&u8g2, font_seg_mid);
    snprintf(buff, buffer_size, "%03lu", Hz);
    u8g2_DrawStr(&u8g2, 94, 31, buff);
    u8g2_DrawBox(&u8g2, 90, 29, 3, 3);

    // Üzemmód
    const uint8_t text_height = 14u;
    u8g2_SetFont(&u8g2, u8g2_font_9x15_tf);
    u8g2_DrawStr(&u8g2, 0, text_height, modes[settings.channel.mode]);
    uint16_t x = u8g2_GetStrWidth(&u8g2, modes[0]) + 2;

    // Hangerő
    display_draw_volume(settings.global.volume, x);

    // Jelszint
    snprintf(buff, buffer_size, "% 4ddBm", (int)power_dBm);
    uint16_t w = u8g2_GetStrWidth(&u8g2, buff);
    u8g2_DrawStr(&u8g2, 127 - w, text_height, buff);

    // Hangolási lépésköz
    u8g2_SetFont(&u8g2, u8g2_font_7x14_tf);
    w = u8g2_GetStrWidth(&u8g2, STEPS[settings.channel.step]);
    u8g2_DrawStr(&u8g2, 127 - w, 42, STEPS[settings.channel.step]);

    int8_t power_s = dBm_to_S(power_dBm);
    const uint16_t seg_w = 8;
    const uint16_t seg_h = 12;
    const uint16_t seg_y = 47;
    const uint16_t seg_x = 3;

    u8g2_SetDrawColor(&u8g2, 1);
    u8g2_DrawRFrame(&u8g2, seg_x, seg_y, (seg_w + 1) * 13 + 4, seg_h + 5, 2);
    for (int8_t i = 0; i < 13; i++) {
        u8g2_SetDrawColor(&u8g2, 0);
        u8g2_DrawRBox(&u8g2, i * (seg_w + 1) - 1 + seg_x + 2, seg_y + 2, seg_w + 2, seg_h + 2, 2);
        u8g2_SetDrawColor(&u8g2, 1);

        if (i < power_s) {
            u8g2_DrawRBox(&u8g2, i * (seg_w + 1) + seg_x + 2, seg_y + 2, seg_w, seg_h, 2);
        }
    }
    u8g2_DrawVLine(&u8g2, settings.global.squelch_threshold * (seg_w + 1) + seg_x + 2, seg_y, seg_h + 4);

    const char smeter[13][6] = {"S0", "S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8", "S9", "+10", "+20", "+30"};
    u8g2_SetFont(&u8g2, u8g2_font_9x15_tf);
    w = u8g2_GetStrWidth(&u8g2, smeter[power_s]);
    u8g2_SetDrawColor(&u8g2, 0);
    u8g2_DrawRBox(&u8g2, (128 - (w + 4)) / 2, 48, w + 4, 14, 2);
    u8g2_SetDrawColor(&u8g2, 1);
    u8g2_DrawStr(&u8g2, (128 - w) / 2, 60, smeter[power_s]);

    display_show();
}

void ui::renderpage_oscilloscope(rx_status &status, rx &receiver) {
    display_clear();
    for (uint8_t i = 0; i < 127; i++) {
        u8g2_DrawLine(&u8g2, i, audio[i], i + 1, audio[i + 1]);
        u8g2_DrawLine(&u8g2, i, audio[i] + 1, i + 1, audio[i + 1] + 1);
        u8g2_DrawLine(&u8g2, i, audio[i] - 1, i + 1, audio[i + 1] - 1);
    }
    u8g2_SetDrawColor(&u8g2, 0);
    u8g2_DrawBox(&u8g2, 0, 0, 128, 8);
    u8g2_SetDrawColor(&u8g2, 1);
    draw_slim_status(0, status, receiver);
    display_show();
}

////////////////////////////////////////////////////////////////////////////////
// Nagyított spektrumnézet
////////////////////////////////////////////////////////////////////////////////
void ui::renderpage_bigspectrum(rx_status &status, rx &receiver) {
    display_clear();
    draw_slim_status(0, status, receiver);
    draw_h_tick_marks(8);
    draw_spectrum(13, 63);
    display_show();
}

////////////////////////////////////////////////////////////////////////////////
// Kombinált spektrum- és vízesésnézet
////////////////////////////////////////////////////////////////////////////////
void ui::renderpage_combinedspectrum(bool view_changed, rx_status &status, rx &receiver) {
    if (view_changed) {
        display_clear();
    }
    oled_graphics_fill_rectangle(&disp, 0, 0, 128, 48, 0);
    draw_waterfall(48);
    draw_slim_status(0, status, receiver);
    draw_h_tick_marks(8);
    draw_spectrum(13, 47);
    display_show();
}

////////////////////////////////////////////////////////////////////////////////
// Nagyított vízesésnézet
////////////////////////////////////////////////////////////////////////////////
void ui::renderpage_waterfall(bool view_changed, rx_status &status, rx &receiver) {
    if (view_changed) {
        display_clear();
    }
    oled_graphics_fill_rectangle(&disp, 0, 0, 128, 13, 0);
    draw_waterfall(13);
    draw_h_tick_marks(8);
    draw_slim_status(0, status, receiver);
    display_show();
}

////////////////////////////////////////////////////////////////////////////////
// Diagnosztikai állapotképernyő
////////////////////////////////////////////////////////////////////////////////
void ui::renderpage_status(rx_status &status, rx &receiver) {
    receiver.access(false);
    const float temp_voltage = 3.3f * (status.temp / 65535.0f);
    const float temp = 27.0f - (temp_voltage - 0.706f) / 0.001721f;
    const float block_time = (float)adc_block_size / (float)adc_sample_rate;
    const float busy_time = ((float)status.busy_time * 1e-6f);
    const uint8_t usb_buf_level = status.usb_buf_level;
    const float tuning_offset_Hz = status.tuning_offset_Hz;
    receiver.release();

    display_clear();
    draw_slim_status(0, status, receiver);

    u8g2_SetDrawColor(&u8g2, 1);
    u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
    u8g2_DrawHLine(&u8g2, 0, 8, 128);

    const uint8_t buffer_size = 23;
    char buff[buffer_size];

    // Akkumulátorállapot
    uint16_t y = 8;
    y += 10;
    snprintf(buff, buffer_size, "Battery    : N/A");
    u8g2_DrawStr(&u8g2, 0, y, buff);

    // A lapka hőmérséklete
    y += 10;
    snprintf(buff, buffer_size, "CPU Temp   : %2.0f%cC", temp, '\xb0');
    u8g2_DrawStr(&u8g2, 0, y, buff);

    // Processzorterhelés
    y += 10;
    snprintf(buff, buffer_size, "CPU Load   : %3.0f%%", (100.0f * busy_time) / block_time);
    u8g2_DrawStr(&u8g2, 0, y, buff);

    // USB-puffer telítettsége
    y += 10;
    snprintf(buff, buffer_size, "USB Buff   : %3d%%", usb_buf_level);
    u8g2_DrawStr(&u8g2, 0, y, buff);

    // Hangolási frekvenciaeltérés
    y += 10;
    snprintf(buff, buffer_size, "Freq offset: %4.0fHz", tuning_offset_Hz);
    u8g2_DrawStr(&u8g2, 0, y, buff);

    display_show();
}

void ui::renderpage_fun(bool view_updated, rx_status &status, rx &receiver) {
    static int degrees = 0;
    static int xm, ym;

    if (degrees == 0) {
        xm = rand() % 10 + 1;
        ym = rand() % 10;
    }
    display_clear();
    oled_graphics_bmp_show_image(&disp, crystal, sizeof(crystal));
    oled_graphics_scroll_screen(&disp, 40 * cos(xm * M_PI * degrees / 180), 20 * sin(ym * M_PI * degrees / 180));
    if ((degrees += 3) >= 360) {
        degrees = 0;
    }
    display_show();
}

// Keskeny, nyolcpixeles állapotsor.
void ui::draw_slim_status(uint16_t y, rx_status &status, rx &receiver) {
    receiver.access(false);
    const float power_dBm = status.signal_strength_dBm;
    receiver.release();

    display_set_xy(0, y);
    display_print_freq(',', settings.channel.frequency, 1);
    display_add_xy(4, 0);

    // Üzemmód
    display_print_str(modes[settings.channel.mode], 1);

    // Jelszint dBm-ben
    display_print_num("% 4ddBm", (int)power_dBm, 1, style_right);
}

// Függőleges jelszintjelző.
void ui::draw_vertical_dBm(uint16_t x, float power_dBm, float squelch) {
    int bar_len = dBm_to_63px(power_dBm);
    int sq = dBm_to_63px(squelch);
    oled_graphics_fill_rectangle(&disp, x, 0, 3, 63, 0);
    oled_graphics_fill_rectangle(&disp, x, 63 - bar_len, 3, bar_len + 1, 1);
    oled_graphics_draw_line(&disp, x, 63 - sq, x + 3, 63 - sq, 2);
}

int ui::dBm_to_S(float power_dBm) {
    int power_s = floorf((power_dBm - S0) / 6.0f);
    if (power_dBm >= S9) {
        power_s = floorf((power_dBm - S9) / 10.0f) + 9;
    }
    if (power_s < 0) {
        power_s = 0;
    }
    if (power_s > 12) {
        power_s = 12;
    }
    return (power_s);
}

float ui::S_to_dBm(int S) {
    float dBm = 0;
    if (S <= 9) {
        dBm = S0 + 6.0f * S;
    } else {
        dBm = S9_10 + (S - 10) * 10.f;
    }
    return (dBm);
}

int32_t ui::dBm_to_63px(float power_dBm) {
    int32_t power = floorf((power_dBm - S0));
    power = power * 63 / (S9_10 + 20 - S0);
    if (power < 0) {
        power = 0;
    }
    if (power > 63) {
        power = 63;
    }
    return (power);
}

void ui::draw_h_tick_marks(uint16_t startY) {
    // A skála alapszintje és osztásai.
    oled_graphics_draw_line(&disp, 0, startY + 2, 127, startY + 2, 1);

    oled_graphics_draw_line(&disp, 0, startY, 0, startY + 4, 1);
    oled_graphics_draw_line(&disp, 64, startY, 64, startY + 4, 1);
    oled_graphics_draw_line(&disp, 127, startY, 127, startY + 4, 1);

    oled_graphics_draw_line(&disp, 32, startY + 1, 32, startY + 3, 1);
    oled_graphics_draw_line(&disp, 96, startY + 1, 96, startY + 3, 1);
}

////////////////////////////////////////////////////////////////////////////////
// Analóg műszer rajzolása.
////////////////////////////////////////////////////////////////////////////////
// Pozitív magasságnál köríves, negatívnál egyenes skála készül.
void ui::draw_analogmeter(uint16_t startx, uint16_t starty, uint16_t width, int16_t height, float needle_pct, int numticks, const char *legend,
                          const char labels[][5]) {

#define TICK_LEN 3

    int segment_h = height;
    int segment_w2 = width / 2;
    // A köríves skála geometriája.
    float radius;
    float halfdeg_range;
    float deg_min, deg_max, deg_range;

    if (numticks < 0) {
        panic("A műszerosztások száma nem lehet negatív");
    }
    if (height == 0) {
        return;
    }

    if (height > 0) { // Köríves skála.
        if (height <= segment_w2) {
            radius = (pow(segment_w2, 2) / segment_h + segment_h) / 2;
            halfdeg_range = asinf(segment_w2 / radius) * 180.0 / M_PI;
            deg_min = (90 - halfdeg_range);
            deg_max = (90 + halfdeg_range);
            deg_range = (deg_max - deg_min);
        } else { // (height > segment_w2)
            radius = segment_w2;
            halfdeg_range = acosf((segment_h - radius) / radius) * 180.0 / M_PI;
            deg_min = (-90 + halfdeg_range);
            deg_max = (270 - halfdeg_range);
            deg_range = (deg_max - deg_min);
        }

        // Skálaív.
        for (int degrees = deg_min; degrees <= deg_max; degrees++) {
            oled_graphics_draw_pixel(&disp, (startx + width / 2) + radius * cos(M_PI * degrees / 180), (starty + radius) - radius * sin(M_PI * degrees / 180),
                                     1);
            oled_graphics_draw_pixel(&disp, (startx + width / 2) + (1 + radius) * cos(M_PI * degrees / 180),
                                     (starty + radius) - (1 + radius) * sin(M_PI * degrees / 180), 1);
        }

        // Osztások és feliratok.
        if (numticks) {
            for (int i = 0; i < numticks; i++) {
                const float degrees = numticks > 1 ? deg_max - deg_range * i / (numticks - 1) : deg_max;
                for (int8_t l = -TICK_LEN; l <= +TICK_LEN; l++) {
                    oled_graphics_draw_pixel(&disp, (startx + width / 2) + (radius + l) * cos(M_PI * degrees / 180),
                                             (starty + radius) - (radius + l) * sin(M_PI * degrees / 180), 1);
                }
                if ((labels) && (strlen(labels[i]))) {
                    display_set_xy((startx + width / 2) + (radius + 6) * cos(M_PI * degrees / 180) - 2 * strlen(labels[i]),
                                   (starty + radius) - (radius + 6) * sin(M_PI * degrees / 180) - 8);
                    display_print_str(labels[i]);
                }
            }
        }

        // A skála középső felirata.
        if (legend && *legend) {
            if (height == width) { // Teljes kör.
                display_set_xy(startx + width / 2 - 12 * strlen(legend) / 2, starty + segment_h / 2 - 8);
            } else {
                display_set_xy(startx + width / 2 - 12 * strlen(legend) / 2, starty + segment_h - 8);
            }
            display_print_str(legend, 2);
        }

        // Mutató.
        float degrees = needle_pct * deg_range / 100.0;
        degrees = deg_max - degrees;
        if (degrees < deg_min) {
            degrees = deg_min;
        }
        if (degrees > deg_max) {
            degrees = deg_max;
        }
        // A látható részt pixelenként rajzoljuk; a kijelző 64 pixel magas.
        int startr = 0;
        if (starty + radius > 64) {
            startr = starty + radius - 64;
        }
        for (int r = startr; r < radius; r++) {
            oled_graphics_draw_pixel(&disp, (startx + width / 2) + r * cos(M_PI * degrees / 180), (starty + radius) - r * sin(M_PI * degrees / 180), 1);
        }
    } else { // Egyenes skálájú műszer.
        height *= -1;
        // A skála vonala.
        oled_graphics_draw_line(&disp, startx, starty + height / 2 - 1, startx + width, starty + height / 2 - 1, 1);
        oled_graphics_draw_line(&disp, startx, starty + height / 2, startx + width, starty + height / 2, 1);

        // Osztások és feliratok.
        if (numticks) {
            for (int i = 0; i < numticks; i++) {
                int x = startx + (numticks > 1 ? i * width / (numticks - 1) : 0);
                oled_graphics_draw_line(&disp, x, starty + (height / 2) - TICK_LEN - 1, x, starty + (height / 2) + TICK_LEN, 1);
                if ((labels) && strlen(labels[i])) {
                    display_set_xy(x - (3 * strlen(labels[i]) - 1), starty + (height / 2) - TICK_LEN - 10);
                    display_print_str(labels[i]);
                }
            }
        }

        // Mutató.
        int x = startx + width * needle_pct / 100;
        oled_graphics_draw_line(&disp, x, starty, x, starty + height, 1);

        // Skálafelirat.
        if (legend && *legend) {
            display_set_xy(startx + width / 2 - 6 * strlen(legend) / 2, starty + (height / 2) + TICK_LEN + 3);
            display_print_str(legend, 1);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
// S-mérős állapotképernyő
////////////////////////////////////////////////////////////////////////////////
void ui::renderpage_smeter(bool view_changed, rx_status &status, rx &receiver) {

#define NUM_DBM 3
    static int dBm_ptr = 0;
    static float dBm_avg[NUM_DBM] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};

    receiver.access(false);
    const float power_dBm = status.signal_strength_dBm;
    receiver.release();

    dBm_avg[dBm_ptr++] = power_dBm;
    if (dBm_ptr >= NUM_DBM) {
        dBm_ptr = 0;
    }

    float avg_power_dBm = 0.0;
    for (uint8_t i = 0; i < NUM_DBM; i++) {
        avg_power_dBm += dBm_avg[i];
    }
    avg_power_dBm /= NUM_DBM;

    display_clear();

    draw_slim_status(0, status, receiver);
    // A mutató bal széle -127 dBm; a teljes kitérés 84 dB.
    uint16_t percent = (avg_power_dBm + 127) * 100 / 84;

    const char labels[13][5] = {"", "1", "", "3", "", "5", "", "7", "", "9", "", "+12", ""};

    // Köríves műszer.
    draw_analogmeter(9, 33, 110, 15, percent, 13, "S", labels);

    oled_graphics_draw_rectangle(&disp, 0, 9, 127, 54, 1);

    display_show();
}

////////////////////////////////////////////////////////////////////////////////
// Spektrum rajzolása a megadott függőleges tartományban
////////////////////////////////////////////////////////////////////////////////
void ui::draw_spectrum(uint16_t startY, uint16_t endY) {

    const uint8_t max_height = (endY - startY - 2);
    const uint8_t scale = 256 / max_height;
    int16_t y = 0;

    for (uint16_t x = 0; x < 128; x++) {
        y = spectrum[x * 2] / scale;
        oled_graphics_draw_line(&disp, x, endY - y, x, endY, 1);
    }

    for (int16_t y = 0; y < max_height; ++y) {
        if (y == ((uint16_t)4 * dB10 / scale)) {
            for (uint8_t x = 0; x < 128; x += 4) {
                oled_graphics_draw_line(&disp, x, endY - y, x + 1, endY - y, 2);
            }
        }
    }
}

void ui::draw_waterfall(uint16_t starty) {
    static int8_t tmp_line[WATERFALL_WIDTH];
    static int8_t curr_line[WATERFALL_WIDTH];

    // Az új sornak lefelé görgetéssel készítünk helyet.
    oled_graphics_scroll_screen(&disp, 0, 1);
    int16_t err = 0;

    for (uint16_t x = 0; x < WATERFALL_WIDTH; x++) {
        int16_t y = spectrum[2 * x] >> 2; // Átskálázás nyolcról hat bitre.
        curr_line[x] = y + tmp_line[x];
        tmp_line[x] = 0;
    }

    for (uint16_t x = 0; x < WATERFALL_WIDTH; x++) {
        // Egyszerű Floyd–Steinberg-hibaszórás.
        if (curr_line[x] > 32) {
            oled_graphics_draw_pixel(&disp, x, starty, 1);
            err = curr_line[x] - 64;
        } else {
            oled_graphics_draw_pixel(&disp, x, starty, 0);
            err = curr_line[x] - 0;
        }

        if (x < (WATERFALL_WIDTH - 1)) {
            curr_line[x + 1] += 7 * err / 16;
            tmp_line[x + 1] += err / 16;
        }
        tmp_line[x] += 5 * err / 16;
        if (x > 0) {
            tmp_line[x - 1] += 3 * err / 16;
        }
    }
}
