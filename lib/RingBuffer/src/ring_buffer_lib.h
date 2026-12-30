/**
 * @file ring_buffer_lib.h
 * @brief Több maggal is használható körpuffer-kezelő függvények.
 * @note A kritikus szakaszokhoz a Raspberry Pi Pico SDK szükséges.
 *
 * MIT License

 * Copyright (c) 2022 rppicomidi

 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:

 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.

 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 */
#ifndef RING_BUFFER_LIB_H
#define RING_BUFFER_LIB_H
#include "pico/stdlib.h"
#include "ring_buffer_lib_config.h"
#include <stdint.h>

// Az alapértelmezett mérettípus legfeljebb 255 bájtot tud címezni.
#ifndef RING_BUFFER_SIZE_TYPE
#define RING_BUFFER_SIZE_TYPE uint8_t
#endif
#ifndef RING_BUFFER_MULTICORE_SUPPORT
#define RING_BUFFER_MULTICORE_SUPPORT 0
#endif
#if RING_BUFFER_MULTICORE_SUPPORT
#include "pico/critical_section.h"
#else
#include "pico/sync.h"
#endif
#ifdef __cplusplus
extern "C" {
#endif
#ifndef RING_BUFFER_ENTER_CRITICAL
#define RING_BUFFER_ENTER_CRITICAL(X)                                                                                                                          \
    uint32_t X;                                                                                                                                                \
    do {                                                                                                                                                       \
        X = save_and_disable_interrupts();                                                                                                                     \
    } while (0)
#endif
#ifndef RING_BUFFER_EXIT_CRITICAL
#define RING_BUFFER_EXIT_CRITICAL(X)                                                                                                                           \
    do {                                                                                                                                                       \
        restore_interrupts(X);                                                                                                                                 \
    } while (0)
#endif

/**
 * Körpuffer állapota és a választott szinkronizáció adatai.
 */
typedef struct ring_buffer_s {
    uint8_t *buf;                       // A külső fél által biztosított tároló.
    RING_BUFFER_SIZE_TYPE bufsize;      // A tároló kapacitása bájtban.
    RING_BUFFER_SIZE_TYPE in_idx;       // A következő írás helye.
    RING_BUFFER_SIZE_TYPE out_idx;      // A legrégebbi adat helye.
    RING_BUFFER_SIZE_TYPE num_buffered; // A tárolt bájtok száma.
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_t crit; // A kétmagos védelmet biztosító kritikus szakasz.
#else
    uint32_t critical_section_data; // Az alkalmazás kritikus szakaszához tartozó adat.
#endif
} ring_buffer_t;

#if RING_BUFFER_MULTICORE_SUPPORT
/**
 * Inicializálja az üres körpuffert és a kétmagos védelmet.
 * @param ring_buf Az inicializálandó állapot.
 * @param buf A hívó által biztosított bájttároló.
 * @param buf_len A tároló nem nulla kapacitása bájtban.
 * @param lock_num A hívó által lefoglalt spinlock azonosítója.
 */
void ring_buffer_init(ring_buffer_t *ring_buf, uint8_t *buf, RING_BUFFER_SIZE_TYPE buf_len, uint lock_num);
#else
/**
 * Inicializálja az üres körpuffert egyetlen magos használathoz.
 * @param ring_buf Az inicializálandó állapot.
 * @param buf A hívó által biztosított bájttároló.
 * @param buf_len A tároló nem nulla kapacitása bájtban.
 * @param critical_section_data Az alkalmazás zárolásához tárolt adat.
 */
void ring_buffer_init(ring_buffer_t *ring_buf, uint8_t *buf, RING_BUFFER_SIZE_TYPE buf_len, uint32_t critical_section_data);
#endif

/**
 * Bájtokat ír a szabad helyre a megszakítások letiltása nélkül.
 * Kétmagos módban a spinlockot megszerzi, ezért megszakításból csak
 * a hívó által biztosított megfelelő szinkronizáció mellett használható.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok tömbje.
 * @param nvals A beírandó bájtok száma.
 * @return A ténylegesen beírt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_push_unsafe(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals);

/**
 * Kritikus szakaszban bájtokat ír a rendelkezésre álló szabad helyre.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok tömbje.
 * @param nvals A beírandó bájtok száma.
 * @return A ténylegesen beírt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_push(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals);

/**
 * Kritikus szakaszban ír; megtelt puffer esetén felülírja a legrégebbi adatot.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok tömbje.
 * @param nvals A beírandó bájtok száma.
 */
void ring_buffer_push_ovr(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals);

/**
 * Lekérdezi a tárolt bájtok számát a megszakítások letiltása nélkül.
 * @param ring_buf A vizsgált puffer állapota.
 * @return A tárolt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_get_num_bytes_unsafe(ring_buffer_t *ring_buf);

/**
 * Kritikus szakaszban lekérdezi a tárolt bájtok számát.
 * @param ring_buf A vizsgált puffer állapota.
 * @return A tárolt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_get_num_bytes(ring_buffer_t *ring_buf);

/**
 * A megszakítások letiltása nélkül megvizsgálja, hogy tele van-e a puffer.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha nincs szabad hely.
 */
bool ring_buffer_is_full_unsafe(ring_buffer_t *ring_buf);

/**
 * Kritikus szakaszban megvizsgálja, hogy tele van-e a puffer.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha nincs szabad hely.
 */
bool ring_buffer_is_full(ring_buffer_t *ring_buf);

/**
 * A megszakítások letiltása nélkül megvizsgálja, hogy üres-e a puffer.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha nincs tárolt bájt.
 */
bool ring_buffer_is_empty_unsafe(ring_buffer_t *ring_buf);

/**
 * Kritikus szakaszban megvizsgálja, hogy üres-e a puffer.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha nincs tárolt bájt.
 */
bool ring_buffer_is_empty(ring_buffer_t *ring_buf);

/**
 * A megszakítások letiltása nélkül kiveszi a legrégebbi bájtokat.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A kiolvasott bájtok célterülete.
 * @param maxvals A célterület mérete, egyben az olvasás felső határa.
 * @return A ténylegesen kivett bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_pop_unsafe(ring_buffer_t *ring_buf, uint8_t *vals, RING_BUFFER_SIZE_TYPE maxvals);

/**
 * Kritikus szakaszban kiveszi a legrégebbi bájtokat.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A kiolvasott bájtok célterülete.
 * @param maxvals A célterület mérete, egyben az olvasás felső határa.
 * @return A ténylegesen kivett bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_pop(ring_buffer_t *ring_buf, uint8_t *vals, RING_BUFFER_SIZE_TYPE maxvals);

/**
 * A megszakítások letiltása és az adatok eltávolítása nélkül olvas.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A kiolvasott bájtok célterülete.
 * @param maxvals A célterület és az olvasás felső határa.
 * @return A célterületre írt bájtok száma, legfeljebb a tárolt adatmennyiség.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_peek_unsafe(ring_buffer_t *ring_buf, uint8_t *vals, RING_BUFFER_SIZE_TYPE maxvals);

/**
 * Kritikus szakaszban, az adatok eltávolítása nélkül olvas.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A kiolvasott bájtok célterülete.
 * @param maxvals A célterület és az olvasás felső határa.
 * @return A célterületre írt bájtok száma, legfeljebb a tárolt adatmennyiség.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_peek(ring_buffer_t *ring_buf, uint8_t *vals, RING_BUFFER_SIZE_TYPE maxvals);
#ifdef __cplusplus
}
#endif
#endif // RING_BUFFER_LIB_H
