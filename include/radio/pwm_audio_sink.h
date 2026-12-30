#pragma once

/** @file pwm_audio_sink.h
 * A DMA-val kiszolgált PWM-hangkimenet felülete.
 */
#include <stdint.h>

#include "rx_definitions.h"

/** Az egy hívással átadott, interpoláció előtti hangminták száma. */
#define PWM_AUDIO_NUM_SAMPLES (adc_block_size / decimation_rate)

/**
 * Inicializálja a hangkimenet PWM-lábát és lefoglal két DMA-csatornát.
 * A PWM felső határát és a mintaskálázást előbb be kell állítani.
 */
void pwm_audio_sink_init(void);

/** Konfigurálja a két DMA-csatorna célját és puffereit, de nem indít átvitelt. */
void pwm_audio_sink_start(void);

/** Leállítja és megtisztítja a két hangkimeneti DMA-csatornát. */
void pwm_audio_sink_stop(void);

/**
 * Hangerővel skáláz és interpolál egy hangblokkot, majd elindítja a DMA-adást.
 * Az előző, másik pufferből történő átvitel végét szükség esetén blokkolva várja.
 * @param samples A PWM_AUDIO_NUM_SAMPLES darab előjeles bemeneti hangminta.
 * @param gain A hangerő 256-os osztóval értelmezett egész szorzója.
 * @return Az interpolálás utáni, DMA-várakozás előtti time_us_32 időbélyeg.
 */
uint32_t pwm_audio_sink_push(int16_t samples[PWM_AUDIO_NUM_SAMPLES], int16_t gain);

/**
 * Beállítja a PWM számláló felső határát és újraszámolja a hangminták skálázását.
 * @param new_max A nem nulla PWM-felső határ; nullával osztás nem megengedett.
 */
void pwm_audio_sink_update_pwm_max(uint32_t new_max);

/**
 * A választott mód szerint változatlanul hagyja vagy elnémítja a PWM-kimenetet.
 * @param tuning_option Nulla: nincs változás; 1: a GPIO SIO funkcióra vált;
 * más érték: elindítja a lekeverést és 40 ms-ot vár.
 */
void disable_pwm(uint8_t tuning_option);

/**
 * A választott mód szerint visszakapcsolja a PWM-et vagy a felfutó hangerőt.
 * @param tuning_option Nulla: nincs változás; 1: 15 ms után PWM-re vált;
 * más érték: a lekeverést megszünteti és a felfutást nulláról indítja.
 */
void enable_pwm(uint8_t tuning_option);
