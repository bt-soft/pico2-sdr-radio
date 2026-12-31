/**
 * @file DiagnosticLog.cpp
 * A második USB CDC interfészre dolgozó diagnosztikai naplózó megvalósítása.
 */

#include "DiagnosticLog.h"

#include <hardware/sync.h>
#include <sys/types.h>
#include <tusb.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

/**
 * Visszaadja a rendszer közös naplózó példányát (Singleton).
 * @return A naplózó példányára mutató referencia.
 */
DiagnosticLog &DiagnosticLog::instance() {
    static DiagnosticLog instance; // Singleton példány létrehozása.
    return instance;               // Visszaadjuk a singleton példányt.
}

/**
 * Inicializálja a diagnosztikai naplózót.
 *
 * Ezt az első magon, a második mag felszabadítása előtt kell meghívni.
 */
void DiagnosticLog::begin() {
    critical_section_init(&lock_);
    buffer_.addDropped(early_dropped_.exchange(0, std::memory_order_relaxed));
    ready_.store(true, std::memory_order_release);
}

/**
 * Konfigurálja a szabványos kimenetet és hibakimenetet pufferelés nélkül az aktuális magon.
 *
 * Mindkét magon külön meg kell hívni, mielőtt az adott mag printf-et használ.
 * @return Igaz, ha a szabványos és a hibakimenet beállítása is sikerült.
 */
bool DiagnosticLog::configureStandardStreams() {
    const int stdout_result = std::setvbuf(stdout, nullptr, _IONBF, 0);
    const int stderr_result = std::setvbuf(stderr, nullptr, _IONBF, 0);
    return stdout_result == 0 && stderr_result == 0;
}

/**
 * A diagnosztikai naplóba írja az adatokat.
 * @param data A kiírandó adatok.
 * @param length Az adatok hossza bájtokban.
 * @return A ténylegesen elfogadott bájtok száma.
 */
size_t DiagnosticLog::write(const char *data, size_t length) {
    if (!ready_.load(std::memory_order_acquire)) {
        early_dropped_.fetch_add(static_cast<uint32_t>(length), std::memory_order_relaxed);
        return 0;
    }

    critical_section_enter_blocking(&lock_);
    const size_t accepted = buffer_.push(data, length);
    critical_section_exit(&lock_);
    return accepted;
}

/**
 * Nullával lezárt szöveget ad át a meglévő bájtsorozat-naplózónak.
 * @param text Az érvényes, nullával lezárt szöveg címe.
 * @return A pufferbe ténylegesen bekerült bájtok száma.
 */
size_t DiagnosticLog::write(const char *text) {
    return write(text, std::strlen(text));
}

/**
 * Az F() makróval megadott szöveget naplózza a Pico memóriatérképén keresztül.
 * @param text Az érvényes, F() makróval megadott szöveg címe.
 * @return A pufferbe ténylegesen bekerült bájtok száma.
 */
size_t DiagnosticLog::write(const __FlashStringHelper *text) {
    return write(reinterpret_cast<const char *>(text));
}

/**
 * Frissíti a diagnosztikai napló állapotát és továbbítja az adatokat a második USB CDC interfészen keresztül.
 * Ezt rendszeresen kell hívni a naplózott adatok továbbításához.
 */
void DiagnosticLog::update() {

    // Ellenőrizzük, hogy a napló készen áll-e, és a második USB CDC interfész csatlakoztatva van-e.
    if (!ready_.load(std::memory_order_acquire) || !tud_inited()) {
        return;
    }
    // A CDC állapotát és műveleteit az ugyanazon magon futó USB-időzítőtől védjük.
    const uint32_t connection_interrupts = save_and_disable_interrupts();
    const bool connected = tud_cdc_n_connected(CDC_INTERFACE);
    restore_interrupts(connection_interrupts);
    if (!connected) {
        return;
    }

    // Ha az előző átviteli csomag teljesen elküldésre került, új csomagot készítünk elő.
    if (transfer_sent_ == transfer_length_) {
        critical_section_enter_blocking(&lock_);
        transfer_length_ = buffer_.pop(transfer_, sizeof(transfer_));
        const uint32_t dropped = transfer_length_ == 0 ? buffer_.takeDropped() : 0;
        critical_section_exit(&lock_);
        transfer_sent_ = 0;

        if (dropped != 0) {
            const int length = std::snprintf(transfer_, sizeof(transfer_), "\r\n[LOG] Elveszett bájtok: %lu\r\n", static_cast<unsigned long>(dropped));
            if (length < 0 || static_cast<size_t>(length) >= sizeof(transfer_)) {
                critical_section_enter_blocking(&lock_);
                buffer_.addDropped(dropped);
                critical_section_exit(&lock_);
                return;
            }
            transfer_length_ = static_cast<size_t>(length);
        }
    }

    // Ha van még elküldésre váró adat, próbáljuk meg elküldeni.
    if (transfer_sent_ < transfer_length_) {
        const uint32_t interrupts = save_and_disable_interrupts();
        transfer_sent_ += tud_cdc_n_write(CDC_INTERFACE, transfer_ + transfer_sent_, transfer_length_ - transfer_sent_);
        tud_cdc_n_write_flush(CDC_INTERFACE);
        restore_interrupts(interrupts);
    }
}

/**
 * A C-könyvtár szabványos kimenetét a diagnosztikai pufferbe irányítja.
 * @param fd A C-könyvtár által megadott fájlleíró.
 * @param data A kiírandó bájtok címe.
 * @param length A kiírandó bájtok száma.
 * @return A kért hossz, vagy -1 érvénytelen fájlleírónál; az esetleges
 *         puffer-túlcsordulást a naplózó külön jelzi.
 */
extern "C" ssize_t _write(int fd, const void *data, size_t length) {
    if (fd != 1 && fd != 2) {
        errno = EBADF;
        return -1;
    }
    DiagnosticLog::instance().write(static_cast<const char *>(data), length);
    return static_cast<ssize_t>(length);
}
