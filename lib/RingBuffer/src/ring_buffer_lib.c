/**
 * @file ring_buffer_lib.c
 * @brief Körpufferek kezelésére szolgáló függvények.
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

#include "pico/assert.h"
#include "ring_buffer_lib.h"

/**
 * Kezdeti állapotba állítja a körpuffert és a választott zárolást.
 * @param ring_buf Az inicializálandó puffer állapota.
 * @param buf A hívó által biztosított tároló.
 * @param buf_len A tároló nem nulla kapacitása.
 * @param lock_num Kétmagos módban a hívó által lefoglalt spinlock száma.
 * @param critical_section_data Egy mag esetén az alkalmazás zárolási adata.
 */
#if RING_BUFFER_MULTICORE_SUPPORT
void ring_buffer_init(ring_buffer_t *ring_buf, uint8_t* buf, RING_BUFFER_SIZE_TYPE buf_len, uint lock_num)
#else
void ring_buffer_init(ring_buffer_t *ring_buf, uint8_t* buf, RING_BUFFER_SIZE_TYPE buf_len, uint32_t critical_section_data)
#endif
{
    assert(ring_buf);
    assert(buf);
    assert(buf_len > 0);
    ring_buf->buf = buf;
    ring_buf->bufsize = buf_len;
    ring_buf->in_idx = 0;
    ring_buf->out_idx = 0;
    ring_buf->num_buffered = 0;
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_init_with_lock_num(&ring_buf->crit, lock_num);
#else
    ring_buf->critical_section_data = critical_section_data;
#endif
}

/**
 * A szabad hely erejéig bájtokat ír a már zárolt körpufferbe.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok.
 * @param nvals A beírandó bájtok száma.
 * @return A ténylegesen eltárolt bájtok száma.
 */
static RING_BUFFER_SIZE_TYPE ring_buffer_push_core(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals)
{
    assert(ring_buf);
    assert(vals);
    RING_BUFFER_SIZE_TYPE npushed = 0;
    for (RING_BUFFER_SIZE_TYPE idx = 0; ring_buf->num_buffered < ring_buf->bufsize && idx < nvals; idx++) {
        ring_buf->buf[ring_buf->in_idx] = vals[idx];
        ring_buf->in_idx = ((ring_buf->in_idx+1) % ring_buf->bufsize);
        ++ring_buf->num_buffered;
        ++npushed;
    }
    return npushed;
}

/**
 * A zárolt körpufferbe ír, és szükség esetén felülírja a legrégebbi adatokat.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok.
 * @param nvals A beírandó bájtok száma.
 */
static void ring_buffer_push_ovr_core(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals)
{
    assert(ring_buf);
    assert(vals);
    for (RING_BUFFER_SIZE_TYPE idx = 0; idx < nvals; idx++) {
        ring_buf->buf[ring_buf->in_idx] = vals[idx];
        ring_buf->in_idx = ((ring_buf->in_idx+1) % ring_buf->bufsize);
        if (ring_buf->num_buffered < ring_buf->bufsize)
        {
            ++ring_buf->num_buffered;
        } else {
            // A legrégebbi bájtot az új adat felülírta.
            ring_buf->out_idx = ring_buf->in_idx;
        }
    }
}

/**
 * A megszakítások letiltása nélkül, kétmagos módban spinlockkal ír.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok.
 * @param nvals A beírandó bájtok száma.
 * @return A ténylegesen beírt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_push_unsafe(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_lock_unsafe_blocking(ring_buf->crit.spin_lock);
#endif
    RING_BUFFER_SIZE_TYPE result =  ring_buffer_push_core(ring_buf, vals, nvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_unlock_unsafe(ring_buf->crit.spin_lock);
#endif
    return result;
}

/**
 * Kritikus szakaszban ír a körpuffer szabad helyére.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok.
 * @param nvals A beírandó bájtok száma.
 * @return A ténylegesen beírt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_push(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_enter_blocking(&ring_buf->crit);
#else
    RING_BUFFER_ENTER_CRITICAL(status);
#endif
    RING_BUFFER_SIZE_TYPE result = ring_buffer_push_core(ring_buf, vals, nvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_exit(&ring_buf->crit);
#else
    RING_BUFFER_EXIT_CRITICAL(status);
#endif
    return result;
}

/**
 * Kritikus szakaszban ír, és megtelt puffer esetén felülírja a régi adatokat.
 * @param ring_buf A célpuffer állapota.
 * @param vals A bemeneti bájtok.
 * @param nvals A beírandó bájtok száma.
 */
void ring_buffer_push_ovr(ring_buffer_t *ring_buf, const uint8_t *vals, RING_BUFFER_SIZE_TYPE nvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_enter_blocking(&ring_buf->crit);
#else
    RING_BUFFER_ENTER_CRITICAL(status);
#endif
    ring_buffer_push_ovr_core(ring_buf, vals, nvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_exit(&ring_buf->crit);
#else
    RING_BUFFER_EXIT_CRITICAL(status);
#endif
}

/**
 * A megszakítások letiltása nélkül lekérdezi a puffer foglaltságát.
 * @param ring_buf A vizsgált puffer állapota.
 * @return A tárolt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_get_num_bytes_unsafe(ring_buffer_t *ring_buf)
{
    assert(ring_buf);
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_lock_unsafe_blocking(ring_buf->crit.spin_lock);
#endif
    RING_BUFFER_SIZE_TYPE num_bytes = ring_buf->num_buffered;
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_unlock_unsafe(ring_buf->crit.spin_lock);
#endif
    return num_bytes;
}

/**
 * Kritikus szakaszban lekérdezi a puffer foglaltságát.
 * @param ring_buf A vizsgált puffer állapota.
 * @return A tárolt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_get_num_bytes(ring_buffer_t *ring_buf)
{
    assert(ring_buf);
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_enter_blocking(&ring_buf->crit);
#else
    RING_BUFFER_ENTER_CRITICAL(status);
#endif

    RING_BUFFER_SIZE_TYPE num_bytes = ring_buf->num_buffered;

#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_exit(&ring_buf->crit);
#else
    RING_BUFFER_EXIT_CRITICAL(status);
#endif
    return num_bytes;
}

/**
 * A megszakítások letiltása nélkül ellenőrzi a telítettséget.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha a puffer megtelt.
 */
bool ring_buffer_is_full_unsafe(ring_buffer_t *ring_buf)
{
    assert(ring_buf);
    return ring_buffer_get_num_bytes_unsafe(ring_buf) == ring_buf->bufsize;
}

/**
 * Kritikus szakaszban ellenőrzi a telítettséget.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha a puffer megtelt.
 */
bool ring_buffer_is_full(ring_buffer_t *ring_buf)
{
    assert(ring_buf);
    return ring_buffer_get_num_bytes(ring_buf) == ring_buf->bufsize;
}

/**
 * A megszakítások letiltása nélkül ellenőrzi, üres-e a puffer.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha nincs tárolt bájt.
 */
bool ring_buffer_is_empty_unsafe(ring_buffer_t *ring_buf)
{
    RING_BUFFER_SIZE_TYPE result = ring_buffer_get_num_bytes_unsafe(ring_buf);
    return result == 0;
}

/**
 * Kritikus szakaszban ellenőrzi, üres-e a puffer.
 * @param ring_buf A vizsgált puffer állapota.
 * @return Igaz, ha nincs tárolt bájt.
 */
bool ring_buffer_is_empty(ring_buffer_t *ring_buf)
{
    RING_BUFFER_SIZE_TYPE result = ring_buffer_get_num_bytes(ring_buf);
    return result == 0;
}

/**
 * A már zárolt körpufferből kiveszi a legrégebbi bájtokat.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A bájtokat fogadó tömb.
 * @param maxvals A célterület mérete és az olvasás felső határa.
 * @return A ténylegesen kivett bájtok száma.
 */
static RING_BUFFER_SIZE_TYPE ring_buffer_pop_core(ring_buffer_t *ring_buf, uint8_t* vals, RING_BUFFER_SIZE_TYPE maxvals)
{
    assert(ring_buf);
    assert(vals);
    RING_BUFFER_SIZE_TYPE npopped = 0;
    while (ring_buf->num_buffered > 0 && npopped < maxvals) {
        vals[npopped++] = ring_buf->buf[ring_buf->out_idx];
        ring_buf->out_idx = (ring_buf->out_idx+1) % ring_buf->bufsize;
        --ring_buf->num_buffered;
    }
    return npopped;
}

/**
 * A megszakítások letiltása nélkül kiveszi a legrégebbi bájtokat.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A bájtokat fogadó tömb.
 * @param maxvals A célterület mérete és az olvasás felső határa.
 * @return A ténylegesen kivett bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_pop_unsafe(ring_buffer_t *ring_buf, uint8_t* vals, RING_BUFFER_SIZE_TYPE maxvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_lock_unsafe_blocking(ring_buf->crit.spin_lock);
#endif
    RING_BUFFER_SIZE_TYPE result =  ring_buffer_pop_core(ring_buf, vals, maxvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_unlock_unsafe(ring_buf->crit.spin_lock);
#endif
    return result;
}

/**
 * Kritikus szakaszban kiveszi a legrégebbi bájtokat.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A bájtokat fogadó tömb.
 * @param maxvals A célterület mérete és az olvasás felső határa.
 * @return A ténylegesen kivett bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_pop(ring_buffer_t *ring_buf, uint8_t *vals, RING_BUFFER_SIZE_TYPE maxvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_enter_blocking(&ring_buf->crit);
#else
    RING_BUFFER_ENTER_CRITICAL(status);
#endif
    RING_BUFFER_SIZE_TYPE result = ring_buffer_pop_core(ring_buf, vals, maxvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_exit(&ring_buf->crit);
#else
    RING_BUFFER_EXIT_CRITICAL(status);
#endif
    return result;
}

/**
 * A már zárolt körpufferből a kimeneti index módosítása nélkül másol.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A bájtokat fogadó tömb.
 * @param maxvals A célterület mérete és az olvasás felső határa.
 * @return A másolt bájtok száma, legfeljebb a tárolt bájtok száma.
 */
static RING_BUFFER_SIZE_TYPE ring_buffer_peek_core(ring_buffer_t *ring_buf, uint8_t* vals, RING_BUFFER_SIZE_TYPE maxvals)
{
    assert(ring_buf);
    assert(vals);
    RING_BUFFER_SIZE_TYPE npopped = 0;
    RING_BUFFER_SIZE_TYPE out_idx = ring_buf->out_idx;
    while (npopped < ring_buf->num_buffered && npopped < maxvals) {
        vals[npopped++] = ring_buf->buf[out_idx];
        out_idx = (out_idx+1) % ring_buf->bufsize;
    }
    return npopped;
}

/**
 * A megszakítások letiltása és az adatok kivétele nélkül másol.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A bájtokat fogadó tömb.
 * @param maxvals A célterület mérete és az olvasás felső határa.
 * @return A másolt bájtok száma, legfeljebb a tárolt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_peek_unsafe(ring_buffer_t *ring_buf, uint8_t* vals, RING_BUFFER_SIZE_TYPE maxvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_lock_unsafe_blocking(ring_buf->crit.spin_lock);
#endif
    RING_BUFFER_SIZE_TYPE result =  ring_buffer_peek_core(ring_buf, vals, maxvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    spin_unlock_unsafe(ring_buf->crit.spin_lock);
#endif
    return result;
}

/**
 * Kritikus szakaszban, az adatok kivétele nélkül másol.
 * @param ring_buf A forráspuffer állapota.
 * @param vals A bájtokat fogadó tömb.
 * @param maxvals A célterület mérete és az olvasás felső határa.
 * @return A másolt bájtok száma, legfeljebb a tárolt bájtok száma.
 */
RING_BUFFER_SIZE_TYPE ring_buffer_peek(ring_buffer_t *ring_buf, uint8_t *vals, RING_BUFFER_SIZE_TYPE maxvals)
{
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_enter_blocking(&ring_buf->crit);
#else
    RING_BUFFER_ENTER_CRITICAL(status);
#endif
    RING_BUFFER_SIZE_TYPE result = ring_buffer_peek_core(ring_buf, vals, maxvals);
#if RING_BUFFER_MULTICORE_SUPPORT
    critical_section_exit(&ring_buf->crit);
#else
    RING_BUFFER_EXIT_CRITICAL(status);
#endif
    return result;
}
