/* EA2OY fork - USB keyboard to user interface. GPLv3.
 *
 *   F1..F5        the five keys under the display; with Shift, held. They transmit exactly where those do
 *   Esc           stops a transmission; if there is none, discards the typed line or leaves the screen
 *   arrows        main screen: up and down tune, left and right change the step. Other screens: up and down
 *                 choose (ENC2), left and right change (ENC3). Shift + up and down: the big knob
 *   PgUp PgDn     band
 *   Ctrl+F, or a digit in a phone mode      type the frequency
 *   text          CW, RTTY, PSK: a line that goes on air with Enter, and only then
 *
 * The JTTY screen and the text editors take the whole keyboard. Nothing that can transmit repeats itself
 * while a key is held down. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "ui_v2_kbd.h"
#include "screen.h"
#include "menu_v2.h"
#include "morse_app.h"
#include "screen_ftx.h"
#include "screen_jtty.h"
#include "screen_contest.h"
#include "screen_voice.h"
#include "sstv_tx_screen.h"
#include "station_id.h"
#include "text_edit.h"
#include "text_tx.h"
#include "screen_texts.h"
#include "tools_screens.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_digi_buffer.h"
#include "uhsdr_keypad.h"
#include "voice_tx.h"
#include <string.h>

#define LINE_MAX_CH 60u

extern volatile int32_t g_enc_inject[];      /* ui_rotary.c */
void UiDriver_InjectKey(uint8_t id, uint8_t hold);

static char    s_line[LINE_MAX_CH + 1u];
static uint8_t s_line_mode, s_line_digi;     /* the line belongs to the mode it was typed in */

static void check_line(void)
{
    if (s_line[0] && (!TextTx_Mode() || ts.dmod_mode != s_line_mode || ts.digital_mode != s_line_digi)) { s_line[0] = '\0'; }
}

const char* UiV2Kbd_Line(void) { check_line(); return s_line[0] ? s_line : NULL; }

/* kHz with decimals, or MHz if below 100: 7074, 14074.5, 7.074 */
static uint32_t parse_freq(const char* s)
{
    uint64_t v = 0u;
    uint32_t scale = 0u;                     /* 0 before the point, then 10, 100... */
    int digits = 0;
    for (; *s; s++) {
        if (*s == '.' && !scale) { scale = 1u; continue; }
        if (*s < '0' || *s > '9' || ++digits > 9) { return 0u; }
        v = v * 10u + (uint64_t)(*s - '0');
        if (scale) { scale *= 10u; }
    }
    if (!digits) { return 0u; }
    if (!scale) { scale = 1u; }
    const uint32_t unit = v < 100ull * scale ? 1000000u : 1000u;
    return (uint32_t)(v * unit / scale);
}

static bool freq_done(const char* s)
{
    UiV2Radio_Snapshot r;
    const uint32_t f = parse_freq(s);
    UiV2Radio_GetSnapshot(&r);
    if (f < 100000u || f > 450000000u || r.freq_lock || r.tx_active || r.tune_active) { return false; }
    UiV2Radio_SetFreqHz(f);
    return true;
}

static void ask_freq(const usbkbd_key_t* first)
{
    if (UiV2Radio_IsTx()) { return; }
    TextEdit_Open("FRECUENCIA (kHz, O MHz SI ES MENOR DE 100)", "", 10, false, freq_done, Screen_Current());
    if (first) { (void)TextEdit_OnUsbKey(first); }
}

static void send_line(void)
{
    size_t n = strlen(s_line);
    if (!n) { return; }
    if (UiV2Radio_IsTx() || VoiceTx_Busy()) { UiV2_Toast("ESPERA: TRANSMITIENDO"); return; }
    if (!Station_CallValid(UiV2_GetCallsign())) { UiV2_OpenCallGridEditor(false, Screen_Current()); return; }
    if (ts.dmod_mode == DEMOD_CW && s_line[n - 1u] != ' ') { s_line[n] = ' '; s_line[n + 1u] = '\0'; }
    const char* e = TextTx_Send(s_line);
    if (e) { UiV2_Toast(e); return; }
    s_line[0] = '\0';
}

static void main_text(const usbkbd_key_t* k)
{
    size_t n = strlen(s_line);
    if (!TextTx_Mode()) {
        if (!k->repeat && k->ch >= '0' && k->ch <= '9') { ask_freq(k); }
        return;
    }
    if (k->usage == UK_BACKSPACE) { if (n) { s_line[n - 1u] = '\0'; } return; }
    if (k->usage == UK_ENTER || k->usage == UK_KP_ENTER) { if (!k->repeat) { send_line(); } return; }
    if (k->ch < ' ' || k->ch > '~' || n >= LINE_MAX_CH - 1u) { return; }        /* one place is for the final blank */
    if (!n) { s_line_mode = ts.dmod_mode; s_line_digi = ts.digital_mode; }
    s_line[n] = k->ch;
    s_line[n + 1u] = '\0';
}

/* These screens key the radio themselves and their key SALIR ends it in the right order */
static bool keys_itself(const Screen* cs)
{
    return cs == &FtxScreen || cs == &Jtty_Screen || cs == &Contest_Screen || cs == &Texts_Screen || cs == &Voice_Screen || cs == &SstvTx_Screen
        || cs == &WsprBeacon_Screen || cs == &SwrAnalyzerScreen || cs == &PropScannerScreen;
}

/* Esc. False if nothing was being sent, or if the screen has to end it with its own key */
static bool stop_tx(const Screen* cs)
{
    if (VoiceTx_Busy()) { VoiceTx_Stop(); return true; }
    if (keys_itself(cs)) { return false; }
    if (UiV2_StopOwnTx()) { return true; }
    if (ts.tune) { UiV2Radio_ToggleTune(); return true; }
    if (!UiV2Radio_IsTx()) { return false; }
    DigiModes_TxBufferReset();                /* takes away the mark that ends the text too: the stop has to be explicit */
    UiV2Radio_TxStop();
    return true;
}

void UiV2Kbd_OnKey(const usbkbd_key_t* k)
{
    static const uint8_t fkeys[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
    if (!UiV2_IsActive()) { return; }
    UiV2_OperatorHere();
    check_line();
    const Screen* cs = Screen_Current();
    const bool on_main = UiV2_OnMainScreen();

    if (VoiceTx_Repeating()) {               /* as with the keys of the radio: any key ends it and does nothing else */
        VoiceTx_Stop();
        UiV2_Toast("REPETICION PARADA");
        return;
    }
    if (k->usage == UK_ESC) {
        if (k->repeat) { return; }
        if (stop_tx(cs)) { return; }
        if (UiV2_OnUsbKeyEditor(k) || TextEdit_OnUsbKey(k)) { return; }
        if (cs == &Jtty_Screen && JttyScreen_OnUsbKey(k->usage, '\0')) { return; }
        if (on_main) { s_line[0] = '\0'; }
        else { UiDriver_InjectKey(BUTTON_F5_PRESSED, 0u); }
        return;
    }
    if (k->usage >= UK_F1 && k->usage <= UK_F5) {
        if (!k->repeat) { UiDriver_InjectKey(fkeys[k->usage - UK_F1], k->shift ? 1u : 0u); }
        return;
    }
    if (k->usage == UK_PGUP || k->usage == UK_PGDN) {
        if (!k->repeat) { UiDriver_InjectKey(k->usage == UK_PGUP ? BUTTON_BNDP_PRESSED : BUTTON_BNDM_PRESSED, 0u); }
        return;
    }
    if (UiV2_OnUsbKeyEditor(k) || TextEdit_OnUsbKey(k)) { return; }

    int d = k->usage == UK_UP || k->usage == UK_RIGHT ? 1 : k->usage == UK_DOWN || k->usage == UK_LEFT ? -1 : 0;
    if (d) {
        const bool updown = k->usage == UK_UP || k->usage == UK_DOWN;
        if (updown && (on_main || k->shift)) { g_enc_inject[UIV2_ENCFREQ] += d; }
        else if (on_main) { if (!k->repeat) { UiDriver_InjectKey(d > 0 ? BUTTON_STEPP_PRESSED : BUTTON_STEPM_PRESSED, 0u); } }
        else if (updown) { Screen_OnEnc(cs == &FtxScreen ? UIV2_ENCFREQ : UIV2_ENC2, -d); }     /* lists grow downwards */
        else { Screen_OnEnc(UIV2_ENC3, d); }
        return;
    }
    if (k->ctrl || k->alt) {
        if (k->ctrl && k->usage == 0x09u && on_main && !k->repeat) { ask_freq(NULL); }
        return;
    }
    if (k->repeat && (k->usage == UK_ENTER || k->usage == UK_KP_ENTER)) { return; }
    if (MorseApp_OnUsbKey(k->usage, k->ch) || JttyScreen_OnUsbKey(k->usage, k->ch)) { return; }
    if (on_main) { main_text(k); }
}
