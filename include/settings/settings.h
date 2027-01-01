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
    bool beep_disabled; // A korábban fenntartott mező tárolja, hogy ki legyen-e kapcsolva a hangjelzés.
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
                                         5,    // volume -> hangerő (0 = némítva, 10 = max)
                                         10,   // cw_sidetone = 1000Hz -> CW mellékhang (0 = ki, 10 = 1000Hz)
                                         0,    // squelch_threshold -> zajkapu küszöbérték (0 = ki, 10 = max)
                                         0,    // squelch_timeout = never -> zajkapu időkorlát (0 = soha, 10 = max)
                                         2,    // spectrum_zoom -> spektrum nagyítás (0 = min, 10 = max)
                                         0,    // deemphasis -> 0 = ki, 1 = be
                                         0,    // regmode -> 0 = normál, 1 = speciális
                                         0,    // display_timeout = never -> kijelző időkorlát (0 = soha, 10 = max)
                                         15,   // display_contrast = 255 -> kijelző kontraszt (0 = min, 255 = max)
                                         5,    // tft_rotation -> TFT forgatás (0 = normál, 1 = 90, 2 = 180, 3 = 270)
                                         1,    // tft_colour -> TFT szín (0 = monokróm, 1 = színes)
                                         0,    // tft_invert -> TFT invertálás (0 = normál, 1 = invertált)
                                         0,    // tft_driver -> TFT meghajtó (0 = alapértelmezett, 1 = alternatív)
                                         62,   // gain_cal -> erősítés kalibrációs értéke
                                         0,    // ppm -> részenkénti millió korrekció
                                         0x02, // band1 -> 1. frekvenciasáv
                                         0x04, // band2 -> 2. frekvenciasáv
                                         0x08, // band3 -> 3. frekvenciasáv
                                         0x10, // band4 -> 4. frekvenciasáv
                                         0x20, // band5 -> 5. frekvenciasáv
                                         0x40, // band6 -> 6. frekvenciasáv
                                         0x80, // band7 -> 7. frekvenciasáv
                                         0x00, // pwm_min -> PWM minimum értéke
                                         0x55, // pwm_max -> PWM maximum értéke
                                         10,   // test_tone_frequency -> teszthang frekvenciája Hz-ben
                                         0,    // cw_paddle -> CW billentyű (0 = ki, 1 = be)
                                         0,    // cw_speed -> CW sebessége (0 = lassú, 1 = közepes, 2 = gyors)
                                         0,    // mic_gain -> mikrofon erősítés szintje
                                         0,    // pwm_threshold -> PWM jel küszöbértéke
                                         45,   // if_frequency_hz_over_100 = 4500Hz -> köztes frekvencia 100-zal osztva
                                         2,    // if_mode -> köztes frekvencia mód (pl. legközelebbi)
                                         2,    // noise_estimation -> zajbecslés sebessége (nagyon_gyors, gyors, normál, lassú, nagyon_lassú)
                                         0,    // noise_threshold -> zajküszöb (normál, magas, nagyon_magas)
                                         0,    // view -> kijelző nézet módja
                                         1,    // spectrum_smoothing -> spektrum simítás szintje
                                         0,    // treble -> magas hang beállítás szintje
                                         0,    // bass -> mély hang beállítás szintje
                                         0,    // aux_view -> segéd nézet módja
                                         2,    // tuning_option -> hangolási módszer kiválasztása
                                         0,    // impulse blanker threshold -> impulzus elnyomó küszöbértéke
                                         0,    // usb_stream -> USB streaming mód (0 = ki, 1 = be)
                                         0,    // enable_auto_notch -> automatikus notch engedélyezése (0 = ki, 1 = be)
                                         0,    // iq_correction -> IQ korrekció (0 = ki, 1 = be)
                                         0,    // enable_noise_reduction -> zajcsökkentés engedélyezése (0 = ki, 1 = be)
                                         1,    // reverse_encoder -> enkóder irányának megfordítása (0 = normál, 1 = fordított)
                                         1,    // encoder_resolution -> enkóder felbontása (0 = alapértelmezett, 1 = magas, 2 = alacsony)
                                         0,    // swap_iq -> IQ jel csere mód (0 = normál, 1 = cserélt)
                                         0,    // flip_oled -> OLED kijelző forgatás mód (0 = normál, 1 = fordított)
                                         0,    // beep_disabled -> hangjelzés (0 = be, 1 = ki); a mentési méret változatlan marad
                                         0,    // enable_test_tone -> teszt hang engedélyezése (0 = ki, 1 = be)
                                         0,    // tx_modulation -> TX moduláció mód (0 = ki, 1 = be)
                                         1,    // enable_external_nco -> külső NCO engedélyezése (0 = ki, 1 = be)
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
