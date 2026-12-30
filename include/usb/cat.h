#pragma once

#include "settings.h"

/**
 * Feldolgozza az USB CDC kapcsolaton érkező CAT-parancsok egyikét.
 *
 * A függvényt rendszeresen kell hívni; a válasz küldése több híváson át
 * folytatódhat, ha az USB-kimenet átmenetileg nem tudja fogadni az adatot.
 * @param settings_to_apply A vevő által átvett, szinkronizált beállítások.
 * @param status A vevő lekérdezhető állapota.
 * @param receiver A vevő és a hozzáférését védő szinkronizáció.
 * @param settings A kezelőfelület aktuális, módosítható beállításai.
 */
void process_cat_control(rx_settings &settings_to_apply, rx_status &status, rx &receiver, s_settings &settings);
