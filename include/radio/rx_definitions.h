#pragma once

#include <cmath>
#include <cstdint>
#include <Arduino.h>

// A CIC (Cascaded Integrator–Comb) egy egyszerű digitális szűrő, amelyet itt decimálásra,
//  vagyis a minták számának csökkentésére használunk.
const uint16_t decimation_rate = 32u;                      // cic decimáció
const uint16_t cic_decimation_rate = decimation_rate / 2u; // cic decimáció fele

const uint16_t fft_size = 256;              // FFT méret
const uint16_t new_fft_size = fft_size / 2; // új FFT méret

const uint32_t adc_sample_rate = 480e3;                               // ADC mintavételi sebesség
const uint32_t audio_sample_rate = adc_sample_rate / decimation_rate; // audio mintavételi sebesség
const uint32_t pwm_audio_sample_rate = adc_sample_rate / 2;           // PWM audio mintavételi sebesség
const uint8_t adc_bits = ADC_RESOLUTION;                              // ADC bitek száma -> 12
const uint16_t adc_max = 1 << (adc_bits - 1);                         // ADC maximális érték
const uint16_t adc_block_size = new_fft_size * cic_decimation_rate;   // ADC blokk méret

// Demodulációs módok
const uint8_t AM = 0u;
const uint8_t AMSYNC = 1u;
const uint8_t LSB = 2u;
const uint8_t USB = 3u;
const uint8_t FM = 4u;
const uint8_t CW = 5u;

const uint16_t interpolation_rate = decimation_rate / 2u;                                                    // interpolációs ráta
const uint16_t extra_bits = 1u;                                                                              // extra bitek száma
const uint8_t cic_order = 4u;                                                                                // CIC szűrő rendje
const uint8_t cic_bit_growth = ceilf(cic_order * log2f(cic_decimation_rate));                                // CIC bit növekedés
const float cic_gain = powf(2.0f, (cic_order * log2f(cic_decimation_rate)) - (cic_bit_growth - extra_bits)); // CIC erősítés

const float full_scale_signal_strength = 0.707f * adc_max * (1 << extra_bits);   // teljes skálás jelerősség
const float full_scale_rms_mW = (0.5f * 0.707f * 1000.0f * 3.3f * 3.3f) / 50.0f; // teljes skálás RMS mW
const float full_scale_dBm = 10.0f * log10f(full_scale_rms_mW);                  // teljes skálás dBm
const float S0 = -127.0f;                                                        // S0 jel szint
const float S1 = -121.0f;                                                        // S1 jel szint
const float S9 = -73.0f;                                                         // S9 jel szint
const float S9_10 = -63.0f;                                                      // S9+10 dB jel szint