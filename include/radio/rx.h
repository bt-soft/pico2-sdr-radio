#pragma once

#include <hardware/adc.h>
#include <hardware/dma.h>
#include <hardware/pwm.h>
#include <pico/sem.h>
#include <pico/stdlib.h>

#include "fft_filter.h"
#include "quadrature_si5351.h"
#include "rx_definitions.h"

#include "rx_definitions.h"
#include "rx_dsp.h"

/** A felhasználói felület által a vevőnek átadott, közös beállítások. */
struct rx_settings {
    double tuned_frequency_Hz;
    int step_Hz;
    uint8_t agc_setting;
    uint8_t agc_gain;
    uint8_t mode;
    uint8_t volume;
    uint8_t squelch_threshold;
    uint8_t squelch_timeout;
    uint8_t bandwidth;
    uint8_t deemphasis;
    uint8_t treble;
    uint8_t bass;
    uint16_t cw_sidetone_Hz;
    uint16_t gain_cal;
    uint8_t band_1_limit;
    uint8_t band_2_limit;
    uint8_t band_3_limit;
    uint8_t band_4_limit;
    uint8_t band_5_limit;
    uint8_t band_6_limit;
    uint8_t band_7_limit;
    uint8_t impulse_threshold;
    int8_t ppm;
    bool suspend;
    bool swap_iq;
    bool iq_correction;
    bool enable_auto_notch;
    bool enable_noise_reduction;
    uint8_t noise_estimation;
    uint8_t noise_threshold;
    uint8_t if_frequency_hz_over_100;
    uint8_t if_mode;
    uint8_t spectrum_smoothing;
    uint8_t tuning_option;
    bool enable_external_nco;
    bool stream_raw_iq;
    bool iq_test_enabled = false; // Az aktuális munkamenetben belső I/Q-tesztjel helyettesíti a bemenetet.
};

/** A vevő által szolgáltatott, a felületen is megjeleníthető állapot. */
struct rx_status {
    int32_t signal_strength_dBm;
    uint32_t busy_time;
    uint16_t temp;
    uint16_t battery;
    s_filter_control filter_config;
    uint8_t usb_buf_level;
    uint16_t audio_level;
    float tuning_offset_Hz;
    bool transmitting;
    bool lo_out_of_range;
    bool lo_i2c_error;
};

/** Kezeli a hardveres mintavételezést, a hangolást és a DSP-feldolgozást. */
class rx {
  private:
    /**
     * Sikeres szemaforfoglalás esetén frissíti a felülettel megosztott állapotot.
     * Ha a szemafor foglalt, a hívás várakozás nélkül visszatér.
     */
    void update_status();

    // A vevő működési és hangolási állapota.
    uint32_t system_clock_rate;
    double tuned_frequency_Hz = -1;
    double nco_frequency_Hz;
    double offset_frequency_Hz;
    semaphore_t settings_semaphore;
    bool settings_changed;
    bool suspend;
    uint16_t temp;
    uint16_t battery;
    uint8_t if_frequency_hz_over_100 = 0;
    uint8_t if_mode = 0;
    int8_t ppm = 0;

    // A hangminták rögzítéséhez használt DMA-csatorna.
    static int capture_dma;
    static dma_channel_config capture_cfg;

    // Az ADC egymást váltó mintapufferei és DMA-csatornái.
    static int adc_dma_ping;
    static int adc_dma_pong;
    static dma_channel_config ping_cfg;
    static dma_channel_config pong_cfg;
    static uint16_t ping_samples[adc_block_size];
    static uint16_t pong_samples[adc_block_size];

    static bool audio_running;
    /** Kiszolgálja az ADC kettős DMA-pufferének megszakítását. */
    static void dma_handler();
    /**
     * Feldolgoz egy ADC-mintablokkot, hangot és a választott USB-adatokat állít elő.
     * @param adc_samples Az adc_block_size darab váltakozó ADC I/Q-minta.
     * @param audio A hangminták legalább PWM_AUDIO_NUM_SAMPLES elemű célpuffere.
     */
    void process_block(uint16_t adc_samples[], int16_t audio[]);

    // A feldolgozás mért ideje a terhelés kijelzéséhez.
    uint32_t busy_time;

    repeating_timer_t usb_timer_{};

    // A hangkimenet skálázásához használt erősítési számláló.
    int16_t gain_numerator = 0;

    // A projekt helyi oszcillátora az Si5351.
    quad_si5351 external_nco;
    bool external_nco_initialised = false;
    bool external_nco_good = false;
    bool external_nco_active = false;

    // Igaz esetén hang helyett demodulálatlan, szűrt I/Q minták kerülnek az USB-re.
    uint8_t stream_raw_iq;

  public:
    /**
     * Inicializálja a vevő hardverét és a közös állapot szinkronizálását.
     * @param settings_to_apply A vevő élettartamáig érvényes, felülettel közös beállítások.
     * @param status A vevő élettartamáig érvényes, felülettel közös állapot.
     */
    rx(rx_settings &settings_to_apply, rx_status &status);
    /**
     * Sikeres szemaforfoglalás esetén alkalmazza a közös vevőbeállításokat;
     * foglalt szemafornál nem várakozik, és nem törli a módosításjelzőt.
     */
    void apply_settings();
    /**
     * A második magon folyamatosan futtatja a mintavételezést és a DSP-t.
     * Az initialize_usb() metódust az első magon előzetesen meg kell hívni.
     */
    void run();
    /**
     * Sikeres szemaforfoglalásnál a kért frekvenciára hangolja az Si5351-et,
     * ellenőrzi az LO-tartományt, és kezeli az I²C-hibát, illetve az újrapróbálást.
     */
    void tune();
    /**
     * Átveszi a legutóbbi spektrumot.
     * @param spectrum A 256 megjelenítési értéket fogadó célpuffer.
     * @param dB10 A megjelenítés decibelskálája, kimeneti érték.
     * @param zoom A spektrum nagyítása.
     */
    void get_spectrum(uint8_t spectrum[], uint8_t &dB10, uint8_t zoom);

    /**
     * Átveszi a legutóbbi hanghullámforma mintáit.
     * @param audio A 128 megjelenítési értéket fogadó célpuffer.
     */
    void get_audio(uint8_t audio[]);

    /**
     * Az első magon inicializálja az USB-t és elindítja a kiszolgáló időzítőjét.
     * @param pool Az első magon létrehozott időzítőkészlet; a vevő futása alatt érvényes marad.
     * @return Igaz, ha az USB és az időzítő is elindult.
     */
    bool initialize_usb(alarm_pool_t *pool);

    rx_settings &settings_to_apply; // A vevő élettartamáig érvényes, felülettel közös beállítások.
    rx_status &status;              // A vevő élettartamáig érvényes, felülettel közös állapot.
    rx_dsp rx_dsp_inst;             // A vevő DSP-állapota és feldolgozó egysége.

    /**
     * A belső hőmérő 16 nyers ADC-értékét összegzi; az akkumulátorérték nulla.
     * Az ADC-csatornát a hívó által biztosított mintavételi szünetben váltja át.
     */
    void read_batt_temp();

    /**
     * Blokkolva megszerzi a megosztott állapot szemaforját.
     * A hívónak a művelet után a release() hívással fel kell oldania.
     * @param settings_changed Igaz esetén alkalmazandó módosításként jelöli a beállításokat.
     */
    void access(bool settings_changed);

    /** Feloldja az access hívással megszerzett hozzáférést. */
    void release();

    /**
     * Megpróbál átvenni egy szűrt, demodulálatlan I/Q mintapárt a dekódolási sorból.
     * Üres sor esetén a kimeneti változók értéke változatlan marad.
     * @param i A sikeres kiolvasáskor átadott I komponens.
     * @param q A sikeres kiolvasáskor átadott Q komponens.
     * @return Igaz, ha rendelkezésre állt mintapár; üres sornál hamis.
     */
    bool get_raw_data(int16_t &i, int16_t &q);

    /**
     * Lekérdezi a DSP nyers I/Q sorának foglaltságát.
     * @return A sorban várakozó I/Q mintapárok száma.
     */
    uint32_t get_iq_buffer_level();
};