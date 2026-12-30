
#include <pico/stdlib.h>

#include "button.h"

/**
 * Inicializálja a nyomógomb állapotát, GPIO-bemenetét és belső felhúzását.
 * @param gpio_num A földre kapcsoló nyomógomb bemeneti GPIO-száma.
 */
button::button(uint8_t gpio_num) : gpio_num(gpio_num) {
    button_state = idle;
    time_pressed = 0;
    pressed_count = 0;
    held_count = 0;

    gpio_init(gpio_num);
    gpio_set_dir(gpio_num, GPIO_IN);
    gpio_pull_up(gpio_num);
}

/**
 * Beolvassa a gombot, és a lenyomás időtartama alapján frissíti az eseményeket.
 * A felengedett rövid nyomást számlálja, 250 ms után a tartást jelzi.
 * A függvény külön pergésmentesítési késleltetést nem alkalmaz.
 * @return Igaz, ha új lenyomást észlelt.
 */
bool button::update_state() {
    bool newly_pressed = false;

    if (button_state == idle) {
        if (!gpio_get(gpio_num)) // A felhúzott bemenet alacsony szintje lenyomást jelent.
        {
            time_pressed = time_us_32();
            button_state = decoding;
            newly_pressed = true;
        }
    } else if (button_state == decoding) {
        if (gpio_get(gpio_num)) // A magas szint a gomb felengedését jelzi.
        {
            pressed_count++;
            button_state = idle;
        } else { // A gomb továbbra is le van nyomva.
            if ((time_us_32() - time_pressed) > (250UL * 1000)) {
                held_count++;
                button_state = active;
            }
        }
    } else if (button_state == active) {
        if (gpio_get(gpio_num)) // A hosszú nyomás felengedéskor megszűnik.
        {
            held_count = 0;
            button_state = idle;
        }
    }

    return newly_pressed;
}

/**
 * Lekérdezi és törli a felengedett rövid nyomások várakozó eseményeit.
 * @return Igaz, ha legalább egy ilyen esemény érkezett az előző lekérdezés óta.
 */
bool button::is_pressed() {
    bool ret = pressed_count > 0;
    pressed_count = 0;
    return ret;
}

/**
 * Lekérdezi a legutóbbi frissítés szerinti hosszú nyomást, törlés nélkül.
 * @return Igaz, ha a legalább 250 ms-ig nyomva tartott gomb még aktív.
 */
bool button::is_held() {
    bool ret = held_count > 0;
    return ret;
}
