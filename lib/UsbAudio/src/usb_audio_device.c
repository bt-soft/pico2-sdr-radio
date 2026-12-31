/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2020 Reinhard Panhuber
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

/** @file usb_audio_device.c
 * A rádió USB-audió eszközének TinyUSB-visszahívásai.
 */
#include "usb_audio_device.h"

enum
{
  VOLUME_CTRL_0_DB = 0,
  VOLUME_CTRL_10_DB = 2560,
  VOLUME_CTRL_20_DB = 5120,
  VOLUME_CTRL_30_DB = 7680,
  VOLUME_CTRL_40_DB = 10240,
  VOLUME_CTRL_50_DB = 12800,
  VOLUME_CTRL_60_DB = 15360,
  VOLUME_CTRL_70_DB = 17920,
  VOLUME_CTRL_80_DB = 20480,
  VOLUME_CTRL_90_DB = 23040,
  VOLUME_CTRL_100_DB = 25600,
  VOLUME_CTRL_SILENCE = 0x8000,
};

// Az USB-hang gazdagép által vezérelhető állapotai.
// Aktuális értékek.
bool mute[CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX + 1]; 						// A nulladik csatorna a főcsatorna.
uint16_t volume[CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX + 1]; 					// A nulladik csatorna a főcsatorna.
uint32_t sampFreq;
uint8_t clkValid;

// Az USB-gazdagépnek jelentett beállítási tartományok.
audio_control_range_2_n_t(1) volumeRng[CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX+1]; 			// A hangerő megengedett tartománya.
audio_control_range_4_n_t(1) sampleFreqRng; 						// A mintavételi frekvencia tartománya.

static usb_audio_device_tx_ready_handler_t usb_audio_device_tx_ready_handler = NULL;
static usb_audio_device_mutevol_handler_t usb_audio_device_mutevol_handler = NULL;

/**
 * Elindítja a TinyUSB-t és előkészíti az audióórához tartozó válaszokat.
 * @return Igaz, ha a TinyUSB elindult.
 */
bool usb_audio_device_init(void)
{
  // Az alapértelmezett órajel- és tartományértékek beállítása.
  sampFreq = USB_A_SAMPLE_RATE;
  clkValid = 1;

  sampleFreqRng.wNumSubRanges = 1;
  sampleFreqRng.subrange[0].bMin = USB_A_SAMPLE_RATE;
  sampleFreqRng.subrange[0].bMax = USB_A_SAMPLE_RATE;
  sampleFreqRng.subrange[0].bRes = 0;
  return tusb_init();
}

/**
 * Nyilvántartja az audióadatokat szolgáltató visszahívást.
 * @param handler A megszakításból is hívható függvény; nullával törölhető.
 */
void usb_audio_device_set_tx_ready_handler(usb_audio_device_tx_ready_handler_t handler)
{
  usb_audio_device_tx_ready_handler = handler;
}

/**
 * Nyilvántartja a gazdagép hangerő- és némításbeállításainak kezelőjét.
 * @param handler A hívandó függvény; nullával törölhető.
 */
void usb_audio_device_set_mutevol_handler(usb_audio_device_mutevol_handler_t handler)
{
  usb_audio_device_mutevol_handler = handler;
}

/**
 * Az adatokat átadja a TinyUSB audióküldési pufferének.
 * @param data Az átküldendő bájtok címe.
 * @param len Az átküldendő bájtok száma.
 * @return A ténylegesen átvett bájtok száma.
 */
uint16_t usb_audio_device_write(const void * data, uint16_t len)
{
  return tud_audio_write ((uint8_t *)data, len);
}

/** Kiszolgálja a TinyUSB várakozó eszközeseményeit. */
void usb_audio_device_task()
{
  tud_task();
}

//--------------------------------------------------------------------+
// Az alkalmazás visszahívási felületének megvalósításai.
//--------------------------------------------------------------------+

/**
 * Végpontra érkező audióbeállítási kérést kezel; jelenleg nem támogatott.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A gazdagép vezérlőkérése.
 * @param pBuff A kérés adatainak puffere.
 * @return Hamis, mert a végpontbeállítás nincs megvalósítva.
 */
bool tud_audio_set_req_ep_cb(uint8_t rhport, tusb_control_request_t const * p_request, uint8_t *pBuff)
{
  (void) rhport;
  (void) pBuff;

  // Tartománybeállítást nem támogat; csak az aktuális értékre irányuló kérést kezeli.
  TU_VERIFY(p_request->bRequest == AUDIO_CS_REQ_CUR);

  // Az UAC2 specifikáció 91. oldala szerinti mezők kiolvasása.
  uint8_t channelNum = TU_U16_LOW(p_request->wValue);
  uint8_t ctrlSel = TU_U16_HIGH(p_request->wValue);
  uint8_t ep = TU_U16_LOW(p_request->wIndex);

  (void) channelNum; (void) ctrlSel; (void) ep;

  return false; 	// A végpontbeállítás még nincs megvalósítva.
}

/**
 * Audióinterfész-beállítási kérést kezel; jelenleg nem támogatott.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A gazdagép vezérlőkérése.
 * @param pBuff A kérés adatainak puffere.
 * @return Hamis, mert az interfészbeállítás nincs megvalósítva.
 */
bool tud_audio_set_req_itf_cb(uint8_t rhport, tusb_control_request_t const * p_request, uint8_t *pBuff)
{
  (void) rhport;
  (void) pBuff;

  // Tartománybeállítást nem támogat; csak az aktuális értékre irányuló kérést kezeli.
  TU_VERIFY(p_request->bRequest == AUDIO_CS_REQ_CUR);

  // Az UAC2 specifikáció 91. oldala szerinti mezők kiolvasása.
  uint8_t channelNum = TU_U16_LOW(p_request->wValue);
  uint8_t ctrlSel = TU_U16_HIGH(p_request->wValue);
  uint8_t itf = TU_U16_LOW(p_request->wIndex);

  (void) channelNum; (void) ctrlSel; (void) itf;

  return false; 	// Az interfészbeállítás még nincs megvalósítva.
}

/**
 * Átveszi az audióegység hangerő- vagy némításbeállítását.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A gazdagép vezérlőkérése.
 * @param pBuff A beállítás értékét tartalmazó puffer.
 * @return Igaz a támogatott és elfogadott kérésnél, egyébként hamis.
 */
bool tud_audio_set_req_entity_cb(uint8_t rhport, tusb_control_request_t const * p_request, uint8_t *pBuff)
{
  (void) rhport;

  // Az UAC2 specifikáció 91. oldala szerinti mezők kiolvasása.
  uint8_t channelNum = TU_U16_LOW(p_request->wValue);
  uint8_t ctrlSel = TU_U16_HIGH(p_request->wValue);
  uint8_t itf = TU_U16_LOW(p_request->wIndex);
  uint8_t entityID = TU_U16_HIGH(p_request->wIndex);

  (void) itf;

  // Tartománybeállítást nem támogat; csak az aktuális értékre irányuló kérést kezeli.
  TU_VERIFY(p_request->bRequest == AUDIO_CS_REQ_CUR);

  // A saját szolgáltatásegységre (Feature Unit) érkező kérést dolgozza fel.
  if ( entityID == 2 )
  {
    switch ( ctrlSel )
    {
      case AUDIO_FU_CTRL_MUTE:
        // A kérés az 1-es elrendezésű vezérlőértéket használja.
        TU_VERIFY(p_request->wLength == sizeof(audio_control_cur_1_t));

        mute[channelNum] = ((audio_control_cur_1_t*) pBuff)->bCur;

        TU_LOG2("    Set Mute: %d of channel: %u\r\n", mute[channelNum], channelNum);
//        printf("    Set Mute: %d of channel: %u\r\n", mute[channelNum], channelNum);
        if (usb_audio_device_mutevol_handler)
        {
          usb_audio_device_mutevol_handler((bool)mute[channelNum], (int16_t)volume[channelNum]);
        }

      return true;

      case AUDIO_FU_CTRL_VOLUME:
        // Request uses format layout 2
        TU_VERIFY(p_request->wLength == sizeof(audio_control_cur_2_t));

        volume[channelNum] = ((audio_control_cur_2_t*) pBuff)->bCur;

        TU_LOG2("    Set Volume: %d dB of channel: %u\r\n", volume[channelNum], channelNum);
//        printf("    Set Volume: %d dB of channel: %u\r\n", volume[channelNum], channelNum);
        if (usb_audio_device_mutevol_handler)
        {
          usb_audio_device_mutevol_handler((bool)mute[channelNum], (int16_t)volume[channelNum]);
        }

     return true;

        // Unknown/Unsupported control
      default:
        TU_BREAKPOINT();
      return false;
    }
  }
  return false;    // Yet not implemented
}

/**
 * Végpontra vonatkozó audiólekérdezést kezel; jelenleg nem támogatott.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A gazdagép vezérlőkérése.
 * @return Hamis, mert a végpontlekérdezés nincs megvalósítva.
 */
bool tud_audio_get_req_ep_cb(uint8_t rhport, tusb_control_request_t const * p_request)
{
  (void) rhport;

  // Az UAC2 specifikáció 91. oldala szerinti mezők kiolvasása.
  uint8_t channelNum = TU_U16_LOW(p_request->wValue);
  uint8_t ctrlSel = TU_U16_HIGH(p_request->wValue);
  uint8_t ep = TU_U16_LOW(p_request->wIndex);

  (void) channelNum; (void) ctrlSel; (void) ep;

  //	return tud_control_xfer(rhport, p_request, &tmp, 1);

  return false; 	// Yet not implemented
}

/**
 * Audióinterfész-lekérdezést kezel; jelenleg nem támogatott.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A gazdagép vezérlőkérése.
 * @return Hamis, mert az interfészlekérdezés nincs megvalósítva.
 */
bool tud_audio_get_req_itf_cb(uint8_t rhport, tusb_control_request_t const * p_request)
{
  (void) rhport;

  // Page 91 in UAC2 specification
  uint8_t channelNum = TU_U16_LOW(p_request->wValue);
  uint8_t ctrlSel = TU_U16_HIGH(p_request->wValue);
  uint8_t itf = TU_U16_LOW(p_request->wIndex);

  (void) channelNum; (void) ctrlSel; (void) itf;

  return false; 	// Yet not implemented
}

/**
 * Az audióegység támogatott csatlakozó-, hangerő- és órajeladatait válaszolja meg.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A gazdagép vezérlőkérése.
 * @return Igaz, ha sikerült a választ ütemezni; nem támogatott kérésnél hamis.
 */
bool tud_audio_get_req_entity_cb(uint8_t rhport, tusb_control_request_t const * p_request)
{
  (void) rhport;

  // Page 91 in UAC2 specification
  uint8_t channelNum = TU_U16_LOW(p_request->wValue);
  uint8_t ctrlSel = TU_U16_HIGH(p_request->wValue);
  // uint8_t itf = TU_U16_LOW(p_request->wIndex); 			// Since we have only one audio function implemented, we do not need the itf value
  uint8_t entityID = TU_U16_HIGH(p_request->wIndex);

  // Bemeneti terminál (mikrofonbemenet).
  if (entityID == 1)
  {
    switch (ctrlSel)
    {
      case AUDIO_TE_CTRL_CONNECTOR:;
      // A terminál csatlakozóvezérlése csak az aktuális érték lekérdezését támogatja.

      audio_desc_channel_cluster_t ret;

      // Jelenleg helyettesítő értékeket ad vissza.
      ret.bNrChannels = 1;
      ret.bmChannelConfig = 0;
      ret.iChannelNames = 0;

      TU_LOG2("    Get terminal connector\r\n");

      return tud_audio_buffer_and_schedule_control_xfer(rhport, p_request, (void*)&ret, sizeof(ret));

      // Ismeretlen vagy nem támogatott vezérlőválasztó.
      default: TU_BREAKPOINT(); return false;
    }
  }

  // Szolgáltatásegység.
  if (entityID == 2)
  {
    switch (ctrlSel)
    {
      case AUDIO_FU_CTRL_MUTE:
	// A némítás aktuális értéke egyetlen bájt, ezért közvetlenül továbbítható.
	// A némításhoz nem tartozik külön tartományparaméter.
	TU_LOG2("    Get Mute of channel: %u\r\n", channelNum);
	return tud_control_xfer(rhport, p_request, &mute[channelNum], 1);

      case AUDIO_FU_CTRL_VOLUME:

	switch (p_request->bRequest)
	{
	  case AUDIO_CS_REQ_CUR:
	    TU_LOG2("    Get Volume of channel: %u\r\n", channelNum);
	    return tud_control_xfer(rhport, p_request, &volume[channelNum], sizeof(volume[channelNum]));
	  case AUDIO_CS_REQ_RANGE:
	    TU_LOG2("    Get Volume range of channel: %u\r\n", channelNum);

	    // A hangerőtartomány közvetlen felépítése.
	    audio_control_range_2_n_t(1) ret;

	    ret.wNumSubRanges = 1;
	    ret.subrange[0].bMin = -VOLUME_CTRL_50_DB;  // -50 dB
	    ret.subrange[0].bMax = VOLUME_CTRL_0_DB;    // +0 dB
	    ret.subrange[0].bRes = 256;                 // 256 steps

	    return tud_audio_buffer_and_schedule_control_xfer(rhport, p_request, (void*)&ret, sizeof(ret));

	    // Unknown/Unsupported control
	  default: TU_BREAKPOINT(); return false;
	}

	// Unknown/Unsupported control
	  default: TU_BREAKPOINT(); return false;
    }
  }

  // Órajel-forrásegység.
  if (entityID == 4)
  {
    switch (ctrlSel)
    {
      case AUDIO_CS_CTRL_SAM_FREQ:

	// Az órajel-forrás vezérlésénél a csatornaszám mindig nulla.

	switch (p_request->bRequest)
	{
	  case AUDIO_CS_REQ_CUR:
	    TU_LOG2("    Get Sample Freq.\r\n");
	    return tud_control_xfer(rhport, p_request, &sampFreq, sizeof(sampFreq));
	  case AUDIO_CS_REQ_RANGE:
	    TU_LOG2("    Get Sample Freq. range\r\n");
	    return tud_control_xfer(rhport, p_request, &sampleFreqRng, sizeof(sampleFreqRng));

	    // Unknown/Unsupported control
	  default: TU_BREAKPOINT(); return false;
	}

	  case AUDIO_CS_CTRL_CLK_VALID:
	    // Ehhez a kéréshez csak az aktuális érték attribútuma tartozik.
	    TU_LOG2("    Get Sample Freq. valid\r\n");
	    return tud_control_xfer(rhport, p_request, &clkValid, sizeof(clkValid));

	    // Unknown/Unsupported control
	  default: TU_BREAKPOINT(); return false;
    }
  }

  TU_LOG2("  Unsupported entity: %d\r\n", entityID);
  return false; 	// A kért audióegység-vezérlés nincs megvalósítva.
}

/**
 * A TinyUSB 0.19 átviteli eseménye után előkészíti a következő hangcsomagot.
 * A függvény megszakítási környezetben fut.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param n_bytes_sent Az előző csomag elküldött bájtjainak száma.
 * @param func_id Az audiófunkció azonosítója.
 * @param ep_in A bemeneti végpont címe.
 * @param cur_alt_setting Az aktuális alternatív interfészbeállítás.
 * @return Igaz, ha az esemény feldolgozása sikeres.
 */
bool tud_audio_tx_done_isr(uint8_t rhport, uint16_t n_bytes_sent, uint8_t func_id,
                           uint8_t ep_in, uint8_t cur_alt_setting)
{
  (void) rhport;
  (void) n_bytes_sent;
  (void) func_id;
  (void) ep_in;
  (void) cur_alt_setting;

  if (usb_audio_device_tx_ready_handler)
  {
    usb_audio_device_tx_ready_handler();
  }

  return true;
}

/**
 * Tudomásul veszi az audióinterfész végpontjának bezárását.
 * @param rhport Az USB-vezérlő azonosítója.
 * @param p_request A bezárást kiváltó interfészbeállítási kérés.
 * @return Mindig igaz; nincs külön lezárási feladat.
 */
bool tud_audio_set_itf_close_EP_cb(uint8_t rhport, tusb_control_request_t const * p_request)
{
  (void) rhport;
  (void) p_request;

  return true;
}
