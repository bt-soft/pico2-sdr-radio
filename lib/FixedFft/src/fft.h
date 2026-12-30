/** @file fft.h A fixpontos Fourier-transzformáció felülete. */
#ifndef FFT_H_
#define FFT_H_
#include <cstdint>
#include <cmath>

const uint8_t fraction_bits = 14;
const int16_t K  =  (1 << (fraction_bits - 1));

/**
 * Feltölti az FFT forgatási tényezőit tartalmazó szinusz- és koszinusztáblát.
 * A transzformációk használata előtt egyszer meg kell hívni.
 */
void fft_initialise();
/**
 * Helyben végrehajtja a komplex, fixpontos előre irányuló FFT-t.
 * @param reals A 2^m bemeneti, majd kimeneti valós komponens tömbje.
 * @param imaginaries A 2^m bemeneti, majd kimeneti képzetes komponens tömbje.
 * @param m A transzformáció hosszának kettes alapú kitevője; legfeljebb 8.
 * @param scale Fenntartott kompatibilitási paraméter; a jelenlegi kód nem használja.
 */
void fixed_fft(int16_t reals[], int16_t imaginaries[], unsigned m, bool scale=true);
/**
 * Helyben végrehajtja az inverz transzformációt a két komponens felcserélésével.
 * @param reals A 2^m bemeneti, majd kimeneti valós komponens tömbje.
 * @param imaginaries A 2^m bemeneti, majd kimeneti képzetes komponens tömbje.
 * @param m A transzformáció hosszának kettes alapú kitevője; legfeljebb 8.
 */
void fixed_ifft(int16_t reals[], int16_t imaginaries[], unsigned m);

/**
 * Lebegőpontos számot alakít a könyvtár 14 törtrészes bites formátumára.
 * @param float_value Az átalakítandó érték.
 * @return A kerekített fixpontos érték; a hívó felel a reprezentálható tartományért.
 */
static inline int16_t float2fixed(float float_value) {
        return round(float_value * (1 << fraction_bits));
}

/**
 * Két 14 törtrészes bites fixpontos értéket szoroz és visszaskáláz.
 * @param a Az első tényező.
 * @param b A második tényező.
 * @return A visszaskálázott és kerekített szorzat.
 */
static inline int16_t product(int16_t a, int16_t b) {
        return ((static_cast<int32_t>(b) * a)+K) >> fraction_bits;
}

#endif
