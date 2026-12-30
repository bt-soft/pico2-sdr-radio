#pragma once
/**
 * @file rx_dsp.h
 * A vevő DSP-feldolgozásához szükséges definíciók és segédfüggvények.
 */

#include <pico/sem.h>
#include <pico/util/queue.h>
#include <stdint.h>

// library a körpuffer-kezeléshez szükséges könyvtár.
#include <ring_buffer_lib.h>

#include "fft_filter.h"
#include "rx_definitions.h"

/** A dekódolók számára fenntartott mintasor állapota. */
typedef struct {
    int32_t phase_locked;
    int32_t x1;
    int32_t x2;
    int32_t y1;
    int32_t y2;
    int32_t y0_err;
} amsync_t;

/** Az I/Q minták decimálását, szűrését, demodulálását és hangfeldolgozását végzi. */
class rx_dsp {
  public:
    /** Inicializálja a szűrőket, az állapotot és a mintapuffereket. */
    rx_dsp();

    /**
     * ADC-mintablokkból demodulált hangot és opcionálisan nyers I/Q adatot állít elő.
     * @param samples Az ADC-ből érkezett összefűzött I/Q minták.
     * @param audio_samples A demodulált hang célpuffere.
     * @param iq_samples A nyers I/Q adat célpuffere, vagy null, ha nincs rá szükség.
     * @return Az előállított hangminták száma.
     */
    uint16_t process_block(uint16_t samples[], int16_t audio_samples[], ring_buffer_t *iq_samples);

    /**
     * Be- vagy kikapcsolja a belső, amplitúdómodulált I/Q-tesztjelet.
     * A beállítás a DSP-feldolgozás szünetében, a vevő második magján módosítható.
     * @param enabled Igaz esetén a generált jel a decimátor kimenetét helyettesíti.
     */
    void set_iq_test_enabled(bool enabled);

    /**
     * Beállítja a digitális frekvenciaeltolást.
     * @param offset_frequency Az eltolás hertzben.
     */
    void set_frequency_offset_Hz(double offset_frequency);

    /**
     * Beállítja az automatikus vagy kézi erősítést.
     * @param agc_control Az AGC működési módja.
     * @param agc_gain A kézi erősítés beállítása.
     */
    void set_agc_control(uint8_t agc_control, uint8_t agc_gain);

    /**
     * Beállítja a demoduláció módját és a szűrő sávszélességét.
     * @param mode A demodulációs mód kódja.
     * @param bw A sávszélesség beállításának kódja.
     */
    void set_mode(uint8_t mode, uint8_t bw);

    /**
     * Beállítja a CW oldaltónus frekvenciáját.
     * @param val A CW oldaltónus frekvenciája hertzben. */
    void set_cw_sidetone_Hz(uint16_t val);

    /**
     * Beállítja a bemeneti erősítés kalibrációját decibelben.
     * @param val A bemeneti erősítés kalibrációja decibelben.
     */
    void set_gain_cal_dB(uint16_t val);

    /**
     * Beállítja a zajzár küszöbét és késleltetését.
     * @param threshold A küszöb beállítási értéke.
     * @param timeout A nyitva tartás késleltetésének beállítása.
     */
    void set_squelch(uint8_t threshold, uint8_t timeout);

    /**
     * Beállítja az I és Q csatornák felcserélését.
     * @param val Nem nulla érték felcseréli az I és Q csatornát.
     */
    void set_swap_iq(uint8_t val);

    /**
     * Beállítja az I/Q-egyensúly korrekcióját.
     * @param val Nem nulla érték engedélyezi az I/Q-egyensúly korrekcióját.
     */
    void set_iq_correction(uint8_t val);

    /**
     * Beállítja a de-emphasis szűrőt.
     * @param deemph A de-emphasis szűrő beállításának kódja.
     */
    void set_deemphasis(uint8_t deemph);

    /**
     * Beállítja a magas hangok erősítését.
     * @param tr A magas hangok erősítésének beállítása.
     */
    void set_treble(uint8_t tr);

    /**
     * Beállítja a mély hangok erősítését.
     * @param bs A mély hangok erősítésének beállítása.
     */
    void set_bass(uint8_t bs);

    /**
     * Beállítja az impulzuszaj-elnyomó küszöbét.
     * @param it Az impulzuszaj-elnyomó küszöbének beállítása.
     */
    void set_impulse_threshold(uint8_t it);

    /**
     * Beállítja az automatikus bevágószűrőt.
     * @param enable_auto_notch Igaz esetén engedélyezi az automatikus bevágószűrőt.
     */
    void set_auto_notch(bool enable_auto_notch);

    /**
     * Beállítja a spektrális zajcsökkentést.
     * @param enable_noise_reduction Igaz esetén a zajcsökkentés aktív.
     * @param noise_smoothing A zajbecslés simításának beállítása.
     * @param noise_threshold A zajküszöb beállítása.
     */
    void set_noise_reduction(bool enable_noise_reduction, int8_t noise_smoothing, int8_t noise_threshold);

    /**
     * Beállítja a spektrum időbeli simítását.
     * @param spectrum_smoothing A spektrum időbeli simításának beállítása.
     */
    void set_spectrum_smoothing(uint8_t spectrum_smoothing);

    /**
     * Lekéri a számított bemeneti jelszintet dBm-ben.
     * @return A számított bemeneti jelszint dBm-ben. */
    int16_t get_signal_strength_dBm();

    /**
     * Átveszi a megjelenítendő spektrumot.
     * @param spectrum A spektrum célpuffere.
     * @param dB10 A függőleges skála kimeneti értéke.
     * @param zoom A spektrum nagyítása.
     */
    void get_spectrum(uint8_t spectrum[], uint8_t &dB10, uint8_t zoom);

    /**
     * Átveszi az oszcilloszkóp számára eltárolt hangmintákat.
     * @param audio A hangminták célpuffere.
     */
    void get_audio_capture(uint8_t audio[]);

    /**
     * Lekéri az aktuális FFT-szűrési beállítások pillanatképét.
     * @return Az aktuális FFT-szűrési beállítások pillanatképe. */
    s_filter_control get_filter_config();

    /**
     * Megpróbál egy mintapárt kivenni a dekódolók számára fenntartott sorból.
     * Üres sor esetén a kimeneti változók értéke változatlan marad.
     * @param i A sikeres kiolvasáskor átadott I komponens.
     * @param q A sikeres kiolvasáskor átadott Q komponens.
     * @return Igaz, ha sikerült mintapárt kivenni; üres sornál hamis.
     */
    bool get_raw_data(int16_t &i, int16_t &q);

    /**
     * Lekéri az I/Q sorban várakozó minták számát.
     * @return Az I/Q sorban várakozó minták száma.
     */
    uint32_t get_iq_buffer_level();

    /**
     * Lekéri a becsült hangolási hibát.
     * @return A becsült hangolási hiba hertzben.
     */
    float get_tuning_offset_Hz();

    /**
     * Lekéri a becsült hangolási hibát hertzben.
     * @return A becsült hangolási hiba hertzben.
     */
    void amsync_reset(void);

  private:
    /**
     * Digitálisan eltol egy I/Q mintapárt.
     * @param i Az I komponens, helyben módosítva.
     * @param q A Q komponens, helyben módosítva.
     */
    void frequency_shift(int16_t &i, int16_t &q);

    /**
     * A CIC-szűrőn át csökkenti a mintavételi frekvenciát.
     * @param i Az I komponens; elkészült kimenet esetén a szűrt érték.
     * @param q A Q komponens; elkészült kimenet esetén a szűrt érték.
     * @return Igaz, ha elkészült egy decimált mintapár.
     */
    bool decimate(int16_t &i, int16_t &q);

    /**
     * A kiválasztott üzemmóddal demodulál egy mintát.
     * @param i Az I komponens.
     * @param q A Q komponens.
     * @param mag A komplex minta amplitúdója.
     * @param phi A komplex minta fázisa.
     * @return A demodulált hangminta.
     */
    int16_t demodulate(int16_t i, int16_t q, uint16_t mag, int16_t phi);

    /**
     * Automatikusan szabályozza a bemeneti hangminta erősítését.
     * @param audio A bemeneti hangminta.
     * @return Az erősítésszabályozott minta.
     */
    int16_t automatic_gain_control(int16_t audio);

    /**
     * Alkalmazza a de-emphasis szűrőt a bemeneti hangmintára.
     * @param x A bemeneti hangminta.
     * @return A de-emphasis szűrt minta.
     */
    int16_t apply_deemphasis(int16_t x);

    /**
     * A jelszint és az időzítés alapján nyitja vagy zárja a hangutat.
     * @param audio A bemeneti hangminta.
     * @param amplitude A jelszinthez használt amplitúdó.
     * @return A zajzárral kezelt hangminta.
     */
    int16_t squelch(int16_t audio, int32_t amplitude);

    /**
     * Alkalmazza a magashang-szűrőt a bemeneti hangmintára.
     * @param x A bemeneti hangminta.
     * @return A magashang-szűrő kimenete.
     */
    int16_t apply_treble(int16_t x);

    /**
     * Alkalmazza a mélyhang-szűrőt a bemeneti hangmintára.
     * @param x A bemeneti hangminta.
     * @return A mélyhang-szűrő kimenete.
     */
    int16_t apply_bass(int16_t x);

    /**
     * Kiszűri az impulzuszaj által érintett I/Q mintákat.
     * @param i Az I komponens, helyben módosítva.
     * @param q A Q komponens, helyben módosítva.
     * @param mag A komplex minta amplitúdója.
     */
    void apply_impulse_blanker(int16_t &i, int16_t &q, uint16_t mag);

    /**
     * Korrigálja az I és Q csatorna eltérését.
     * @param i Az I komponens, helyben módosítva.
     * @param q A Q komponens, helyben módosítva.
     */
    void iq_imbalance_correction(int16_t &i, int16_t &q);

    // A dekódolók számára sorba rendezett I/Q mintapárok.
    queue_t data_queue;

    // A spektrumelemzéshez rögzített minták és azok olvasását védő szemafor.
    int16_t capture[256];
    semaphore_t spectrum_semaphore;

    // A hullámforma-kijelzéshez rögzített hangminták és azok olvasását védő szemafor.
    int16_t audio_capture[128];
    uint16_t audio_capture_idx;
    semaphore_t audio_semaphore;

    // A CIC-decimátor integrátorai, késleltető elemei és mintaszámlálója.
    uint8_t decimate_count;
    int32_t integratori1, integratorq1;
    int32_t integratori2, integratorq2;
    int32_t integratori3, integratorq3;
    int32_t integratori4, integratorq4;
    int32_t delayi0, delayq0;
    int32_t delayi1, delayq1;
    int32_t delayi2, delayq2;
    int32_t delayi3, delayq3;

    // Az FFT-szűrő állapota, vezérlése és a spektrumrekesz eltolása.
    int16_t fft_bin;
    fft_filter fft_filter_inst;
    s_filter_control filter_control;
    s_filter_control capture_filter_control;

    // A frekvenciaeltoló és az I/Q-korrekció állapota.
    uint8_t swap_iq;
    uint8_t iq_correction;
    bool iq_test_enabled = false;
    uint32_t iq_test_carrier_phase = 0;
    uint32_t iq_test_modulation_phase = 0;
    int32_t offset_frequency_Hz;
    int32_t dither;
    uint32_t phase;
    int32_t frequency;
    int64_t frequency_accumulator = 0;
    int32_t frequency_count = 0;
    float frequency_offset_Hz = 0.0f;

    // A CW-oldaltónus előállításának fázis- és frekvenciaállapota.
    int16_t cw_i, cw_q;
    int16_t cw_sidetone_phase;
    int16_t cw_sidetone_frequency_Hz = 1000;

    int32_t signal_amplitude;

    // A demodulátor módja és az előző minták állapota.
    int32_t mode = 0;
    int32_t audio_dc = 0;
    uint8_t ssb_phase = 0;
    int16_t last_phase = 0;

    // A de-emphasis szűrő beállítása.
    uint8_t deemphasis = 0;

    // Magashang-szabályozás.
    uint8_t treble = 0;

    // Mélyhang-szabályozás.
    uint8_t bass = 0;

    // Impulzuszaj-elnyomási küszöb.
    uint8_t impulse_threshold;

    // Zajzár-küszöb és időzítési állapot.
    int16_t squelch_threshold = 0;
    int16_t s9_threshold = 0;
    uint32_t squelch_time_ms = 0;
    uint32_t squelch_timeout_ms = 0;

    // Az automatikus vagy kézi erősítésszabályozás állapota.
    uint8_t attack_factor;
    uint8_t decay_factor;
    uint16_t hang_time;
    uint16_t hang_timer;
    int32_t max_hold;
    int16_t gain;
    int16_t manual_gain;
    bool manual_gain_control = false;

    // Bemeneti erősítés kalibrációja és az USB-puffer szintjének átlaga.
    float amplifier_gain_dB = 62.0f;
    int32_t usb_buf_level_avg = 0;

    // A szinkron AM-demodulátor belső állapota.
    amsync_t amsync;
};