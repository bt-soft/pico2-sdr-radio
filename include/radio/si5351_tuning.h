#pragma once
/**
 * @file si5351_tuning.h
 * Az Si5351 LO-frekvenciájának számítási segédfüggvényei.
 */

#include <cstdint>

constexpr double SI5351_MIN_LO_HZ = 50000.0;             ///< Az elfogadott alsó LO-határ hertzben.
constexpr double SI5351_MAX_LO_HZ = 30020000.0;          ///< Az elfogadott felső LO-határ hertzben.
constexpr uint8_t SI5351_IF_MODE_LOWER = 0;              ///< Az IF-et kivonó üzemmód kódja.
constexpr uint32_t SI5351_MAX_MULTISYNTH_DIVIDER = 2048; ///< Az egész multisynth osztó felső határa.
constexpr uint32_t SI5351_LOW_FREQUENCY_RDIV = 32;       ///< A nagy osztáshoz használt R-osztó.

/**
 * A vételi frekvenciából ppm-korrekcióval és IF-eltolással kiszámítja a kért LO-t.
 * @param tuned_hz A kijelzett vételi frekvencia hertzben.
 * @param ppm A kvarc korrekciója milliomodrészben.
 * @param if_mode Nulla esetén levonja az IF-et, más értéknél hozzáadja.
 * @param if_hz_over_100 A középfrekvencia száz hertzes egységekben.
 * @return A kívánt helyi oszcillátorfrekvencia hertzben.
 */
constexpr double si5351_requested_lo_hz(double tuned_hz, int8_t ppm, uint8_t if_mode, uint8_t if_hz_over_100) {
    return tuned_hz * 1000000.0 / (1000000.0 + ppm) + (if_mode == SI5351_IF_MODE_LOWER ? -100.0 : 100.0) * if_hz_over_100;
}

/**
 * Ellenőrzi a megvalósítás által elfogadott oszcillátortartományt.
 * @param frequency_hz A vizsgált oszcillátorfrekvencia hertzben.
 * @return Igaz, ha a frekvencia a két határérték között van, a határokat is beleértve.
 */
constexpr bool si5351_lo_in_range(double frequency_hz) { return frequency_hz >= SI5351_MIN_LO_HZ && frequency_hz <= SI5351_MAX_LO_HZ; }

/**
 * Ha szükséges, a teljes osztásarányt az R-osztó nem kisebb többszörösére kerekíti.
 * @param divider A kívánt teljes osztásarány; a kerekítés ne lépje túl az uint32_t tartományát.
 * @return Az R-osztóval és egész multisynth osztóval előállítható osztásarány.
 */
constexpr uint32_t si5351_low_total_divider(uint32_t divider) {
    return divider > SI5351_MAX_MULTISYNTH_DIVIDER ? ((divider + SI5351_LOW_FREQUENCY_RDIV - 1) / SI5351_LOW_FREQUENCY_RDIV) * SI5351_LOW_FREQUENCY_RDIV
                                                   : divider;
}
