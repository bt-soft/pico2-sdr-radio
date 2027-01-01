#pragma once
/**
 * @file iq_balance.h
 * I/Q-egyensúly korrekcióhoz szükséges segédfüggvények és konstansok.
 */

#include <cstdint>

/** Az I/Q-egyensúly korrekciós együtthatóinak biztonságos számítása. */
namespace iq_balance {
constexpr int32_t Q15_ONE = 32768;                              // Egységnyi Q15 erősítés.
constexpr int32_t MAX_COEFFICIENT = 65535;                      // A 16 bites mintával még túlcsordulás nélkül szorozható érték.
constexpr int64_t MAX_FILTERED_SUM = int64_t{32768} * 512 + 32; // A 512 teljes skálájú minta és a szűrőkerekítés határa.
constexpr unsigned SQUARE_SHIFT = 18;                           // A négyzetes tagok eredeti visszaskálázása.
constexpr int64_t Q30_ONE = int64_t{1} << 30;                   // Az együttható négyzetének Q30 skálája.

/**
 * Kiszámítja egy 32 bites előjel nélküli szám egész négyzetgyökét.
 * @param value A nemnegatív bemeneti szám.
 * @return A négyzetgyök lefelé kerekített egész része.
 */
inline uint32_t integer_sqrt(uint32_t value) {
    uint8_t shift = 32;
    uint32_t result = 0;
    do {
        shift -= 2;
        result <<= 1;
        result |= 1;
        result ^= result * result > (value >> shift);
    } while (shift != 0);
    return result;
}

/**
 * A korrigált mintát az előjeles 16 bites kimeneti tartományra korlátozza.
 * @param value A 32 biten számított mintavételi érték.
 * @return A szükség esetén telített 16 bites minta.
 */
inline int16_t saturate_sample(int32_t value) {
    if (value > INT16_MAX) {
        return INT16_MAX;
    }
    if (value < INT16_MIN) {
        return INT16_MIN;
    }
    return static_cast<int16_t>(value);
}

/**
 * Csak érvényes, nem elfajult becslésből frissíti a Q15 korrekciós együtthatókat.
 * Gyenge jel vagy túl nagy korrekció esetén a meglévő értékeket megtartja.
 * @param phase Az I és Q kapcsolatának szűrt becslése.
 * @param i_level Az I csatorna szűrt abszolút amplitúdóösszege.
 * @param q_level A Q csatorna szűrt abszolút amplitúdóösszege.
 * @param phase_coefficient A fáziskorrekció meglévő, illetve új Q15 együtthatója.
 * @param gain_coefficient Az erősítéskorrekció meglévő, illetve új Q15 együtthatója.
 * @return Igaz, ha mindkét együttható érvényes becslés alapján frissült.
 */
inline bool update_coefficients(int64_t phase, int64_t i_level, int64_t q_level, int32_t &phase_coefficient, int32_t &gain_coefficient) {
    if (phase < -MAX_FILTERED_SUM || phase > MAX_FILTERED_SUM || i_level <= 0 || i_level > MAX_FILTERED_SUM || q_level < 0 || q_level > MAX_FILTERED_SUM) {
        return false;
    }

    const int64_t phase_squared = (phase * phase) >> SQUARE_SHIFT;
    const int64_t i_squared = (i_level * i_level) >> SQUARE_SHIFT;
    const int64_t q_squared = (q_level * q_level) >> SQUARE_SHIFT;
    if (i_squared == 0 || q_squared <= phase_squared) {
        return false;
    }

    const int64_t new_phase = (phase * Q15_ONE) / i_level;
    const int64_t gain_squared = ((q_squared - phase_squared) * Q30_ONE) / i_squared;
    if (new_phase < -MAX_COEFFICIENT || new_phase > MAX_COEFFICIENT || gain_squared <= 0 || gain_squared > UINT32_MAX) {
        return false;
    }

    phase_coefficient = static_cast<int32_t>(new_phase);
    gain_coefficient = static_cast<int32_t>(integer_sqrt(static_cast<uint32_t>(gain_squared)));
    return true;
}
} // namespace iq_balance
