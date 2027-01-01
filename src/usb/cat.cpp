/** @file cat.cpp
 * A soros CAT-parancsok (Computer Aided Transceiver) feldolgozása és válaszok továbbítása TinyUSB-n.
 */

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <hardware/sync.h>
#include <pico/stdlib.h>
#include <tusb.h>

#include "cat.h"
#include "cat_protocol.h"
#include "settings.h"

namespace {
constexpr size_t CAT_RESPONSE_CAPACITY = 256;
constexpr size_t CAT_BUFFER_CAPACITY = 256;
constexpr size_t CAT_COMMAND_CAPACITY = CAT_BUFFER_CAPACITY + 1;

char cat_response[CAT_RESPONSE_CAPACITY];
size_t cat_response_length = 0;
size_t cat_response_sent = 0;
char cat_vfo_receive = '0';
char cat_vfo_transmit = '0';
uint8_t cat_tx_status = 0;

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
        // A TinyUSB időzítős kiszolgálása nem szakíthatja meg a CDC-műveletet.
        const uint32_t interrupts = save_and_disable_interrupts();
        cat_response_sent += tud_cdc_write(cat_response + cat_response_sent, cat_response_length - cat_response_sent);
        tud_cdc_write_flush();
        restore_interrupts(interrupts);
    }
    if (cat_response_sent < cat_response_length) {
        return false;
    }
    cat_response_length = 0;
    cat_response_sent = 0;
    return true;
}

/**
 * Körpufferben tárolja a bejövő USB CDC adatokat és a pontosvesszővel
 * lezárt CAT-parancsokat szolgáltatja.
 */
class CatInputBuffer {
  public:
    /**
     * Beolvassa a rendelkezésre álló USB CDC adatokat a körpufferbe.
     */
    void receive() {
        const uint32_t free_bytes = CAT_BUFFER_CAPACITY - items_;
        const uint32_t bytes_to_end = std::min(CAT_BUFFER_CAPACITY - write_index_, free_bytes);
        if (bytes_to_end > 0) {
            const uint32_t interrupts = save_and_disable_interrupts();
            const uint32_t bytes_read = tud_cdc_read(buffer_ + write_index_, bytes_to_end);
            restore_interrupts(interrupts);
            items_ += bytes_read;
            write_index_ = (write_index_ + bytes_read) % CAT_BUFFER_CAPACITY;
        }
    }

    /**
     * Kiemel egy teljes, pontosvesszővel lezárt parancsot a körpufferből.
     * @param command A kiemelt, nullával lezárt parancs célja.
     * @param command_length A lezáró pontosvesszőt is tartalmazó parancshossz.
     * @return Igaz, ha egy teljes parancs kiemelésére került sor.
     */
    bool take_command(char (&command)[CAT_COMMAND_CAPACITY], uint32_t &command_length) {
        if (items_ == 0) {
            return false;
        }

        const uint32_t bytes_to_end = std::min(items_, CAT_BUFFER_CAPACITY - read_index_);
        const uint32_t bytes_remaining = items_ - bytes_to_end;
        memcpy(command, buffer_ + read_index_, bytes_to_end);
        memcpy(command + bytes_to_end, buffer_, bytes_remaining);

        char *command_end = static_cast<char *>(memchr(command, ';', items_));
        if (discarding_oversized_command_) {
            const uint32_t discarded = command_end == nullptr ? items_ : static_cast<uint32_t>(command_end - command + 1);
            consume(discarded);
            if (command_end != nullptr) {
                discarding_oversized_command_ = false;
            }
            return false;
        }

        if (command_end == nullptr) {
            if (items_ == CAT_BUFFER_CAPACITY) {
                items_ = 0;
                read_index_ = 0;
                write_index_ = 0;
                discarding_oversized_command_ = true;
                cat_reply("?;");
            }
            return false;
        }

        command_length = static_cast<uint32_t>(command_end - command + 1);
        consume(command_length);
        command[command_length] = '\0';
        return true;
    }

  private:
    char buffer_[CAT_BUFFER_CAPACITY]{};
    uint32_t read_index_ = 0;
    uint32_t write_index_ = 0;
    uint32_t items_ = 0;
    bool discarding_oversized_command_ = false;

    /**
     * Törli a körpufferből a feldolgozott adatokat.
     * @param count A körpufferből törlendő bájtok száma.
     */
    void consume(uint32_t count) {
        read_index_ = (read_index_ + count) % CAT_BUFFER_CAPACITY;
        items_ -= count;
    }
};

/** Egy állandó válaszú lekérdezési parancs és a hozzá tartozó válasz. */
struct FixedCommand {
    const char *command;
    const char *response;
};

/** Állandó válaszú CAT-parancsok tömbje. */
constexpr FixedCommand FIXED_COMMANDS[] = {
    {"AI", "AI0;"},   {"ID", "ID020;"},   {"XT", "XT1;"},    {"RT", "RT1;"},      {"RC", "RC;"},          {"FL", "FL0;"},     {"PS", "PS1;"},
    {"VX", "VX0;"},   {"RS", "RS0;"},     {"AC", "AC010;"},  {"SL", "SL00;"},     {"SH", "SH00;"},        {"IS", "IS+0000;"}, {"PR", "PR0;"},
    {"NB", "NB0;"},   {"LK", "LK00;"},    {"MG", "MG000;"},  {"PL", "PL000000;"}, {"VD", "VD0000;"},      {"VG", "VG000;"},   {"BC", "BC0;"},
    {"ML", "ML000;"}, {"NR", "NR0;"},     {"SD", "SD0000;"}, {"KS", "KS010;"},    {"EX", "EX000000000;"}, {"RL", "RL00;"},    {"SQ", "SQ0000;"},
    {"RG", "RG000;"}, {"RM", "RM10000;"}, {"PA", "PA00;"},   {"RA", "RA0000;"},   {"GT", "GT000;"},       {"PC", "PC005;"},   {"FW", "FW0000;"},
};

/**
 * Teljesíti az állandó válaszú kétbetűs lekérdezési parancsokat.
 * @param command A nullával lezárt CAT-parancs.
 * @param command_length A pontosvesszőt is tartalmazó parancshossz.
 * @return Igaz, ha a parancsot ez a kezelő felismerte.
 */
bool handle_fixed_command(const char *command, uint32_t command_length) {
    if (command_length != 3 || command[2] != ';') {
        return false;
    }
    for (const FixedCommand &entry : FIXED_COMMANDS) {
        if (strncmp(command, entry.command, 2) == 0) {
            cat_reply("%s", entry.response);
            return true;
        }
    }
    return false;
}

/**
 * Egyesíti a CAT-parancsokhoz szükséges vevő- és beállítási állapotot.
 */
class CatCommandContext {
  public:
    /**
     * Létrehozza a parancsfeldolgozó állapotot.
     * @param settings_to_apply A vevőnek alkalmazandó beállítások.
     * @param status A vevő lekérdezhető állapota.
     * @param receiver A vevő objektuma.
     * @param settings A kezelőfelület beállításai.
     */
    CatCommandContext(rx_settings &settings_to_apply, rx_status &status, rx &receiver, s_settings &settings)
        : settings_to_apply_(settings_to_apply), status_(status), receiver_(receiver), settings_(settings) {}

    /**
     * Egy teljes CAT-parancsot feléldolgoz és beállítja a változásjelzőt.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle(const char *command, uint32_t command_length) {
        if (command_length < 3 || memchr(command, '\0', command_length) != nullptr) {
            cat_reply("?;");
            return;
        }

        if (handle_fixed_command(command, command_length)) {
            return;
        }

        if (strncmp(command, "FA", 2) == 0 || strncmp(command, "FB", 2) == 0) {
            handle_frequency(command, command_length);

        } else if (strncmp(command, "SM", 2) == 0) {
            handle_signal_meter(command, command_length);

        } else if (strncmp(command, "MD", 2) == 0) {
            handle_mode(command, command_length);

        } else if (strncmp(command, "IF", 2) == 0) {
            handle_if_query(command);

        } else if (strncmp(command, "FR", 2) == 0) {
            handle_vfo_selection(command, command_length, cat_vfo_receive);

        } else if (strncmp(command, "FT", 2) == 0) {
            handle_vfo_selection(command, command_length, cat_vfo_transmit);

        } else if (strncmp(command, "AG", 2) == 0) {
            handle_volume(command, command_length);

        } else if (strncmp(command, "TX", 2) == 0) {
            handle_tx(command);

        } else if (strncmp(command, "ZUP", 3) == 0) {
            handle_memory_upload(command, command_length);

        } else if (strncmp(command, "ZDN", 3) == 0) {
            handle_memory_download(command, command_length);

        } else {
            cat_reply("?;");
        }
    }

    /**
     * Lekérdezi, hogy a parancsfeldolgozás módosított-e vevőbeállítást.
     * @return Igaz, ha a beállításokat újra kell alkalmazni.
     */
    bool settings_changed() const { return settings_changed_; }

  private:
    rx_settings &settings_to_apply_;
    rx_status &status_;
    rx &receiver_;
    s_settings &settings_;
    bool settings_changed_ = false;

    /**
     * A frekvencia lekérdezését vagy beállítását kezeli.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle_frequency(const char *command, uint32_t command_length) {
        if (command[2] == ';') {
            cat_reply("FA%011lu;", settings_.channel.frequency);
            return;
        }
        constexpr uint32_t MAX_CAT_FREQUENCY_HZ = 30000000;
        uint32_t frequency_hz = 0;
        if (parse_decimal_field(command + 2, command_length - 3, MAX_CAT_FREQUENCY_HZ, frequency_hz)) {
            settings_.channel.frequency = frequency_hz;
            settings_changed_ = true;
        } else {
            cat_reply("?;");
        }
    }

    /**
     * Lekérdezi a jelszintmérő értékét.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle_signal_meter(const char *command, uint32_t command_length) {
        if (!((command_length == 3 && command[2] == ';') || (command_length == 4 && command[3] == ';'))) {
            cat_reply("?;");
            return;
        }
        receiver_.access(false);
        const float power_dbm = status_.signal_strength_dBm;
        receiver_.release();
        constexpr float MINIMUM_DBM = -127.0f;
        constexpr float DBM_RANGE = 114.0f;
        constexpr float METER_MAXIMUM = 32.0f;
        float power_scaled = 20.0f * ((power_dbm - MINIMUM_DBM) / DBM_RANGE);
        power_scaled = std::min(METER_MAXIMUM, power_scaled);
        power_scaled = std::max(0.0f, power_scaled);
        cat_reply("SM%05X;", static_cast<uint16_t>(power_scaled));
    }

    /**
     * Lekérdezi vagy beállítja a demodulációs módot.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle_mode(const char *command, uint32_t command_length) {
        constexpr char MODE_TRANSLATION[] = "551243";
        if (command[2] == ';') {
            cat_reply("MD%c;", MODE_TRANSLATION[settings_.channel.mode]);
            return;
        }
        if (command_length != 4) {
            cat_reply("?;");
            return;
        }
        switch (command[2]) {
            case '1':
                settings_.channel.mode = MODE_LSB;
                settings_changed_ = true;
                break;
            case '2':
                settings_.channel.mode = MODE_USB;
                settings_changed_ = true;
                break;
            case '3':
                settings_.channel.mode = MODE_CW;
                settings_changed_ = true;
                break;
            case '4':
                settings_.channel.mode = MODE_FM;
                settings_changed_ = true;
                break;
            case '5':
                settings_.channel.mode = MODE_AM;
                settings_changed_ = true;
                break;
            default:
                cat_reply("?;");
                break;
        }
    }

    /**
     * A középfrekvencia státuszaképarancsát kezeli.
     * @param command A nullával lezárt CAT-parancs.
     */
    void handle_if_query(const char *command) {
        constexpr char MODE_TRANSLATION[] = "551243";
        if (command[2] == ';') {
            cat_reply("IF%011lu     +0000000000%c%c00000 ;", settings_.channel.frequency, MODE_TRANSLATION[settings_.channel.mode], cat_vfo_receive);
        } else {
            cat_reply("?;");
        }
    }

    /**
     * Lekérdezi vagy beállítja a vevő vagy adó VFO-kiválasztását.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     * @param vfo A módosítandó VFO állapotváltozó.
     */
    void handle_vfo_selection(const char *command, uint32_t command_length, char &vfo) {
        if (command[2] == ';') {
            cat_reply("%.*s%c;", 2, command, vfo);
        } else if (command_length == 4) {
            vfo = command[2];
        } else {
            cat_reply("?;");
        }
    }

    /**
     * Lekérdezi vagy beállítja a globális hangerőt.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle_volume(const char *command, uint32_t command_length) {
        constexpr uint32_t VOLUME_SCALE = 24;
        constexpr uint32_t MAX_CAT_VOLUME = 999;
        constexpr uint32_t MAX_RADIO_VOLUME = 9;
        if (command_length == 4 && command[2] == '0' && command[3] == ';') {
            cat_reply("AG%03lu;", static_cast<uint32_t>(settings_.global.volume * 24));
            return;
        }
        uint32_t volume = 0;
        if (command_length <= 4 || command[2] != '0' || !parse_decimal_field(command + 3, command_length - 4, MAX_CAT_VOLUME, volume)) {
            cat_reply("?;");
            return;
        }
        settings_.global.volume = std::min(volume / VOLUME_SCALE, MAX_RADIO_VOLUME);
        settings_changed_ = true;
    }

    /**
     * Lekérdezi vagy módosítja a CAT adásállapot-jelzőt.
     * @param command A nullával lezárt CAT-parancs.
     */
    void handle_tx(const char *command) {
        if (command[2] == ';') {
            cat_reply("TX%d;", cat_tx_status);
        } else if (command[2] == '1' && command[3] == ';') {
            cat_tx_status = 1;
        } else if (command[2] == '0' && command[3] == ';') {
            cat_tx_status = 0;
        } else {
            cat_reply("?;");
        }
    }

    /**
     * Feltölti és flashre menti egy memória csatorna adatait.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle_memory_upload(const char *command, uint32_t command_length) {
        constexpr uint32_t ZUP_LENGTH = 135;
        if (command_length != ZUP_LENGTH || command[134] != ';') {
            cat_reply("?;");
            return;
        }
        uint32_t channel_number = 0;
        if (!parse_hex_field(&command[3], 3, channel_number) || channel_number >= NUM_CHANS) {
            cat_reply("?;");
            return;
        }
        uint32_t words[16];
        for (uint32_t word_index = 0; word_index < 16; ++word_index) {
            if (!parse_hex_field(&command[(word_index * 8) + 6], 8, words[word_index])) {
                cat_reply("?;");
                return;
            }
        }
        s_memory_channel memory_channel;
        memcpy(&memory_channel, words, sizeof(memory_channel));
        memory_store_channel(memory_channel, channel_number, settings_, receiver_, settings_to_apply_);
        cat_reply("ZUP%03lx;", channel_number);
    }

    /**
     * Letölti egy memória csatorna adatait.
     * @param command A nullával lezárt CAT-parancs.
     * @param command_length A pontosvesszőt is tartalmazó parancshossz.
     */
    void handle_memory_download(const char *command, uint32_t command_length) {
        if (command_length != 7 || command[6] != ';') {
            cat_reply("?;");
            return;
        }
        uint32_t channel_number = 0;
        if (!parse_hex_field(&command[3], 3, channel_number) || channel_number >= NUM_CHANS) {
            cat_reply("?;");
            return;
        }
        cat_reply("ZDN%03lx", channel_number);
        s_memory_channel memory_channel = get_channel(channel_number);
        uint32_t words[16];
        memcpy(words, &memory_channel, sizeof(memory_channel));
        for (uint32_t word_index = 0; word_index < 16; ++word_index) {
            cat_reply("%08lx", words[word_index]);
        }
        cat_reply(";");
    }
};

} // namespace

/**
 * Feldolgozza a soros CAT-parancsokat és kezeli a válaszok küldését.
 * @param settings_to_apply Az alkalmazandó vevőbeállítások.
 * @param status A vevő állapota.
 * @param receiver A vevő objektuma.
 * @param settings A globális beállítások.
 */
void process_cat_control(rx_settings &settings_to_apply, rx_status &status, rx &receiver, s_settings &settings) {
    static CatInputBuffer input_buffer;

    if (!tud_inited() || !flush_cat_response()) {
        return;
    }

    input_buffer.receive();

    char command[CAT_COMMAND_CAPACITY];
    uint32_t command_length = 0;
    if (!input_buffer.take_command(command, command_length)) {
        return;
    }

    CatCommandContext context(settings_to_apply, status, receiver, settings);
    context.handle(command, command_length);
    apply_settings_to_rx(receiver, settings_to_apply, settings, false, context.settings_changed());
}
