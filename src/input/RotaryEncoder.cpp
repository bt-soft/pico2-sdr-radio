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
// Gyorsulás konfiguráció (1000Hz-es ::service() hívásokhoz)
// #define ENC_ACCEL_TOP 3072  // max. gyorsulás: *12 (val >> 8)
#define ENC_ACCEL_TOP 6400 // max. gyorsulás: *25 (val >> 8)
#define ENC_ACCEL_INC 50   // gyorsulás növelése
#define ENC_ACCEL_DEC 2    // lassítás mértéke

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
    : pinA(A), pinB(B), pinBTN(BTN), steps(stepsPerNotch), pinsActive(pinsActive), doubleClickEnabled(true), accelerationEnabled(true), delta(0), last(0),
      acceleration(0), buttonState(ButtonState::Open) {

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
    bool moved = false;
    unsigned long now = millis();

    if (accelerationEnabled) { // lassítás minden ciklusban
        acceleration -= ENC_ACCEL_DEC;
        if (acceleration & 0x8000) { // MSB be van állítva, túlcsordulás kezelése
            acceleration = 0;
        }
    }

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
        const int32_t next = static_cast<int32_t>(delta) + tbl;
        delta = static_cast<int16_t>(constrain(next, INT16_MIN, INT16_MAX));
        moved = true;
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
        const int32_t next = static_cast<int32_t>(delta) + (diff & 2) - 1;
        delta = static_cast<int16_t>(constrain(next, INT16_MIN, INT16_MAX));
        moved = true;
    }
#else
#error "Hiba: definiáld az ENC_DECODER-t ENC_NORMAL-ra vagy ENC_FLAKY-re"
#endif

    if (accelerationEnabled && moved) {
        // növeli a gyorsítót, ha az enkóder el lett mozdítva
        if (acceleration <= (ENC_ACCEL_TOP - ENC_ACCEL_INC)) {
            acceleration += ENC_ACCEL_INC;
        }
    }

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
    steps = stepsPerNotch;
    return true;
}

/**
 * Atomikusan kiolvassa az összegyűlt teljes lépéseket és megőrzi a törtlépést.
 * @return Az előjeles lépésszám, szükség esetén gyorsítással és 16 bitre korlátozva.
 */
int16_t RotaryEncoder::getValue(void) {
    const uint32_t interrupt_state = save_and_disable_interrupts();
    const int16_t transitions = delta;
    const uint16_t current_acceleration = acceleration;
    const bool accelerate = accelerationEnabled;
    const uint8_t transitions_per_step = (steps == 2 || steps == 4) ? steps : 1;
    delta = transitions % transitions_per_step;
    restore_interrupts(interrupt_state);

    const int32_t value = transitions / transitions_per_step;
    const int32_t factor = accelerate ? 1 + (current_acceleration >> 8) : 1;
    return static_cast<int16_t>(constrain(value * factor, INT16_MIN, INT16_MAX));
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
