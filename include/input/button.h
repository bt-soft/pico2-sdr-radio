#pragma once

#include <cstdint>

/**
 * Aktív alacsony szintű nyomógomb rövid és hosszú nyomását figyelő állapotgép.
 * A GPIO belső felhúzást kap; a kód nem valósít meg külön pergésmentesítést.
 */
class button {
  public:
    /**
     * Inicializálja a nyomógomb bemenetét és bekapcsolja a belső felhúzást.
     * @param gpio_num A földre kapcsoló nyomógomb bemeneti GPIO-száma.
     */
    button(uint8_t gpio_num);

    /**
     * Lekérdezi és törli a felengedett rövid nyomások várakozó eseményeit.
     * @return Igaz, ha legalább egy ilyen esemény érkezett az előző lekérdezés óta.
     */
    bool is_pressed();

    /**
     * A legutóbbi állapotfrissítés alapján lekérdezi a hosszú nyomás állapotát.
     * A lekérdezés nem törli az állapotot; azt a felengedés frissítése törli.
     * @return Igaz, ha a legalább 250 ms-ig nyomva tartott gomb még aktív.
     */
    bool is_held();

    /**
     * Mintavételezi a bemenetet és frissíti a rövid vagy hosszú nyomás állapotát.
     * A hosszú nyomást 250 ms után jelzi; azt felengedéskor nem számolja rövidnek.
     * @return Igaz, ha a gomb az előző mintavétel óta lenyomott állapotba került.
     */
    bool update_state();

  private:
    uint8_t gpio_num; // A gomb bemeneti GPIO-száma

    enum e_button_state { idle, decoding, active }; // A gomb állapotainak enumja
    e_button_state button_state = idle;             // A gomb aktuális állapota
    uint32_t time_pressed = 0;                      // A gomb lenyomásának időpontja mikrosekundumban
    uint8_t pressed_count;                          // A rövid nyomások száma
    uint8_t held_count;                             // A hosszú nyomások száma
};
