/* EA2OY fork - sends one line of text. GPLv3. See text_tx.h. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "radio_management.h"
#include "uhsdr_digi_buffer.h"
#include "text_tx.h"
#include "ui_v2_radio.h"

bool TextTx_Mode(void) { return ts.dmod_mode == DEMOD_CW || is_demod_rtty() || is_demod_psk(); }

const char* TextTx_Send(const char* s)
{
    const bool cw = ts.dmod_mode == DEMOD_CW;
    if (!TextTx_Mode()) { return "Modo sin texto"; }
    if (cw && ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT) { return "Manipulador en modo recto: no envia textos"; }
    if (!cw && !UiV2Radio_IsTxAllowed(RadioManagement_GetTXDialFrequency())) { return "TX no permitida aqui"; }
    if (cw && RadioManagement_IsTxDisabled()) { return "TX desactivada"; }
    DigiModes_TxBufferReset();
    for (; *s; s++) { (void)DigiModes_TxBufferPutChar((uint8_t)*s, UI); }
    if (!cw) { (void)DigiModes_TxBufferPutChar(0x04, UI); }     /* back to RX when the text has gone out */
    RadioManagement_Request_TxOn();
    return NULL;
}
