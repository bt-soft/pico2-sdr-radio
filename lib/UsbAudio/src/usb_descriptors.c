/* 
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Ha Thach (tinyusb.org)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

/** @file usb_descriptors.c
 * Az USB-audiót, a CAT-ot és a diagnosztikai portot leíró eszközadatok.
 */
#include "tusb.h"
#include "pico/unique_id.h"

/* Az eltérő interfész-összeállítás külön termékazonosítót kap, mert a
 * számítógép a VID/PID alapján megjegyezheti a korábbi illesztőprogramot.
 * A termékazonosító bitkiosztása:
 *   [MSB]     KÉT CDC | VENDOR | AUDIO | MIDI | HID | MSC | CDC [LSB]
 */
#define _PID_MAP(itf, n)  ( ((CFG_TUD_##itf) != 0) << (n) )
// A két CDC-t tartalmazó új összeállítás az előzőtől külön PID-et kap.
#define USB_PID           (0x4000 | _PID_MAP(CDC, 0) | _PID_MAP(MSC, 1) | _PID_MAP(HID, 2) | \
    _PID_MAP(MIDI, 3) | _PID_MAP(AUDIO, 4) | _PID_MAP(VENDOR, 5) | 0x0040)

//--------------------------------------------------------------------+
// Az USB-eszköz alapleírója
//--------------------------------------------------------------------+
tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,

    // A CDC-interfészek csoportosításához IAD-kompatibilis osztálybeállítás kell.
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor           = 0xCafe,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,

    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,

    .bNumConfigurations = 0x01
};

/**
 * A TinyUSB eszközleíró-kérésére visszaadja az állandó leírót.
 * @return Az USB-eszköz statikus élettartamú leírójának címe.
 */
uint8_t const * tud_descriptor_device_cb(void)
{
  return (uint8_t const *) &desc_device;
}

//--------------------------------------------------------------------+
// Az audiót és a két soros portot összefogó konfiguráció
//--------------------------------------------------------------------+
enum
{
  ITF_NUM_AUDIO_CONTROL = 0,
  ITF_NUM_AUDIO_STREAMING,
  ITF_NUM_CDC,
  ITF_NUM_CDC_DATA,
  ITF_NUM_LOG_CDC,
  ITF_NUM_LOG_CDC_DATA,
  ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN    	(TUD_CONFIG_DESC_LEN + CFG_TUD_AUDIO * TUD_AUDIO_PICORX_DESC_LEN + CFG_TUD_CDC * TUD_CDC_DESC_LEN)

#define EPNUM_AUDIO       0x01
#define EPNUM_CDC_NOTIF   0x83
#define EPNUM_CDC_OUT     0x04
#define EPNUM_CDC_IN      0x84
#define EPNUM_LOG_NOTIF   0x85
#define EPNUM_LOG_OUT     0x06
#define EPNUM_LOG_IN      0x86

uint8_t const desc_configuration[] =
{
    // Konfiguráció: interfészek száma, hossz, tulajdonságok és felvett áram.
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

    // Az audióinterfész és a hozzá tartozó bemeneti végpont.
    TUD_AUDIO_PICORX_DESCRIPTOR(ITF_NUM_AUDIO_CONTROL, 0, CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_TX, CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_TX*8, 0x80 | EPNUM_AUDIO, CFG_TUD_AUDIO_EP_SZ_IN),

    // Első CDC: CAT; második CDC: diagnosztikai napló.
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 5, EPNUM_CDC_NOTIF, 8, EPNUM_CDC_OUT, EPNUM_CDC_IN, 64),
    TUD_CDC_DESCRIPTOR(ITF_NUM_LOG_CDC, 6, EPNUM_LOG_NOTIF, 8, EPNUM_LOG_OUT, EPNUM_LOG_IN, 64)
};

_Static_assert(sizeof(desc_configuration) == CONFIG_TOTAL_LEN, "Hibás USB-leíróhossz");

/**
 * A TinyUSB konfigurációs kérésére visszaadja a kompozit eszközleírót.
 * @param index A kért konfiguráció indexe; itt csak egy konfiguráció van.
 * @return A statikus élettartamú konfigurációs leíró címe.
 */
uint8_t const * tud_descriptor_configuration_cb(uint8_t index)
{
  (void) index;
  return desc_configuration;
}

//--------------------------------------------------------------------+
// Az USB-eszköz szöveges leírói
//--------------------------------------------------------------------+

// A TinyUSB által kért szöveges leírók indexei.
enum {
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
};

// A rögzített szövegek; a sorozatszámot az eszközazonosítóból képezzük.
char const *string_desc_arr[] =
{
        (const char[]){0x09, 0x04}, // 0: támogatott nyelv: angol (0x0409)
        "dawsonjon",                // 1: gyártói szöveg
        "PicoRX",                   // 2: terméknév
        NULL,                       // 3: a sorozatszámot külön állítjuk elő
        "UAC2",                     // 4: audióinterfész
        "CAT",                      // 5: CAT soros interfész
        "Diagnostic Log",           // 6: diagnosztikai soros interfész
};

static uint16_t _desc_str[32 + 1];

/**
 * A lapka egyedi azonosítójából UTF-16-os hexadecimális sorozatszámot készít.
 * @param desc_str1 A karakterek számára biztosított kimeneti tömb.
 * @param max_chars A kimeneti tömb kapacitása 16 bites karakterekben.
 * @return A ténylegesen előállított karakterek száma.
 */
static inline size_t board_usb_get_serial(uint16_t desc_str1[],
                                          size_t max_chars) {
  pico_unique_board_id_t uid;

  pico_get_unique_board_id(&uid);
  size_t uid_len = sizeof(uid);

  if (uid_len > max_chars / 2) {
    uid_len = max_chars / 2;
  }

  for (size_t i = 0; i < uid_len; i++) {
    for (size_t j = 0; j < 2; j++) {
      const char nibble_to_hex[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                      '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
      uint8_t const nibble = (uid.id[i] >> (j * 4)) & 0xf;
      desc_str1[i * 2 + (1 - j)] = nibble_to_hex[nibble];  // UTF-16-LE
    }
  }

  return 2 * uid_len;
}

/**
 * Létrehozza a kért USB-szövegleírót a közös, statikus válaszpufferben.
 * @param index A kért szöveges leíró indexe.
 * @param langid A kért nyelv azonosítója; ez a megvalósítás nem használja.
 * @return A statikus leírótömb címe, ismeretlen indexnél nullmutató.
 */
uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
  (void) langid;
  size_t chr_count;

  switch ( index ) {
    case STRID_LANGID:
      memcpy(&_desc_str[1], string_desc_arr[0], 2);
      chr_count = 1;
      break;

    case STRID_SERIAL:
      chr_count = board_usb_get_serial(_desc_str + 1, 32);
      break;

    default:
      // Az ismeretlen indexeket, köztük a nem támogatott 0xEE indexet is elutasítjuk.
      if ( !(index < sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) ) {
        return NULL;
      }

      const char *str = string_desc_arr[index];

      // A statikus puffer méreténél hosszabb szöveget levágjuk.
      chr_count = strlen(str);
      size_t const max_count = sizeof(_desc_str) / sizeof(_desc_str[0]) - 1; // Egy szó a fejléc.
      if ( chr_count > max_count ) {
        chr_count = max_count;
      }

      // Az ASCII-táblázat karaktereit UTF-16 formára bővítjük.
      for ( size_t i = 0; i < chr_count; i++ ) {
        _desc_str[1 + i] = str[i];
      }
      break;
  }

  // Az első bájt a leíró teljes hossza, a második a szövegleíró típusa.
  _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));

  return _desc_str;
}
