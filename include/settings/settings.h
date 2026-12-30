#pragma once

#include "rx.h"

// A frekvencialépések és a lépésekhez tartozó szöveges megjelenítés.
const uint32_t step_sizes[13] = {10, 50, 100, 500, 1000, 5000, 6250, 9000, 10000, 12500, 25000, 50000, 100000};
const char steps[13][8] = {"10Hz", "50Hz", "100Hz", "500Hz", "1kHz", "5kHz", "6.25kHz", "9kHz", "10kHz", "12.5kHz", "25kHz", "50kHz", "100kHz"};

const uint8_t autosave_chan_size = 32;
const uint8_t memory_chan_size = 16;
const uint16_t num_chans = 512;

enum e_mode {
    MODE_AM = 0,
    MODE_AMS = 1,
    MODE_LSB = 2,
    MODE_USB = 3,
    MODE_FM = 4,
    MODE_CW = 5,
};

/** A frekvenciacsatornához tartozó hangolási és vételi beállítások.
 *
 * Ez a struktúra tartalmazza a csatorna frekvenciáját, a maximális és minimális frekvenciát,
 * a demodulációs módot, az AGC-beállításokat, a hangolási lépést és a sávszélességet.
 */
struct s_channel_settings {
    uint32_t frequency;
    uint32_t max_frequency;
    uint32_t min_frequency;
    uint8_t mode;
    uint8_t agc_setting;
    uint8_t agc_gain;
    uint8_t step;
    uint8_t bandwidth;
};

/** A csatornáktól független kezelőfelületi és vevőbeállítások. */
struct s_global_settings {
    uint8_t volume;
    uint8_t cw_sidetone;
    uint8_t squelch_threshold;
    uint8_t squelch_timeout;
    uint8_t spectrum_zoom;
    uint8_t deemphasis;
    uint8_t regmode;
    uint8_t display_timeout;
    uint8_t display_contrast;
    uint8_t tft_rotation;
    uint8_t tft_colour;
    uint8_t tft_driver;
    uint8_t tft_invert;
    uint8_t gain_cal;
    int8_t ppm;
    uint8_t band1;
    uint8_t band2;
    uint8_t band3;
    uint8_t band4;
    uint8_t band5;
    uint8_t band6;
    uint8_t band7;
    uint8_t pwm_min;
    uint8_t pwm_max;
    uint8_t test_tone_frequency;
    uint8_t cw_paddle;
    uint8_t cw_speed;
    uint8_t mic_gain;
    uint8_t pwm_threshold;
    uint8_t if_frequency_hz_over_100;
    uint8_t if_mode;
    uint8_t noise_estimation;
    uint8_t noise_threshold;
    uint8_t view;
    uint8_t spectrum_smoothing;
    uint8_t treble;
    uint8_t bass;
    uint8_t aux_view;
    uint8_t tuning_option;
    uint8_t impulse_threshold;
    bool usb_stream;
    bool enable_auto_notch;
    bool iq_correction;
    bool enable_noise_reduction;
    bool reverse_encoder;
    bool encoder_resolution;
    bool swap_iq;
    bool flip_oled;
    bool oled_type; // Fenntartott mező a korábban mentett beállítások formátumához.
    bool enable_test_tone;
    bool tx_modulation;
    bool enable_external_nco;
};

/** A kiválasztott csatorna és a közös beállítások együttese. */
struct s_settings {
    s_channel_settings channel;
    s_global_settings global;
};

const s_settings default_settings = {{
                                         1413000,  // Frekvencia hertzben.
                                         30000000, // Legnagyobb frekvencia hertzben.
                                         0,        // Legkisebb frekvencia hertzben.
                                         0,        // Demodulációs mód: AM.
                                         3,        // AGC-beállítás: nagyon lassú.
                                         10,       // Kézi AGC-erősítés.
                                         4,        // Hangolási lépés: 1 kHz.
                                         2,        // Sávszélesség: normál.
                                     },
                                     {
                                         5,    // volume
                                         10,   // cw_sidetone = 1000Hz
                                         0,    // squelch_threshold
                                         0,    // squelch_timeout = never
                                         2,    // spectrum_zoom
                                         0,    // deemphasis
                                         0,    // regmode
                                         0,    // display_timeout = never
                                         15,   // display_contrast = 255
                                         5,    // tft_rotation
                                         1,    // tft_colour
                                         0,    // tft_invert
                                         0,    // tft_driver
                                         62,   // gain_cal
                                         0,    // ppm
                                         0x02, // band1
                                         0x04, // band2
                                         0x08, // band3
                                         0x10, // band4
                                         0x20, // band5
                                         0x40, // band6
                                         0x80, // band7
                                         0x00, // pwm_min
                                         0x55, // pwm_max
                                         10,   // test_tone_frequency
                                         0,    // cw_paddle;
                                         0,    // cw_speed;
                                         0,    // mic_gain;
                                         0,    // pwm_threshold;
                                         45,   // if_frequency_hz_over_100 = 4500Hz
                                         2,    // if_mode = nearest
                                         2,    // noise_estimation very_fast, fast, normal, slow, very_slow
                                         0,    // noise_threshold normal, high, very_high
                                         0,    // view
                                         1,    // spectrum_smoothing
                                         0,    // treble
                                         0,    // bass
                                         0,    // aux_view
                                         2,    // tuning_option
                                         0,    // impulse blanker threshold
                                         0,    // usb_stream
                                         0,    // enable_auto_notch
                                         0,    // iq_correction
                                         0,    // enable_noise_reduction
                                         0,    // reverse_encoder
                                         0,    // encoder_resolution
                                         0,    // swap_iq
                                         0,    // flip_oled
                                         0,    // oled_type: a mentési formátum miatt fenntartva.
                                         0,    // enable_test_tone
                                         0,    // tx_modulation
                                         1,    // enable_external_nco
                                     }};

/** Egy flashben tárolható csatorna és legfeljebb 16 karakteres címkéje. */
struct s_memory_channel {
    s_channel_settings channel;
    char label[17]; // 16 karakter és a lezáró nulla.
};

/**
 * Szinkronizálva átadja a felületi beállításokat a vevőnek.
 * @param receiver A megosztott állapot hozzáférését védő vevő.
 * @param rx_settings A vevő által átvett beállítások célja.
 * @param settings A kezelőfelület aktuális beállításai.
 * @param suspend Igaz esetén a vevő mintafolyamának felfüggesztését kéri.
 * @param settings_changed Jelzi, hogy a DSP beállításait újra kell alkalmazni.
 */
void apply_settings_to_rx(rx &receiver, rx_settings &rx_settings, s_settings &settings, bool suspend, bool settings_changed);

/**
 * A legutóbbi automatikusan mentett beállítást tölti be, ennek hiányában az alapértékeket.
 * @param settings A visszaállított beállítások célja.
 */
void autosave_restore_settings(s_settings &settings);

/**
 * A következő automatikus mentési helyre írja a beállításokat.
 * @param settings A mentendő beállítások másolata.
 * @param receiver A flashművelet idejére felfüggesztendő vevő.
 * @param rx_settings A vevőnek átadott, közös beállítások.
 */
void autosave_store_settings(s_settings settings, rx &receiver, rx_settings &rx_settings);

/**
 * Kiolvassa egy flashben tárolt csatorna adatait.
 * @param channel_number A csatorna indexe; kisebbnek kell lennie a num_chans értéknél.
 * @return A csatornabeállítások és a nullával lezárt címke.
 */
s_memory_channel get_channel(uint16_t channel_number);

/**
 * Elment egy csatornát a flash megfelelő szektorának újraírásával.
 * @param memory_channel A mentendő csatorna és címke.
 * @param channel_number A célhely indexe; kisebbnek kell lennie a num_chans értéknél.
 * @param settings A vevő felfüggesztésekor és újraindításakor átadott beállítások.
 * @param receiver A flashművelet idejére felfüggesztendő vevő.
 * @param rx_settings A vevőnek átadott, közös beállítások.
 */
void memory_store_channel(s_memory_channel memory_channel, uint16_t channel_number, s_settings &settings, rx &receiver, rx_settings &rx_settings);
