#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

/**
 * Rögzített méretű bájtsor a diagnosztikai napló számára.
 *
 * A tároló önmagában nem szinkronizált; több mag esetén a hívónak kell
 * védenie minden műveletet. A be nem férő bájtok számát megőrzi, és
 * túlcsordulás helyett a számláló maximális értékénél megállítja.
 */
class DiagnosticLogBuffer {
  public:
    static constexpr size_t CAPACITY = 1024;

    /**
     * A szabad hely erejéig hozzáfűzi az adatokat a pufferhez.
     * @param data A beolvasandó bájtok címe.
     * @param length A beolvasandó bájtok száma.
     * @return A ténylegesen eltárolt bájtok száma.
     */
    constexpr size_t push(const char *data, size_t length) {
        size_t accepted = 0;
        while (accepted < length && size_ < CAPACITY) {
            data_[(head_ + size_) % CAPACITY] = data[accepted++];
            ++size_;
        }
        addDropped(length - accepted);
        return accepted;
    }

    /**
     * Kiveszi a legrégebbi adatokat a pufferből.
     * @param destination A kivett bájtokat fogadó tömb.
     * @param maximum A fogadó tömb mérete bájtban.
     * @return A ténylegesen kivett bájtok száma.
     */
    constexpr size_t pop(char *destination, size_t maximum) {
        size_t count = 0;
        while (count < maximum && size_ > 0) {
            destination[count++] = data_[head_];
            head_ = (head_ + 1) % CAPACITY;
            --size_;
        }
        return count;
    }

    /**
     * Hozzáadja az elveszett bájtok számát a telítődő hibaszámlálóhoz.
     * @param count Az elveszett bájtok száma.
     */
    constexpr void addDropped(size_t count) {
        const uint32_t remaining = std::numeric_limits<uint32_t>::max() - dropped_;
        dropped_ += count > remaining ? remaining : static_cast<uint32_t>(count);
    }

    /**
     * Kiolvassa és törli az elveszett bájtok számát.
     * @return Az előző kiolvasás óta elveszett bájtok száma.
     */
    constexpr uint32_t takeDropped() {
        const uint32_t result = dropped_;
        dropped_ = 0;
        return result;
    }

  private:
    char data_[CAPACITY]{}; // A puffer tárolója.
    size_t head_ = 0;       // A puffer fejének indexe.
    size_t size_ = 0;       // A pufferben jelenleg tárolt bájtok száma.
    uint32_t dropped_ = 0;  // A telítődő hibaszámláló az elveszett bájtok számára.
};
