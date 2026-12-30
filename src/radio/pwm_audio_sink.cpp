/**
 * @file pwm_audio_sink.cpp
 * PWM-hangkimenet, interpoláció és kettős DMA-puffer.
 */
#include <hardware/dma.h>
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/pwm.h>
#include <pico/sync.h>

#include "pinouts.h"
#include "pwm_audio_sink.h"

// A hangblokk interpoláció utáni, DMA-val küldött mintáinak száma.
#define NUM_OUT_SAMPLES (PWM_AUDIO_NUM_SAMPLES * interpolation_rate)

// A PWM szelete és a felváltva használt DMA-csatornák konfigurációi.
static int audio_pwm_slice_num;
static int pwm_dma_ping;
static int pwm_dma_pong;
static dma_channel_config audio_ping_cfg;
static dma_channel_config audio_pong_cfg;

// Az egyik puffer továbbítása közben a másik feltölthető.
static int16_t ping_audio[NUM_OUT_SAMPLES];
static int16_t pong_audio[NUM_OUT_SAMPLES];

// A PWM számlálójának határa és az arra illesztő osztó.
static uint32_t pwm_max;
static uint32_t pwm_scale;

// A némítási átmenet hosszát bemeneti hangmintákban adjuk meg.
const uint32_t ramp_samples = 500;
static uint32_t ramp = ramp_samples;
static bool ground = false;

/**
 * Egy hangmintát hangerőz, a PWM tartományába skáláz és részmintákra interpolál.
 * A le- vagy felfutó némítás szintjét, valamint az előző minta interpolációs
 * állapotát a hívások között megőrzi.
 * @param sample Az előjeles bemeneti hangminta.
 * @param pwm_samples Az interpolation_rate darab kimeneti részmintát fogadó tömb.
 * @param gain A hangerő 256-os osztóval értelmezett egész szorzója.
 */
static void interpolate(int16_t sample, int16_t pwm_samples[], int16_t gain) {

    // Digitális hangerőskálázás.
    sample = ((int32_t)sample * gain) >> 8;

    // Eltolás és skálázás a PWM számlálójának tartományába.
    sample += INT16_MAX;
    sample = (uint16_t)sample / pwm_scale;

    // Némításkor le-, visszakapcsoláskor felfutó szint alkalmazása.
    if (ground) {
        sample = ramp * sample / ramp_samples;
        if (ramp)
            ramp--;
    } else {
        sample = ramp * sample / ramp_samples;
        if (ramp < ramp_samples)
            ramp++;
    }

    // Az előző és az aktuális minta közötti értékek előállítása.
    static int16_t last_sample = 0;
    int32_t comb = sample - last_sample;
    last_sample = sample;
    for (uint8_t subsample = 0; subsample < interpolation_rate; ++subsample) {
        static int32_t integrator = 0;
        integrator += comb;
        pwm_samples[subsample] = integrator / interpolation_rate;
    }
}

/**
 * Inicializálja a PWM GPIO-ját és a két hangkimeneti DMA-csatornát.
 * A PWM felső határát és a mintaskálázást előbb be kell állítani.
 */
void pwm_audio_sink_init(void) {
    gpio_set_function(PIN_AUDIO, GPIO_FUNC_PWM);
    gpio_set_drive_strength(PIN_AUDIO, GPIO_DRIVE_STRENGTH_12MA);
    audio_pwm_slice_num = pwm_gpio_to_slice_num(PIN_AUDIO);
    pwm_config config = pwm_get_default_config();
    pwm_config_set_clkdiv(&config, 1.f);
    pwm_config_set_wrap(&config, pwm_max);
    pwm_init(audio_pwm_slice_num, &config, true);

    pwm_dma_ping = dma_claim_unused_channel(true);
    pwm_dma_pong = dma_claim_unused_channel(true);
    audio_ping_cfg = dma_channel_get_default_config(pwm_dma_ping);
    audio_pong_cfg = dma_channel_get_default_config(pwm_dma_pong);

    channel_config_set_transfer_data_size(&audio_ping_cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&audio_ping_cfg, true);
    channel_config_set_write_increment(&audio_ping_cfg, false);
    channel_config_set_dreq(&audio_ping_cfg, DREQ_PWM_WRAP0 + audio_pwm_slice_num);

    channel_config_set_transfer_data_size(&audio_pong_cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&audio_pong_cfg, true);
    channel_config_set_write_increment(&audio_pong_cfg, false);
    channel_config_set_dreq(&audio_pong_cfg, DREQ_PWM_WRAP0 + audio_pwm_slice_num);
}

/** Konfigurálja a DMA-csatornák puffereit; az első küldést a push indítja. */
void pwm_audio_sink_start(void) {
    dma_channel_configure(pwm_dma_ping, &audio_ping_cfg, &pwm_hw->slice[audio_pwm_slice_num].cc, ping_audio, NUM_OUT_SAMPLES, false);
    dma_channel_configure(pwm_dma_pong, &audio_pong_cfg, &pwm_hw->slice[audio_pwm_slice_num].cc, pong_audio, NUM_OUT_SAMPLES, false);
}

/** Leállítja és megtisztítja a két hangkimeneti DMA-csatornát. */
void pwm_audio_sink_stop(void) {
    dma_channel_cleanup(pwm_dma_ping);
    dma_channel_cleanup(pwm_dma_pong);
}

/**
 * Az egyik pufferbe interpolálja a hangblokkot, megvárja a másik DMA-adás végét,
 * majd elindítja az új adást és átváltja a következőként használt puffert.
 * @param samples A PWM_AUDIO_NUM_SAMPLES darab előjeles bemeneti hangminta.
 * @param gain A hangerő 256-os osztóval értelmezett egész szorzója.
 * @return Az interpolálás utáni, DMA-várakozás előtti time_us_32 időbélyeg.
 */
uint32_t pwm_audio_sink_push(int16_t samples[PWM_AUDIO_NUM_SAMPLES], int16_t gain) {
    static bool toggle = false;
    uint32_t time;

    if (toggle) {
        for (uint16_t i = 0; i < PWM_AUDIO_NUM_SAMPLES; i++) {
            interpolate(samples[i], &ping_audio[i * interpolation_rate], gain);
        }
        time = time_us_32();
        dma_channel_wait_for_finish_blocking(pwm_dma_pong);
        dma_channel_set_read_addr(pwm_dma_ping, ping_audio, true);
    } else {
        for (uint16_t i = 0; i < PWM_AUDIO_NUM_SAMPLES; i++) {
            interpolate(samples[i], &pong_audio[i * interpolation_rate], gain);
        }
        time = time_us_32();
        dma_channel_wait_for_finish_blocking(pwm_dma_ping);
        dma_channel_set_read_addr(pwm_dma_pong, pong_audio, true);
    }
    toggle ^= 1;
    return time;
}

/**
 * A megadott némítási mód szerint változtatja a hangkimenet állapotát.
 * @param tuning_option Nulla: nincs változás; 1: GPIO-váltás SIO funkcióra;
 * más érték: fokozatos lekeverés kérése, majd 40 ms várakozás.
 */
void disable_pwm(uint8_t tuning_option) {

    if (tuning_option == 0) {
        // A választott mód nem módosítja a kimenetet.
    } else if (tuning_option == 1) {
        // A lábat SIO funkcióra váltja, és kikapcsolja a fel- és lehúzásokat.
        gpio_set_function(PIN_AUDIO, GPIO_FUNC_SIO);
        gpio_disable_pulls(PIN_AUDIO);
    } else {
        // A következő mintákon fokozatos némítást kér.
        ground = true;
        ramp = ramp_samples;
        sleep_us(40000);
    }
}

/**
 * A megadott némítási módnak megfelelően visszaállítja a hangkimenetet.
 * @param tuning_option Nulla: nincs változás; 1: 15 ms után PWM funkció;
 * más érték: a némítás feloldása és a felfutás nulláról való indítása.
 */
void enable_pwm(uint8_t tuning_option) {

    if (tuning_option == 0) {
        // A választott mód nem módosítja a kimenetet.
    } else if (tuning_option == 1) {
        // Rövid várakozás után a GPIO ismét a PWM-et vezeti ki.
        sleep_us(15000);
        gpio_set_function(PIN_AUDIO, GPIO_FUNC_PWM);
    } else {
        // A következő minták hangereje fokozatosan felfut.
        ground = false;
        ramp = 0;
    }
}

/**
 * Beállítja a PWM számláló felső határát, és újraszámolja a mintaskálázást.
 * @param new_max A nem nulla PWM-felső határ; nullával osztás nem megengedett.
 */
void pwm_audio_sink_update_pwm_max(uint32_t new_max) {
    pwm_max = new_max;
    pwm_set_wrap(audio_pwm_slice_num, pwm_max);
    pwm_scale = 1 + ((INT16_MAX * 2) / pwm_max);
}
