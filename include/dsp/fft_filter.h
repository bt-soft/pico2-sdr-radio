#pragma once
//  _  ___  _   _____ _     _
// / |/ _ \/ | |_   _| |__ (_)_ __   __ _ ___
// | | | | | |   | | | '_ \| | '_ \ / _` / __|
// | | |_| | |   | | | | | | | | | | (_| \__ \.
// |_|\___/|_|   |_| |_| |_|_|_| |_|\__, |___/
//                                  |___/
//
// Copyright (c) Jonathan P Dawson 2024
// filename: fft_filter.h
// description: FFT-alapú sávszűrő és zajcsökkentő osztály deklarációja.
// License: MIT
//

#include <cmath>
#include <fft.h>
#include <stdint.h>

#include "rx_definitions.h"

/** Az FFT-alapú sávszűrő és zajcsökkentő aktuális beállításai. */
struct s_filter_control {
    uint16_t start_bin;          /**< Az áteresztett sáv első frekvenciarekesze. */
    uint16_t stop_bin;           /**< Az áteresztett sáv utolsó frekvenciarekesze. */
    int16_t fft_bin;             /**< Az elhangoláshoz tartozó CIC-korrekciós eltolás. */
    int8_t noise_smoothing;      /**< A zajbecslés biteltolásos skálázása. */
    int8_t noise_threshold;      /**< A zajküszöb szorzója; nulla esetén adaptív. */
    uint8_t spectrum_smoothing;  /**< A spektrummérés simításának biteltolása. */
    bool lower_sideband;         /**< Az alsó oldalsáv áteresztésének engedélyezése. */
    bool upper_sideband;         /**< A felső oldalsáv áteresztésének engedélyezése. */
    bool capture;                /**< Igaz esetén a szűrés előtti spektrum is frissül. */
    bool enable_auto_notch;      /**< A tartós spektrumcsúcs automatikus elnyomása. */
    bool enable_noise_reduction; /**< A frekvenciatartománybeli zajcsökkentés engedélye. */
};

/** Blokkalapú, átlapolt FFT-szűrést és spektrális zajkezelést végez. */
class fft_filter {

    int16_t last_input_real[fft_size / 2u];              ///< Az előző bemeneti félblokk I mintái.
    int16_t last_input_imag[fft_size / 2u];              ///< Az előző bemeneti félblokk Q mintái.
    int16_t last_output_real[new_fft_size / 2u];         ///< Az átlapoláshoz félretett I kimenet.
    int16_t last_output_imag[new_fft_size / 2u];         ///< Az átlapoláshoz félretett Q kimenet.
    int32_t positive_noise_estimate[new_fft_size / 2u];  ///< A pozitív rekeszek zajbecslései.
    int16_t positive_signal_estimate[new_fft_size / 2u]; ///< A pozitív rekeszek jelbecslései.
    int32_t negative_noise_estimate[new_fft_size / 2u];  ///< A negatív rekeszek zajbecslései.
    int16_t negative_signal_estimate[new_fft_size / 2u]; ///< A negatív rekeszek jelbecslései.
    int32_t window[fft_size];                            ///< Fixpontos Hann-ablakegyütthatók.
    /**
     * Ablakoz, FFT-t, sávszűrést és szükség szerint zaj- vagy csúcselnyomást végez,
     * majd a rövidített frekvenciablokkon inverz FFT-t számít.
     * @param sample_real A legalább fft_size hosszú valós komponensű munkatömb.
     * @param sample_imag A legalább fft_size hosszú képzetes komponensű munkatömb.
     * @param filter_control Az alkalmazandó szűrő-, zaj- és spektrumbeállítások.
     * @param capture A spektrum korábbi értékeit is tartalmazó, fft_size elemű puffer.
     */
    void filter_block(int16_t sample_real[], int16_t sample_imag[], s_filter_control &filter_control, int16_t capture[]);

  public:
    /**
     * Inicializálja az FFT-táblákat és a Hann-ablakot, törli az átlapolási
     * állapotot, és a zajbecsléseket a kiindulási értékeikre állítja.
     */
    fft_filter() {
        fft_initialise();
        for (uint16_t i = 0; i < fft_size; i++) {
            const float multiplier = 0.5 * (1 - cosf(2 * M_PI * i / (fft_size - 1)));
            window[i] = float2fixed(multiplier);
        }
        for (uint16_t i = 0; i < fft_size / 2u; i++) {
            last_input_real[i] = 0;
            last_input_imag[i] = 0;
        }
        for (uint16_t i = 0; i < new_fft_size / 2; i++) {
            last_output_real[i] = 0;
            last_output_imag[i] = 0;
            positive_noise_estimate[i] = INT32_MAX - 1;
            positive_signal_estimate[i] = 0;
            negative_noise_estimate[i] = INT32_MAX - 1;
            negative_signal_estimate[i] = 0;
        }
    }
    /**
     * Egy átlapolt I/Q blokkot szűr, és az eredményét az eredeti tömb elejére írja.
     * @param sample_iq Váltakozó I és Q elemek: fft_size bemeneti, majd
     * new_fft_size kimeneti int16_t érték; a tömb legyen legalább fft_size elemű.
     * @param filter_control Az aktuális szűrési beállítások.
     * @param capture Az fft_size elemű, simított spektrumot tartalmazó puffer;
     * csak akkor módosul, ha a filter_control.capture igaz.
     */
    void process_sample(int16_t sample_iq[], s_filter_control &filter_control, int16_t capture[]);
};
