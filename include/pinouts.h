#pragma once

#include <Arduino.h>
#include <stdint.h>

/**
 * @file pinouts.h
 * @brief A Pico 2 firmware GPIO-kiosztása a KiCad rajz szerint.
 *
 * Az értékek RP2350 GPIO-számok, nem a Pico modul fizikai lábszámai.
 * Az ILI9488 TFT és a touch közös SPI-buszt használ;
 * Az I2C-buszon a rádió Si5351 frekvenciaszintetizátora és az SH1106 OLED kijelző osztozik.
 */

// Az ILI9488 TFT és touchpanel: közös SPI-busz (hardveres SPI0 vezérléssel), külön vezérlőjelekkel.
constexpr uint8_t PIN_TFT_BACKLIGHT = 0; // TFT-LED
constexpr uint8_t PIN_DC = 1;            // TFT-DC
constexpr uint8_t PIN_SCK = 2;           // TFT-SCK
constexpr uint8_t PIN_MOSI = 3;          // TFT-SDI
constexpr uint8_t PIN_MISO = 4;          // TFT-T-SDO – az érintővezérlő kimenete
constexpr uint8_t PIN_TFT_RESET = 5;     // TFT-RST
constexpr uint8_t PIN_CS = 6;            // TFT-CS
constexpr uint8_t PIN_TOUCH_CS = 7;      // TFT-T-CS

// Az SH1106 OLED kijelző és a Si5351 közös I2C-busza.
constexpr uint8_t PIN_DISPLAY_SDA = 8; // I2C-SDA
constexpr uint8_t PIN_DISPLAY_SCL = 9; // I2C-SCL
constexpr uint8_t PIN_I2C_RESET = 10;  // I2C-RESET; jelenleg nincs rákötött periféria.

// I²C periféria címek
// A Pico I²C-függvénye 7 bites címet használ, így mindkettő 7 bites I2C-cím:
constexpr uint8_t I2C_ADDRESS_SI5351 = 0x60; // Si5351 frekvenciaszintetizátor
constexpr uint8_t I2C_ADDRESS_SH1106 = 0x3C; // SH1106 OLED-kijelző (a panelen 0x78-ként van szitázva)

// A három digitális sávválasztó kimenet.
constexpr uint8_t PIN_BAND_0 = 11; // BAND-0
constexpr uint8_t PIN_BAND_1 = 12; // BAND-1
constexpr uint8_t PIN_BAND_2 = 13; // BAND-2

// Kezelőszervek: előre, vissza, valamint az inkrementális jeladó.
constexpr uint8_t PIN_BACK = 14;         // BTN_BACK
constexpr uint8_t PIN_MENU = 15;         // BTN_FWD
constexpr uint8_t PIN_AUDIO = 16;        // SPEAKER, PWM 0A
constexpr uint8_t PIN_BUZZER = 18;       // BUZZER, PWM 1A
constexpr uint8_t PIN_AB = 19;           // ROT_DT; az enkóder A bemenete
constexpr uint8_t PIN_B = 20;            // ROT_CLK; az enkóder B bemenete
constexpr uint8_t PIN_ENCODER_PUSH = 21; // ROT_SW

// A vevő I és Q ágának ADC-bemenetei, valamint a Pico 2 beépített LED-je.
constexpr uint8_t PIN_ADC_I = 26; // RX-I, ADC0
constexpr uint8_t PIN_ADC_Q = 27; // RX-Q, ADC1

static_assert(((PIN_AUDIO >> 1) & 0x07) != ((PIN_BUZZER >> 1) & 0x07), "A hangszórónak és a buzzernek külön PWM-szeletet kell használnia.");

// PICO Beépített LED
constexpr uint8_t PIN_LED_MODULE = LED_BUILTIN; // A Pico 2 beépített LED-je
