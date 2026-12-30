#pragma once

/** Inicializálja a PWM-es hangjelzőt. */
void buzzer_init();

/** Elindítja az egyszeri bekapcsolási hangjelzést. */
void buzzer_startup();

/** Elindítja a rövid, gombnyomást visszajelző hangot. */
void buzzer_button();

/** Leállítja a hangjelzést, ha annak időtartama lejárt. */
void buzzer_update();
