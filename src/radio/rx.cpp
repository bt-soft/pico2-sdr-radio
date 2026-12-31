/**
 * @file rx.cpp
 * A rádió ADC–DMA-mintavételezése, Si5351-hangolása és DSP-vezérlése.
 */

#include <hardware/clocks.h>
#include <pico/multicore.h>
#include <pico/stdlib.h>

// Lib
#include <ring_buffer_lib.h>
#include <usb_audio_device.h>

#include "clocks.h"
#include "fft_filter.h"
#include "pinouts.h"
#include "pwm_audio_sink.h"
#include "rx.h"
#include "si5351_tuning.h"
#include "utils.h"

namespace {
constexpr uint32_t SI5351_CRYSTAL_HZ = 25000000;
constexpr uint8_t SI5351_DRIVE_8MA = 3;
constexpr uint8_t SI5351_LOAD_10PF = 3;
constexpr uint32_t SI5351_RETRY_US = 1000000;
} // namespace

// Az USB felé továbbítandó hang- vagy I/Q minták körpuffere.
#define USB_BUF_SIZE (sizeof(int16_t) * 8 * (1 + (adc_block_size / decimation_rate)))
static ring_buffer_t usb_ring_buffer;
static uint8_t usb_buf[USB_BUF_SIZE];

// Az ADC két váltakozó DMA-csatornája és puffere.
int rx::adc_dma_ping;
int rx::adc_dma_pong;
dma_channel_config rx::ping_cfg;
dma_channel_config rx::pong_cfg;
uint16_t rx::ping_samples[adc_block_size];
uint16_t rx::pong_samples[adc_block_size];

bool rx::audio_running; // Az audio kimenet állapota (fut-e)

// A rögzítési puffer DMA-csatornája.
int rx::capture_dma;
dma_channel_config rx::capture_cfg;

/**
 * Nyugtázza az elkészült ADC-DMA-csatornák megszakításait, és újra beállítja
 * az adott ping vagy pong puffer kezdőcímét a következő átvitelhez.
 */
void rx::dma_handler() {

    // A két DMA-csatorna váltakozva tölti a puffereket, amíg a DSP
    // az előzőleg megtelt blokkot feldolgozza.

    if (dma_hw->ints0 & (1u << adc_dma_ping)) {
        dma_channel_set_write_addr(adc_dma_ping, ping_samples, false);
        dma_hw->ints0 = 1u << adc_dma_ping;
    }

    if (dma_hw->ints0 & (1u << adc_dma_pong)) {
        dma_channel_set_write_addr(adc_dma_pong, pong_samples, false);
        dma_hw->ints0 = 1u << adc_dma_pong;
    }
}

/**
 * Blokkolva megszerzi a megosztott beállítások szemaforját, és a megadott
 * értékkel megjelöli, hogy szükséges-e a beállítások újbóli alkalmazása.
 * A hozzáférést a hívó a release() segítségével köteles feloldani.
 * @param s Igaz esetén beállítja a módosításjelzőt; hamis esetén nem törli azt.
 */
void rx::access(bool s) {
    sem_acquire_blocking(&settings_semaphore);
    settings_changed |= s;
}

/**
 * Várakozás nélkül megkísérli megszerezni a beállítások szemaforját, majd
 * szükség esetén inicializálja és hangolja az Si5351-et. Ellenőrzi a kért
 * LO-tartományt, a DSP felé átadja a számított frekvenciaeltérést, az I²C-hibát
 * jelzi, és sikertelen inicializálás után legfeljebb másodpercenként próbálkozik.
 */
void rx::tune() {
    if (sem_try_acquire(&settings_semaphore)) {
        bool force_tune = false;
        if (!external_nco_initialised) {
            static uint32_t last_attempt_us = 0;
            static bool attempted = false;
            const uint32_t now = time_us_32();
            if (attempted && now - last_attempt_us < SI5351_RETRY_US) {
                sem_release(&settings_semaphore);
                return;
            }
            attempted = true;
            last_attempt_us = now;
            external_nco_good = external_nco.initialise(i2c0, PIN_DISPLAY_SDA, PIN_DISPLAY_SCL, I2C_ADDRESS_SI5351, SI5351_CRYSTAL_HZ);
            if (external_nco_good) {
                external_nco.set_drive(SI5351_DRIVE_8MA);
                external_nco.crystal_load(SI5351_LOAD_10PF);
                external_nco_good = external_nco.healthy();
            }
            if (!external_nco_good) {
                status.lo_i2c_error = true;
                sem_release(&settings_semaphore);
                return;
            }
            external_nco_initialised = true;
            force_tune = true;
        }

        if (force_tune || (tuned_frequency_Hz != settings_to_apply.tuned_frequency_Hz) || (ppm != settings_to_apply.ppm) ||
            (if_mode != settings_to_apply.if_mode) || (if_frequency_hz_over_100 != settings_to_apply.if_frequency_hz_over_100)) {
            tuned_frequency_Hz = settings_to_apply.tuned_frequency_Hz;
            ppm = settings_to_apply.ppm;
            if_mode = settings_to_apply.if_mode;
            if_frequency_hz_over_100 = settings_to_apply.if_frequency_hz_over_100;
            const double adjusted_tuned_frequency_Hz = tuned_frequency_Hz * 1e6 / (1e6 + ppm);
            const double requested_lo_Hz = si5351_requested_lo_hz(tuned_frequency_Hz, ppm, if_mode, if_frequency_hz_over_100);
            if (!si5351_lo_in_range(requested_lo_Hz)) {
                if (external_nco_active) {
                    external_nco.stop();
                    external_nco_active = false;
                }
                status.lo_out_of_range = true;
                printf("Si5351: az LO-frekvencia tartományon kívül esik: %.0f Hz\n", requested_lo_Hz);
            } else {
                if (!external_nco_active) {
                    external_nco.start();
                    external_nco_active = true;
                }
                nco_frequency_Hz = external_nco.set_frequency_hz(requested_lo_Hz);
                if (external_nco.healthy()) {
                    status.lo_out_of_range = false;
                    offset_frequency_Hz = adjusted_tuned_frequency_Hz - nco_frequency_Hz;
                    rx_dsp_inst.set_frequency_offset_Hz(offset_frequency_Hz);
                }
            }
        }
        if (!external_nco.healthy()) {
            external_nco_initialised = false;
            external_nco_active = false;
            status.lo_i2c_error = true;
        } else {
            status.lo_i2c_error = false;
        }
        sem_release(&settings_semaphore);
    }
}

/** Feloldja az access() által korábban megszerzett beállítási szemafort. */
void rx::release() { sem_release(&settings_semaphore); }

/**
 * A szemafor azonnali megszerzése esetén frissíti a felületnek átadott
 * jelszintet, terhelést, ADC-értékeket, szűrőállapotot és USB-pufferfoglaltságot.
 * Foglalt szemafor esetén várakozás nélkül visszatér.
 */
void rx::update_status() {

    const bool sem_acquired = sem_try_acquire(&settings_semaphore);
    if (sem_acquired) {
        suspend = settings_to_apply.suspend;

        // A DSP-ből és az USB-pufferből átvett értékek a felületen jelennek meg.
        status.signal_strength_dBm = rx_dsp_inst.get_signal_strength_dBm();
        status.busy_time = busy_time;
        status.battery = battery;
        status.temp = temp;
        status.filter_config = rx_dsp_inst.get_filter_config();
        static uint16_t avg_level = 0;
        avg_level = (avg_level - (avg_level >> 2)) + (ring_buffer_get_num_bytes(&usb_ring_buffer) >> 2);
        status.usb_buf_level = 100 * avg_level / USB_BUF_SIZE;
        status.tuning_offset_Hz = rx_dsp_inst.get_tuning_offset_Hz();

        sem_release(&settings_semaphore);
    }
}

/**
 * Sikeres, nem blokkoló szemaforfoglalás esetén beállítja a sávválasztó GPIO-kat,
 * továbbadja a DSP- és hangerőbeállításokat, majd törli a módosításjelzőt.
 */
void rx::apply_settings() {
    if (sem_try_acquire(&settings_semaphore)) {

        if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_7_limit * 125000)) {
            gpio_put(PIN_BAND_0, 0);
            gpio_put(PIN_BAND_1, 0);
            gpio_put(PIN_BAND_2, 0);
        } else if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_6_limit * 125000)) {
            gpio_put(PIN_BAND_0, 1);
            gpio_put(PIN_BAND_1, 0);
            gpio_put(PIN_BAND_2, 0);
        } else if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_5_limit * 125000)) {
            gpio_put(PIN_BAND_0, 0);
            gpio_put(PIN_BAND_1, 1);
            gpio_put(PIN_BAND_2, 0);
        } else if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_4_limit * 125000)) {
            gpio_put(PIN_BAND_0, 1);
            gpio_put(PIN_BAND_1, 1);
            gpio_put(PIN_BAND_2, 0);
        } else if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_3_limit * 125000)) {
            gpio_put(PIN_BAND_0, 0);
            gpio_put(PIN_BAND_1, 0);
            gpio_put(PIN_BAND_2, 1);
        } else if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_2_limit * 125000)) {
            gpio_put(PIN_BAND_0, 1);
            gpio_put(PIN_BAND_1, 0);
            gpio_put(PIN_BAND_2, 1);
        } else if (settings_to_apply.tuned_frequency_Hz > (settings_to_apply.band_1_limit * 125000)) {
            gpio_put(PIN_BAND_0, 0);
            gpio_put(PIN_BAND_1, 1);
            gpio_put(PIN_BAND_2, 1);
        } else {
            gpio_put(PIN_BAND_0, 1);
            gpio_put(PIN_BAND_1, 1);
            gpio_put(PIN_BAND_2, 1);
        }

        // Frekvenciaeltolás, CW-hang és erősítés kalibrálása.
        rx_dsp_inst.set_frequency_offset_Hz(offset_frequency_Hz);
        rx_dsp_inst.set_cw_sidetone_Hz(settings_to_apply.cw_sidetone_Hz);
        rx_dsp_inst.set_gain_cal_dB(settings_to_apply.gain_cal);

        // Automatikus erősítésszabályozás és jelfeldolgozási szűrők.
        rx_dsp_inst.set_agc_control(settings_to_apply.agc_setting, settings_to_apply.agc_gain);
        rx_dsp_inst.set_auto_notch(settings_to_apply.enable_auto_notch);
        rx_dsp_inst.set_spectrum_smoothing(settings_to_apply.spectrum_smoothing);
        rx_dsp_inst.set_noise_reduction(settings_to_apply.enable_noise_reduction, settings_to_apply.noise_estimation, settings_to_apply.noise_threshold);

        // Demodulációs mód és sávszélesség.
        rx_dsp_inst.set_mode(settings_to_apply.mode, settings_to_apply.bandwidth);

        // A hangerőfokozatok 256-os nevezőjű lineáris szorzói.
        static const int16_t gain[] = {
            0,   // 0 = 0/256 -infdB
            16,  // 1 = 16/256 -24dB
            23,  // 2 = 23/256 -21dB
            32,  // 3 = 32/256 -18dB
            45,  // 4 = 45/256 -15dB
            64,  // 5 = 64/256 -12dB
            90,  // 6 = 90/256  -9dB
            128, // 7 = 128/256 -6dB
            180, // 8 = 180/256 -3dB
            256  // 9 = 256/256  0dB
        };
        gain_numerator = gain[settings_to_apply.volume];

        // Hangszínszabályozás, impulzuselnyomás és zajzár.
        rx_dsp_inst.set_deemphasis(settings_to_apply.deemphasis);
        rx_dsp_inst.set_treble(settings_to_apply.treble);
        rx_dsp_inst.set_bass(settings_to_apply.bass);
        rx_dsp_inst.set_impulse_threshold(settings_to_apply.impulse_threshold);
        rx_dsp_inst.set_squelch(settings_to_apply.squelch_threshold, settings_to_apply.squelch_timeout);

        // A két bemeneti ág sorrendje és az I/Q-egyensúly korrekciója.
        rx_dsp_inst.set_swap_iq(settings_to_apply.swap_iq);
        rx_dsp_inst.set_iq_correction(settings_to_apply.iq_correction);
        rx_dsp_inst.set_iq_test_enabled(settings_to_apply.iq_test_enabled);

        stream_raw_iq = settings_to_apply.stream_raw_iq;

        settings_changed = false;
        sem_release(&settings_semaphore);
    }
}

/**
 * Átveszi a DSP-től a felület számára előkészített spektrumot és annak skáláját.
 * @param spectrum A 256 megjelenítési értéket fogadó célpuffer.
 * @param dB10 A DSP által módosított, megjelenítéshez használt decibelskála.
 * @param zoom A spektrum megjelenítési nagyítása.
 */
void rx::get_spectrum(uint8_t spectrum[], uint8_t &dB10, uint8_t zoom) { rx_dsp_inst.get_spectrum(spectrum, dB10, zoom); }

/**
 * Átveszi a DSP-től a kijelzéshez igazított hanghullámforma-mintákat.
 * @param audio A 128 megjelenítési értéket fogadó célpuffer.
 */
void rx::get_audio(uint8_t audio[]) { rx_dsp_inst.get_audio_capture(audio); }

/**
 * Előkészíti az ADC-t, a sávválasztókat, a PWM-hangot, a DMA-csatornákat,
 * az USB-körpuffert és a közös beállítások szemaforját.
 * @param settings_to_apply A vevő élettartamáig érvényes, közös beállítások.
 * @param status A vevő élettartamáig érvényes, közös kijelzési állapot.
 */
rx::rx(rx_settings &settings_to_apply, rx_status &status) : settings_to_apply(settings_to_apply), status(status) {

    settings_to_apply.suspend = false;
    suspend = false;
    stream_raw_iq = 0;

    system_clock_rate = clock_get_hz(clk_sys);
    pwm_audio_sink_update_pwm_max((system_clock_rate / pwm_audio_sample_rate) - 1);

    ring_buffer_init(&usb_ring_buffer, usb_buf, USB_BUF_SIZE, spin_lock_claim_unused(true));

    // Az ADC a 26-os és 27-es GPIO-n veszi az I és Q csatornákat.
    adc_init();
    adc_gpio_init(26);
    adc_gpio_init(27);
    adc_set_temp_sensor_enabled(true);
    adc_set_clkdiv(99); // 48 MHz-es ADC-órajelből 480 kHz-es mintavétel.

    // A beépített LED inicializálása.
    gpio_init(PIN_LED_MODULE);                        // Inicializálja a beépített LED GPIO-ját.
    gpio_set_function(PIN_LED_MODULE, GPIO_FUNC_SIO); // Beállítja a beépített LED GPIO-ját SIO funkcióra.
    gpio_set_dir(PIN_LED_MODULE, GPIO_OUT);           // Beállítja a beépített LED GPIO-ját kimeneti irányra.

    // A három GPIO a frekvenciasáv-választást vezérli.
    gpio_init(PIN_BAND_0);
    gpio_init(PIN_BAND_1);
    gpio_init(PIN_BAND_2);
    gpio_set_function(PIN_BAND_0, GPIO_FUNC_SIO);
    gpio_set_function(PIN_BAND_1, GPIO_FUNC_SIO);
    gpio_set_function(PIN_BAND_2, GPIO_FUNC_SIO);
    gpio_set_dir(PIN_BAND_0, GPIO_OUT);
    gpio_set_dir(PIN_BAND_1, GPIO_OUT);
    gpio_set_dir(PIN_BAND_2, GPIO_OUT);

    // A DMA-csatornák egymást indítják újra; az ADC adatkérése ütemezi őket.
    adc_dma_ping = dma_claim_unused_channel(true);
    adc_dma_pong = dma_claim_unused_channel(true);
    ping_cfg = dma_channel_get_default_config(adc_dma_ping);
    pong_cfg = dma_channel_get_default_config(adc_dma_pong);

    channel_config_set_transfer_data_size(&ping_cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&ping_cfg, false);
    channel_config_set_write_increment(&ping_cfg, true);
    channel_config_set_dreq(&ping_cfg, DREQ_ADC);
    channel_config_set_chain_to(&ping_cfg, adc_dma_pong);

    channel_config_set_transfer_data_size(&pong_cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&pong_cfg, false);
    channel_config_set_write_increment(&pong_cfg, true);
    channel_config_set_dreq(&pong_cfg, DREQ_ADC);
    channel_config_set_chain_to(&pong_cfg, adc_dma_ping);

    // A megosztott beállításokhoz egyszerre egy mag férhet hozzá.
    sem_init(&settings_semaphore, 1, 1);

    pwm_audio_sink_init();

    // DMA-csatorna előkészítése a minták rögzítéséhez.
    capture_dma = dma_claim_unused_channel(true);
    capture_cfg = dma_channel_get_default_config(capture_dma);
    channel_config_set_transfer_data_size(&capture_cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&capture_cfg, true);
    channel_config_set_write_increment(&capture_cfg, true);

    dma_set_irq0_channel_mask_enabled((1u << adc_dma_ping) | (1u << adc_dma_pong), true);
    irq_set_exclusive_handler(DMA_IRQ_0, dma_handler);
    irq_set_enabled(DMA_IRQ_0, true);
}

/**
 * Az ADC belső hőmérőcsatornáján 16 nyers minta összegét tárolja.
 * Az akkumulátor értékét nullára állítja; a hívónak ADC-mintavételi szünetet
 * kell biztosítania a csatornaváltás idejére.
 */
void rx::read_batt_temp() {
    battery = 0;
    adc_select_input(4);
    temp = 0;
    for (uint8_t i = 0; i < 16; i++) {
        temp += adc_read();
    }
}

/**
 * Időzítőből kiszolgálja a TinyUSB feladatait.
 * @param rt A meghívó ismétlődő időzítő leírója.
 * @return Igaz, hogy az időzítő a következő periódusban is fusson.
 */
static bool __not_in_flash_func(usb_callback)(repeating_timer_t *rt) {
    usb_audio_device_task();
    return true;
}

/**
 * Eltárolja az USB időzítőjének létrehozásához használandó időzítőkészletet.
 * @param p Az inicializált készlet, amelynek a vevő futása alatt érvényesnek kell maradnia.
 */
void rx::set_alarm_pool(alarm_pool_t *p) { pool = p; }

critical_section_t usb_volumute;
static int16_t usb_volume = 32767; // Lineáris USB-hangerő, egységnyi erősítésnél 32767.
static bool usb_mute = false;      // A gazdagép által kért némítás.

/**
 * Átveszi a gazdagéptől érkező USB-hangerő és -némítás beállítását.
 * @param mute Igaz esetén a hangot némítani kell.
 * @param vol A hangerő USB Audio formátumú, 1/256 dB egységű értéke.
 */
static void on_usb_set_mutevol(bool mute, int16_t vol) {
    critical_section_enter_blocking(&usb_volumute);
    usb_volume = 32767 * powf(10, (float)vol / (20 * 256));
    usb_mute = mute;
    critical_section_exit(&usb_volumute);
}

/**
 * Az USB audióvégpont újabb adatkérelmére mintákat vesz ki a körpufferből.
 */
static void on_usb_audio_tx_ready() {
    uint16_t usb_buf[SAMPLE_BUFFER_SIZE] = {0}; // USB-körpuffer ideiglenes tárolója.

    ring_buffer_pop(&usb_ring_buffer, (uint8_t *)usb_buf, sizeof(usb_buf));
    usb_audio_device_write(usb_buf, sizeof(usb_buf));
}

/**
 * Megpróbál egy szűrt, demodulálatlan I/Q mintapárt kivenni a DSP sorából.
 * Üres sor esetén a kimeneti változókat nem módosítja.
 * @param i A sikeres kiolvasáskor átadott I komponens.
 * @param q A sikeres kiolvasáskor átadott Q komponens.
 * @return Igaz, ha a sorból sikerült mintapárt kivenni; üres sornál hamis.
 */
bool rx::get_raw_data(int16_t &i, int16_t &q) { return rx_dsp_inst.get_raw_data(i, q); }

/**
 * Lekérdezi a DSP I/Q mintapárokat tároló sorának aktuális foglaltságát.
 * @return A sorban várakozó mintapárok száma.
 */
uint32_t rx::get_iq_buffer_level() { return rx_dsp_inst.get_iq_buffer_level(); }

/**
 * Az ADC-blokkból DSP-vel hangot állít elő; a választott módban a feldolgozott
 * hangot vagy a DSP szűrt I/Q mintáit az USB-körpufferbe is továbbítja.
 * A gazdagép hangerő- és némításállapotát a feldolgozás előtt szinkronizálva átveszi.
 * @param adc_samples Az adc_block_size darab váltakozó ADC I/Q-minta.
 * @param audio A hangminták legalább PWM_AUDIO_NUM_SAMPLES elemű célpuffere.
 */
void __not_in_flash_func(rx::process_block)(uint16_t adc_samples[], int16_t audio[]) {
    // A gazdagéptől kapott hangerőt és némítást szinkronizálva vesszük át.
    critical_section_enter_blocking(&usb_volumute);
    int32_t safe_usb_volume = usb_volume;
    bool safe_usb_mute = usb_mute;
    critical_section_exit(&usb_volumute);

    // Az ADC I/Q mintáiból hang keletkezik; I/Q módban a DSP a
    // demodulálatlan, de már szűrt mintákat helyezi az USB-körpufferbe.
    int16_t usb_audio[adc_block_size / decimation_rate];
    uint16_t num_samples = rx_dsp_inst.process_block(adc_samples, audio, stream_raw_iq ? &usb_ring_buffer : NULL);

    for (uint16_t idx = 0; idx < num_samples; ++idx) {
        // Az USB-hang erősítését és némítását a gazdagép szabályozza.
        if (safe_usb_mute) {
            usb_audio[idx] = 0;
        } else {
            usb_audio[idx] = (audio[idx] * safe_usb_volume) / 32767;
        }
    }

    if (!stream_raw_iq) {
        // Feldolgozott hang módban két azonos csatornát küldünk az USB-re.
        int16_t tmp_audio[2 * num_samples];
        for (uint16_t idx = 0; idx < num_samples; idx++) {
            tmp_audio[2 * idx] = usb_audio[idx];
            tmp_audio[2 * idx + 1] = usb_audio[idx];
        }
        ring_buffer_push_ovr(&usb_ring_buffer, (uint8_t *)tmp_audio, sizeof(int16_t) * 2 * num_samples);
    }
}

/**
 * A második magon inicializálja az USB-audiót és annak időzítőjét, majd
 * folyamatosan indítja a kettős ADC-DMA mintavételezést és a PWM-hangkimenetet.
 * A szünetekben hőmérőt olvas, a módosított beállításokat alkalmazza, és
 * felfüggesztés közben is frissíti a megosztott állapotot.
 * A set_alarm_pool() előzetes meghívása szükséges; normál esetben nem tér vissza.
 */
void rx::run() {

    // Inicializáljuk az USB-audiót és a hozzá tartozó időzítőt.
    usb_audio_device_init();

    // Inicializáljuk a kritikus szekciót az USB-hangerő védelmére.
    critical_section_init(&usb_volumute);

    // Beállítjuk az USB-audió TX-kész állapotának és hangerő/némítás kezelőit.
    usb_audio_device_set_tx_ready_handler(on_usb_audio_tx_ready);

    // Beállítjuk az USB-audió némítási és hangerő kezelőjét.
    usb_audio_device_set_mutevol_handler(on_usb_set_mutevol);

    repeating_timer_t usb_timer;
    hard_assert(pool);

    // Az USB-feladatokat a 15 kHz-es hangfolyam mellett körülbelül
    // 533 µs-onként szolgáljuk ki; a 1067 µs-os időköz felét használjuk.
    bool ret = alarm_pool_add_repeating_timer_us(pool, 1067 / 2, usb_callback, NULL, &usb_timer);
    hard_assert(ret);

    // A második magon folyamatosan futó fő ciklus.
    while (true) {
        if (settings_changed) {
            apply_settings();
        }

        // A mintafolyam szünetében olvassuk a belső hőmérséklet-érzékelőt.
        uint32_t timeout = 15000;
        read_batt_temp();

        // Az első teljes blokkig a hangkimenet nem tekinthető aktívnak.
        audio_running = false;
        hw_clear_bits(&adc_hw->fcs, ADC_FCS_UNDER_BITS);
        hw_clear_bits(&adc_hw->fcs, ADC_FCS_OVER_BITS);
        adc_set_clkdiv(100 - 1);
        adc_fifo_setup(true, true, 1, false, false);
        adc_select_input(0);
        adc_set_round_robin(3);
        dma_channel_configure(adc_dma_ping, &ping_cfg, ping_samples, &adc_hw->fifo, adc_block_size, false);
        dma_channel_configure(adc_dma_pong, &pong_cfg, pong_samples, &adc_hw->fifo, adc_block_size, false);
        dma_channel_set_irq0_enabled(adc_dma_ping, true);
        dma_channel_set_irq0_enabled(adc_dma_pong, true);
        dma_start_channel_mask(1u << adc_dma_ping);
        adc_run(true);

        pwm_audio_sink_start();

        // A mintafolyam fő ciklusa.
        while (true) {
            // A megosztott állapotot az első magon futó felület számára frissítjük.
            update_status();

            // Időszakosan vagy kérésre megállítjuk a mintafolyamot.
            if (timeout-- == 0 || suspend || settings_changed) {

                dma_channel_cleanup(adc_dma_ping);
                dma_channel_cleanup(adc_dma_pong);
                pwm_audio_sink_stop();

                adc_run(false);
                adc_fifo_drain();
                adc_set_round_robin(0);
                adc_fifo_setup(false, false, 1, false, false);
                break;
            }
            // A teljes blokk feldolgozása előtt ellenőrizzük a mintafolyam állapotát.
            // A ping és pong pufferekre várva feldolgozzuk a teljes blokkokat.
            int16_t audio[PWM_AUDIO_NUM_SAMPLES];
            dma_channel_wait_for_finish_blocking(adc_dma_ping);
            uint32_t start_time = time_us_32();
            process_block(ping_samples, audio);
            busy_time = pwm_audio_sink_push(audio, gain_numerator);
            busy_time -= start_time;
            dma_channel_wait_for_finish_blocking(adc_dma_pong);
            process_block(pong_samples, audio);
            pwm_audio_sink_push(audio, gain_numerator);
        }

        // Felfüggesztés alatt az állapotot továbbra is frissítjük.
        if (suspend) {
            while (true) {
                update_status();

                // A beállítás visszavonásakor folytatódhat a mintavételezés.
                if (!suspend) {
                    break;
                }
            }
        }
    }
}
