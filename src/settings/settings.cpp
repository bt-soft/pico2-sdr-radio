/** @file settings.cpp
 * A vevőbeállítások átadása és flashmemóriás tárolása.
 */

#include <Arduino.h>
#include <cstring>
#include <hardware/flash.h>
#include <pico/multicore.h>

#include "autosave_memory.h"
#include "memory.h"
#include "settings.h"

/**
 * A felületi értékeket a vevő megosztott beállításaiba másolja.
 * @param receiver A megosztott állapot hozzáférését védő vevő.
 * @param rx_settings A célként használt vevőbeállítások.
 * @param settings A kezelőfelület aktuális beállításai.
 * @param suspend Igaz esetén a mintafolyam felfüggesztését kéri.
 * @param settings_changed Igaz esetén a DSP beállításainak újraalkalmazását kéri.
 */
void apply_settings_to_rx(rx &receiver, rx_settings &rx_settings, s_settings &settings, bool suspend, bool settings_changed) {
    receiver.access(settings_changed);
    rx_settings.tuned_frequency_Hz = settings.channel.frequency;
    rx_settings.agc_setting = settings.channel.agc_setting;
    rx_settings.agc_gain = settings.channel.agc_gain;
    rx_settings.enable_auto_notch = settings.global.enable_auto_notch;
    rx_settings.enable_noise_reduction = settings.global.enable_noise_reduction;
    rx_settings.mode = settings.channel.mode;
    rx_settings.volume = settings.global.volume;
    rx_settings.squelch_threshold = settings.global.squelch_threshold;
    rx_settings.squelch_timeout = settings.global.squelch_timeout;
    rx_settings.step_Hz = STEP_SIZES[settings.channel.step];
    rx_settings.cw_sidetone_Hz = settings.global.cw_sidetone * 100;
    rx_settings.gain_cal = settings.global.gain_cal;
    rx_settings.suspend = suspend;
    rx_settings.swap_iq = settings.global.swap_iq;
    rx_settings.bandwidth = settings.channel.bandwidth;
    rx_settings.deemphasis = settings.global.deemphasis;
    rx_settings.band_1_limit = settings.global.band1;
    rx_settings.band_2_limit = settings.global.band2;
    rx_settings.band_3_limit = settings.global.band3;
    rx_settings.band_4_limit = settings.global.band4;
    rx_settings.band_5_limit = settings.global.band5;
    rx_settings.band_6_limit = settings.global.band6;
    rx_settings.band_7_limit = settings.global.band7;
    rx_settings.ppm = settings.global.ppm;
    rx_settings.iq_correction = settings.global.iq_correction;
    rx_settings.if_mode = settings.global.if_mode;
    rx_settings.if_frequency_hz_over_100 = settings.global.if_frequency_hz_over_100;
    rx_settings.noise_estimation = settings.global.noise_estimation + 8;
    rx_settings.noise_threshold = settings.global.noise_threshold;
    rx_settings.spectrum_smoothing = settings.global.spectrum_smoothing;
    rx_settings.enable_external_nco = settings.global.enable_external_nco;
    rx_settings.treble = settings.global.treble;
    rx_settings.bass = settings.global.bass;
    rx_settings.stream_raw_iq = settings.global.usb_stream;
    rx_settings.tuning_option = settings.global.tuning_option;
    rx_settings.impulse_threshold = settings.global.impulse_threshold;
    receiver.release();
}

/**
 * Egy csatorna adatait átmásolja a flashből és lezárja a szöveges címkéjét.
 * @param channel_number A kiolvasandó, num_chans alatti csatornaindex.
 * @return A kiolvasott beállítás és a nullával lezárt címke.
 */
s_memory_channel get_channel(uint16_t channel_number) {
    static_assert(sizeof(s_memory_channel) < MEMORY_CHAN_SIZE * 4);
    s_memory_channel memory_channel;
    memcpy(&memory_channel.channel, radio_memory[channel_number], sizeof(s_memory_channel));
    memory_channel.label[16] = 0; // A 16 karakteres név lezárása.
    return memory_channel;
}

/**
 * A flashszektor RAM-másolatában frissít egy csatornát, majd újraírja a szektort.
 * @param memory_channel A mentendő csatorna és címke.
 * @param channel_number A célhely num_chans alatti indexe.
 * @param settings A vevő felfüggesztésekor és újraindításakor átadott értékek.
 * @param receiver A flashművelet idejére felfüggesztendő vevő.
 * @param rx_settings A vevőnek átadott, közös beállítások.
 */
void memory_store_channel(s_memory_channel memory_channel, uint16_t channel_number, s_settings &settings, rx &receiver, rx_settings &rx_settings) {
    static_assert(sizeof(s_memory_channel) < MEMORY_CHAN_SIZE * 4);

    // Meghatározzuk a csatornát tartalmazó szektort és a szektoron belüli indexet.
    const uint32_t num_channels_per_sector = FLASH_SECTOR_SIZE / (sizeof(int) * MEMORY_CHAN_SIZE);
    const uint32_t first_channel_in_sector = num_channels_per_sector * (channel_number / num_channels_per_sector);
    const uint32_t channel_offset_in_sector = channel_number % num_channels_per_sector;

    // A módosítás előtt a szektor összes csatornáját RAM-ba másoljuk.
    static uint32_t sector_copy[num_channels_per_sector][MEMORY_CHAN_SIZE];
    for (uint16_t channel = 0; channel < num_channels_per_sector; channel++) {
        for (uint16_t location = 0; location < MEMORY_CHAN_SIZE; location++) {
            if (channel + first_channel_in_sector < NUM_CHANS) {
                sector_copy[channel][location] = radio_memory[channel + first_channel_in_sector][location];
            }
        }
    }

    // A másolatban lecseréljük a kiválasztott csatornát.
    memcpy(sector_copy[channel_offset_in_sector], &memory_channel, sizeof(s_memory_channel));

    // Az XIP-cím helyett a flash elejéhez viszonyított eltolás szükséges.
    const uint32_t address = (uint32_t)&(radio_memory[first_channel_in_sector]);
    const uint32_t flash_address = address - XIP_BASE;

    // Flashművelet alatt a másik mag és a megszakítások nem futtathatnak flashkódot.
    apply_settings_to_rx(receiver, rx_settings, settings, true, false);
    sleep_us(10000); // 10 ms várakozás a vevő felfüggesztésére.
    rp2040.idleOtherCore();
    const uint32_t ints = save_and_disable_interrupts();

    flash_range_erase(flash_address, FLASH_SECTOR_SIZE);
    flash_range_program(flash_address, (const uint8_t *)&sector_copy, FLASH_SECTOR_SIZE);

    restore_interrupts(ints);
    rp2040.resumeOtherCore();
    apply_settings_to_rx(receiver, rx_settings, settings, false, false);
}

/**
 * Visszaállítja a legutóbbi használt automatikus mentést vagy az alapértékeket.
 * @param settings A visszaállított beállítások célja.
 */
void autosave_restore_settings(s_settings &settings) {

    // A mentési helynek be kell fogadnia a teljes beállításstruktúrát.
    static_assert(sizeof(s_settings) < AUTOSAVE_CHAN_SIZE * 4);

    uint16_t latest_channel = 0xffff;
    for (uint16_t i = 0; i < 512; i++) {
        if (autosave_memory[i][0] != 0xffffffff) // A törölt flashszó 0xffffffff.
        {
            latest_channel = i;
        }
    }

    if (latest_channel == 0xffff) {
        settings = DEFAULT_SETTINGS;
    } else {
        memcpy(&settings, autosave_memory[latest_channel], sizeof(s_settings));
    }
}

/**
 * A következő szabad automatikus mentési helyre kiírja a beállításokat.
 * @param settings A mentendő beállítások másolata.
 * @param receiver A flashművelet idejére felfüggesztendő vevő.
 * @param rx_settings A vevőnek átadott, közös beállítások.
 */
void autosave_store_settings(s_settings settings, rx &receiver, rx_settings &rx_settings) {

    // A mentési helynek be kell fogadnia a teljes beállításstruktúrát.
    static_assert(sizeof(s_settings) < AUTOSAVE_CHAN_SIZE * 4);

    // A beállításokat a flashszavaknak megfelelő RAM-tömbbe másoljuk.
    uint32_t data_to_save[AUTOSAVE_CHAN_SIZE] = {0xffffffff};
    memcpy(data_to_save, &settings, sizeof(s_settings));

    // Az 512 mentési hely váltogatása ritkítja a teljes terület törlését.
    // A szabad hely első szava a törölt flash értéke, 0xffffffff.
    uint16_t empty_channel = 0;
    bool empty_channel_found = false;
    for (uint16_t i = 0; i < 512; i++) {
        volatile uint32_t *check_address = (uint32_t *)&autosave_memory[i][0];
        if (*check_address == 0xffffffff) {
            empty_channel = i;
            empty_channel_found = true;
            break;
        }
    }

    // Ha nincs szabad hely, a teljes automatikus mentési területet töröljük.
    if (!empty_channel_found) {
        const uint32_t address = (uint32_t)&(autosave_memory[0]);
        const uint32_t flash_address = address - XIP_BASE;
        // A flash törléséhez felfüggesztjük a vevőt, a másik magot és a megszakításokat.
        apply_settings_to_rx(receiver, rx_settings, settings, true, false);
        sleep_us(10000); // 10 ms várakozás a vevő felfüggesztésére.
        rp2040.idleOtherCore();
        const uint32_t ints = save_and_disable_interrupts();

        flash_range_erase(flash_address, sizeof(int) * AUTOSAVE_CHAN_SIZE * 512);

        restore_interrupts(ints);
        rp2040.resumeOtherCore();
        apply_settings_to_rx(receiver, rx_settings, settings, false, false);
    }

    // Meghatározzuk a célhelyet tartalmazó szektort és a szektoron belüli indexet.
    const uint32_t num_channels_per_sector = FLASH_SECTOR_SIZE / (sizeof(int) * AUTOSAVE_CHAN_SIZE);
    const uint32_t first_channel_in_sector = num_channels_per_sector * (empty_channel / num_channels_per_sector);
    const uint32_t channel_offset_in_sector = empty_channel % num_channels_per_sector;

    // A meglévő szektort a módosításhoz RAM-ba másoljuk.
    static uint32_t sector_copy[num_channels_per_sector][AUTOSAVE_CHAN_SIZE];
    for (uint16_t channel = 0; channel < num_channels_per_sector; channel++) {
        for (uint16_t location = 0; location < AUTOSAVE_CHAN_SIZE; location++) {
            if (channel + first_channel_in_sector < NUM_CHANS) {
                sector_copy[channel][location] = autosave_memory[channel + first_channel_in_sector][location];
            }
        }
    }

    // A kiválasztott helyet a mentendő adatokkal töltjük fel.
    for (uint8_t i = 0; i < AUTOSAVE_CHAN_SIZE; i++) {
        sector_copy[channel_offset_in_sector][i] = data_to_save[i];
    }

    // Az XIP-címet a flash elejéhez viszonyított eltolássá alakítjuk.
    const uint32_t address = (uint32_t)&(autosave_memory[first_channel_in_sector]);
    const uint32_t flash_address = address - XIP_BASE;

    // Az írás idejére felfüggesztjük a vevőt, a másik magot és a megszakításokat.
    apply_settings_to_rx(receiver, rx_settings, settings, true, false);
    sleep_us(10000); // 10 ms várakozás a vevő felfüggesztésére.
    rp2040.idleOtherCore();
    const uint32_t ints = save_and_disable_interrupts();

    // A flash írása előtt töröljük a szektort.
    flash_range_program(flash_address, (const uint8_t *)&sector_copy, FLASH_SECTOR_SIZE);

    restore_interrupts(ints);
    rp2040.resumeOtherCore();

    // A flash írása után várakozunk egy rövid ideig, hogy biztosítsuk a művelet befejeződését.
    apply_settings_to_rx(receiver, rx_settings, settings, false, false);
}
