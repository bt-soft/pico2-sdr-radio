#pragma once
/**
 *  @file utils.h
 * I/Q koordinátaátalakítás és a szinusztábla előállítása.
 * Különböző segédfüggvények és táblák a DSP műveletekhez.
 */

#include <cstdint>

/** A teljes periódust 2048 mintával leíró, initialise_luts által feltöltött szinusztábla. */
extern int16_t sin_table[2048];

/**
 * A komplex minta amplitúdóját max(|I|, |Q|) + min(|I|, |Q|) / 4 alapján becsüli.
 * @param i A minta valós, I komponense.
 * @param q A minta képzetes, Q komponense.
 * @return A gyökös számítás helyett egyszerű közelítéssel becsült amplitúdó.
 * @warning Az INT16_MIN bemenet abszolút értéke nem ábrázolható int16_t típussal.
 */
uint16_t rectangular_2_magnitude(int16_t i, int16_t q);

/**
 * CORDIC-forgatásokkal közelítő amplitúdót és fázist számít egy I/Q mintából.
 * @param i A minta valós, I komponense.
 * @param q A minta képzetes, Q komponense.
 * @param mag A számított amplitúdót fogadó, érvényes mutató.
 * @param phase A fázist fogadó, érvényes mutató; egy teljes fordulat 65536 egység.
 */
void rectangular_2_polar(int16_t i, int16_t q, uint16_t *mag, int16_t *phase);

/** Feltölti a 2048 elemű szinusztáblát közelítőleg ±32767 amplitúdóval. */
void initialise_luts();
