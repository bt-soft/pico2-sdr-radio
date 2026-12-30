#pragma once

#include <Arduino.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <pico/critical_section.h>

#include "DiagnosticLogBuffer.h"

/**
 * Két magról használható, pufferelt USB-s diagnosztikai naplózó.
 *
 * A producerek csak a rövid ideig zárolt memóriapufferbe írnak. A tényleges
 * USB-küldés kizárólag a core-0 update() hívásakor történik. A puffer
 * megtelésekor az üzenet vége elveszhet; az elveszett bájtok számát a
 * puffer későbbi kiürülésekor külön figyelmeztetés jelzi.
 *
 * A printf formázásának futási ideje és a két mag közötti rövid zárolás
 * nem determinisztikus, ezért időkritikus megszakításból ne használjuk.
 */
class DiagnosticLog {
  public:
    /**
     * Visszaadja a rendszer közös naplózó példányát.
     * @return A naplózó példányára mutató referencia.
     */
    static DiagnosticLog &instance();

    /**
     * Inicializálja a magok közötti szinkronizációt.
     *
     * Az első magon, a második mag felszabadítása előtt pontosan egyszer hívandó.
     */
    void begin();

    /**
     * Pufferelés nélküli C szabványos kimenetet állít be az aktuális magon.
     *
     * Mindkét magon külön meg kell hívni, mielőtt az adott mag printf-et használ.
     * @return Igaz, ha a szabványos és a hibakimenet beállítása is sikerült.
     */
    static bool configureStandardStreams();

    /**
     * Bájtsorozatot helyez el a naplópufferben USB-re várakozás nélkül.
     * @param data A naplózandó bájtok címe.
     * @param length A naplózandó bájtok száma.
     * @return A pufferbe ténylegesen bekerült bájtok száma.
     */
    size_t write(const char *data, size_t length);

    /**
     * Nullával lezárt szöveget helyez el a naplópufferben.
     * @param text Az érvényes, nullával lezárt szöveg címe.
     * @return A pufferbe ténylegesen bekerült bájtok száma.
     */
    size_t write(const char *text);

    /**
     * Arduino F() makróval megadott, nullával lezárt szöveget naplóz.
     * @param text Az érvényes, F() makróval megadott szöveg címe.
     * @return A pufferbe ténylegesen bekerült bájtok száma.
     */
    size_t write(const __FlashStringHelper *text);

    /**
     * A függőben lévő naplót részletekben továbbítja a második CDC portra.
     *
     * Kizárólag az első mag hívhatja. Kapcsolat nélkül az üzenetek a pufferben
     * maradnak; megtelt puffer esetén az új adatok egy része elveszhet.
     * A veszteségre figyelmeztető sor a puffer kiürülése után kerül sorra.
     */
    void update();

  private:
    DiagnosticLog() = default;                                // Privát konstruktor a singleton mintához.
    DiagnosticLog(const DiagnosticLog &) = delete;            // Másolat tiltva a singleton mintához.
    DiagnosticLog &operator=(const DiagnosticLog &) = delete; // Hozzárendelés tiltva a singleton mintához.

    static constexpr uint8_t cdc_interface = 1;     // A használt CDC interfész azonosítója.
    static constexpr size_t transfer_capacity = 64; // Az USB átviteli puffer kapacitása bájtban.

    critical_section_t lock_{};              // A pufferhez való hozzáférés szinkronizálására.
    DiagnosticLogBuffer buffer_{};           // A tényleges naplópuffer.
    std::atomic<bool> ready_{false};         // Jelzi, hogy a naplózó készen áll-e.
    std::atomic<uint32_t> early_dropped_{0}; // Az előzetesen elveszett bájtok száma.
    char transfer_[transfer_capacity]{};     // Az aktuális USB átviteli puffer.
    size_t transfer_length_ = 0;             // Az átviteli pufferben lévő adatok hossza.
    size_t transfer_sent_ = 0;               // Az átviteli pufferből már elküldött bájtok száma.
};