#pragma once
/**
 * @file noise_reduction.h
 * A frekvenciatartománybeli zajcsökkentés felülete.
 */

#include <cstdint>

/**
 * A megadott FFT-rekeszekhez zaj- és jelszintet becsül, majd csillapítást alkalmaz.
 * A becslések és az I/Q komponensek helyben módosulnak; a határok befoglalók.
 * @param i A valós FFT-komponensek tömbje; legalább stop + 1 elemet tartalmazzon.
 * @param q A képzetes FFT-komponensek tömbje; legalább stop + 1 elemet tartalmazzon.
 * @param noise_estimate A rekeszenkénti, hívások között megőrzött zajszintbecslések.
 * @param signal_estimate A rekeszenkénti, hívások között megőrzött jelszintbecslések.
 * @param start Az első feldolgozandó rekesz indexe; stop fölött nincs feldolgozás.
 * @param stop Az utolsó feldolgozandó rekesz indexe; értéke legyen kisebb 65535-nél.
 * @param noise_smoothing A zajbecslés bitskálázását megadó, nemnegatív eltolás.
 * @param threshold A küszöb szorzója; nulla esetén a küszöb jel/zaj arányból változik.
 * Nulla skálázott zajszintnél az adaptív mód a legkisebb küszöböt használja.
 * @warning Az érvényes biteltolási és számábrázolási tartományt a hívónak
 * kell biztosítania; a függvény nem végez paraméterellenőrzést.
 */
void noise_reduction(int16_t i[], int16_t q[], int32_t noise_estimate[], int16_t signal_estimate[], uint16_t start, uint16_t stop, const int8_t noise_smoothing,
                     const int8_t threshold);