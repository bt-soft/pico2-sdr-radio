/**
 *  @file utils.cpp
 * I/Q koordinátaátalakítás és a szinusztábla előállítása.
 * Különböző segédfüggvények és táblák a DSP műveletekhez.
 */

#include <cstdint>
#include <math.h>
#include <pico/stdlib.h>

#include "utils.h"

#define CORDIC_ITERS (6)

int16_t sin_table[2048];

static const uint32_t CORDIC_GAIN = 39803;
static int16_t CORDIC_ATAN_LUT[CORDIC_ITERS] = {8192, 4836, 2555, 1297, 651, 326};

/**
 * Hat CORDIC-forgatással közelítő amplitúdót és fázist számít egy I/Q mintából.
 * @param i A minta valós, I komponense.
 * @param q A minta képzetes, Q komponense.
 * @param mag A számított amplitúdót fogadó, érvényes mutató.
 * @param phase A fázist fogadó, érvényes mutató; egy teljes fordulat 65536 egység.
 */
void __time_critical_func(rectangular_2_polar)(int16_t i, int16_t q, uint16_t *mag, int16_t *phase) {
    int16_t temp_i;
    int16_t angle = 0;

    if (i < 0) {
        // Bal félsík esetén először negyed fordulattal kedvező tartományba forgat.
        temp_i = i;
        if (q > 0.0f) {
            i = q; // Az I/Q vektort 90 fokkal az óramutató járásával egyezően forgatja.
            q = -temp_i;
            angle = 16384;
        } else {
            i = -q; // Az I/Q vektort 90 fokkal az óramutató járásával ellentétesen forgatja.
            q = temp_i;
            angle = -16384;
        }
    }

    // CORDIC-iterációk a vektor forgatására a pozitív I-tengelyhez közelítő szögbe.
    for (uint16_t k = 0; k < CORDIC_ITERS; k++) {
        temp_i = i;
        if (q > 0) {
            /* Forgatás az óramutató járásával egyezően. */
            i += (q >> k);
            q -= (temp_i >> k);
            angle += CORDIC_ATAN_LUT[k];
        } else {
            /* Forgatás az óramutató járásával ellentétesen. */
            i -= (q >> k);
            q += (temp_i >> k);
            angle -= CORDIC_ATAN_LUT[k];
        }
    }

    *mag = ((uint32_t)i * CORDIC_GAIN) >> 16;
    *phase = angle;
}

/**
 * A nagyobb abszolút komponens és a kisebb negyede alapján amplitúdót becsül.
 * Az átvett közelítés forrása: http://dspguru.com/dsp/tricks/magnitude-estimator/
 * @param i A minta valós, I komponense.
 * @param q A minta képzetes, Q komponense.
 * @return A négyzetgyök számítása nélkül becsült amplitúdó.
 * @warning Az INT16_MIN bemenet abszolút értéke nem ábrázolható int16_t típussal.
 */
uint16_t rectangular_2_magnitude(int16_t i, int16_t q) {
    // Az abszolút komponensekből számított gyors amplitúdóközelítés.
    const int16_t absi = i > 0 ? i : -i;
    const int16_t absq = q > 0 ? q : -q;
    return absi > absq ? absi + absq / 4 : absq + absi / 4;
}

/**
 * Feltölti a teljes periódust leíró 2048 elemű, előjeles szinusztáblát.
 */
void initialise_luts() {
    // Az egységamplitúdójú szinuszt a 16 bites pozitív maximumhoz skálázza.
    float scaling_factor = (1 << 15) - 1;
    for (uint16_t idx = 0; idx < 2048; idx++) {
        sin_table[idx] = roundf(sinf(2.0 * M_PI * idx / 2048.0) * scaling_factor);
    }
}