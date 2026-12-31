/*
 * Copyright (c) 2021 Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 */

/** @file usb_audio_device.h Az USB-audió illesztő nyilvános felülete. */
#ifndef _USB_AUDIO_DEVICE_H_
#define _USB_AUDIO_DEVICE_H_

#include "tusb.h"

#define USB_A_SAMPLE_RATE (CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE)
#define SAMPLE_BUFFER_SIZE \
  ((CFG_TUD_AUDIO_EP_SZ_IN / 2) - CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX)

#ifdef __cplusplus
extern "C"
{
#endif

    /** A következő USB-hangcsomag előkészítését kérő visszahívás típusa. */
    typedef void (*usb_audio_device_tx_ready_handler_t)(void);
    /**
     * A gazdagéptől érkező némítás és hangerő feldolgozására szolgáló típus.
     * Az első paraméter a némítás, a második a hangerő 1/256 dB egységben.
     */
    typedef void (*usb_audio_device_mutevol_handler_t)(bool, int16_t);

    /**
     * Inicializálja a TinyUSB-t és a rögzített mintavételi frekvencia adatait.
     * @return Igaz, ha a TinyUSB inicializálása sikerült.
     */
    bool usb_audio_device_init(void);
    /**
     * Beállítja a következő hangcsomagot előkészítő visszahívást.
     * @param handler A visszahívandó függvény; nullával törölhető.
     */
    void usb_audio_device_set_tx_ready_handler(usb_audio_device_tx_ready_handler_t handler);
    /**
     * Beállítja a gazdagép hangerő- és némításkéréseit fogadó visszahívást.
     * @param handler A visszahívandó függvény; nullával törölhető.
     */
    void usb_audio_device_set_mutevol_handler(usb_audio_device_mutevol_handler_t handler);
    /** Egyszer kiszolgálja a TinyUSB várakozó eszközfeladatait. */
    void usb_audio_device_task();
    /**
     * Hangadatokat helyez a TinyUSB audióátviteli pufferébe.
     * @param data Az átadandó bájtok címe.
     * @param len Az átadandó bájtok száma.
     * @return A TinyUSB által ténylegesen átvett bájtok száma.
     */
    uint16_t usb_audio_device_write(const void *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif // _USB_AUDIO_DEVICE_H_
