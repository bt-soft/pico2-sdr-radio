#pragma once
/**
 * @file iq_test_signal.h
 * A vevő belső, amplitúdómodulált I/Q-tesztjelének előállítása.
 */

#include <cstdint>

#include "rx_definitions.h"
#include "utils.h"

namespace iq_test_signal {
constexpr uint32_t SAMPLE_RATE_HZ = adc_sample_rate / cic_decimation_rate;
constexpr uint32_t CARRIER_HZ = 1500;
constexpr uint32_t MODULATION_HZ = 1000;
constexpr uint32_t CARRIER_INCREMENT = (uint64_t{1} << 32) * CARRIER_HZ / SAMPLE_RATE_HZ;
constexpr uint32_t MODULATION_INCREMENT = (uint64_t{1} << 32) * MODULATION_HZ / SAMPLE_RATE_HZ;
constexpr uint8_t PHASE_SHIFT = 21; ///< A 32 bites fázisból a 2048 elemű szinusztábla indexe.
constexpr uint16_t TABLE_MASK = 2047;
constexpr uint16_t QUARTER_PERIOD = 512;
constexpr int32_t AMPLITUDE = 3 * adc_max / 4; ///< A fixpontos FFT biztonságos tartományához igazított vivőszint.
constexpr int32_t MODULATION_DIVISOR = 64;     ///< A vivőszint harmadának megfelelő modulációs amplitúdó.
constexpr int32_t SINE_SCALE = 32768;          ///< A szinusztábla Q15-skálázása.

/**
 * A fázisállapotokat léptetve előállít egy 1 kHz-cel modulált komplex vivőmintát.
 * A szintet úgy választja meg, hogy a fixpontos FFT pillangóműveletei a
 * tesztjelen ne lépjék túl a 16 bites tartományt.
 * @param carrier_phase A vivő 32 bites fázisállapota; a függvény tovább lépteti.
 * @param modulation_phase A moduláció 32 bites fázisállapota; a függvény tovább lépteti.
 * @param i A generált minta valós, I komponensének kimenete.
 * @param q A generált minta képzetes, Q komponensének kimenete.
 */
inline void generate(uint32_t &carrier_phase, uint32_t &modulation_phase, int16_t &i, int16_t &q) {
    const uint16_t carrier_index = carrier_phase >> PHASE_SHIFT;
    const uint16_t modulation_index = modulation_phase >> PHASE_SHIFT;
    const int32_t amplitude = AMPLITUDE + sin_table[modulation_index] / MODULATION_DIVISOR;
    i = amplitude * sin_table[(carrier_index + QUARTER_PERIOD) & TABLE_MASK] / SINE_SCALE;
    q = amplitude * sin_table[carrier_index] / SINE_SCALE;
    carrier_phase += CARRIER_INCREMENT;
    modulation_phase += MODULATION_INCREMENT;
}
} // namespace iq_test_signal
