/**
 * @file noise_reduction.cpp
 * FFT-rekeszenkénti, becslésalapú zajcsökkentés.
 */

#include <algorithm>
#include <cstdint>
#include <iostream>

#include "noise_reduction.h"
#include "utils.h"

const int8_t magnitude_smoothing = 3;
const uint8_t fraction_bits = 15u;
const int32_t scaling = (1 << fraction_bits) - 1;

// Az adaptív küszöbtábla eredeti generátora: simulations/noise_canceler_constants.py.
const uint32_t adaptive_threshold_low = (scaling * 1);     // Alacsony adaptív küszöb
const uint32_t adaptive_threshold_high = (scaling * 6);    // Magas adaptív küszöb
const uint32_t snr_lin_low = 0.5623413251903491 * scaling; // Alacsony SNR lineáris skálán
const uint32_t snr_lin_high = 10.0 * scaling;              // Magas SNR lineáris skálán
const uint32_t snr_lut_scale = 818u;                       // SNR LUT skálázási tényező
// Az adaptív küszöbtábla (LUT) értékei.
static const uint32_t adaptive_threshold_lut[] = {
    196602, 194126, 191753, 189476, 187285, 185176, 183143, 181179, 179281, 177445, 175665, 173940, 172265, 170639, 169057, 167518, 166020, 164560, 163137,
    161748, 160393, 159069, 157775, 156510, 155272, 154061, 152874, 151713, 150574, 149458, 148363, 147289, 146234, 145199, 144183, 143184, 142202, 141237,
    140289, 139355, 138437, 137534, 136644, 135768, 134906, 134056, 133219, 132394, 131580, 130779, 129988, 129208, 128439, 127680, 126931, 126191, 125462,
    124741, 124029, 123327, 122632, 121947, 121269, 120599, 119937, 119283, 118636, 117996, 117364, 116738, 116119, 115507, 114902, 114303, 113710, 113123,
    112542, 111967, 111397, 110834, 110276, 109723, 109176, 108634, 108097, 107565, 107037, 106515, 105998, 105485, 104977, 104473, 103973, 103478, 102988,
    102501, 102019, 101540, 101066, 100596, 100129, 99666,  99207,  98752,  98300,  97852,  97407,  96966,  96528,  96093,  95662,  95234,  94809,  94387,
    93969,  93553,  93141,  92731,  92325,  91921,  91520,  91122,  90727,  90334,  89944,  89557,  89172,  88790,  88411,  88034,  87659,  87287,  86918,
    86550,  86186,  85823,  85463,  85105,  84749,  84395,  84044,  83695,  83348,  83003,  82660,  82319,  81980,  81643,  81308,  80975,  80644,  80315,
    79988,  79663,  79340,  79018,  78698,  78380,  78064,  77749,  77437,  77126,  76816,  76508,  76202,  75898,  75595,  75294,  74994,  74696,  74400,
    74105,  73812,  73520,  73229,  72940,  72653,  72367,  72082,  71799,  71517,  71237,  70958,  70680,  70404,  70129,  69855,  69583,  69312,  69042,
    68773,  68506,  68240,  67975,  67712,  67449,  67188,  66928,  66670,  66412,  66156,  65900,  65646,  65393,  65141,  64891,  64641,  64392,  64145,
    63898,  63653,  63409,  63165,  62923,  62682,  62442,  62203,  61964,  61727,  61491,  61256,  61022,  60788,  60556,  60325,  60094,  59865,  59636,
    59408,  59182,  58956,  58731,  58507,  58283,  58061,  57839,  57619,  57399,  57180,  56962,  56745,  56528,  56313,  56098,  55884,  55671,  55458,
    55247,  55036,  54826,  54617,  54408,  54200,  53993,  53787,  53582,  53377,  53173,  52969,  52767,  52565,  52364,  52163,  51964,  51765,  51566,
    51369,  51172,  50975,  50780,  50585,  50391,  50197,  50004,  49812,  49620,  49429,  49239,  49049,  48860,  48671,  48483,  48296,  48110,  47924,
    47738,  47553,  47369,  47185,  47002,  46820,  46638,  46457,  46276,  46096,  45916,  45737,  45559,  45381,  45204,  45027,  44851,  44675,  44500,
    44325,  44151,  43978,  43805,  43632,  43460,  43289,  43118,  42947,  42777,  42608,  42439,  42271,  42103,  41935,  41768,  41602,  41436,  41271,
    41106,  40941,  40777,  40613,  40450,  40288,  40125,  39964,  39803,  39642,  39481,  39321,  39162,  39003,  38844,  38686,  38529,  38371,  38215,
    38058,  37902,  37747,  37592,  37437,  37283,  37129,  36975,  36822,  36670,  36518,  36366,  36214,  36063,  35913,  35763,  35613,  35463,  35314,
    35166,  35018,  34870,  34722,  34575,  34428,  34282,  34136,  33991,  33845,  33701,  33556,  33412,  33268,  33125,  32982,  32839,
};

/**
 * A kijelölt FFT-rekeszek I/Q komponenseit becsült jel/zaj arány alapján csillapítja.
 * A jel- és zajbecslések, valamint a minták ugyanazokban a tömbökben frissülnek.
 *
 * @param i A valós FFT-komponensek, legalább stop + 1 elemmel.
 * @param q A képzetes FFT-komponensek, legalább stop + 1 elemmel.
 * @param noise_estimate A rekeszek hívások között megőrzött zajbecslései.
 * @param signal_estimate A rekeszek hívások között megőrzött jelbecslései.
 * @param start Az első feldolgozandó rekesz; stop fölött nincs feldolgozás.
 * @param stop Az utolsó feldolgozandó rekesz; értéke legyen kisebb 65535-nél.
 * @param noise_smoothing A zajbecslés skálázásához használt nemnegatív biteltolás.
 * @param threshold A fix küszöb szorzója; nulla esetén adaptív küszöböt választ.
 * Nulla skálázott zajszintnél a jel/zaj arányt nem osztással számítja:
 * az adaptív mód a legkisebb küszöböt használja.
 * @warning A biteltolások és a számok érvényességét a függvény nem ellenőrzi.
 */
void noise_reduction(int16_t i[], int16_t q[], int32_t noise_estimate[], int16_t signal_estimate[], uint16_t start, uint16_t stop, const int8_t noise_smoothing,
                     const int8_t threshold) {

    // Feldolgozás minden kijelölt FFT-rekeszre.
    for (uint16_t idx = start; idx <= stop; ++idx) {

        const int32_t magnitude = rectangular_2_magnitude(i[idx], q[idx]);
        int32_t signal_level = signal_estimate[idx];
        int32_t noise_level = noise_estimate[idx];

        signal_level = ((signal_level << magnitude_smoothing) + (magnitude - signal_level)) >> magnitude_smoothing;
        noise_level = std::min(noise_level + 1, signal_level << noise_smoothing);

        const int32_t scaled_noise = noise_level >> noise_smoothing;

        // mryndzionek adaptív módszere: nulla küszöbnél a jel/zaj arányból választ.
        uint32_t adaptive_threshold = threshold * scaling;
        if (threshold == 0) {
            if (scaled_noise == 0) {
                adaptive_threshold = adaptive_threshold_low;
            } else {
                const uint32_t snr = (signal_level * scaling) / scaled_noise;
                if (snr < snr_lin_low) {
                    adaptive_threshold = adaptive_threshold_high;
                } else if (snr > snr_lin_high) {
                    adaptive_threshold = adaptive_threshold_low;
                } else {
                    uint16_t idx = (snr - snr_lin_low) / snr_lut_scale;
                    adaptive_threshold = adaptive_threshold_lut[idx];
                }
            }
        }

        int32_t gain = 0;
        if (signal_level > 0) {
            gain = scaling - (adaptive_threshold * scaled_noise / signal_level);
            gain = std::min(std::max(gain, (int32_t)0), scaling);
        }

        signal_estimate[idx] = signal_level;
        noise_estimate[idx] = noise_level;
        i[idx] = (i[idx] * gain) >> fraction_bits;
        q[idx] = (q[idx] * gain) >> fraction_bits;
    }
}
