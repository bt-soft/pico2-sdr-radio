/**
 * @file buzzer.cpp
 * A felhasználói kezelőszervek PWM-es hangjelzése.
 */
#include "buzzer.h"

#include <hardware/clocks.h>
#include <hardware/pwm.h>
#include <pico/time.h>

#include "pinouts.h"

namespace {
constexpr uint32_t buzzer_frequency_hz = 2000;
constexpr uint32_t startup_beep_duration_ms = 80;
constexpr uint32_t button_beep_duration_ms = 15;
constexpr float buzzer_clock_divider = 2.0f;

uint buzzer_slice;
uint buzzer_channel;
uint16_t buzzer_duty_level;
uint32_t buzzer_stop_time_us = 0;
bool buzzer_active = false;

/**
 * Elindít egy nem blokkoló hangjelzést a megadott időtartamra.
 * @param duration_ms A hangjelzés időtartama ezredmásodpercben.
 */
void buzzer_start(uint32_t duration_ms) {
    if (duration_ms == 0) {
        return;
    }

    buzzer_stop_time_us = time_us_32() + duration_ms * 1000;
    if (!buzzer_active) {
        pwm_set_chan_level(buzzer_slice, buzzer_channel, buzzer_duty_level);
        pwm_set_enabled(buzzer_slice, true);
        buzzer_active = true;
    }
}
} // namespace

/** Beállítja a hangjelző GPIO-ját és a hozzá tartozó PWM-szeletet. */
void buzzer_init() {
    gpio_set_function(PIN_BUZZER, GPIO_FUNC_PWM);
    buzzer_slice = pwm_gpio_to_slice_num(PIN_BUZZER);
    buzzer_channel = pwm_gpio_to_channel(PIN_BUZZER);

    const uint32_t pwm_clock_hz = static_cast<uint32_t>(clock_get_hz(clk_sys) / buzzer_clock_divider);
    const uint16_t wrap = static_cast<uint16_t>(pwm_clock_hz / buzzer_frequency_hz - 1);
    pwm_config config = pwm_get_default_config();
    pwm_config_set_clkdiv(&config, buzzer_clock_divider);
    pwm_config_set_wrap(&config, wrap);
    pwm_init(buzzer_slice, &config, false);

    buzzer_duty_level = static_cast<uint16_t>((wrap + 1) / 2);
    pwm_set_chan_level(buzzer_slice, buzzer_channel, 0);
}

/** Elindítja az egyszeri bekapcsolási hangjelzést. */
void buzzer_startup() { buzzer_start(startup_beep_duration_ms); }

/** Elindítja a rövid, gombnyomást visszajelző hangot. */
void buzzer_button() { buzzer_start(button_beep_duration_ms); }

/** Leállítja a hangjelzést, ha annak időtartama lejárt. */
void buzzer_update() {
    if (buzzer_active && static_cast<int32_t>(time_us_32() - buzzer_stop_time_us) >= 0) {
        pwm_set_enabled(buzzer_slice, false);
        pwm_set_chan_level(buzzer_slice, buzzer_channel, 0);
        buzzer_active = false;
    }
}
