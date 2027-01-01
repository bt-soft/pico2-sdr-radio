#include <cassert>
#include <cstdint>

#include "iq_balance.h"

namespace {
constexpr int64_t REFERENCE_LEVEL = 524288; // 512 minta, mintánként 1024-es átlagos amplitúdóval.
constexpr int32_t PREVIOUS_PHASE = 1234;
constexpr int32_t PREVIOUS_GAIN = 23456;

/**
 * Érvénytelen becslésnél ellenőrzi, hogy az előző együtthatók változatlanok.
 * @param phase Az I/Q-fázis szűrt becslése.
 * @param i_level Az I csatorna szűrt amplitúdóösszege.
 * @param q_level A Q csatorna szűrt amplitúdóösszege.
 */
void expectRetainedCoefficients(int64_t phase, int64_t i_level, int64_t q_level) {
    int32_t phase_coefficient = PREVIOUS_PHASE;
    int32_t gain_coefficient = PREVIOUS_GAIN;
    assert(!iq_balance::update_coefficients(phase, i_level, q_level, phase_coefficient, gain_coefficient));
    assert(phase_coefficient == PREVIOUS_PHASE);
    assert(gain_coefficient == PREVIOUS_GAIN);
}
} // namespace

/**
 * Vizsgálja a hiányzó és gyenge jelet, a hibás becsléseket és az érvényes korrekciót.
 * @return Nulla, ha minden ellenőrzés teljesült.
 */
int main() {
    // Nulla vagy túl kis I-jelnél nem szabad egyik nevezővel sem osztani.
    expectRetainedCoefficients(0, 0, 0);
    expectRetainedCoefficients(0, REFERENCE_LEVEL, 0);
    expectRetainedCoefficients(0, 511, REFERENCE_LEVEL);
    // A negatív gyök, a túl nagy erősítés és a túl nagy fáziskorrekció érvénytelen.
    expectRetainedCoefficients(1024, 1024, 512);
    expectRetainedCoefficients(0, 512, 2048);
    expectRetainedCoefficients(2048, 1024, 2304);
    expectRetainedCoefficients(0, iq_balance::MAX_FILTERED_SUM + 1, REFERENCE_LEVEL);

    int32_t phase_coefficient = PREVIOUS_PHASE;
    int32_t gain_coefficient = PREVIOUS_GAIN;
    assert(iq_balance::update_coefficients(0, REFERENCE_LEVEL, REFERENCE_LEVEL, phase_coefficient, gain_coefficient));
    assert(phase_coefficient == 0);
    assert(gain_coefficient == iq_balance::Q15_ONE);
    assert(iq_balance::update_coefficients(-REFERENCE_LEVEL / 2, REFERENCE_LEVEL, REFERENCE_LEVEL, phase_coefficient, gain_coefficient));
    assert(phase_coefficient == -iq_balance::Q15_ONE / 2);
    assert(gain_coefficient == 28377); // sqrt(3/4) Q15 formátumban, lefelé kerekítve.

    assert(iq_balance::integer_sqrt(0) == 0);
    assert(iq_balance::integer_sqrt(UINT32_MAX) == 65535);
    assert(iq_balance::saturate_sample(INT16_MAX + 1) == INT16_MAX);
    assert(iq_balance::saturate_sample(INT16_MIN - 1) == INT16_MIN);
    assert(iq_balance::saturate_sample(1234) == 1234);
    return 0;
}
