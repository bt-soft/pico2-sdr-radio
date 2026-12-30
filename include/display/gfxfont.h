#pragma once

// Az Adafruit_GFX 1.1-es és újabb változatainak betűkészlet-adatszerkezetei.
// Egy betűkészlet használatához be kell illeszteni a megfelelő fejlécet, majd
// át kell adni a GFXfont példány címét a setFont() függvénynek. Nullmutatóval
// visszaállítható a klasszikus, rögzített szélességű bitképes betűkészlet.

#include <cstdint>

/// Egyetlen karakterjelhez tartozó betűkészletadatok.
typedef struct {
    uint16_t bitmapOffset; ///< A karakterjel bitképadatainak eltolása a GFXfont->bitmap tömbben.
    uint8_t width;         ///< A karakterjel bitképének szélessége pixelben.
    uint8_t height;        ///< A karakterjel bitképének magassága pixelben.
    uint8_t xAdvance;      ///< A kurzor vízszintes továbbléptetése a karakter után.
    int8_t xOffset;        ///< A bitkép bal felső sarkának vízszintes eltolása a kurzortól.
    int8_t yOffset;        ///< A bitkép bal felső sarkának függőleges eltolása a kurzortól.
} GFXglyph;

/// A teljes betűkészlethez tartozó adatok.
typedef struct {
    uint8_t *bitmap;  ///< Egymás után tárolt karakterjel-bitképek.
    GFXglyph *glyph;  ///< A karakterjelek leíróinak tömbje.
    uint16_t first;   ///< A támogatott ASCII-karakterek közül az első.
    uint16_t last;    ///< A támogatott ASCII-karakterek közül az utolsó.
    uint8_t yAdvance; ///< A kurzor függőleges továbblépése új sor esetén.
} GFXfont;
