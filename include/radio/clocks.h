#pragma once

#include <cstdint>

/** Egy rendszerórajel-frekvencia és az azt előállító PLL-osztók. */
struct PLLSettings {
    uint32_t frequency; /**< A táblázatban megadott kimeneti frekvencia hertzben. */
    uint8_t refdiv;     /**< A referenciajel bemeneti osztója. */
    uint16_t fbdiv;     /**< A PLL visszacsatolási szorzója. */
    uint8_t postdiv1;   /**< Az első kimeneti utóosztó. */
    uint8_t postdiv2;   /**< A második kimeneti utóosztó. */
};

/** A kiindulási firmware-ből átvett rendszerórajel-beállítások táblázata. */
extern PLLSettings possible_frequencies[];

/** A rendszerórajel-beállításokat tartalmazó táblázat elemszáma. */
extern uint16_t num_possible_frequencies;