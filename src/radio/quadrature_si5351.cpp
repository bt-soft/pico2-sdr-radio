//  _  ___  _   _____ _     _
// / |/ _ \/ | |_   _| |__ (_)_ __   __ _ ___
// | | | | | |   | | | '_ \| | '_ \ / _` / __|
// | | |_| | |   | | | | | | | | | | (_| \__ \.
// |_|\___/|_|   |_| |_| |_|_|_| |_|\__, |___/
//                                  |___/
//
// Copyright (c) Jonathan P Dawson 2024
// Fájlnév: quadrature_si5351.cpp
// Leírás: Az Si5351 két, közel kvadratúrafázisú órajelének előállítása.
//
// Kétfázisú Si5351-oszcillátor, megközelítőleg 50 kHz és 30 MHz között.
// 5 MHz fölött a Hans Summers-féle fázisregiszteres módszert alkalmazza:
// https://github.com/etherkit/Si5351Arduino?tab=readme-ov-file#phase
//
// Legfeljebb 5 MHz-en az Uebo-féle késleltetéses módszert alkalmazza:
// https://tj-lab.org/2020/08/27/si5351%e5%8d%98%e4%bd%93%e3%81%a73mhz%e4%bb%a5%e4%b8%8b%e3%81%ae%e7%9b%b4%e4%ba%a4%e4%bf%a1%e5%8f%b7%e3%82%92%e5%87%ba%e5%8a%9b%e3%81%99%e3%82%8b/
//
// License: MIT
//

/**
 * @file quadrature_si5351.cpp
 * Kétfázisú Si5351-oszcillátor I²C-vezérlése.
 */

#include <cmath>
#include <cstdio>
#include <pico/stdlib.h>

#include "quadrature_si5351.h"
#include "si5351_tuning.h"

/**
 * Elindítja a 400 kHz-es I²C-buszt, letiltja a kimeneteket és alapállapotba
 * helyezi az órajel-vezérlőregisztereket. Új inicializáláskor törli a korábbi
 * I²C-hiba állapotát; sikertelen írásnál naplózza a hibát. Az első hangolás
 * előtt a meghajtóáramot külön, a set_drive() hívással kell megadni.
 * @param i2c A használandó I²C-vezérlő.
 * @param sda_pin Az SDA GPIO-száma.
 * @param scl_pin Az SCL GPIO-száma.
 * @param address Az Si5351 hétbites I²C-címe.
 * @param crystal_frequency_Hz A referencia-kvarc nem nulla frekvenciája hertzben.
 * @return Igaz, ha az inicializáló írások sikeresek.
 */
bool quad_si5351::initialise(i2c_inst_t *i2c, uint8_t sda_pin, uint8_t scl_pin, uint8_t address, uint32_t crystal_frequency_Hz) {
    i2c_init(i2c, 400 * 1000);
    gpio_set_function(sda_pin, GPIO_FUNC_I2C);
    gpio_set_function(scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(sda_pin);
    gpio_pull_up(scl_pin);
    m_i2c = i2c;
    m_address = address; // Az eszköztől függően például 0x60 vagy 0x61.
    m_crystal_frequency_Hz = crystal_frequency_Hz;
    m_i2c_ok = true;
    m_pll_needs_reset = true;
    m_mode = low_mode;
    m_divider = 0;
    m_rdiv = 0;

    stop();

    // A 16-os regisztertől kezdődő nyolc bájt a CLK0–CLK7 kimenetek
    // alapértelmezett vezérlőértékét állítja be.
    const uint8_t reset_sequence[] = {16,
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80),
                                      static_cast<uint8_t>(0x80)};
    if (m_i2c_ok && i2c_write_timeout_us(m_i2c, m_address, reset_sequence, sizeof(reset_sequence), false, 100000) != sizeof(reset_sequence)) {
        m_i2c_ok = false;
        printf("Si5351: sikertelen I2C visszaállítás\n");
    }
    return m_i2c_ok;
}

/**
 * Megkísérli engedélyezni a CLK0 és CLK1 kimenetet; a többit letiltja.
 * A letiltott kimenetekhez nagy impedanciájú állapotot választ.
 */
void quad_si5351::start() {
    // A letiltott kimenetek nagy impedanciájúak.
    // A 0xFC maszkkal csak a CLK0 és CLK1 marad engedélyezve.
    write_reg(SI_CLK_DIS_STATE, 0xAA);
    write_reg(SI_OUPUT_ENABLE, 0xFC);
}

/**
 * Megkísérli letiltani az összes kimenetet, és nagy impedanciát állít be.
 * I²C-hiba esetén a tényleges hardverállapot nem garantálható.
 */
void quad_si5351::stop() {
    // A letiltott kimenetek nagy impedanciájúak.
    // A 0xFF maszkkal mind a nyolc órajelkimenet letiltásra kerül.
    write_reg(SI_CLK_DIS_STATE, 0xAA);
    write_reg(SI_OUPUT_ENABLE, 0xFF);
}

/**
 * Egy regisztercímet és adatbájtot küld az Si5351-nek időkorlátos I²C-írással.
 * Hiba után megőrzi a hibás állapotot, és az újrainicializálásig nem ír tovább.
 * @param address Az eszközön belüli célregiszter címe.
 * @param data A kiírandó regiszterérték.
 */
void quad_si5351::write_reg(uint8_t address, uint8_t data) {
    const uint8_t command[] = {address, data};
    if (m_i2c_ok && i2c_write_timeout_us(m_i2c, m_address, command, sizeof(command), false, 100000) != sizeof(command)) {
        m_i2c_ok = false;
        printf("Si5351: sikertelen I2C írás\n");
    }
}

/**
 * A kvarcterhelés kódját az Si5351 kristályterhelési regiszterébe írja.
 * @param load Az adatlap szerinti kapacitáskód, amelyet a felső két bitre tol.
 */
void quad_si5351::crystal_load(uint8_t load) {
    // A terhelési kód a 183-as regiszter felső két bitjében található;
    // az alsó bitek 0x12-es értéke a kvarcoszcillátor többi beállítását őrzi.
    write_reg(183, (load << 6) | 0x12);
}

/**
 * Az egész és tört PLL-szorzóból kiszámítja az AN619 szerinti P1–P3 értékeket,
 * majd a kiválasztott PLL nyolc regiszterébe írja őket.
 * @param pll A PLL-regiszterblokk kezdőcíme.
 * @param a A PLL-szorzó egész része.
 * @param b A tört számlálója.
 * @param c A tört nem nulla nevezője.
 */
void quad_si5351::configure_pll(uint8_t pll, uint8_t a, uint32_t b, uint32_t c) {

    // Az AN619 képleteinek forrása:
    // https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN619.pdf
    // Az adatlap AN619 alkalmazási jegyzetének 3.2. szakasza szerinti képletek.

    // A P1, P2 és P3 értékek a PLL egész és tört szorzóját kódolják.
    const uint32_t P1 = (128 * a) + ((128 * b) / c) - 512;
    const uint32_t P2 = (128 * b) - (c * (128 * b / c));
    const uint32_t P3 = c;

    // A három paraméter nyolc, egymást követő regisztermezőbe kerül.
    write_reg(pll + 0, (P3 & 0x0000FF00) >> 8);
    write_reg(pll + 1, P3 & 0x000000FF);
    write_reg(pll + 2, (P1 & 0x00030000) >> 16);
    write_reg(pll + 3, (P1 & 0x0000FF00) >> 8);
    write_reg(pll + 4, P1 & 0x000000FF);
    write_reg(pll + 5, ((P3 & 0x000F0000) >> 12) | ((P2 & 0x000F0000) >> 16));
    write_reg(pll + 6, (P2 & 0x0000FF00) >> 8);
    write_reg(pll + 7, P2 & 0x000000FF);
}

/**
 * Beírja egy kiválasztott kimenet hétbites fáziseltolási értékét.
 * @param clk A kimenet sorszáma, amely a fázisregiszter címét is meghatározza.
 * @param phase_offset A regiszterbe írandó fáziseltolás; csak az alsó hét bit él.
 */
void quad_si5351::configure_phase_offset(uint8_t clk, uint8_t phase_offset) { write_reg(clk + 165, phase_offset & 0x7f); }

/**
 * Egész multisynth osztásarányt és R-osztókódot ír a kiválasztott regiszterblokkba.
 * @param synth A multisynth-regiszterblokk kezdőcíme.
 * @param divider Az egész multisynth osztásarány.
 * @param rDiv Az R-osztás regiszterben használt kódja.
 */
void quad_si5351::configure_multisynth(uint8_t synth, uint32_t divider, uint8_t rDiv) {
    // Egész osztónál a tört számlálója nulla, nevezője pedig egy.
    const uint32_t P1 = 128 * divider - 512;
    const uint32_t P2 = 0;
    const uint32_t P3 = 1;

    // Az R-osztó kódja a P1 magas bitjeivel közös regiszterbe kerül.
    write_reg(synth + 0, (P3 & 0x0000FF00) >> 8);
    write_reg(synth + 1, (P3 & 0x000000FF));
    write_reg(synth + 2, ((P1 & 0x00030000) >> 16) | rDiv);
    write_reg(synth + 3, (P1 & 0x0000FF00) >> 8);
    write_reg(synth + 4, (P1 & 0x000000FF));
    write_reg(synth + 5, ((P3 & 0x000F0000) >> 12) | ((P2 & 0x000F0000) >> 16));
    write_reg(synth + 6, (P2 & 0x0000FF00) >> 8);
    write_reg(synth + 7, (P2 & 0x000000FF));
}

/**
 * Az egész multisynth osztót átmenetileg tört osztóra cseréli, blokkolva kivárja
 * a számított fáziseltoláshoz szükséges időt, majd visszaállítja az egész osztót.
 * @param synth A módosítandó multisynth-regiszterblokk kezdőcíme.
 * @param a Az osztásarány egész része.
 * @param b Az ideiglenes tört osztó számlálója.
 * @param c Az ideiglenes tört osztó nem nulla nevezője.
 * @param rDiv Az R-osztás regiszterben használt kódja.
 * @param delay_us Az átmeneti osztó alkalmazásának ideje mikroszekundumban.
 */
void quad_si5351::adjust_phase(uint8_t synth, uint32_t a, uint32_t b, uint32_t c, uint8_t rDiv, uint32_t delay_us) {
    const uint32_t P1 = 128 * a - 512;
    const uint32_t P2 = 0;
    const uint32_t P3 = 1;

    // Az AN619 képleteinek forrása:
    // https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN619.pdf
    // Az AN619 alkalmazási jegyzet 4.1.2. szakasza szerinti tört osztó.
    // A P1/P2/P3 értékekkel előbb a tört osztó ideiglenes állapota kerül be.
    const uint32_t P1_offset = (128 * a) + ((128 * b) / c) - 512;
    const uint32_t P2_offset = (128 * b) - (c * (128 * b / c));
    const uint32_t P3_offset = c;

    write_reg(synth + 0, (P3_offset & 0x0000FF00) >> 8);
    write_reg(synth + 1, (P3_offset & 0x000000FF));
    write_reg(synth + 2, ((P1_offset & 0x00030000) >> 16) | rDiv);
    write_reg(synth + 3, (P1_offset & 0x0000FF00) >> 8);
    write_reg(synth + 4, (P1_offset & 0x000000FF));
    write_reg(synth + 5, ((P3_offset & 0x000F0000) >> 12) | ((P2_offset & 0x000F0000) >> 16));
    write_reg(synth + 6, (P2_offset & 0x0000FF00) >> 8);
    write_reg(synth + 7, (P2_offset & 0x000000FF));

    // A várt fáziseltolás idejéig blokkol; a várakozás hossza a hívótól érkezik.
    sleep_us(delay_us);

    // Visszaállítja az eredeti egész osztót, hogy a kimeneti frekvencia ne maradjon eltérő.
    write_reg(synth + 0, (P3 & 0x0000FF00) >> 8);
    write_reg(synth + 1, (P3 & 0x000000FF));
    write_reg(synth + 2, ((P1 & 0x00030000) >> 16) | rDiv);
    write_reg(synth + 3, (P1 & 0x0000FF00) >> 8);
    write_reg(synth + 4, (P1 & 0x000000FF));
    write_reg(synth + 5, ((P3 & 0x000F0000) >> 12) | ((P2 & 0x000F0000) >> 16));
    write_reg(synth + 6, (P2 & 0x0000FF00) >> 8);
    write_reg(synth + 7, (P2 & 0x000000FF));
}

/**
 * Eltárolja a későbbi órajel-beállításkor használandó meghajtóáram-kódot.
 * @param drive_strength Az alsó két bit: 0 = 2 mA, 1 = 4 mA, 2 = 6 mA, 3 = 8 mA.
 */
void quad_si5351::set_drive(uint8_t drive_strength) { m_drive_strength = drive_strength & 3; }

/**
 * A kért frekvencia alapján kiválasztja és végrehajtja a megfelelő fázisállítást.
 * @param frequency A kívánt, nem nulla LO-frekvencia hertzben.
 * @return A névleges kvarcfrekvenciából számított, nem mért frekvencia hertzben.
 * @warning A tartományt és a nem nulla referenciafrekvenciát a hívó ellenőrzi;
 * az I²C-írás sikerét külön, a healthy() segítségével kell lekérdezni.
 */
double quad_si5351::set_frequency_hz(uint32_t frequency) {
    // 5 MHz fölött a fázisregiszter, ezen vagy alatta a késleltetéses módszer működik.
    if (frequency > 5000000) {
        return set_frequency_hz_high(frequency);
    } else {
        return set_frequency_hz_low(frequency);
    }
}

/**
 * Az 5 MHz fölötti frekvencián egész osztóval és fázisregiszterrel hangol.
 * Mód- vagy osztóváltásnál a beállítás után a PLL-t is újraindítja.
 * @param frequency_Hz A kívánt, nem nulla LO-frekvencia hertzben.
 * @return A PLL- és osztóértékekből számított, névleges frekvencia hertzben.
 */
double quad_si5351::set_frequency_hz_high(uint32_t frequency_Hz) {

    if (m_mode == low_mode) {
        m_pll_needs_reset = true;
        m_mode = high_mode;
    }

    // A PLL-frekvenciát a kívánt kimeneti frekvencia páros többszörösére választja.
    // A PLL célfrekvenciája legalább 600 MHz körül legyen; a páros osztó
    // lehetővé teszi a két kimenet közötti félperiódusnyi fáziseltolást.
    uint32_t divider = 2 * ((600000000 + (2 * frequency_Hz)) / (2 * frequency_Hz));
    const uint32_t pll_frequency = divider * frequency_Hz;
    if (divider != m_divider)
        m_pll_needs_reset = true;

    const uint32_t multiplier_integer_part = pll_frequency / m_crystal_frequency_Hz;
    const uint64_t multiplier_fractional_part = pll_frequency % m_crystal_frequency_Hz;
    // Az Si5351 legfeljebb 20 bites tört nevezőjét használjuk: 2^20 - 1.
    const uint32_t multiplier_denominator = 1048575u;
    const uint64_t multiplier_numerator = (multiplier_fractional_part * multiplier_denominator) / m_crystal_frequency_Hz;
    const double exact_pll_frequency = m_crystal_frequency_Hz * (multiplier_integer_part + ((double)multiplier_numerator / multiplier_denominator));
    const double exact_frequency = exact_pll_frequency / divider;

    // A PLL A a számított egész és tört szorzót kapja.
    configure_pll(SI_SYNTH_PLL_A, multiplier_integer_part, multiplier_numerator, multiplier_denominator);
    configure_multisynth(SI_SYNTH_MS_0, divider, SI_R_DIV_1);
    configure_multisynth(SI_SYNTH_MS_1, divider, SI_R_DIV_1);
    configure_phase_offset(0, 0);
    configure_phase_offset(1, divider);

    if (m_pll_needs_reset) {
        // A 0xA0 az A és B PLL újraindítását kéri.
        write_reg(SI_PLL_RESET, 0xA0);
        m_pll_needs_reset = false;
    }

    write_reg(SI_CLK0_CONTROL, 0x4C | SI_CLK_SRC_PLL_A | m_drive_strength);
    write_reg(SI_CLK1_CONTROL, 0x4C | SI_CLK_SRC_PLL_A | m_drive_strength);

    m_frequency = frequency_Hz;
    m_divider = divider;

    return exact_frequency;
}

/**
 * Legfeljebb 5 MHz-en szükség esetén R-osztót és késleltetéses fázisállítást használ.
 * A fázisbeállítást mód-, osztó- vagy R-osztóváltás után újra elvégzi.
 * @param frequency_Hz A kívánt, nem nulla LO-frekvencia hertzben.
 * @return A PLL- és osztóértékekből számított, névleges frekvencia hertzben.
 */
double quad_si5351::set_frequency_hz_low(uint32_t frequency_Hz) {

    if (m_mode == high_mode) {
        m_pll_needs_reset = true;
        m_mode = low_mode;
    }

    // A teljes osztó a kívánt kimenet páros többszörösére állítja a PLL-t.
    // A PLL célfrekvenciája legalább 600 MHz körül legyen; a páros osztó
    // lehetővé teszi a két kimenet közötti félperiódusnyi fáziseltolást.
    uint32_t divider = 2 * ((600000000 + (2 * frequency_Hz)) / (2 * frequency_Hz));
    uint32_t rdiv = 1;
    if (divider > si5351_max_multisynth_divider) {
        rdiv = si5351_low_frequency_rdiv;
    }
    const uint32_t total_divider = si5351_low_total_divider(divider);
    divider = total_divider / rdiv;
    const uint32_t pll_frequency = total_divider * frequency_Hz;

    if (divider != m_divider)
        m_pll_needs_reset = true;
    if (rdiv != m_rdiv)
        m_pll_needs_reset = true;

    const uint32_t multiplier_integer_part = pll_frequency / m_crystal_frequency_Hz;
    const uint64_t multiplier_fractional_part = pll_frequency % m_crystal_frequency_Hz;
    // Az Si5351 legfeljebb 20 bites tört nevezőjét használjuk: 2^20 - 1.
    const uint32_t multiplier_denominator = 1048575u;
    const uint64_t multiplier_numerator = (multiplier_fractional_part * multiplier_denominator) / m_crystal_frequency_Hz;
    const double exact_pll_frequency = m_crystal_frequency_Hz * (multiplier_integer_part + ((double)multiplier_numerator / multiplier_denominator));
    const double exact_frequency = exact_pll_frequency / (divider * rdiv);

    // A PLL A a számított egész és tört szorzót kapja.
    configure_pll(SI_SYNTH_PLL_A, multiplier_integer_part, multiplier_numerator, multiplier_denominator);

    if (m_pll_needs_reset) {
        configure_multisynth(SI_SYNTH_MS_0, divider, rdiv == 32 ? SI_R_DIV_32 : SI_R_DIV_1);
        configure_multisynth(SI_SYNTH_MS_1, divider, rdiv == 32 ? SI_R_DIV_32 : SI_R_DIV_1);
        configure_phase_offset(0, 0);
        configure_phase_offset(1, 0);
        // A késleltetéses fázisállításhoz mindkét kimeneti osztónak futnia kell.
        write_reg(SI_CLK0_CONTROL, 0x4C | SI_CLK_SRC_PLL_A | m_drive_strength);
        write_reg(SI_CLK1_CONTROL, 0x4C | SI_CLK_SRC_PLL_A | m_drive_strength);
        // A 0xA0 az A és B PLL újraindítását kéri.
        write_reg(SI_PLL_RESET, 0xA0);
        // Kivárja a PLL újraindításához beállított 100 ms-ot.
        sleep_us(100000);

        // A CLK1 órajelet ideiglenesen közel 4 Hz-cel csökkenti; az ebből adódó
        // tényleges frekvenciakülönbség alapján számítja ki a negyedperiódusnyi várakozást.
        const double adjusted_frequency = exact_frequency - 4.0;
        const double adjusted_divider = exact_pll_frequency / (rdiv * adjusted_frequency);
        const uint32_t adjusted_divider_integer_part = divider;
        const uint32_t adjusted_divider_denominator = 1048575u;
        const uint32_t adjusted_divider_numerator = round((adjusted_divider - adjusted_divider_integer_part) * adjusted_divider_denominator);
        const double actual_adjusted_frequency =
            exact_pll_frequency / (rdiv * (adjusted_divider_integer_part + ((double)adjusted_divider_numerator / adjusted_divider_denominator)));
        const double frequency_difference = exact_frequency - actual_adjusted_frequency;
        // Negyed periódusnyi fázisnak megfelelő idő mikroszekundumban.
        const uint32_t quarter_cycle_delay_us = 0.25e6 / frequency_difference;

        adjust_phase(SI_SYNTH_MS_1, adjusted_divider_integer_part, adjusted_divider_numerator, adjusted_divider_denominator,
                     rdiv == 32 ? SI_R_DIV_32 : SI_R_DIV_1, quarter_cycle_delay_us);
        m_pll_needs_reset = false;
    }

    write_reg(SI_CLK0_CONTROL, 0x4C | SI_CLK_SRC_PLL_A | m_drive_strength);
    write_reg(SI_CLK1_CONTROL, 0x4C | SI_CLK_SRC_PLL_A | m_drive_strength);

    m_frequency = frequency_Hz;
    m_divider = divider;
    m_rdiv = rdiv;

    return exact_frequency;
}