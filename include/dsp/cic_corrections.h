#pragma once
/** @file cic_corrections.h
 * A CIC-szűrő frekvenciafüggő korrekciójának felülete.
 */

#include <cstdint>

/** A frekvenciarekeszekhez tartozó erősítési tényezők, 256-os skálázással. */
extern const uint16_t cic_correction[];

/**
 * Egy FFT-komponenst a CIC-szűrő amplitúdómenetéhez igazít és telítésre korlátoz.
 * @param fft_bin A korrigálandó frekvenciarekesz előjeles indexe.
 * @param fft_offset A frekvenciaeltolás rekeszekben megadott értéke.
 * @param sample A korrigálandó, előjeles 16 bites komponens.
 * @return A táblázat tényezőjével korrigált, int16_t tartományra korlátozott minta.
 * @warning Az indexet a megvalósítás legfeljebb egyszer fordítja körbe;
 * a hívónak olyan bemeneteket kell adnia, amelyek ezután a táblázatba esnek.
 */
int16_t cic_correct(int16_t fft_bin, int16_t fft_offset, int16_t sample);