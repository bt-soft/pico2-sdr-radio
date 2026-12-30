/*
MIT License

Copyright (c) 2021 David Schramm

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

/** 
* @file oled_graphics.h
* 
* Vezérlőfüggetlen rajzolóműveletek egy külső képpufferhez.
*/

#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** A külsőleg kezelt, lapokra bontott OLED-képpuffer leírója. */
typedef struct {
    uint8_t width;              /**< A kijelző szélessége képpontban. */
    uint8_t height;             /**< A kijelző magassága képpontban. */
    uint8_t pages;              /**< A nyolc képpont magas lapok száma. */
    uint8_t *buffer;            /**< Az alkalmazás által rendelkezésre bocsátott képpuffer. */
    size_t bufsize;             /**< A képpuffer tényleges mérete bájtban. */
} oled_graphics_t;

/**
 * A képpuffer tartalmát eltolja; a felszabaduló képpontokat törli.
 * @param p Az érvényes képpuffert tartalmazó kijelzőállapot.
 * @param x A vízszintes eltolás képpontban; pozitív értéknél jobbra.
 * @param y A függőleges eltolás képpontban; pozitív értéknél lefelé.
 */
void oled_graphics_scroll_screen(oled_graphics_t *p, int16_t x, int16_t y);


/**
 * A teljes képpuffert feketével vagy fehérrel tölti ki.
 * @param p A kitöltendő képpuffert tartalmazó kijelzőállapot.
 * @param colour Nulla esetén fekete, bármely más értéknél fehér.
 */
void oled_graphics_clear(oled_graphics_t *p, uint8_t colour);

/**
 * Egy képpontot módosít a képpufferben; a kijelzőn kívüli pontokat kihagyja.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x A képpont vízszintes koordinátája.
 * @param y A képpont függőleges koordinátája.
 * @param colour Nulla: fekete, 2: invertálás, más érték: fehér.
 */
void oled_graphics_draw_pixel(oled_graphics_t *p, int32_t x, int32_t y, uint8_t colour);

/**
 * A két végpont közé vonalat rajzol a képpufferben.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x1 A kezdőpont vízszintes koordinátája.
 * @param y1 A kezdőpont függőleges koordinátája.
 * @param x2 A végpont vízszintes koordinátája.
 * @param y2 A végpont függőleges koordinátája.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_draw_line(oled_graphics_t *p, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t colour);

/**
 * Kitöltött téglalapot rajzol a képpufferbe.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x A bal felső sarok vízszintes koordinátája.
 * @param y A bal felső sarok függőleges koordinátája.
 * @param width A kitöltés szélessége képpontban.
 * @param height A kitöltés magassága képpontban.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_fill_rectangle(oled_graphics_t *p, int32_t x, int32_t y, uint32_t width, uint32_t height, uint8_t colour);

/**
 * Négy vonallal téglalapkeretet rajzol a képpufferbe.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x A bal felső sarok vízszintes koordinátája.
 * @param y A bal felső sarok függőleges koordinátája.
 * @param width A keret jobb szélének vízszintes távolsága.
 * @param height A keret alsó szélének függőleges távolsága.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_draw_rectangle(oled_graphics_t *p, int32_t x, int32_t y, uint32_t width, uint32_t height, uint8_t colour);

/**
 * Egy tömörítetlen, egybites BMP kép kijelölt képpontjait a pufferbe rajzolja.
 * @param p A célként használt kijelzőállapot.
 * @param data A teljes, érvényes BMP-fájl bájtjai.
 * @param size A fájl mérete bájtban; a megvalósítás csak a fejléc minimális méretét ellenőrzi.
 * @param x_offset A kép bal szélének vízszintes eltolása.
 * @param y_offset A kép felső szélének függőleges eltolása.
 */
void oled_graphics_bmp_show_image_with_offset(oled_graphics_t *p, const uint8_t *data, const long size, uint32_t x_offset, uint32_t y_offset);

/**
 * Egy tömörítetlen, egybites BMP képet eltolás nélkül a pufferbe rajzol.
 * @param p A célként használt kijelzőállapot.
 * @param data A teljes, érvényes BMP-fájl bájtjai.
 * @param size A fájl mérete bájtban; a megvalósítás csak a fejléc minimális méretét ellenőrzi.
 */
void oled_graphics_bmp_show_image(oled_graphics_t *p, const uint8_t *data, const long size);

/**
 * Egy karaktert rajzol a megadott, kompatibilis bittérképes betűkészlettel.
 * @param p A célként használt kijelzőállapot.
 * @param x A karakter bal szélének vízszintes koordinátája.
 * @param y A karakter felső szélének függőleges koordinátája.
 * @param scale Az eredeti betűméret egész számú szorzója.
 * @param font A fejlécet és a karakterek bitjeit tartalmazó betűkészlet.
 * @param c A kirajzolandó karakter.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_draw_char_with_font(oled_graphics_t *p, int32_t x, int32_t y, uint32_t scale, const uint8_t *font, char c, uint8_t colour);

#ifdef __cplusplus
}

#endif
