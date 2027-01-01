/*
 * Project: [pico-radio-9] Raspberry Pi Pico Si4735 Radio                                                              *
 * File: RotaryEncoder.h                                                                                               *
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
 * Last Modified: 2025.11.16, Sunday  09:49:13                                                                         *
 * Modified By: BT-Soft                                                                                                *
 * -----                                                                                                               *
 * HISTORY:                                                                                                            *
 * Date      	By	Comments                                                                                           *
 * ----------	---	-------------------------------------------------------------------------------------------------  *
 */
// inspired:  http://www.mikrocontroller.net/articles/Drehgeber

#pragma once

#include <Arduino.h>

#define ROTARY_ENCODER_STEPS_PER_NOTCH 2                   // Impulzusok száma egy lépéshez, Rotary függő ezt ki kell kísérletezni!!
#define ROTARY_ENCODER_RECOMMENDED_SERVICE_INTERVAL_MSEC 1 // A javasolt service() hívás periódus idő = 1msec

// ----------------------------------------------------------------------------

#define ENC_NORMAL (1 << 1) // use Peter Danneger's decoder
#define ENC_FLAKY (1 << 2)  // use Table-based decoder

// ----------------------------------------------------------------------------

#ifndef ENC_DECODER
#define ENC_DECODER ENC_NORMAL
#endif

#if ENC_DECODER == ENC_FLAKY
#ifndef ENC_HALFSTEP
#define ENC_HALFSTEP 1 // use table for half step per default
#endif
#endif

class RotaryEncoder {
  public:
    static constexpr uint8_t NO_BUTTON = UINT8_MAX;
    // Forgás iránya
    enum Direction {
        None, // nincs irány
        Up,   // jobbra/fel
        Down  // balra/le
    };

    // Gomb állapota
    enum ButtonState {
        Open,         // nyitva
        Pressed,      // lenyomva
        Held,         // nyomva tartava
        Released,     // elengedve
        Clicked,      // klikk
        DoubleClicked // duplaklikk
    };

    // Encoder állapotát tároló struktúra
    struct EncoderState {
        Direction direction;
        ButtonState buttonState;
        int16_t value; // aktuális érték
    };

  private:
    const uint8_t pinA;
    const uint8_t pinB;
    const uint8_t pinBTN;
    const bool pinsActive;
    volatile int16_t delta;
    volatile int32_t acceleratedDelta;
    volatile int8_t transitionRemainder;
    volatile int16_t last;
    volatile uint8_t steps;
    volatile bool accelerationEnabled;
    uint32_t lastStepTime;
    int8_t lastStepDirection;
    bool hasLastStep;
#if ENC_DECODER != ENC_NORMAL
    static const int8_t table[16];
#endif
    volatile ButtonState buttonState;
    bool doubleClickEnabled;
    uint16_t keyDownTicks = 0;
    uint8_t doubleClickTicks = 0;
    unsigned long lastButtonCheck = 0;

    /**
     * Tekergetés állapot lekérdezése
     */
    int16_t getValue(void);
    /**
     * Egy fázisátmenetet teljes lépéssé alakít, és szükség esetén gyorsítja.
     * @param direction Az átmenet előjeles iránya.
     * @param now Az aktuális idő milliszekundumban.
     */
    void recordTransition(int8_t direction, uint32_t now);
    /**
     * Gomb állapot lekérdezése
     */
    ButtonState getButton(void);

  public:
    /**
     * Konstruktor
     * @param A Az A jel bemeneti láb
     * @param B A B jel bemeneti láb
     * @param BTN A gomb bemeneti lába; NO_BUTTON esetén nincs gombkezelés.
     * @param stepsPerNotch A lépésenkénti lépések száma (alapértelmezett: 1)
     * @param pinsActive A lábak aktív állapota (alapértelmezett: PinStatus::LOW)
     */
    RotaryEncoder(uint8_t A, uint8_t B, uint8_t BTN = NO_BUTTON, uint8_t stepsPerNotch = 1, bool pinsActive = PinStatus::LOW);

    /**
     * Ezt a függvényt hívja meg a megszakítás vagy az időzítő rutin
     */
    void service();

    /**
     * Beállítja, hogy hány érzékelt fázisátmenet adjon egy lépést.
     * @param stepsPerNotch A lépéshez szükséges átmenetek száma; 1, 2 vagy 4.
     * @return Igaz, ha a megadott felbontás támogatott.
     */
    bool setStepsPerNotch(uint8_t stepsPerNotch);

    /**
     * Megszakításbiztosan engedélyezi vagy tiltja a lépések gyorsítását.
     * Módváltáskor a korábbi sebességet elfelejti.
     * @param enabled Igaz esetén a teljes lépéseket sebesség szerint szorozza.
     */
    void setAccelerationEnabled(bool enabled);

    /**
     * Lekérdezi, hogy engedélyezett-e a sebességfüggő léptetés.
     * @return Igaz, ha a gyorsítás engedélyezett.
     */
    bool getAccelerationEnabled() const { return accelerationEnabled; }

    /**
     * Dupla kattintás engedélyezése/letiltása
     */
    void setDoubleClickEnabled(const bool &enabled) { doubleClickEnabled = enabled; }

    const bool getDoubleClickEnabled() { return doubleClickEnabled; }

    /**
     * Az enkóder jelenlegi állapotának lekérdezése
     */
    EncoderState read();
};
