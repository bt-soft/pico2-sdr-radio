/** @file rx_dsp.cpp
 * Az I/Q jel digitális szűrése, demodulálása és hangfeldolgozása.
 */

#include <algorithm>
#include <pico/stdlib.h>

#if defined(__ARM_FEATURE_DSP)
#include <arm_acle.h>
#endif

#include "cic_corrections.h"
#include "fft_filter.h"
#include "rx_definitions.h"
#include "rx_dsp.h"
#include "utils.h"

// De-emphasis szűrő koefficiensek
static const int16_t deemph_taps[2][3] = {{14430, 14430, -3909}, {10571, 10571, -11626}};

namespace {
constexpr uint32_t IQ_TEST_SAMPLE_RATE_HZ = adc_sample_rate / cic_decimation_rate;
constexpr uint32_t IQ_TEST_CARRIER_HZ = 1500;
constexpr uint32_t IQ_TEST_MODULATION_HZ = 1000;
constexpr uint32_t IQ_TEST_CARRIER_INCREMENT = (uint64_t{1} << 32) * IQ_TEST_CARRIER_HZ / IQ_TEST_SAMPLE_RATE_HZ;
constexpr uint32_t IQ_TEST_MODULATION_INCREMENT = (uint64_t{1} << 32) * IQ_TEST_MODULATION_HZ / IQ_TEST_SAMPLE_RATE_HZ;
constexpr uint8_t IQ_TEST_PHASE_SHIFT = 21; // A 32 bites fázisból a 2048 elemű szinusztábla indexe.
constexpr uint16_t IQ_TEST_TABLE_MASK = 2047;
constexpr uint16_t IQ_TEST_QUARTER_PERIOD = 512;
constexpr int32_t IQ_TEST_AMPLITUDE = 12288;
constexpr int32_t IQ_TEST_MODULATION_DIVISOR = 8;
constexpr int32_t IQ_TEST_SINE_SCALE = 32768;
constexpr int32_t Q15_ROUNDING_BIAS = 1 << 14; ///< A Q15-visszaskálázás fél-LSB-es kerekítési korrekciója.

/** Egy komplex szorzás két, még visszaskálázás előtti akkumulátora. */
struct s_iq_multiply_accumulator {
    int32_t i; ///< A valós komponens 32 bites, visszaskálázás előtti értéke.
    int32_t q; ///< A képzetes komponens 32 bites, visszaskálázás előtti értéke.
};

/**
 * Két előjeles 16 bites I/Q pár komplex szorzatát 32 bites akkumulátorokban
 * számítja ki. ARMv8-M DSP-kiterjesztés esetén egy-egy két fél-szavas
 * szorzás-összegző utasítással dolgozik; más célprocesszoron azonos egész
 * számtani műveletekre esik vissza.
 *
 * @param i Az első tényező valós, előjeles 16 bites komponense.
 * @param q Az első tényező képzetes, előjeles 16 bites komponense.
 * @param multiplier_i A második tényező valós, előjeles 16 bites komponense.
 * @param multiplier_q A második tényező képzetes, előjeles 16 bites komponense.
 * @param accumulator Mindkét kimeneti szorzatösszeghez hozzáadandó 32 bites
 * előjelhelyes korrekció, például a fixpontos kerekítési bias.
 * @return A valós és képzetes szorzatösszeg visszaskálázás előtti értéke.
 * @warning A szorzótényezők legyenek a szinusztábla Q15-tartományában
 * (-32767..32767), hogy a 32 bites szorzatösszegek ne lépjék túl a tartományukat.
 */
static inline s_iq_multiply_accumulator multiply_iq_accumulate(int16_t i, int16_t q, int16_t multiplier_i, int16_t multiplier_q,
                                                               int32_t accumulator) {
#if defined(__ARM_FEATURE_DSP)
    // A csomagolt szavak alsó fele az I, felső fele a Q komponens.
    const uint32_t packed_iq = (static_cast<uint32_t>(static_cast<uint16_t>(q)) << 16u) | static_cast<uint16_t>(i);
    const uint32_t packed_multiplier =
        (static_cast<uint32_t>(static_cast<uint16_t>(multiplier_q)) << 16u) | static_cast<uint16_t>(multiplier_i);
    return {__smlsd(static_cast<int16x2_t>(packed_iq), static_cast<int16x2_t>(packed_multiplier), accumulator),
            __smladx(static_cast<int16x2_t>(packed_iq), static_cast<int16x2_t>(packed_multiplier), accumulator)};
#else
    return {static_cast<int32_t>(i) * multiplier_i - static_cast<int32_t>(q) * multiplier_q + accumulator,
            static_cast<int32_t>(i) * multiplier_q + static_cast<int32_t>(q) * multiplier_i + accumulator};
#endif
}
} // namespace

/** Alkalmazza a deemphasis szűrőt a bemeneti mintára.
 * @param x A bemeneti minta.
 * @return A szűrt minta.
 */
int16_t __not_in_flash_func(rx_dsp::apply_deemphasis)(int16_t x) {
    if (deemphasis == 0)
        return x;

    static int16_t x1 = 0;
    static int16_t y1 = 0;
    static int16_t err = 0;

    const size_t i = deemphasis - 1;

    int32_t y = ((int32_t)x * deemph_taps[i][0]) + ((int32_t)x1 * deemph_taps[i][1]) - ((int32_t)y1 * deemph_taps[0][2]) + err;

    if (y > 0x1FFFFFFFL) {
        y = 0x1FFFFFFFL;
    }
    if (y < -0x20000000L) {
        y = -0x20000000L;
    }

    err = y & ((1 << 15) - 1);
    y >>= 15;
    x1 = x;
    y1 = y;
    return y;
}

/** Alkalmazza a magas hangszínszűrőt a bemeneti mintára.
 * @param x A bemeneti minta.
 * @return A szűrt minta.
 */
int16_t __not_in_flash_func(rx_dsp::apply_treble)(int16_t x) {
    static const int32_t treble_taps[4][2][3] = {{{26363, -36747, 14207}, {16383, -19828, 7267}},
                                                 {{42359, -62303, 24741}, {16383, -18062, 6476}},
                                                 {{67860, -104422, 42534}, {16383, -16114, 5703}},
                                                 {{108241, -173031, 72157}, {16383, -13987, 4972}}};

    static int16_t x1 = 0;
    static int16_t y1 = 0;
    static int16_t x2 = 0;
    static int16_t y2 = 0;
    static int16_t err = 0;

    if (treble == 0)
        return x;

    const uint8_t i = treble - 1;

    x >>= 1;
    int32_t y = ((int32_t)x * treble_taps[i][0][0]) + ((int32_t)x1 * treble_taps[i][0][1]) + ((int32_t)x2 * treble_taps[i][0][2]) + err;
    y -= ((int32_t)y1 * treble_taps[i][1][1]) + ((int32_t)y2 * treble_taps[i][1][2]);

    if (y > 0xFFFFFFFL) {
        y = 0xFFFFFFFL;
    }
    if (y < -0x10000000L) {
        y = -0x10000000L;
    }

    err = y & ((1 << 14) - 1);
    y >>= 14;

    x2 = x1;
    x1 = x;
    y2 = y1;
    y1 = y;
    return y << 1;
}

/** Alkalmazza a mély hangszínszűrőt a bemeneti mintára.
 * @param x A bemeneti minta.
 * @return A szűrt minta.
 */
int16_t __not_in_flash_func(rx_dsp::apply_bass)(int16_t x) {
    static const int32_t bass_taps[4][2][3] = {{{16808, -30178, 13691}, {16383, -30248, 14045}},
                                               {{17253, -30437, 13616}, {16383, -30584, 14338}},
                                               {{17728, -30637, 13490}, {16383, -30876, 14596}},
                                               {{18245, -30777, 13313}, {16383, -31129, 14824}}};

    static int16_t x1 = 0;
    static int16_t y1 = 0;
    static int16_t x2 = 0;
    static int16_t y2 = 0;
    static int16_t err = 0;

    if (bass == 0)
        return x;

    const uint8_t i = bass - 1;

    x >>= 1;
    int32_t y = ((int32_t)x * bass_taps[i][0][0]) + ((int32_t)x1 * bass_taps[i][0][1]) + ((int32_t)x2 * bass_taps[i][0][2]) + err;
    y -= ((int32_t)y1 * bass_taps[i][1][1]) + ((int32_t)y2 * bass_taps[i][1][2]);

    if (y > 0xFFFFFFFL) {
        y = 0xFFFFFFFL;
    }
    if (y < -0x10000000L) {
        y = -0x10000000L;
    }

    err = y & ((1 << 14) - 1);
    y >>= 14;

    x2 = x1;
    x1 = x;
    y2 = y1;
    y1 = y;
    return y << 1;
}
/** Alkalmazza az impulzus blankert a bemeneti I/Q mintára.
 * @param i Az I komponens referenciája.
 * @param q A Q komponens referenciája.
 * @param mag Az I/Q minta magnitúdója.
 */
void __not_in_flash_func(rx_dsp::apply_impulse_blanker)(int16_t &i, int16_t &q, uint16_t mag) {
    static uint32_t avg_g = 32767;
    static uint32_t avg_mag;
    const uint32_t thres_lut[6] = {98301, 91748, 85194, 78641, 72087, 65534}; // 3.0 to 2.0 in 0.2 steps

    if (impulse_threshold == 0) {
        return;
    }

    avg_mag += mag - (avg_mag / 4096);
    const uint32_t a_mag = avg_mag / 4096;

    const uint32_t thr = thres_lut[impulse_threshold - 1];

    uint32_t g = 32767;
    if (mag > ((a_mag * thr) >> 15)) {
        g = (a_mag << 15) / mag;
    }
    avg_g += g - avg_g / 8;
    g = avg_g / 8;

    if (g < 32767) {
        i = (g * i) >> 15;
        q = (g * q) >> 15;
    }
}

/** Számítja az egész szám négyzetgyökét.
 * @param n A bemeneti szám.
 * @return A négyzetgyök.
 */
static uint32_t __not_in_flash_func(intsqrt)(const uint32_t n) {
    uint8_t shift = 32u;
    shift += shift & 1; // round up to next multiple of 2

    uint32_t result = 0;

    do {
        shift -= 2;
        result <<= 1;                             // Előkészíti az eredmény következő bitjét.
        result |= 1;                              // Az új bitet elsőként 1-re becsüli.
        result ^= result * result > (n >> shift); // revert if guess too high
    } while (shift != 0);

    return result;
}

/** Alkalmazza az I/Q egyensúly korrekciót a bemeneti mintára.
 * @param i Az I komponens referenciája.
 * @param q A Q komponens referenciája.
 */
void inline rx_dsp::iq_imbalance_correction(int16_t &i, int16_t &q) {
    if (iq_correction) {
        static uint16_t index = 0;
        static int32_t theta1 = 0;
        static int32_t theta2 = 0;
        static int32_t theta3 = 0;

        theta1 += ((i < 0) ? -q : q);
        theta2 += ((i < 0) ? -i : i);
        theta3 += ((q < 0) ? -q : q);

        static int32_t c1 = 0;
        static int32_t c2 = 0;
        if (++index == 512) {
            static int64_t theta1_filtered = 0;
            static int64_t theta2_filtered = 0;
            static int64_t theta3_filtered = 0;
            theta1_filtered = theta1_filtered - (theta1_filtered >> 5) + (-theta1 >> 5);
            theta2_filtered = theta2_filtered - (theta2_filtered >> 5) + (theta2 >> 5);
            theta3_filtered = theta3_filtered - (theta3_filtered >> 5) + (theta3 >> 5);

            // A négyzeteket 32 biten kezelhető tartományban tartja.
            // Feltételezi, hogy az I és Q minták az int16_t teljes tartományát kihasználják.
            // Az 512 minta összegzése 9 bit növekményt ad; a négyzetképzés után 18 bitet eltávolít.
            const int64_t theta1_squared = (theta1_filtered * theta1_filtered) >> 18;
            const int64_t theta2_squared = (theta2_filtered * theta2_filtered) >> 18;
            const int64_t theta3_squared = (theta3_filtered * theta3_filtered) >> 18;

            c1 = (theta1_filtered << 15) / theta2_filtered;
            c2 = intsqrt(((theta3_squared - theta1_squared) << 30) / theta2_squared);

            theta1 = 0;
            theta2 = 0;
            theta3 = 0;
            index = 0;
        }

        q += ((int32_t)i * c1) >> 15;
        i = ((int32_t)i * c2) >> 15;
    }
}

/** Feldolgoz egy ADC blokkot, és előállítja a decimált I/Q mintákat.
 * @param samples Az ADC minták tömbje.
 * @param audio_samples Az audio minták tömbje.
 * @param iq_samples Az I/Q minták gyűrűs puffere.
 * @return A decimált minták száma.
 */
uint16_t __not_in_flash_func(rx_dsp::process_block)(uint16_t samples[], int16_t audio_samples[], ring_buffer_t *iq_samples) {

    uint16_t decimated_index = 0;
    int32_t magnitude_sum = 0;
    int16_t iq[2 * adc_block_size / cic_decimation_rate];

    for (uint16_t idx = 0; idx < adc_block_size; idx++) {
        // Az előjel nélküli ADC-értéket előjeles mintaként értelmezi.
        const int16_t raw_sample = samples[idx];

        // Az egymást váltó ADC-mintákból szétválasztja az I és Q komponenst.
        int16_t i = ((idx & 1) ^ 1 ^ swap_iq) * raw_sample; // Páros indexen érkezik az I komponens.
        int16_t q = ((idx & 1) ^ swap_iq) * raw_sample;     // Páratlan indexen érkezik a Q komponens.

        // A CIC-szűrő kész kimenete csökkentett mintavételi frekvenciájú.
        if (decimate(i, q)) {

            static uint32_t iq_count = 0;
            static int32_t i_accumulator = 0;
            static int32_t q_accumulator = 0;
            static int16_t i_avg = 0;
            static int16_t q_avg = 0;
            i_accumulator += i;
            q_accumulator += q;
            if (++iq_count == 2048) // power of 2 avoids division
            {
                i_avg = i_accumulator / 2048;
                q_avg = q_accumulator / 2048;
                i_accumulator = 0;
                q_accumulator = 0;
                iq_count = 0;
            }
            i -= i_avg;
            q -= q_avg;

            if (iq_test_enabled) {
                // A tesztjel a decimátor utáni alapsávba kerül, a tényleges LO-tól függetlenül.
                const uint16_t carrier_index = iq_test_carrier_phase >> IQ_TEST_PHASE_SHIFT;
                const uint16_t modulation_index = iq_test_modulation_phase >> IQ_TEST_PHASE_SHIFT;
                const int32_t amplitude = IQ_TEST_AMPLITUDE + sin_table[modulation_index] / IQ_TEST_MODULATION_DIVISOR;
                i = amplitude * sin_table[(carrier_index + IQ_TEST_QUARTER_PERIOD) & IQ_TEST_TABLE_MASK] / IQ_TEST_SINE_SCALE;
                q = amplitude * sin_table[carrier_index] / IQ_TEST_SINE_SCALE;
                iq_test_carrier_phase += IQ_TEST_CARRIER_INCREMENT;
                iq_test_modulation_phase += IQ_TEST_MODULATION_INCREMENT;
            }

            iq_imbalance_correction(i, q);

            // A frekvenciaeltolással a hangolt állomást az alapsávba, nulla frekvenciára helyezi.
            if (!iq_test_enabled) {
                frequency_shift(i, q);
            }

#ifdef MEASURE_DC_BIAS
            static int64_t bias_measurement = 0;
            static int32_t num_bias_measurements = 0;
            if (num_bias_measurements == 100000) {
                printf("DC BIAS x 100 %lli\n", bias_measurement / 1000);
                num_bias_measurements = 0;
                bias_measurement = 0;
            } else {
                num_bias_measurements++;
                bias_measurement += i;
            }
#endif

            iq[decimated_index] = i;
            iq[decimated_index + 1] = q;
            decimated_index += 2;
        }
    }

    // Az FFT-szűrő további kétszeres decimálást végez.
    // A spektrumrögzítő puffert csak akkor frissíti, ha másik mag nem olvassa.
    filter_control.capture = sem_try_acquire(&spectrum_semaphore);
    s_filter_control active_filter_control = filter_control;
    if (iq_test_enabled) {
        active_filter_control.fft_bin = 0;
    }
    capture_filter_control = active_filter_control;
    fft_filter_inst.process_sample(iq, active_filter_control, capture);
    if (active_filter_control.capture) {
        sem_release(&spectrum_semaphore);
    }

    for (uint16_t idx = 0; idx < adc_block_size / decimation_rate; idx++) {
        int16_t i = iq[2 * idx];
        int16_t q = iq[2 * idx + 1];

        uint32_t complex_sample = (uint32_t)i << 16 | ((uint32_t)q & 0xffff);
        queue_try_add(&data_queue, (void *)&complex_sample);

        // Amplitúdót számít a jelszint kijelzéséhez.
        uint16_t magnitude;
        int16_t phase;
        rectangular_2_polar(i, q, &magnitude, &phase);
        magnitude_sum += magnitude;

        // Impulse noise blanker
        apply_impulse_blanker(i, q, magnitude);

        // Demodulálja az I/Q mintát hangmintává.
        int32_t audio = demodulate(i, q, magnitude, phase);

        // Alkalmazza az FM-vételhez szükséges de-emphasis szűrőt.
        audio = apply_deemphasis(audio);

        // Bass
        audio = apply_bass(audio);

        // Treble
        audio = apply_treble(audio);

        // Az automatikus erősítésszabályozás a teljes 16 bites tartományhoz igazítja a jelet.
        audio = automatic_gain_control(audio);

        // A zajzár küszöbe alatt lenémítja a hangot.
        audio = squelch(audio, signal_amplitude);

        // A feldolgozott hangmintát a kimeneti pufferbe írja.
        audio_samples[idx] = audio;
    }

    if (sem_try_acquire(&audio_semaphore)) {
        for (uint16_t idx = 0; idx < adc_block_size / decimation_rate; idx += 4) {
            audio_capture[audio_capture_idx * 16 + (idx / 4)] = audio_samples[idx];
        }
        audio_capture_idx++;
        if (audio_capture_idx == 8) {
            audio_capture_idx = 0;
        }
        sem_release(&audio_semaphore);
    }

    if (iq_samples) {
        ring_buffer_push_ovr(iq_samples, (uint8_t *)iq, 2 * sizeof(int16_t) * adc_block_size / decimation_rate);
    }

    // A blokk átlagos amplitúdóját számítja ki a jelszintmérőhöz.
    signal_amplitude = (magnitude_sum * decimation_rate) / adc_block_size;

    return adc_block_size / decimation_rate;
}

/** Elvégzi a frekvenciaeltolást az I/Q mintán.
 * @param i Az I komponens referenciája.
 * @param q A Q komponens referenciája.
 * @note A frekvenciaeltolás a globális `phase` és `frequency` változókat használja.
 */
void __not_in_flash_func(rx_dsp::frequency_shift)(int16_t &i, int16_t &q) {
    // A komplex forgatással a hangolt frekvenciát az alapsávba tolja.
    const uint16_t scaled_phase = (phase >> 21);
    const int16_t rotation_i = sin_table[(scaled_phase + 512u) & 0x7ff]; // A táblacím a fázis 11 legfelső bitjéből áll.
    const int16_t rotation_q = -sin_table[scaled_phase];

    phase += frequency;
    // A kerekítési bias megtartja az eredeti Q15-visszaskálázás viselkedését.
    const s_iq_multiply_accumulator shifted = multiply_iq_accumulate(i, q, rotation_i, rotation_q, Q15_ROUNDING_BIAS);
    const int16_t i_shifted = shifted.i >> 15;
    const int16_t q_shifted = shifted.q >> 15;

    i = i_shifted;
    q = q_shifted;
}

/** Elvégzi a decimálást az I/Q mintán.
 * @param i Az I komponens referenciája.
 * @param q A Q komponens referenciája.
 * @return Igaz, ha a minta átment a decimáláson, hamis egyébként.
 */
bool __not_in_flash_func(rx_dsp::decimate)(int16_t &i, int16_t &q) {

    // CIC decimation filter
    // implement integrator stages
    integratori1 += i;
    integratorq1 += q;
    integratori2 += integratori1;
    integratorq2 += integratorq1;
    integratori3 += integratori2;
    integratorq3 += integratorq2;
    integratori4 += integratori3;
    integratorq4 += integratorq3;

    decimate_count++;
    if (decimate_count >= cic_decimation_rate) {
        decimate_count = 0;

        // implement comb stages
        const int32_t combi1 = integratori4 - delayi0;
        const int32_t combq1 = integratorq4 - delayq0;
        const int32_t combi2 = combi1 - delayi1;
        const int32_t combq2 = combq1 - delayq1;
        const int32_t combi3 = combi2 - delayi2;
        const int32_t combq3 = combq2 - delayq2;
        const int32_t combi4 = combi3 - delayi3;
        const int32_t combq4 = combq3 - delayq3;
        delayi0 = integratori4;
        delayq0 = integratorq4;
        delayi1 = combi1;
        delayq1 = combq1;
        delayi2 = combi2;
        delayq2 = combq2;
        delayi3 = combi3;
        delayq3 = combq3;

        // Eltávolítja a CIC-szűrő bitnövekményét, de megtart néhány bitet az alacsonyabb zajszint miatt.
        i = combi4 >> (cic_bit_growth - extra_bits);
        q = combq4 >> (cic_bit_growth - extra_bits);

        return true;
    }

    return false;
}

// A képletek levezetése: PicoRX/simulations/am_sync_des.py, pll_3rd_order_des.
// A PLL szabályozási huroksávszélessége 30 Hz.
#define AMSYNC_NUM_TAPS (3)
#define AMSYNC_B0 (1160)
#define AMSYNC_B1 (-2306)
#define AMSYNC_B2 (1146)
#define AMSYNC_A0 (32767)
#define AMSYNC_A1 (-65534)
#define AMSYNC_A2 (32767)
#define AMSYNC_PI (102941)
#define AMSYNC_ONE (32767)
#define AMSYNC_MAX (262143)
#define AMSYNC_ERR_SCALE (3)
#define AMSYNC_PHI_SCALE (101)
#define AMSYNC_FRACTION_BITS (15)
#define AMSYNC_BASE_FRACTION_BITS (15)
#define AMSYNC_FILT_BITS (15)
#define AMSYNC_FILT_ONE (32767)

inline int32_t wrap(int32_t x) {
    if (x > AMSYNC_PI) {
        x = -AMSYNC_PI + (x % AMSYNC_PI);
    } else if (x < -AMSYNC_PI) {
        x = AMSYNC_PI + (x % AMSYNC_PI);
    }
    return x;
}

/** Visszaállítja az AMSYNC szinkronizáció állapotát.
 * @note Ezt a függvényt akkor kell meghívni, ha új szinkronizációt szeretnénk kezdeni.
 */
void rx_dsp::amsync_reset(void) { amsync = {0}; }

/** Demodulálja az I/Q mintát a megadott módban.
 * @param i Az I komponens.
 * @param q A Q komponens.
 * @param magnitude Az I/Q minta magnitúdója.
 * @param phase Az I/Q minta fázisa.
 * @return A demodulált audio minta.
 */
int16_t __not_in_flash_func(rx_dsp::demodulate)(int16_t i, int16_t q, uint16_t magnitude, int16_t phase) {
    int16_t frequency = phase - last_phase;
    last_phase = phase;

    frequency_accumulator += frequency;
    frequency_count++;

    if (mode == AM) {
        const int16_t amplitude = magnitude;
        // measure DC using first order IIR low-pass filter
        audio_dc = amplitude + (audio_dc - (audio_dc >> 5));
        // subtract DC component
        return amplitude - (audio_dc >> 5);
    } else if (mode == AMSYNC) {
        size_t idx = (amsync.phase_locked / AMSYNC_PHI_SCALE);

        if (amsync.phase_locked < 0) {
            idx = 2048 + idx;
        }

        // VCO
        const int16_t vco_i = sin_table[(idx + 512u) & 0x7ffu];
        const int16_t vco_q = sin_table[idx & 0x7ffu];

        // Phase Detector
        const s_iq_multiply_accumulator synced = multiply_iq_accumulate(i, q, vco_i, -vco_q, 0);
        const int16_t synced_i = synced.i >> AMSYNC_BASE_FRACTION_BITS;
        const int16_t synced_q = synced.q >> AMSYNC_BASE_FRACTION_BITS;

        int16_t phi;
        uint16_t mag;

        rectangular_2_polar(synced_i, synced_q, &mag, &phi);

        const int32_t phi_err = ((int32_t)phi * AMSYNC_ERR_SCALE);

        int32_t y0 = phi_err * AMSYNC_B0 + amsync.x1 * AMSYNC_B1 + amsync.x2 * AMSYNC_B2;
        y0 += amsync.y0_err;
        amsync.y0_err = y0 & AMSYNC_FILT_ONE;
        y0 >>= AMSYNC_FILT_BITS;
        y0 += 2 * amsync.y1 - amsync.y2;
        amsync.y2 = amsync.y1;
        amsync.y1 = y0;
        amsync.x2 = amsync.x1;
        amsync.x1 = phi_err;
        amsync.phase_locked += y0;

        amsync.phase_locked = wrap(amsync.phase_locked);

        // measure DC using first order IIR low-pass filter
        audio_dc = synced_i + (audio_dc - (audio_dc >> 5));
        // subtract DC component
        return synced_i - (audio_dc >> 5);
    } else if (mode == FM) {
        return frequency;
    } else if (mode == LSB || mode == USB) {
        return i;
    } else // A fennmaradó támogatott eset a CW mód.
    {
        cw_sidetone_phase += cw_sidetone_frequency_Hz * 2048 * decimation_rate / adc_sample_rate;
        const int16_t rotation_i = sin_table[(cw_sidetone_phase + 512u) & 0x7ffu];
        const int16_t rotation_q = -sin_table[cw_sidetone_phase & 0x7ffu];
        const s_iq_multiply_accumulator sidetone = multiply_iq_accumulate(i, q, rotation_i, rotation_q, 0);
        return sidetone.i >> 15;
    }
}
/** Alkalmazza a squelch-ot az audio mintára.
 * @param audio A bemeneti audio minta.
 * @param signal_amplitude A jel amplitúdója.
 * @return A squelch-olt audio minta.
 */
int16_t __not_in_flash_func(rx_dsp::squelch)(int16_t audio, int32_t signal_amplitude) {
    if (signal_amplitude > squelch_threshold)
        squelch_time_ms = to_ms_since_boot(get_absolute_time());
    const uint32_t time_since_active = to_ms_since_boot(get_absolute_time()) - squelch_time_ms;

    if (time_since_active < squelch_timeout_ms) {
        return audio;
    } else {
        return 0;
    }
}
/** Alkalmazza az automatikus erősítésvezérlést az audio mintára.
 * @param audio_in A bemeneti audio minta.
 * @return Az AGC-vel feldolgozott audio minta.
 */
int16_t __not_in_flash_func(rx_dsp::automatic_gain_control)(int16_t audio_in) {
    // Szivárgó maximumtartással becsüli a hangjel teljesítményét.
    //             _
    //            | |
    //            | |
    //    audio __| |_____________________
    //            | |
    //            |_|
    //
    //                _____________
    //               /             \_
    //    max_hold  /                \_
    //           _ /                   \_
    //              ^                ^
    //            attack             |
    //                <---tartás---> |
    //                             decay

    // A gyors felfutás miatt az AGC hamar reagál a jelszint növekedésére.
    // A tartási és lecsengési idő lassabb, hogy az erősítés ne változzon hirtelen.

    static const uint8_t extra_bits = 16;
    int32_t audio = audio_in;
    const int32_t audio_scaled = audio << extra_bits;
    if (audio_scaled > max_hold) {
        // Felfutás: növeli a becsült csúcsszintet.
        max_hold += (audio_scaled - max_hold) >> attack_factor;
        hang_timer = hang_time;
    } else if (hang_timer) {
        // Tartás: a csúcsszintet még változatlanul hagyja.
        hang_timer--;
    } else if (max_hold > 0) {
        // Lecsengés: fokozatosan csökkenti a becsült csúcsszintet.
        max_hold -= max_hold >> decay_factor;
    }

    // Kiszámítja a teljes jeltartomány kihasználásához szükséges erősítést.
    const int16_t magnitude = max_hold >> extra_bits;
    const int16_t limit = INT16_MAX;    // hard limit
    const int16_t setpoint = limit / 2; // about half full scale

    // apply gain
    if (magnitude > 0) {
        if (manual_gain_control) {
            gain = manual_gain;
        } else {
            const int16_t agc_gain = setpoint / magnitude;
            gain = std::min(agc_gain, manual_gain);
        }
        if (gain < 1)
            gain = 1;
        audio *= gain;
    }

    // soft clip (compress)
    if (audio > setpoint)
        audio = setpoint + ((audio - setpoint) >> 1);
    if (audio < -setpoint)
        audio = -setpoint - ((audio + setpoint) >> 1);

    // A kimenetet a megengedett jeltartományra korlátozza.
    if (audio > limit)
        audio = limit;
    if (audio < -limit)
        audio = -limit;

    return audio;
}
/** Konstruktor az rx_dsp osztályhoz.
 * Inicializálja az alapértelmezett állapotokat, frekvenciatáblákat és szinkronizációs mechanizmusokat.
 */
rx_dsp::rx_dsp() {
    // Kezdeti állapotok és frekvenciatáblák beállítása.
    phase = 0;
    frequency = 0;
    initialise_luts();
    swap_iq = 0;
    iq_correction = 0;

    // Inicializálja a spektrumpuffer és az I/Q-mintasor szinkronizációját.
    set_mode(AM, 2);
    sem_init(&spectrum_semaphore, 1, 1);
    queue_init(&data_queue, 4, 2048);
    set_agc_control(3, 0);
    filter_control.enable_auto_notch = false;
    filter_control.enable_noise_reduction = false;
    filter_control.noise_smoothing = 10;
    filter_control.noise_threshold = 1;
    filter_control.spectrum_smoothing = 1;

    sem_init(&audio_semaphore, 1, 1);

    // Nullázza a CIC-szűrő integrátorait és késleltető elemeit.
    decimate_count = 0;
    integratori1 = 0;
    integratorq1 = 0;
    integratori2 = 0;
    integratorq2 = 0;
    integratori3 = 0;
    integratorq3 = 0;
    integratori4 = 0;
    integratorq4 = 0;
    delayi0 = 0;
    delayq0 = 0;
    delayi1 = 0;
    delayq1 = 0;
    delayi2 = 0;
    delayq2 = 0;
    delayi3 = 0;
    delayq3 = 0;
}
/** Beállítja az automatikus notch szűrő állapotát.
 * @param enable_auto_notch Igaz, ha engedélyezni kell az automatikus notch szűrőt, hamis egyébként.
 */
void rx_dsp::set_auto_notch(bool enable_auto_notch) { filter_control.enable_auto_notch = enable_auto_notch; }

/** Beállítja a spektrum simítás mértékét.
 * @param spectrum_smoothing A spektrum simítás mértéke.
 */
void rx_dsp::set_spectrum_smoothing(uint8_t spectrum_smoothing) { filter_control.spectrum_smoothing = spectrum_smoothing; }

/** Beállítja a zajcsökkentés paramétereit.
 * @param enable_noise_reduction Igaz, ha engedélyezni kell a zajcsökkentést, hamis egyébként.
 * @param noise_smoothing A zaj simításának mértéke.
 * @param noise_threshold A zajküszöb értéke.
 */
void rx_dsp::set_noise_reduction(bool enable_noise_reduction, int8_t noise_smoothing, int8_t noise_threshold) {
    filter_control.enable_noise_reduction = enable_noise_reduction;
    filter_control.noise_smoothing = noise_smoothing;
    filter_control.noise_threshold = noise_threshold;
}

/** Beállítja a de-emfázis értékét.
 * @param deemph A de-emfázis értéke.
 */
void rx_dsp::set_deemphasis(uint8_t deemph) { deemphasis = deemph; }

/** Beállítja a magas hangszín értékét.
 * @param tr A magas hangszín értéke (0-4).
 */
void rx_dsp::set_treble(uint8_t tr) {
    if (tr > 4) {
        tr = 4;
    }
    treble = tr;
}

/** Beállítja a mély hangszín értékét.
 * @param bs A mély hangszín értéke (0-4).
 */
void rx_dsp::set_bass(uint8_t bs) {
    if (bs > 4) {
        bs = 4;
    }
    bass = bs;
}

/** Beállítja az impulzus küszöb értékét.
 * @param it Az impulzus küszöb értéke (0-6).
 */
void rx_dsp::set_impulse_threshold(uint8_t it) {
    if (it > 6) {
        it = 6;
    }
    impulse_threshold = it;
}

/** Beállítja az automatikus erősítésvezérlés (AGC) paramétereit.
 * @param agc_control Az AGC módja (0: gyors, 1: közepes, 2: lassú, 3: hosszú, egyéb: manuális).
 * @param agc_gain Az AGC erősítésének értéke.
 */
void rx_dsp::set_agc_control(uint8_t agc_control, uint8_t agc_gain) {
    // Bemeneti mintavétel: 480 kHz; a két decimálási fokozat összesen 64-szeres.
    // Az AGC időállandóinak táblázata a 15 kHz körüli feldolgozási frekvenciára készült.
    // Mód        Lefutás (s)  Tényező  Felfutás (s)  Tényező  Tartás  Időzítő
    // Gyors      0,151        10       0,001         2        0,1 s   1500
    // Közepes    0,302        11       0,001         2        0,25 s  3750
    // Lassú      0,604        12       0,001         2        1 s     15000
    // Hosszú     2,414        14       0,001         2        2 s     30000

    manual_gain_control = false;
    manual_gain = 1 << (agc_gain);

    switch (agc_control) {
        case 0: // fast
            attack_factor = 2;
            decay_factor = 10;
            hang_time = 1500;
            break;

        case 1: // medium
            attack_factor = 2;
            decay_factor = 11;
            hang_time = 3750;
            break;

        case 2: // slow
            attack_factor = 2;
            decay_factor = 12;
            hang_time = 15000;
            break;

        case 3: // long
            attack_factor = 2;
            decay_factor = 14;
            hang_time = 30000;
            break;

        default: // manual
            manual_gain_control = true;
            break;
    }
}
/** Beállítja a frekvenciaeltolást.
 * @param offset_frequency Az eltolt frekvencia Hertzben.
 */
void rx_dsp::set_frequency_offset_Hz(double offset_frequency) {
    offset_frequency_Hz = offset_frequency;
    const float bin_width = adc_sample_rate / (cic_decimation_rate * 256);
    filter_control.fft_bin = offset_frequency / bin_width;
    frequency = ((double)(1ull << 32) * offset_frequency) * cic_decimation_rate / (adc_sample_rate);
}
/** Beállítja az üzemmódot és a sávszélességet.
 * @param val Az üzemmód értéke (AM, AMS, LSB, USB, NFM, CW).
 * @param bw A sávszélesség értéke (0: very narrow, 1: narrow, 2: normal, 3: wide, 4: very wide).
 */
void rx_dsp::set_mode(uint8_t val, uint8_t bw) {
    mode = val;
    //                           AM AMS LSB USB NFM CW
    uint8_t start_bins[6] = {0, 0, 3, 3, 0, 0};

    uint8_t stop_bins[5][6] = {{19, 19, 16, 16, 31, 0},  // very narrow
                               {22, 22, 19, 19, 34, 1},  // narrow
                               {25, 25, 22, 22, 37, 2},  // normal
                               {31, 31, 25, 25, 40, 3},  // wide
                               {63, 63, 28, 28, 43, 4}}; // very wide

    filter_control.lower_sideband = (mode != USB);
    filter_control.upper_sideband = (mode != LSB);
    filter_control.start_bin = start_bins[mode];
    filter_control.stop_bin = stop_bins[bw][mode];
}
/** Beállítja az IQ jelek cseréjét.
 * @param val Igaz, ha cserélni kell az IQ jeleket, hamis egyébként.
 */
void rx_dsp::set_swap_iq(uint8_t val) { swap_iq = val; }

/**
 * Beállítja a belső I/Q-tesztjel használatát a DSP következő blokkjaihoz.
 * @param enabled Igaz esetén a generált I/Q-jel kerül a szűrő bemenetére.
 */
void rx_dsp::set_iq_test_enabled(bool enabled) {
    if (enabled != iq_test_enabled) {
        iq_test_carrier_phase = 0;
        iq_test_modulation_phase = 0;
    }
    iq_test_enabled = enabled;
}

/** Beállítja az IQ korrekciót.
 * @param val Igaz, ha engedélyezni kell az IQ korrekciót, hamis egyébként.
 */
void rx_dsp::set_iq_correction(uint8_t val) { iq_correction = val; }

/** Beállítja a CW oldalsáv frekvenciáját Hertzben.
 * @param val A CW oldalsáv frekvenciája Hertzben.
 */
void rx_dsp::set_cw_sidetone_Hz(uint16_t val) { cw_sidetone_frequency_Hz = val; }

/** Beállítja az erősítés kalibrációját dB-ben.
 * @param val Az erősítés kalibrációja dB-ben.
 */
void rx_dsp::set_gain_cal_dB(uint16_t val) {
    amplifier_gain_dB = val;
    s9_threshold = full_scale_signal_strength * powf(10.0f, (S9 - full_scale_dBm + amplifier_gain_dB) / 20.0f);
}

/** Beállítja a zajkaput.
 * @param threshold A zajkapu küszöbértéke (0-12).
 * @param timeout A zajkapu időkorlátja (0-7).
 */
void rx_dsp::set_squelch(uint8_t threshold, uint8_t timeout) {
    // 0-9 = s0 to s9, 10 to 12 = S9+10dB to S9+30dB
    const int16_t thresholds[] = {
        (int16_t)(s9_threshold >> 9), // s0
        (int16_t)(s9_threshold >> 8), // s1
        (int16_t)(s9_threshold >> 7), // s2
        (int16_t)(s9_threshold >> 6), // s3
        (int16_t)(s9_threshold >> 5), // s4
        (int16_t)(s9_threshold >> 4), // s5
        (int16_t)(s9_threshold >> 3), // s6
        (int16_t)(s9_threshold >> 2), // s7
        (int16_t)(s9_threshold >> 1), // s8
        (int16_t)(s9_threshold),      // s9
        (int16_t)(s9_threshold * 3),  // s9+10dB
        (int16_t)(s9_threshold * 10), // s9+20dB
        (int16_t)(s9_threshold * 31), // s9+30dB
    };
    const uint16_t timeouts[] = {50, 100, 200, 500, 1000, 2000, 3000, 5000};
    squelch_threshold = thresholds[threshold];
    squelch_timeout_ms = timeouts[timeout];
}
/** Visszaadja a jel erősségét dBm-ben.
 * @return A jel erőssége dBm-ben.
 */
int16_t rx_dsp::get_signal_strength_dBm() {
    if (signal_amplitude == 0) {
        return -130;
    }
    const float signal_strength_dBFS = 20.0 * log10f((float)signal_amplitude / full_scale_signal_strength);
    return roundf(full_scale_dBm - amplifier_gain_dB + signal_strength_dBFS);
}
/** Visszaadja a szűrő konfigurációját.
 * @return A szűrő konfigurációja.
 */
s_filter_control rx_dsp::get_filter_config() { return capture_filter_control; }

/** Visszaadja a frekvencia bin indexét.
 * @param bin A bin indexe.
 * @return A frekvencia bin indexe.
 */
static inline int8_t freq_bin(uint8_t bin) { return bin > 127 ? bin - 256 : bin; }

/** Visszaadja az FFT shiftelt bin indexet.
 * @param bin A bin indexe.
 * @return Az FFT shiftelt bin indexe.
 */
static inline uint8_t fft_shift(uint8_t bin) { return bin ^ 0x80; }

/** Visszaadja a spektrumot.
 * @param spectrum A spektrum tömbje (256 elem).
 * @param dB10 A 10 dB-nek megfelelő lépések száma.
 * @param zoom A zoom faktor.
 */
void rx_dsp::get_spectrum(uint8_t spectrum[], uint8_t &dB10, uint8_t zoom) {
    // FFT and magnitude
    sem_acquire_blocking(&spectrum_semaphore);

    // find minimum and maximum values
    const uint16_t lowest_max = 2500u;
    static uint16_t max = 65523u; // long term maximum
    uint16_t new_max = 0u;
    static uint16_t min = 1u; // long term maximum
    uint16_t new_min = 65535u;
    for (uint16_t i = 0; i < 256; ++i) {
        const uint16_t magnitude = cic_correct(freq_bin(i), capture_filter_control.fft_bin, capture[i]);
        if (magnitude == 0)
            continue;
        new_max = std::max(magnitude, new_max);
        new_min = std::min(magnitude, new_min);
    }
    max = new_max;
    min = new_min;
    const float logmin = log10f(min);
    const float logmax = log10f(std::max(max, lowest_max));

    // Logaritmikus skálára képezi és 0–255 tartományra korlátozza a spektrumot.
    uint8_t temp_spectrum[256];
    for (uint16_t i = 0; i < 256; ++i) {
        const uint16_t magnitude = cic_correct(freq_bin(i), capture_filter_control.fft_bin, capture[i]);
        if (magnitude == 0) {
            temp_spectrum[fft_shift(i)] = 0u;
        } else {
            const float normalised = 255.0f * (log10f(magnitude) - logmin) / (logmax - logmin);
            const float clamped = std::max(std::min(normalised, 255.0f), 0.0f);
            temp_spectrum[fft_shift(i)] = clamped;
        }
    }

    // zoom
    for (int16_t i = 0; i < 256; ++i) {
        uint16_t total = 0;
        for (int16_t j = 0; j < zoom; j++) {
            int16_t from_idx = ((i + j - zoom / 2 - 128) / zoom) + 128;
            total += temp_spectrum[from_idx];
        }
        spectrum[i] = total / zoom;
    }

    sem_release(&spectrum_semaphore);

    // number steps representing 10dB
    dB10 = 256 / (2 * logf(max / min));
}

/** Kiszámítja két audio jel korrelációját.
 * @param a Az első audio jel (128 elem).
 * @param b A második audio jel (128 elem).
 * @return A maximális korreláció eltolása.
 */
static uint16_t __time_critical_func(audio_correlate)(int16_t a[128], int16_t b[128]) {
    int32_t s_max = INT32_MIN;
    uint16_t s_argmax = 0;

    for (uint16_t i = 0; i < 128; i++) {
        const uint16_t l = 128 - i;
        int32_t s = 0;
        for (uint16_t j = 0; j < l; j++) {
            s += (a[j] * b[i + j]) >> 15;
        }
        if (s > s_max) {
            s_max = s;
            s_argmax = i;
        }
    }
    return s_argmax;
}

/** Kiszámítja az audio capture tömböt.
 * @param audio A kimeneti audio tömb (128 elem).
 */
void rx_dsp::get_audio_capture(uint8_t audio[]) {
    static int16_t prev_audio[128];
    int16_t audio_tmp[128];
    int16_t audio_in[128];

    sem_acquire_blocking(&audio_semaphore);
    for (uint16_t i = 0; i < (sizeof(audio_in) / sizeof(audio_in[0])); i++) {
        audio_in[i] = audio_capture[(audio_capture_idx * 16 + i) % 128];
    }
    sem_release(&audio_semaphore);
    const uint16_t x = audio_correlate(audio_in, prev_audio);
    for (uint16_t i = 0; i < x; i++) {
        audio_tmp[i] = prev_audio[127 - x + i];
    }
    for (uint16_t i = x; i < (sizeof(audio_tmp) / sizeof(audio_tmp[0])); i++) {
        audio_tmp[i] = audio_in[i - x];
    }

    for (uint16_t i = 0; i < (sizeof(audio_tmp) / sizeof(audio_tmp[0])); i++) {
        audio[i] = 32 + 6 + (audio_tmp[i] / (32767 / 48));
        prev_audio[i] = audio_in[i];
    }
}
/** Visszaadja az I/Q puffer szintjét.
 * @return Az I/Q puffer szintje.
 */
uint32_t rx_dsp::get_iq_buffer_level() { return queue_get_level(&data_queue); }

/**
 * Megpróbálja kivenni és szétválasztani a dekódolók következő I/Q mintapárját.
 * Üres sor esetén a kimeneti változókat nem módosítja.
 * @param i A sikeres kiolvasáskor átadott I komponens.
 * @param q A sikeres kiolvasáskor átadott Q komponens.
 * @return Igaz, ha sikerült mintapárt kivenni a sorból.
 */
bool rx_dsp::get_raw_data(int16_t &i, int16_t &q) {
    uint32_t data;
    if (!queue_try_remove(&data_queue, &data)) {
        return false;
    }
    i = (data >> 16) & 0xffff;
    q = data & 0xffff;
    return true;
}

/** Visszaadja a hangolási eltérést Hz-ben.
 * @return A hangolási eltérés Hz-ben.
 */
float rx_dsp::get_tuning_offset_Hz() {

    if (frequency_count > 30000) {
        float average_frequency = (float)frequency_accumulator / (float)frequency_count;
        frequency_offset_Hz = (pwm_audio_sample_rate * average_frequency) / (32767.0f * decimation_rate);
        frequency_accumulator = 0;
        frequency_count = 0;
    }
    return frequency_offset_Hz;
}
