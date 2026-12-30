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

/** @file oled_graphics.c Az OLED képpufferének grafikus műveletei. */
#include <string.h>

#include "oled_graphics.h"

/**
 * Felcseréli a két mutató által hivatkozott koordináta értékét.
 * @param a Az első felcserélendő koordináta címe.
 * @param b A második felcserélendő koordináta címe.
 */
inline static void swap(int32_t *a, int32_t *b) {
    int32_t temporary=*a;
    *a=*b;
    *b=temporary;
}

/**
 * A képpuffer tartalmát eltolja; a felszabaduló képpontokat törli.
 * @param p Az érvényes képpuffert tartalmazó kijelzőállapot.
 * @param x A vízszintes eltolás képpontban; pozitív értéknél jobbra.
 * @param y A függőleges eltolás képpontban; pozitív értéknél lefelé.
 */
void oled_graphics_scroll_screen(oled_graphics_t *p, int16_t x, int16_t y) {
    enum { BITS_PER_PAGE = 8 };
    const int32_t width = p->width;
    const int32_t pages = p->pages;
    const int32_t height = pages * BITS_PER_PAGE;

    if (x <= -width || x >= width || y <= -height || y >= height) {
        memset(p->buffer, 0, (size_t)width * pages);
        return;
    }

    if (x != 0) {
        const int32_t shift = x > 0 ? x : -(int32_t)x;
        for (int32_t page = 0; page < pages; ++page) {
            uint8_t *row = p->buffer + page * width;
            if (x > 0) {
                memmove(row + shift, row, (size_t)(width - shift));
                memset(row, 0, (size_t)shift);
            } else {
                memmove(row, row + shift, (size_t)(width - shift));
                memset(row + width - shift, 0, (size_t)shift);
            }
        }
    }

    if (y != 0) {
        const int32_t shift = y > 0 ? y : -(int32_t)y;
        const int32_t page_shift = shift / BITS_PER_PAGE;
        const int32_t bit_shift = shift % BITS_PER_PAGE;
        const int32_t step = y > 0 ? -1 : 1;
        const int32_t first = y > 0 ? pages - 1 : 0;
        const int32_t end = y > 0 ? -1 : pages;

        // A cél felől haladunk, így a még szükséges forráslapokat nem írjuk felül.
        for (int32_t page = first; page != end; page += step) {
            const int32_t source = page + step * page_shift;
            const int32_t adjacent = source + step;
            for (int32_t column = 0; column < width; ++column) {
                uint8_t value = 0;
                if (source >= 0 && source < pages) {
                    const uint8_t input = p->buffer[source * width + column];
                    value = y > 0 ? input << bit_shift : input >> bit_shift;
                }
                if (bit_shift != 0 && adjacent >= 0 && adjacent < pages) {
                    const uint8_t input = p->buffer[adjacent * width + column];
                    value |= y > 0 ? input >> (BITS_PER_PAGE - bit_shift)
                                   : input << (BITS_PER_PAGE - bit_shift);
                }
                p->buffer[page * width + column] = value;
            }
        }
    }
}

/**
 * A teljes képpuffert feketével vagy fehérrel tölti ki.
 * @param p A kitöltendő képpuffert tartalmazó kijelzőállapot.
 * @param colour Nulla esetén fekete, bármely más értéknél fehér.
 */
void oled_graphics_clear(oled_graphics_t *p, uint8_t colour) {
    memset(p->buffer, 0xff*(colour > 0), p->bufsize);
}

/**
 * Egy képpontot módosít; a kijelzőn kívüli koordinátákat kihagyja.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x A képpont vízszintes koordinátája.
 * @param y A képpont függőleges koordinátája.
 * @param colour Nulla: fekete, 2: invertálás, más érték: fehér.
 */
void oled_graphics_draw_pixel(oled_graphics_t *p, int32_t x, int32_t y, uint8_t colour) {
    if(x>=p->width || y>=p->height) {
        return;
    }
    if(x<0 || y<0) {
        return;
    }

    // Az y felső bitjei választják a lapot, az alsó három bit a képpontot.
    if(colour == 2) {
        p->buffer[x + (p->width)*(y>>3) ] ^= 0x1<<(y&0x07);
    } else if (colour) {
        p->buffer[x + (p->width)*(y>>3) ] |= 0x1<<(y&0x07);
    } else {
        p->buffer[x + (p->width)*(y>>3) ] &= ~(0x1<<(y&0x07));
    }
}

/**
 * A két végpont közé vonalat rajzol a képpufferben.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x1 A kezdőpont vízszintes koordinátája.
 * @param y1 A kezdőpont függőleges koordinátája.
 * @param x2 A végpont vízszintes koordinátája.
 * @param y2 A végpont függőleges koordinátája.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_draw_line(oled_graphics_t *p, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t colour) {
    if(x1>x2) {
        swap(&x1, &x2);
        swap(&y1, &y2);
    }

    if(x1==x2) {
        if(y1>y2) {
            swap(&y1, &y2);
        }
        for(int32_t i=y1; i<=y2; ++i) {
            oled_graphics_draw_pixel(p, x1, i, colour);
        }
        return;
    }

    float m=(float) (y2-y1) / (float) (x2-x1);

    for(int32_t i=x1; i<=x2; ++i) {
        float y=m*(float) (i-x1)+(float) y1;
        oled_graphics_draw_pixel(p, i, (int32_t) y, colour);
    }
}

/**
 * Kitöltött téglalapot rajzol a képpufferbe.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x A bal felső sarok vízszintes koordinátája.
 * @param y A bal felső sarok függőleges koordinátája.
 * @param width A kitöltés szélessége képpontban.
 * @param height A kitöltés magassága képpontban.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_fill_rectangle(oled_graphics_t *p, int32_t x, int32_t y, uint32_t width, uint32_t height, uint8_t colour) {
    for(int32_t i=0; i<width; ++i) {
        for(int32_t j=0; j<height; ++j) {
            oled_graphics_draw_pixel(p, x+i, y+j, colour);
        }
    }
}

/**
 * Négy vonallal téglalapkeretet rajzol a képpufferbe.
 * @param p A rajzoláshoz használt kijelzőállapot.
 * @param x A bal felső sarok vízszintes koordinátája.
 * @param y A bal felső sarok függőleges koordinátája.
 * @param width A keret jobb szélének vízszintes távolsága.
 * @param height A keret alsó szélének függőleges távolsága.
 * @param colour A képpontok színe: 0 fekete, 1 fehér, 2 invertálás.
 */
void oled_graphics_draw_rectangle(oled_graphics_t *p, int32_t x, int32_t y, uint32_t width, uint32_t height, uint8_t colour) {
    oled_graphics_draw_line(p, x, y, x+width, y, colour);
    oled_graphics_draw_line(p, x, y+height, x+width, y+height, colour);
    oled_graphics_draw_line(p, x, y, x, y+height, colour);
    oled_graphics_draw_line(p, x+width, y, x+width, y+height, colour);
}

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
void oled_graphics_draw_char_with_font(oled_graphics_t *p, int32_t x, int32_t y, uint32_t scale, const uint8_t *font, char c, uint8_t colour) {
    if(c<font[3]||c>font[4]) {
        return;
    }

    if (colour == 1) {
        oled_graphics_fill_rectangle(p, x, y, (font[1]+font[2])*scale, font[0]*scale, 0);
    } else if (colour == 0) {
        oled_graphics_fill_rectangle(p, x, y, (font[1]+font[2])*scale, font[0]*scale, 1);
    }

    uint32_t parts_per_line=(font[0]>>3)+((font[0]&7)>0);
    for(uint8_t w=0; w<font[1]; ++w) { // A karakter oszlopai.
        uint32_t pp=(c-font[3])*font[1]*parts_per_line+w*parts_per_line+5;
        for(uint32_t lp=0; lp<parts_per_line; ++lp) {
            uint8_t line=font[pp];

            for(int8_t j=0; j<8; ++j, line>>=1) {
                if(line & 1) {
                    oled_graphics_fill_rectangle(p, x+w*scale, y+((lp<<3)+j)*scale, scale, scale, colour);
                }
            }

            ++pp;
        }
    }
}

/**
 * Egy-, két- vagy négybájtos, kis végű számot olvas a BMP adatfolyamából.
 * @param data Az érvényes BMP-adatok kezdete.
 * @param offset A kiolvasandó mező bájteltolása.
 * @param size A mező mérete: 1, 2 vagy 4 bájt.
 * @return A beolvasott előjel nélküli érték.
 */
static inline uint32_t oled_graphics_bmp_get_val(const uint8_t *data, const size_t offset, uint8_t size) {
    switch(size) {
    case 1:
        return data[offset];
    case 2:
        return data[offset]|(data[offset+1]<<8);
    case 4:
        return data[offset]|(data[offset+1]<<8)|(data[offset+2]<<16)|(data[offset+3]<<24);
    default:
        __builtin_unreachable();
    }
    __builtin_unreachable();
}

/**
 * Egy tömörítetlen, egybites BMP kép kijelölt képpontjait a pufferbe rajzolja.
 * @param p A célként használt kijelzőállapot.
 * @param data A teljes, érvényes BMP-fájl bájtjai.
 * @param size A fájl mérete; csak a fejléc minimális mérete ellenőrzött.
 * @param x_offset A kép bal szélének vízszintes eltolása.
 * @param y_offset A kép felső szélének függőleges eltolása.
 */
void oled_graphics_bmp_show_image_with_offset(oled_graphics_t *p, const uint8_t *data, const long size, uint32_t x_offset, uint32_t y_offset) {
    if(size<54) { // A szokásos BMP-fejléchez legalább 54 bájt szükséges.
        return;
    }

    const uint32_t bfOffBits=oled_graphics_bmp_get_val(data, 10, 4);
    const uint32_t biSize=oled_graphics_bmp_get_val(data, 14, 4);
    const int32_t biWidth=(int32_t) oled_graphics_bmp_get_val(data, 18, 4);
    const int32_t biHeight=(int32_t) oled_graphics_bmp_get_val(data, 22, 4);
    const uint16_t biBitCount=(uint16_t) oled_graphics_bmp_get_val(data, 28, 2);
    const uint32_t biCompression=oled_graphics_bmp_get_val(data, 30, 4);

    if(biBitCount!=1) { // Csak egybites kép támogatott.
        return;
    }

    if(biCompression!=0) { // A tömörített kép nem támogatott.
        return;
    }

    const int table_start=14+biSize;
    uint8_t color_val = 0;

    for(uint8_t i=0; i<2; ++i) {
        if(!((data[table_start+i*4]<<16)|(data[table_start+i*4+1]<<8)|data[table_start+i*4+2])) {
            color_val=i;
            break;
        }
    }

    uint32_t bytes_per_line=(biWidth/8)+(biWidth&7?1:0);
    if(bytes_per_line&3) {
        bytes_per_line=(bytes_per_line^(bytes_per_line&3))+4;
    }

    const uint8_t *img_data=data+bfOffBits;

    int step=biHeight>0?-1:1;
    int border=biHeight>0?-1:biHeight;
    for(uint32_t y=biHeight>0?biHeight-1:0; y!=border; y+=step) {
        for(uint32_t x=0; x<biWidth; ++x) {
            if(((img_data[x>>3]>>(7-(x&7)))&1)==color_val) {
                oled_graphics_draw_pixel(p, x_offset+x, y_offset+y, 1);
            }
        }
        img_data+=bytes_per_line;
    }
}

/**
 * Egy tömörítetlen, egybites BMP képet eltolás nélkül a pufferbe rajzol.
 * @param p A célként használt kijelzőállapot.
 * @param data A teljes, érvényes BMP-fájl bájtjai.
 * @param size A fájl mérete; csak a fejléc minimális mérete ellenőrzött.
 */
void oled_graphics_bmp_show_image(oled_graphics_t *p, const uint8_t *data, const long size) {
    oled_graphics_bmp_show_image_with_offset(p, data, size, 0, 0);
}

