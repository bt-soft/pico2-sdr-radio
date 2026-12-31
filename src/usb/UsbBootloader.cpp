/**
 * @file UsbBootloader.cpp
 *
 * A TinyUSB CDC-portjain érkező 1200 bps-es feltöltési kérést kezeli.
 * Ezzel lehetővé teszi, hogy a gazdagép 1200 bps-es resetkéréssel indítsa a BOOTSEL módot és
 * a VS Code vagy más fejlesztői eszközök képesek legyenek a BOOTSEL módot aktiválni.
 */
#include <pico/bootrom.h>
#include <tusb.h>

namespace {
struct cdc_upload_state {
    uint32_t baud_rate = 0;
    bool dtr = false;
};

// A CDC-portok állapotát tárolja a feltöltési reset kezeléséhez.
cdc_upload_state cdc_states[CFG_TUD_CDC]{};

/**
 * BOOTSEL módba indítja az RP2350-et, ha a CDC-port 1200 bps-es resetet kér.
 * @param interface_index A TinyUSB CDC-port sorszáma.
 */
void reset_to_bootloader_if_requested(uint8_t interface_index) {
    if (interface_index < CFG_TUD_CDC && cdc_states[interface_index].baud_rate == 1200 && !cdc_states[interface_index].dtr) {
        reset_usb_boot(0, 0);
    }
}
} // namespace

/**
 * Elmenti a gazdagép által kért CDC-adatsebességet.
 * @param interface_index A TinyUSB CDC-port sorszáma.
 * @param line_coding A gazdagép által küldött soros beállítások.
 */
extern "C" void tud_cdc_line_coding_cb(uint8_t interface_index, cdc_line_coding_t const *line_coding) {
    if (interface_index >= CFG_TUD_CDC || line_coding == nullptr) {
        return;
    }

    cdc_states[interface_index].baud_rate = line_coding->bit_rate;
    reset_to_bootloader_if_requested(interface_index);
}

/**
 * Elmenti a CDC-port DTR-állapotát, és ellenőrzi a feltöltési resetkérést.
 * @param interface_index A TinyUSB CDC-port sorszáma.
 * @param dtr Igaz, ha a gazdagép megnyitva tartja a portot.
 * @param rts A gazdagép RTS-állapota; a feltöltési resethez nem használt.
 */
extern "C" void tud_cdc_line_state_cb(uint8_t interface_index, bool dtr, bool rts) {
    (void)rts;
    if (interface_index >= CFG_TUD_CDC) {
        return;
    }

    cdc_states[interface_index].dtr = dtr;
    reset_to_bootloader_if_requested(interface_index);
}
