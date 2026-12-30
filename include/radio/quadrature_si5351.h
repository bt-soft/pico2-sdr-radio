/**
 * @file quadrature_si5351.h
 * A Si5351 két, közel kvadratúrafázisú helyi oszcillátorkimenetének felülete.
 */
#pragma once

#include <cstdint>
#include <hardware/i2c.h>

#define SI_OUPUT_ENABLE 3
#define SI_CLK0_CONTROL 16 // Az Si5351 vezérlőregisztereinek címei.
#define SI_CLK1_CONTROL 17
#define SI_CLK2_CONTROL 18
#define SI_CLK_DIS_STATE 24
#define SI_SYNTH_PLL_A 26
#define SI_SYNTH_PLL_B 34
#define SI_SYNTH_MS_0 42
#define SI_SYNTH_MS_1 50
#define SI_SYNTH_MS_2 58
#define SI_PLL_RESET 177

#define SI_R_DIV_1 0b00000000 // Az R-osztó regiszterben használt kódjai.
#define SI_R_DIV_32 0b01010000

#define SI_CLK_SRC_PLL_A 0b00000000
#define SI_CLK_SRC_PLL_B 0b00100000

const bool low_mode = false;
const bool high_mode = true;

/**
 * Az Si5351 CLK0 és CLK1, közel kvadratúrás LO-kimenetét kezeli I²C-n.
 * A frekvenciát a referencia-kvarc névleges értékéből számítja; a két fázis
 * tényleges pontosságát és az áramköri működést hardveren mérni kell.
 * I²C-írási hiba után az állapot a következő inicializálásig hibás marad.
 * Az első hangolás előtt az initialise() és a set_drive() meghívása szükséges.
 */
class quad_si5351 {

    /**
     * A kiválasztott PLL szorzóját egész és tört részből számítja ki, majd kiírja.
     * @param pll A PLL-regiszterblokk kezdőcíme.
     * @param mult A szorzó egész része.
     * @param num A tört számlálója.
     * @param denom A tört nem nulla nevezője.
     */
    void configure_pll(uint8_t pll, uint8_t mult, uint32_t num, uint32_t denom);

    /**
     * Beállít egy egész multisynth osztót és az utána kapcsolódó R-osztót.
     * @param synth A multisynth-regiszterblokk kezdőcíme.
     * @param divider Az egész osztásarány.
     * @param rDiv Az R-osztó regiszterbe írandó értéke.
     */
    void configure_multisynth(uint8_t synth, uint32_t divider, uint8_t rDiv);

    /**
     * Beállítja egy kimenet fázisregiszterének alsó hét bitjét.
     * @param clk A kimenet sorszáma.
     * @param phase_offset A fázisregiszterbe írandó, hétbites eltolás.
     */
    void configure_phase_offset(uint8_t clk, uint8_t phase_offset);

    /**
     * Ideiglenes tört osztással eltolja az egyik kimenet fázisát, majd visszaáll
     * az egész osztóra. A megadott időtartam alatt blokkolva várakozik.
     * @param synth A multisynth-regiszterblokk kezdőcíme.
     * @param a Az osztó egész része.
     * @param b A tört számlálója.
     * @param c A tört nem nulla nevezője.
     * @param rDiv Az R-osztó regiszterértéke.
     * @param delay_us Az ideiglenes osztás időtartama mikroszekundumban.
     */
    void adjust_phase(uint8_t synth, uint32_t a, uint32_t b, uint32_t c, uint8_t rDiv, uint32_t delay_us);

    /**
     * Az 5 MHz fölötti tartományban a fázisregiszteres módszerrel hangol.
     * @param frequency_Hz A kívánt, nem nulla LO-frekvencia hertzben.
     * @return A kvarc névleges frekvenciájából számított LO-frekvencia hertzben.
     */
    double set_frequency_hz_high(uint32_t frequency_Hz);

    /**
     * Legfeljebb 5 MHz-en ideiglenes eltérő osztással állítja be a fázist.
     * @param frequency_Hz A kívánt, nem nulla LO-frekvencia hertzben.
     * @return A kvarc névleges frekvenciájából számított LO-frekvencia hertzben.
     */
    double set_frequency_hz_low(uint32_t frequency_Hz);

    i2c_inst_t *m_i2c;               // Az I²C-vezérlő példánya, amelyen keresztül az eszközt elérjük.
    uint8_t m_address;               // Az eszköz I²C-címe.
    uint32_t m_crystal_frequency_Hz; // A referencia-kvarc frekvenciája hertzben.
    uint32_t m_frequency = 0ull;     // A beállított LO-frekvencia hertzben.
    uint32_t m_pll = 0ull;           // A PLL szorzó egész része.
    uint32_t m_divider = 0ull;       // A multisynth osztó egész része.
    uint32_t m_rdiv = 0ull;          // Az R-osztó regiszterértéke.
    bool m_pll_needs_reset = true;   // Igaz, ha a PLL-t újra kell indítani.
    bool m_mode = low_mode;          // A fázisállítási mód (low_mode vagy high_mode).
    bool m_i2c_ok = false;           // Igaz, ha az I²C-kommunikáció sikeres volt.
    uint8_t m_drive_strength;        // A kimeneti meghajtóáram beállítása.

  public:
    /**
     * Elindítja a 400 kHz-es I²C-buszt, letiltja a kimeneteket és az
     * Si5351 órajel-vezérlőregisztereit alapállapotba állítja. Az első hangolás
     * előtt a meghajtóáramot külön, a set_drive() hívással kell megadni.
     * @param i2c A használandó I²C-vezérlő.
     * @param sda_pin Az SDA GPIO-száma.
     * @param scl_pin Az SCL GPIO-száma.
     * @param address Az Si5351 hétbites I²C-címe.
     * @param crystal_frequency_hz A referencia-kvarc nem nulla frekvenciája hertzben.
     * @return Igaz, ha az inicializáló írások sikeresek.
     */
    bool initialise(i2c_inst_t *i2c, uint8_t sda_pin, uint8_t scl_pin, uint8_t address, uint32_t crystal_frequency_hz);

    /**
     * Lekérdezi a korábbi I²C-írások eltárolt állapotát; nem olvassa ki az eszközt.
     * @return Igaz, ha az inicializálás sikeres volt, és azóta sem történt írási hiba.
     */
    bool healthy() const { return m_i2c_ok; }

    /**
     * Kiír egy eszközregisztert; sikertelen írásnál hibásnak jelöli a kapcsolatot.
     * Korábbi hiba esetén a következő inicializálásig nem kísérel meg újabb írást.
     * @param address A célregiszter címe.
     * @param data A kiírandó érték.
     */
    void write_reg(uint8_t address, uint8_t data);

    /**
     * Kiválasztja a frekvenciatartománynak megfelelő fázisállítási módszert.
     * Az I²C-állapotot a számított frekvenciától függetlenül a healthy() jelzi.
     * @param frequency A kívánt LO-frekvencia hertzben.
     * @return A névleges kvarcfrekvenciából számított, nem mért frekvencia hertzben.
     * @warning A függvény nem ellenőrzi a frekvenciatartományt; a nulla frekvencia
     * vagy a nulla referenciafrekvencia osztási hibát okozhat.
     */
    double set_frequency_hz(uint32_t frequency);

    /**
     * Megkísérli engedélyezni a CLK0 és CLK1 kimenetet, a többit letiltja.
     * @warning A függvény nem ellenőrzi az I²C-állapotot; sikertelen írás esetén a healthy() hamisat adhat.
     */
    void start();

    /**
     *  Megkísérli letiltani az összes kimenetet.
     * @warning A függvény nem ellenőrzi az I²C-állapotot; sikertelen írás esetén a healthy() hamisat adhat.
     */
    void stop();

    /**
     * Eltárolja a következő hangoláskor kiírandó meghajtóáram-kódot.
     * @param drive_strength Az alsó két bitben az áram kódja: 0–3, rendre 2–8 mA.
     */
    void set_drive(uint8_t drive_strength);

    /**
     * Beállítja a referencia-kvarc terhelőkapacitását.
     * @param load Az Si5351 adatlapja szerinti kétbites kapacitáskód.
     */
    void crystal_load(uint8_t load);
};