/** @file cat.cpp
 * A soros CAT-parancsok (Computer Aided Transceiver) feldolgozása és válaszok továbbítása TinyUSB-n.
 */

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <pico/stdlib.h>
#include <tusb.h>

#include "cat.h"
#include "cat_protocol.h"
#include "settings.h"

namespace {
constexpr size_t cat_response_capacity = 256;
char cat_response[cat_response_capacity];
size_t cat_response_length = 0;
size_t cat_response_sent = 0;

/**
 * A CAT-választ egy üzenetsorba formázza az USB-busz fogadókészségétől függetlenül.
 * @param format A printf-szintaxisú formátum és az azt követő paraméterek.
 */
void cat_reply(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int length = vsnprintf(cat_response + cat_response_length, sizeof(cat_response) - cat_response_length, format, arguments);
    va_end(arguments);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(cat_response) - cat_response_length) {
        memcpy(cat_response, "?;", 2);
        cat_response_length = 2;
        cat_response_sent = 0;
        return;
    }
    cat_response_length += static_cast<size_t>(length);
}

/**
 * Elkészíti az előző CAT-válasz még el nem küldött részét.
 * @return Igaz, ha nincs további küldésre váró válasz.
 */
bool flush_cat_response() {
    if (cat_response_sent < cat_response_length) {
        cat_response_sent += tud_cdc_write(cat_response + cat_response_sent, cat_response_length - cat_response_sent);
        tud_cdc_write_flush();
    }
    if (cat_response_sent < cat_response_length) {
        return false;
    }
    cat_response_length = 0;
    cat_response_sent = 0;
    return true;
}

} // namespace

void process_cat_control(rx_settings &settings_to_apply, rx_status &status, rx &receiver, s_settings &settings) {
    const uint16_t buffer_length = 256;
    static char buf[buffer_length];
    static uint16_t read_idx = 0;
    static uint16_t write_idx = 0;
    static uint16_t items_in_buffer = 0;
    static bool discarding_oversized_command = false;

    if (!tud_inited() || !flush_cat_response()) {
        return;
    }

    // Az USB-ről érkező adatokat a szabad körpufferterületre olvassuk.
    {
        const uint16_t bytes_to_end = std::min(static_cast<uint16_t>(buffer_length - write_idx), static_cast<uint16_t>(buffer_length - items_in_buffer));
        if (bytes_to_end > 0) {
            const uint32_t retval = tud_cdc_read(buf + write_idx, bytes_to_end);
            items_in_buffer += retval;
            write_idx += retval;
            if (write_idx >= buffer_length) {
                write_idx -= buffer_length;
            }
        }
    }

    // A lezáró nullának külön hely kell akkor is, ha a körpuffer tele van.
    static char cmd[buffer_length + 1];
    const uint16_t bytes_to_read = items_in_buffer;
    const uint16_t bytes_to_end = std::min(bytes_to_read, (uint16_t)(buffer_length - read_idx));
    const uint16_t bytes_remaining = bytes_to_read - bytes_to_end;
    memcpy(cmd, buf + read_idx, bytes_to_end);
    memcpy(cmd + bytes_to_end, buf, bytes_remaining);

    // Túl hosszú parancsnál a következő pontosvesszőig eldobjuk a maradékot.
    char *command_end = (char *)memchr(cmd, ';', items_in_buffer);
    if (discarding_oversized_command) {
        const uint16_t discarded = command_end == nullptr ? items_in_buffer : static_cast<uint16_t>(command_end - cmd + 1);
        read_idx = (read_idx + discarded) % buffer_length;
        items_in_buffer -= discarded;
        if (command_end != nullptr) {
            discarding_oversized_command = false;
        }
        return;
    }
    if (command_end == NULL) {
        // A parancs maradékát sem szabad önálló parancsként feldolgozni.
        if (items_in_buffer == buffer_length) {
            items_in_buffer = 0;
            read_idx = 0;
            write_idx = 0;
            discarding_oversized_command = true;
            cat_reply("?;");
        }
        return;
    }

    // A körpufferből kivett parancsot nullával zárjuk le.
    uint32_t command_length = command_end - cmd + 1;
    read_idx += command_length;
    if (read_idx >= buffer_length) {
        read_idx -= buffer_length;
    }
    items_in_buffer -= command_length;
    cmd[command_length] = '\0';
    if (command_length < 3 || memchr(cmd, '\0', command_length) != nullptr) {
        cat_reply("?;");
        return;
    }

    bool settings_changed = false;
    const char mode_translation[] = "551243";
    static char vfor = '0';
    static char vfot = '0';

    if (strncmp(cmd, "FA", 2) == 0 || strncmp(cmd, "FB", 2) == 0) {

        if (cmd[2] == ';') {
            cat_reply("FA%011lu;", settings.channel.frequency);
        } else {
            constexpr uint32_t max_cat_frequency_hz = 30000000;
            uint32_t frequency_Hz = 0;
            if (parse_decimal_field(cmd + 2, command_length - 3, max_cat_frequency_hz, frequency_Hz)) {
                settings.channel.frequency = frequency_Hz;
                settings_changed = true;
            } else {
                cat_reply("?;");
            }
        }
    } else if (strncmp(cmd, "SM", 2) == 0) {

        // A jelszintmérő lekérdezését kezeli; beállító parancsot nem támogat.
        if (cmd[3] == ';') {
            receiver.access(false);
            float power_dBm = status.signal_strength_dBm;
            receiver.release();
            float power_scaled = 020 * ((power_dBm - (-127)) / 114);
            power_scaled = std::min((float)0x20, power_scaled);
            power_scaled = std::max((float)0, power_scaled);
            cat_reply("SM%05X;", (uint16_t)power_scaled);
        } else {
            cat_reply("?;");
        }

    } else if (strncmp(cmd, "MD", 2) == 0) {

        // Lekérdezi vagy beállítja a CAT-protokoll szerinti demodulációs módot.
        if (cmd[2] == ';') {
            char mode_status = mode_translation[settings.channel.mode];
            cat_reply("MD%c;", mode_status);
        } else if (cmd[2] == '1') {
            settings_changed = true;
            settings.channel.mode = MODE_LSB;
        } else if (cmd[2] == '2') {
            settings_changed = true;
            settings.channel.mode = MODE_USB;
        } else if (cmd[2] == '3') {
            settings_changed = true;
            settings.channel.mode = MODE_CW;
        } else if (cmd[2] == '4') {
            settings_changed = true;
            settings.channel.mode = MODE_FM;
        } else if (cmd[2] == '5') {
            settings_changed = true;
            settings.channel.mode = MODE_AM;
        }

    } else if (strncmp(cmd, "IF", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("IF%011lu     +0000000000%c%c00000 ;", settings.channel.frequency, mode_translation[settings.channel.mode], vfor);
        }

        // Az adóazonosító lekérdezését az adófunkció megvalósításáig rögzített értékkel válaszolja meg.
    } else if (strncmp(cmd, "ID", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("ID020;");
        }
    } else if (strncmp(cmd, "FR", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("FR%c;", vfor);
        } else if (cmd[3] == ';') {
            vfor = cmd[2];
        }
    } else if (strncmp(cmd, "FT", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("FT%c;", vfot);
        } else if (cmd[3] == ';') {
            vfot = cmd[2];
        }
    } else if (strncmp(cmd, "AI", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("AI0;");
        }
    } else if (strncmp(cmd, "AG", 2) == 0) {
        if ((cmd[2] == '0') && (cmd[3] == ';')) {
            cat_reply("AG%03lu;", uint32_t(settings.global.volume * 24));
        } else {
            constexpr uint32_t volume_scale = 24;
            constexpr uint32_t max_cat_volume = 999;
            constexpr uint32_t max_radio_volume = 9;
            uint32_t volume = 0;
            if (command_length <= 4 || cmd[2] != '0' || !parse_decimal_field(cmd + 3, command_length - 4, max_cat_volume, volume)) {
                cat_reply("?;");
            } else {
                settings.global.volume = std::min(volume / volume_scale, max_radio_volume);
                settings_changed = true;
            }
        }
    } else if (strncmp(cmd, "XT", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("XT1;");
        }
    } else if (strncmp(cmd, "RT", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RT1;");
        }
    } else if (strncmp(cmd, "RC", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RC;");
        }
    } else if (strncmp(cmd, "FL", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("FL0;");
        }
    } else if (strncmp(cmd, "PS", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("PS1;");
        }
    } else if (strncmp(cmd, "VX", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("VX0;");
        }
    } else if (strncmp(cmd, "RS", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RS0;");
        }
    } else if (strncmp(cmd, "FL", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("FL0;");
        }
    } else if (strncmp(cmd, "AC", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("AC010;");
        }
    } else if (strncmp(cmd, "SL", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("SL00;");
        }
    } else if (strncmp(cmd, "SH", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("SH00;");
        }
    } else if (strncmp(cmd, "IS", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("IS+0000;");
        }
    } else if (strncmp(cmd, "PR", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("PR0;");
        }
    } else if (strncmp(cmd, "NB", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("NB0;");
        }
    } else if (strncmp(cmd, "LK", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("LK00;");
        }
    } else if (strncmp(cmd, "MG", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("MG000;");
        }
    } else if (strncmp(cmd, "PL", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("PL000000;");
        }
    } else if (strncmp(cmd, "VD", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("VD0000;");
        }
    } else if (strncmp(cmd, "VG", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("VG000;");
        }
    } else if (strncmp(cmd, "BC", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("BC0;");
        }
    } else if (strncmp(cmd, "ML", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("ML000;");
        }
    } else if (strncmp(cmd, "NR", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("NR0;");
        }
    } else if (strncmp(cmd, "SD", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("SD0000;");
        }
    } else if (strncmp(cmd, "KS", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("KS010;");
        }
    } else if (strncmp(cmd, "EX", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("EX000000000;");
        }
    } else if (strncmp(cmd, "RL", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RL00;");
        }
    } else if (strncmp(cmd, "SQ", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("SQ0000;");
        }
    } else if (strncmp(cmd, "RG", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RG000;");
        }
    } else if (strncmp(cmd, "RM", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RM10000;");
        }
    } else if (strncmp(cmd, "PA", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("PA00;");
        }
    } else if (strncmp(cmd, "RA", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("RA0000;");
        }
    } else if (strncmp(cmd, "GT", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("GT000;");
        }
    } else if (strncmp(cmd, "PC", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("PC005;");
        }
    } else if (strncmp(cmd, "FW", 2) == 0) {
        if (cmd[2] == ';') {
            cat_reply("FW0000;");
        }
    } else if (strncmp(cmd, "TX", 2) == 0) {
        static uint8_t tx_status = 0;

        // A TX parancsban lekérdezi vagy módosítja a jelenlegi adásállapot-jelzőt.
        if (cmd[2] == ';') {
            // Visszaadja az adásállapot-jelzőt.
            cat_reply("TX%d;", tx_status);
        } else if (cmd[2] == '1') {
            // Adásmódot jelez; tényleges adófunkciót nem indít.
            tx_status = 1;
        } else if (cmd[2] == '0') {
            // Vételi módot jelez.
            tx_status = 0;
        } else {
            // Ismeretlen TX-paraméter esetén hibaválaszt küld.
            cat_reply("?;");
        }

    } else if (strncmp(cmd, "ZUP", 3) == 0) {
        if (command_length == 135 && cmd[134] == ';') {

            uint32_t channel_number;
            if (!parse_hex_field(&cmd[3], 3, channel_number) || channel_number >= num_chans) {
                cat_reply("?;");
                return;
            }

            uint32_t words[16];
            for (uint8_t word_idx = 0; word_idx < 16; ++word_idx) {
                if (!parse_hex_field(&cmd[(word_idx * 8) + 6], 8, words[word_idx])) {
                    cat_reply("?;");
                    return;
                }
            }

            s_memory_channel memory_channel;
            memcpy(&memory_channel, words, sizeof(memory_channel));
            memory_store_channel(memory_channel, channel_number, settings, receiver, settings_to_apply);
            cat_reply("ZUP%03lx;", channel_number);

        } else {
            cat_reply("?;");
        }
    } else if (strncmp(cmd, "ZDN", 3) == 0) {
        if (command_length == 7 && cmd[6] == ';') {
            uint32_t channel_number;
            if (!parse_hex_field(&cmd[3], 3, channel_number) || channel_number >= num_chans) {
                cat_reply("?;");
                return;
            }

            cat_reply("ZDN%03lx", channel_number);
            s_memory_channel memory_channel = get_channel(channel_number);
            uint32_t words[16];
            memcpy(words, &memory_channel, sizeof(memory_channel));
            for (uint8_t word_idx = 0; word_idx < 16; ++word_idx) {
                cat_reply("%08lx", words[word_idx]);
            }
            cat_reply(";");

        } else {
            cat_reply("?;");
        }
    } else {
        // Unknown command
        cat_reply("?;");
    }

    // apply settings to receiver
    apply_settings_to_rx(receiver, settings_to_apply, settings, false, settings_changed);
}
