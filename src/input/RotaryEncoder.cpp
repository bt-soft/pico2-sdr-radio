/*
 * Project: [pico-radio-9] Raspberry Pi Pico Si4735 Radio                                                              *
 * File: RotaryEncoder.cpp                                                                                             *
 * Created Date: 2025.11.07.                                                                                           *
 *                                                                                                                     *
 * Author: BT-Soft                                                                                                     *
 * GitHub: https://github.com/bt-soft                                                                                  *
 * Blog: https://electrodiy.blog.hu/                                                                                   *
 * -----                                                                                                               *
 * Copyright (c) 2025 BT-Soft                                                                                          *
 * License: MIT License                                                                                                *
 * 	Bárki szabadon használhatja, módosíthatja, terjeszthet, beépítheti más                                             *
 * 	projektbe (akár zártkódúba is), akár pénzt is kereshet vele                                                        *
 * 	Egyetlen feltétel:                                                                                                 *
 * 		a licencet és a szerző nevét meg kell tartani a forrásban!                                                     *
 * -----                                                                                                               *
 * Last Modified: 2025.11.16, Sunday  09:41:44                                                                         *
 * Modified By: BT-Soft                                                                                                *
 * -----                                                                                                               *
 * HISTORY:                                                                                                            *
 * Date      	By	Comments                                                                                           *
 * ----------	---	-------------------------------------------------------------------------------------------------  *
 */

// inspired:  http://www.mikrocontroller.net/articles/Drehgeber
#include <hardware/sync.h>

#include "RotaryEncoder.h"

// ----------------------------------------------------------------------------
// Gomb konfiguráció (értékek 1ms-os időzítő szolgáltatás hívásokhoz)
//
#define ENC_BUTTONINTERVAL 10   // gomb ellenőrzése x milliszekundumonként, egyben a pattogásgátló idő is
#define ENC_DOUBLECLICKTIME 600 // második kattintás 600ms-on belül
#define ENC_HOLDTIME 1200       // a gomb lenyomva tartásának jelentése 1.2s után

// ----------------------------------------------------------------------------
// A teljes enkóderlépések közötti idő küszöbei
constexpr uint32_t ENCODER_ACCEL_VERY_FAST_MS = 20;
constexpr uint32_t ENCODER_ACCEL_FAST_MS = 50;
constexpr uint32_t ENCODER_ACCEL_MEDIUM_MS = 120;
// Az enkóderlépések hangolható szorzói.
constexpr int32_t ENCODER_ACCEL_VERY_FAST_FACTOR = 100;
constexpr int32_t ENCODER_ACCEL_FAST_FACTOR = 20;
constexpr int32_t ENCODER_ACCEL_MEDIUM_FACTOR = 5;
constexpr int32_t ENCODER_ACCEL_SLOW_FACTOR = 1;

static_assert(ENCODER_ACCEL_VERY_FAST_MS < ENCODER_ACCEL_FAST_MS && ENCODER_ACCEL_FAST_MS < ENCODER_ACCEL_MEDIUM_MS,
              "Az enkóder gyorsítási időhatárainak növekvő sorrendben kell lenniük");
static_assert(ENCODER_ACCEL_VERY_FAST_FACTOR > 0 && ENCODER_ACCEL_FAST_FACTOR > 0 && ENCODER_ACCEL_MEDIUM_FACTOR > 0 && ENCODER_ACCEL_SLOW_FACTOR > 0,
              "Az enkóder gyorsítási szorzóinak pozitívnak kell lenniük");

// ----------------------------------------------------------------------------

#if ENC_DECODER != ENC_NORMAL
#ifdef ENC_HALFSTEP
// dekódolási táblázat hibás léptető hardverhez (fél felbontás)
const int8_t RotaryEncoder::table[16] __attribute__((__progmem__)) = {0, 0, -1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, -1, 0, 0};
#else
// dekódolási táblázat normál hardverhez
const int8_t RotaryEncoder::table[16] __attribute__((__progmem__)) = {0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};
#endif
#endif

/**
 * Konstruktor
 */
RotaryEncoder::RotaryEncoder(uint8_t A, uint8_t B, uint8_t BTN, uint8_t stepsPerNotch, bool pinsActive)
    : pinA(A), pinB(B), pinBTN(BTN), pinsActive(pinsActive), delta(0), acceleratedDelta(0), transitionRemainder(0), last(0), steps(stepsPerNotch),
      accelerationEnabled(false), lastStepTime(0), lastStepDirection(0), hasLastStep(false), buttonState(ButtonState::Open), doubleClickEnabled(true) {

    uint8_t mode = (pinsActive == LOW) ? INPUT_PULLUP : INPUT;
    pinMode(pinA, mode);
    pinMode(pinB, mode);
    if (pinBTN != NO_BUTTON) {
        pinMode(pinBTN, mode);
    }

    if (digitalRead(pinA) == pinsActive) {
        last = 3;
    }

    if (digitalRead(pinB) == pinsActive) {
        last ^= 1;
    }
}

/**
 * Megszakításból hívogatjuk 1msec-enként
 */
void RotaryEncoder::service() {
    unsigned long now = millis();

#if ENC_DECODER == ENC_FLAKY
    last = (last << 2) & 0x0F;

    if (digitalRead(pinA) == pinsActive) {
        last |= 2;
    }

    if (digitalRead(pinB) == pinsActive) {
        last |= 1;
    }

    int8_t tbl = static_cast<int8_t>(pgm_read_byte(&table[last]));
    if (tbl) {
        recordTransition(tbl, static_cast<uint32_t>(now));
    }
#elif ENC_DECODER == ENC_NORMAL
    int8_t curr = 0;

    if (digitalRead(pinA) == pinsActive) {
        curr = 3;
    }

    if (digitalRead(pinB) == pinsActive) {
        curr ^= 1;
    }

    int8_t diff = last - curr;

    if (diff & 1) { // 0. bit = lépés
        last = curr;
        recordTransition((diff & 2) - 1, static_cast<uint32_t>(now));
    }
#else
#error "Hiba: definiáld az ENC_DECODER-t ENC_NORMAL-ra vagy ENC_FLAKY-re"
#endif

    // gomb kezelése
    if (pinBTN != NO_BUTTON                               // csak akkor ellenőrizzük a gombot, ha megadtuk a lábát
        && (now - lastButtonCheck) >= ENC_BUTTONINTERVAL) // a gomb ellenőrzése elegendő 10-30ms-ként
    {
        lastButtonCheck = now;

        if (digitalRead(pinBTN) == pinsActive) { // a gomb le van nyomva
            keyDownTicks++;
            if (keyDownTicks > (ENC_HOLDTIME / ENC_BUTTONINTERVAL)) {
                buttonState = ButtonState::Held;
            }
        }

        if (digitalRead(pinBTN) == !pinsActive) { // most engedték fel a gombot
            if (keyDownTicks /*> ENC_BUTTONINTERVAL*/) {
                if (buttonState == ButtonState::Held) {
                    buttonState = ButtonState::Released;
                    doubleClickTicks = 0;
                } else {
#define ENC_SINGLECLICKONLY 1
                    if (doubleClickTicks > ENC_SINGLECLICKONLY) { // megakadályozza az aktiválást egyszrű kattintás módban
                        if (doubleClickTicks < (ENC_DOUBLECLICKTIME / ENC_BUTTONINTERVAL)) {
                            buttonState = ButtonState::DoubleClicked;
                            doubleClickTicks = 0;
                        }
                    } else {
                        doubleClickTicks = (doubleClickEnabled) ? (ENC_DOUBLECLICKTIME / ENC_BUTTONINTERVAL) : ENC_SINGLECLICKONLY;
                    }
                }
            }

            keyDownTicks = 0;
        }

        if (doubleClickTicks > 0) {
            doubleClickTicks--;
            if (--doubleClickTicks == 0) {
                buttonState = ButtonState::Clicked;
            }
        }
    }
}

/**
 * Beállítja az egy lépéshez szükséges fázisátmenetek számát.
 * @param stepsPerNotch A támogatott 1, 2 vagy 4 átmenetes felbontás.
 * @return Igaz, ha a felbontást sikerült beállítani.
 */
bool RotaryEncoder::setStepsPerNotch(uint8_t stepsPerNotch) {
    if (stepsPerNotch != 1 && stepsPerNotch != 2 && stepsPerNotch != 4) {
        return false;
    }
    const uint32_t interrupt_state = save_and_disable_interrupts();
    if (steps != stepsPerNotch) {
        steps = stepsPerNotch;
        transitionRemainder = 0;
        hasLastStep = false;
    }
    restore_interrupts(interrupt_state);
    return true;
}

/**
 * Az átmenetekből teljes lépéseket képez, és a lépések idejéből számít szorzót.
 * @param direction Az átmenet előjeles iránya.
 * @param now Az aktuális idő milliszekundumban.
 */
void RotaryEncoder::recordTransition(int8_t direction, uint32_t now) {
    transitionRemainder += direction;
    const int8_t transitionsPerStep = (steps == 2 || steps == 4) ? steps : 1;
    if (transitionRemainder > -transitionsPerStep && transitionRemainder < transitionsPerStep) {
        return;
    }

    const int8_t stepDirection = transitionRemainder > 0 ? 1 : -1;
    transitionRemainder = 0;
    int32_t factor = ENCODER_ACCEL_SLOW_FACTOR;

    // A gyorsítási szorzót számítjuk az előző lépések ideje alapján.
    if (accelerationEnabled) {
        if (hasLastStep && lastStepDirection == stepDirection) {
            const uint32_t elapsed = now - lastStepTime;
            if (elapsed < ENCODER_ACCEL_VERY_FAST_MS) {
                factor = ENCODER_ACCEL_VERY_FAST_FACTOR;
            } else if (elapsed < ENCODER_ACCEL_FAST_MS) {
                factor = ENCODER_ACCEL_FAST_FACTOR;
            } else if (elapsed < ENCODER_ACCEL_MEDIUM_MS) {
                factor = ENCODER_ACCEL_MEDIUM_FACTOR;
            }
        }
        lastStepTime = now;
        lastStepDirection = stepDirection;
        hasLastStep = true;
    }

    const int32_t next = static_cast<int32_t>(delta) + stepDirection;
    delta = static_cast<int16_t>(constrain(next, INT16_MIN, INT16_MAX));
    const int64_t nextAccelerated = static_cast<int64_t>(acceleratedDelta) + stepDirection * factor;
    acceleratedDelta = static_cast<int32_t>(constrain(nextAccelerated, INT32_MIN, INT32_MAX));
}

/**
 * Megszakításbiztosan váltja a gyorsítást, és új sebességmérést kezd.
 * @param enabled Igaz esetén a lépések sebességfüggő szorzót kapnak.
 */
void RotaryEncoder::setAccelerationEnabled(bool enabled) {
    const uint32_t interrupt_state = save_and_disable_interrupts();
    if (accelerationEnabled != enabled) {
        accelerationEnabled = enabled;
        hasLastStep = false;
        acceleratedDelta = delta;
    }
    restore_interrupts(interrupt_state);
}

/**
 * Atomikusan kiolvassa az összegyűlt teljes lépéseket és megőrzi a törtlépést.
 * @return Az előjeles lépésszám, szükség esetén gyorsítással és 16 bitre korlátozva.
 */
int16_t RotaryEncoder::getValue(void) {
    const uint32_t interrupt_state = save_and_disable_interrupts();
    const int32_t value = accelerationEnabled ? acceleratedDelta : delta;
    delta = 0;
    acceleratedDelta = 0;
    restore_interrupts(interrupt_state);

    return static_cast<int16_t>(constrain(value, INT16_MIN, INT16_MAX));
}

#ifndef WITHOUT_BUTTON
/**
 * Gomb állapotának lekérése
 */
RotaryEncoder::ButtonState RotaryEncoder::getButton(void) {
    ButtonState ret = buttonState;
    if (buttonState != ButtonState::Held) {
        buttonState = ButtonState::Open; // visszaállítás
    }
    return ret;
}
#endif

// ----------------------------------------------------------------------------
//
// Az enkóder állapotának lekérdezése
//
RotaryEncoder::EncoderState RotaryEncoder::read() {

    EncoderState result = {Direction::None, ButtonState::Open, 0};

    // Gomb állapotának lekérdezése
    result.buttonState = getButton();

    // Forgás detektálása, csak akkor figyeljük a forgást, ha a gomb nincs lenyomva/tartva
    if (result.buttonState != ButtonState::Held) {

        // Olvassuk ki a lépés értékét (ez már tartalmazhatja a gyorsítást)
        int16_t currentStep = getValue();

        // Ha volt elmozdulás (getValue() nem 0-t adott vissza)
        if (currentStep != 0) {

            // Irány meghatározása a currentStep előjele alapján
            result.direction = (currentStep > 0) ? Direction::Up : Direction::Down;

            // Az aktuális értéket ELŐJELHELYESEN adjuk vissza
            result.value = currentStep;
        }
    }

    return result;
}
