//  _  ___  _   _____ _     _
// / |/ _ \/ | |_   _| |__ (_)_ __   __ _ ___
// | | | | | |   | | | '_ \| | '_ \ / _` / __|
// | | |_| | |   | | | | | | | | | | (_| \__ \.
// |_|\___/|_|   |_| |_| |_|_|_| |_|\__, |___/
//                                  |___/
//
// Copyright (c) Jonathan P Dawson 2023
// filename: cordic.cpp
// description: convert rectangular to polar using cordic
// License: MIT
//

#include "cordic.h"
#include <cstdio>
#include <math.h>
#include <stdlib.h>

const uint8_t cordic_iterations = 16;
int16_t thetas[cordic_iterations + 1];
const int16_t half_pi = 16384;
int16_t recip_gain;

/** Kiszámítja az iterációk szögeit és a CORDIC erősítésének reciprokát. */
void cordic_init() {
  double k;

  // A fokozatosan feleződő forgatásokhoz tartozó szögek.
  k = 1.0f;
  for (uint8_t idx = 0; idx <= cordic_iterations; idx++) {
    thetas[idx] = round(atan(k) * 32768 / M_PI);
    k *= 0.5f;
  }

  // Az iterációk teljes erősítésének kompenzációja.
  double gain = 1.0;
  for (uint8_t idx=0; idx < cordic_iterations; idx++) {
    const double d = pow(2.0, idx);
    const double magnitude = sqrt(1 + (1.0 / d) * (1.0 / d));
    gain *= magnitude;
  }

  recip_gain = 32767 / gain;
}

/**
 * CORDIC-forgatásokkal a komplex mintához amplitúdót és fázist közelít.
 * @param i A minta valós, I komponense.
 * @param q A minta képzetes, Q komponense.
 * @param magnitude A számított amplitúdó kimenete.
 * @param phase A számított fázis kimenete; fél fordulat 32768 egység.
 */
void cordic_rectangular_to_polar(int16_t i, int16_t q, uint16_t &magnitude,
                                 int16_t &phase) {
  int32_t temp_i;
  int32_t i_32 = i;
  int32_t q_32 = q;

  if (i_32 < 0) {
    // Bal oldali félsíknál először 90 fokkal forgatunk.
    temp_i = i_32;
    if (q > 0.0f) {
      i_32 = q_32; // Negyedfordulat az egyik irányba.
      q_32 = -temp_i;
      phase = -half_pi;
    } else {
      i_32 = -q_32; // Negyedfordulat az ellenkező irányba.
      q_32 = temp_i;
      phase = half_pi;
    }
  } else {
    phase = 0.0;
  }

  // Az egymást követő forgatások egyre kisebb szöggel közelítenek.
  for (uint8_t idx = 0; idx <= cordic_iterations; idx++) {
    temp_i = i_32;
    if (q_32 >= 0.0) {
      // Pozitív képzetes komponensnél az ellenkező irányba forgatunk.
      i_32 += q_32 >> idx;
      q_32 -= temp_i >> idx;
      phase -= thetas[idx];
    } else {
      // Negatív képzetes komponensnél megfordítjuk a forgatás irányát.
      i_32 -= q_32 >> idx;
      q_32 += temp_i >> idx;
      phase += thetas[idx];
    }
  }

  magnitude = (i_32 * recip_gain) >> 14;
}
