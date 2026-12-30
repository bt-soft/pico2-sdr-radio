#pragma once

#include <cstdint>

#include "ili934x.h"
#include "rx.h"
#include "settings.h"

enum e_aux_display_state { waterfall_active, sstv_active };

/** A TFT spektrum-, vízesés- és SSTV-megjelenítését kezeli. */
class waterfall {

  public:
    /** Inicializálja a TFT SPI-buszát és vezérlő GPIO-it. */
    waterfall();
    /** Felszabadítja a kijelzővezérlő példányát. */
    ~waterfall();
    /**
     * Frissíti a spektrumot, a vízesést és az egyéb TFT-adatokat.
     * @param receiver A nyers mintákat és állapotot szolgáltató vevő.
     * @param ui_settings A felhasználói felület beállításai.
     * @param settings A vevő aktív beállításai.
     * @param status A vevő aktuális állapota.
     * @param spectrum A megjelenítendő spektrum mintái.
     * @param dB10 A spektrum amplitúdóskálája.
     * @param zoom A spektrum nagyítása.
     */
    void update_spectrum(rx &receiver, s_settings &ui_settings, rx_settings &settings, rx_status &status, uint8_t spectrum[], uint8_t dB10, uint8_t zoom);
    /**
     * Inicializálja vagy kikapcsolja a TFT-t a kiválasztott nézetnek megfelelően.
     * @param settings A kikapcsolást vagy forgatást megadó beállítás.
     * @param invert_colours Az RGB/BGR színsorrend választása.
     * @param invert_tft A kijelző színeinek invertálása.
     * @param display_driver Örökölt beállítás; az illesztés ILI9488-at használ.
     */
    void configure_display(uint8_t settings, bool invert_colours, bool invert_tft, uint8_t display_driver);
    /**
     * Bekapcsolja vagy alvó állapotba teszi a kijelzőt.
     * @param state Igaz esetén a kijelző aktív.
     */
    void powerOn(bool state);

  private:
    e_aux_display_state m_aux_display_state = waterfall_active;
    /** Újrarajzolja az aktuális TFT-nézet statikus elemeit. */
    void draw();
    /**
     * A spektrum intenzitásából TFT-színt számít.
     * @param value A bemeneti intenzitás.
     * @param lighten Igaz esetén világosított színt használ.
     * @param highlight Igaz esetén kiemeli az adott oszlopot.
     * @return A kijelző által használt RGB565-szín.
     */
    uint16_t heatmap(uint8_t value, bool lighten = false, bool highlight = false);
    /**
     * A jelszintet pixelekben megadott magasságra képezi le.
     * @param power_dBm A jelszint dBm-ben.
     * @param px A rendelkezésre álló pixelszám.
     * @return A skálára illesztett pixelérték.
     */
    uint16_t dBm_to_px(float power_dBm, int16_t px);
    /**
     * S-mérő értéket dBm-re alakít.
     * @param S Az S-skála értéke.
     * @return A megfelelő jelszint dBm-ben.
     */
    float S_to_dBm(int S);
    /**
     * A dBm-ben megadott jelszintet S-mérő értékre alakítja.
     * @param power_dBm A jelszint dBm-ben.
     * @return Az S-skála megfelelő értéke.
     */
    int dBm_to_S(float power_dBm);
    uint8_t waterfall_buffer[120][256];
    uint8_t *spectrum;
    ILI934X *display;
    bool enabled = false;
    bool power_state = true;
    bool refresh = true;
    /**
     * A vevő mintáiból SSTV-képet dekódol.
     * @param receiver A nyers I/Q mintákat szolgáltató vevő.
     */
    void decode_sstv(rx &receiver);
};
