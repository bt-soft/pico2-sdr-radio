#include <cassert>
#include <cstdint>

#include "RotaryEncoder.h"

namespace {
constexpr uint8_t PIN_A = 0;
constexpr uint8_t PIN_B = 1;
uint32_t currentTime = 0;
int pins[] = {HIGH, HIGH};
int phase = 0;

/**
 * Alaphelyzetbe állítja a szimulált bemeneteket és időt.
 */
void resetInputs() {
    pins[PIN_A] = HIGH;
    pins[PIN_B] = HIGH;
    phase = 0;
    currentTime = 0;
}

/**
 * A megadott időben befejez egy szimulált enkóderlépést.
 * @param encoder A vizsgált enkóder.
 * @param direction A lépés iránya: 1 vagy -1.
 * @param endTime Az utolsó átmenet ideje milliszekundumban.
 * @param transitions A lépéshez szükséges átmenetek száma.
 */
void moveStep(RotaryEncoder &encoder, int direction, uint32_t endTime, int transitions = 4) {
    for (int i = 0; i < transitions; ++i) {
        phase = (phase + direction + 4) % 4;
        pins[PIN_A] = phase >= 2 ? LOW : HIGH;
        pins[PIN_B] = (phase == 1 || phase == 2) ? LOW : HIGH;
        currentTime = endTime - transitions + 1 + i;
        encoder.service();
    }
}

/**
 * Ellenőrzi a sebességhatárokat és a pontos határértékek besorolását.
 */
void testSpeedBands() {
    resetInputs();
    RotaryEncoder encoder(PIN_A, PIN_B, RotaryEncoder::NO_BUTTON, 4);
    encoder.setAccelerationEnabled(true);
    moveStep(encoder, 1, 1000);
    assert(encoder.read().value == 1);
    moveStep(encoder, 1, 1120);
    assert(encoder.read().value == 1);
    moveStep(encoder, 1, 1239);
    assert(encoder.read().value == 5);
    moveStep(encoder, 1, 1289);
    assert(encoder.read().value == 5);
    moveStep(encoder, 1, 1338);
    assert(encoder.read().value == 20);
    moveStep(encoder, 1, 1358);
    assert(encoder.read().value == 20);
    moveStep(encoder, 1, 1377);
    assert(encoder.read().value == 100);
    moveStep(encoder, 1, 1497);
    assert(encoder.read().value == 1);
}

/**
 * Ellenőrzi az irányváltás és a megállás utáni újraindulást.
 */
void testDirectionAndPause() {
    resetInputs();
    RotaryEncoder encoder(PIN_A, PIN_B, RotaryEncoder::NO_BUTTON, 4);
    encoder.setAccelerationEnabled(true);
    moveStep(encoder, 1, 1000);
    assert(encoder.read().value == 1);
    moveStep(encoder, 1, 1010);
    assert(encoder.read().value == 100);
    moveStep(encoder, -1, 1020);
    assert(encoder.read().value == -1);
    moveStep(encoder, -1, 1030);
    assert(encoder.read().value == -100);
    moveStep(encoder, -1, 2000);
    assert(encoder.read().value == -1);
}

/**
 * Ellenőrzi az összevont lépéseket, a kapcsolást és a kétátmenetes felbontást.
 */
void testAggregationAndSwitching() {
    resetInputs();
    RotaryEncoder encoder(PIN_A, PIN_B, RotaryEncoder::NO_BUTTON, 2);
    encoder.setAccelerationEnabled(true);
    moveStep(encoder, 1, 1000, 2);
    moveStep(encoder, 1, 1010, 2);
    moveStep(encoder, 1, 1040, 2);
    assert(encoder.read().value == 121);
    moveStep(encoder, 1, 1050, 2);
    encoder.setAccelerationEnabled(false);
    assert(encoder.read().value == 1);
    moveStep(encoder, 1, 1060, 2);
    assert(encoder.read().value == 1);
    encoder.setAccelerationEnabled(true);
    moveStep(encoder, 1, 1070, 2);
    assert(encoder.read().value == 1);
}

/**
 * Ellenőrzi a részlépések megőrzését és az időszámláló körbefordulását.
 */
void testPartialStepsAndTimerWrap() {
    resetInputs();
    RotaryEncoder encoder(PIN_A, PIN_B, RotaryEncoder::NO_BUTTON, 4);
    encoder.setAccelerationEnabled(true);
    moveStep(encoder, 1, 1000, 1);
    moveStep(encoder, 1, 1001, 1);
    assert(encoder.read().value == 0);
    moveStep(encoder, 1, 1002, 1);
    moveStep(encoder, 1, 1003, 1);
    assert(encoder.read().value == 1);

    encoder.setAccelerationEnabled(false);
    encoder.setAccelerationEnabled(true);
    moveStep(encoder, 1, UINT32_MAX - 5);
    assert(encoder.read().value == 1);
    moveStep(encoder, 1, 4);
    assert(encoder.read().value == 100);
}
} // namespace

void pinMode(uint8_t, uint8_t) {}
int digitalRead(uint8_t pin) { return pins[pin]; }
unsigned long millis() { return currentTime; }

int main() {
    testSpeedBands();
    testDirectionAndPause();
    testAggregationAndSwitching();
    testPartialStepsAndTimerWrap();
}
