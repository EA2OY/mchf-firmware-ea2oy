/* EA2OY fork - TEXTOS screen. GPLv3.
 *   F1 sends the selected text (on air, stops)   F2 callsign of the other station   F3 writes TEXTO 1 to 3, the macros of the
 *   keyer   F4 next contest number   F5 leaves; on air, stops.   ENC2 and ENC3 select, the big knob tunes. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "radio_management.h"
#include "uhsdr_digi_buffer.h"
#include "ui_configuration.h"
#include "config_storage.h"
#include "screen_texts.h"
#include "contest.h"
#include "msgs.h"
#include "text_tx.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "menu_v2.h"
#include "station_id.h"
#include "text_edit.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

#define ROW_Y 21
#define ROW_H 17

static struct {
    int      row;
    bool     dirty, dirty_body;
    uint32_t freq, ms;
    uint8_t  tx, mode, digi;
    char     msg[44];
} S;

static void say(const char* m) { snprintf(S.msg, sizeof S.msg, "%s", m); S.dirty_body = true; }

static void tx_draw_body(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[MSG_OUT + 1];
    const uint32_t f = df.tune_new;
    snprintf(b, sizeof b, "%lu.%03lu.%02lu", (unsigned long)(f / 1000000u), (unsigned long)(f / 1000u % 1000u), (unsigned long)(f / 10u % 100u));
    Gfx_TextFixedField(80, 2, 90, b, &Gfx_Font12, t->accent, t->panel, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(176, 3, 100, ts.dmod_mode == DEMOD_CW ? "CW" : is_demod_rtty() ? "RTTY" : is_demod_psk() ? "PSK" : "PON CW/RTTY/PSK", &Gfx_Font10,
                       TextTx_Mode() ? t->text : t->warn, t->panel, GFX_ALIGN_LEFT);
    Widget_PillState(GFX_SCR_W - 38, 2, 14, S.tx ? " TX " : " RX ", &Gfx_Font10, S.tx ? WPILL_ALERT : WPILL_OK, t->panel);
    for (int i = 0; i < MSG_COUNT; i++) {
        const bool sel = i == S.row;
        const uint16_t bg = sel ? t->accent : (i & 1) ? t->panel : t->bg, fg = sel ? t->on_accent : t->text;
        const int y = ROW_Y + i * ROW_H;
        Gfx_Fill(0, y, GFX_SCR_W, ROW_H, bg);
        Gfx_TextFixedField(4, y + 3, 58, Msg_Name(i), &Gfx_Font10, sel ? fg : t->text_dim, bg, GFX_ALIGN_LEFT);
        (void)Msg_Expand(Msg_Text(i), b, sizeof b, ts.dmod_mode == DEMOD_CW, NULL);
        Gfx_TextFixedField(66, y + 3, 250, b[0] ? b : "(vacio: tocalo dos veces para escribirlo)", &Gfx_Font10, b[0] || sel ? fg : t->text_dim, bg, GFX_ALIGN_LEFT);
    }
    snprintf(b, sizeof b, "Su indicativo: %s", Msg_His()[0] ? Msg_His() : "---");
    Gfx_TextFixedField(4, 178, 310, b, &Gfx_Font12, Msg_His()[0] ? t->ok : t->text_dim, t->bg, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(4, 199, 312, S.msg, &Gfx_Font10, t->warn, t->bg, GFX_ALIGN_LEFT);
    const char* sk[WIDGET_SOFTKEY_COUNT] = { S.tx ? "PARAR" : "ENVIAR", "SU INDIC.", "ESCRIBIR", "NUM +1", S.tx ? "PARAR" : "SALIR" };
    Widget_SoftKeys(sk, S.tx ? 1u : 0u, &Gfx_Font10);
    S.dirty_body = false;
}

static void tx_draw(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, "TEXTOS", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
    S.dirty = false;
    tx_draw_body();
}

static void stop_tx(void)
{
    DigiModes_TxBufferReset();                /* takes away the mark that ends the text too: the stop has to be explicit */
    if (UiV2Radio_IsTx()) { UiV2Radio_TxStop(); }
}

static void tx_enter(void) { S.dirty = true; S.msg[0] = '\0'; S.tx = UiV2Radio_IsTx(); }
static void tx_exit(void)  { if (UiV2Radio_IsTx()) { stop_tx(); } }

static void tx_update(void)
{
    const uint32_t now = UiV2Radio_NowMs();
    if ((uint32_t)(now - S.ms) >= 200u) {
        S.ms = now;
        const uint8_t tx = UiV2Radio_IsTx();
        if (tx != S.tx || df.tune_new != S.freq || ts.dmod_mode != S.mode || ts.digital_mode != S.digi) { S.dirty_body = true; }
        S.tx = tx; S.freq = df.tune_new; S.mode = ts.dmod_mode; S.digi = ts.digital_mode;
    }
    if (S.dirty) { tx_draw(); } else if (S.dirty_body) { tx_draw_body(); }
}

static bool his_done(const char* s)
{
    if (s[0] && !Station_CallValid(s)) { return false; }
    Msg_SetHis(s);
    return true;
}

static void ask_his(void) { TextEdit_Open("INDICATIVO DE LA OTRA ESTACION", Msg_His(), MSG_HIS_LEN, true, his_done, &Texts_Screen); }

static bool text_done(const char* s)
{
    volatile uint8_t* m = ts.keyer_mode.macro[S.row - MSG_FIXED];
    for (uint32_t i = 0; i < KEYER_MACRO_LEN; i++) { m[i] = *s ? (uint8_t)*s++ : 0u; }
    (void)ConfigStorage_CopyArray2Serial(EEPROM_KEYER_MEMORY_ADDRESS, (const uint8_t*)ts.keyer_mode.macro, sizeof ts.keyer_mode.macro);
    return true;
}

static void send(void)
{
    char b[MSG_OUT + 1];
    uint8_t next = 0u;
    if (!Station_CallValid(UiV2_GetCallsign())) { UiV2_OpenCallGridEditor(false, &Texts_Screen); return; }
    if (!Msg_Text(S.row)[0]) { say("Ese texto esta vacio: F3 para escribirlo"); return; }
    if (!Msg_His()[0] && strchr(Msg_Text(S.row), '!')) { ask_his(); return; }
    const char* e = Msg_Expand(Msg_Text(S.row), b, sizeof b - 1u, ts.dmod_mode == DEMOD_CW, &next);
    if (!e) {
        if (ts.dmod_mode == DEMOD_CW) { strcat(b, " "); }       /* the last letter needs its gap */
        e = TextTx_Send(b);
    }
    say(e ? e : "");
    if (!e && next) { Contest_Advance(); }
}

static bool tx_key(uint8_t key, bool hold)
{
    (void)hold;
    const bool tx = UiV2Radio_IsTx() != 0u;
    switch (key) {
    case BUTTON_F1_PRESSED: if (tx) { stop_tx(); } else { send(); } return true;
    case BUTTON_F2_PRESSED: if (!tx) { ask_his(); } return true;
    case BUTTON_F3_PRESSED:
        if (tx) { return true; }
        if (S.row < MSG_FIXED) { say("Los tuyos son TEXTO 1, 2 y 3: elige uno"); return true; }
        /* one recorded with the paddle may be longer than the editor: then it starts empty */
        TextEdit_Open(Msg_Name(S.row), strlen(Msg_Text(S.row)) <= TEXT_EDIT_MAX ? Msg_Text(S.row) : "", TEXT_EDIT_MAX, false, text_done, &Texts_Screen);
        return true;
    case BUTTON_F4_PRESSED: { char b[32]; Contest_Advance(); snprintf(b, sizeof b, "Numero que se envia: %03u", (unsigned)Contest_Get()->serial); say(b); return true; }
    case BUTTON_F5_PRESSED: if (tx) { stop_tx(); } else { UiV2_ReturnToMain(); } return true;
    default: return false;
    }
}

static void tx_enc(uint8_t enc, int delta)
{
    if (enc == UIV2_ENCFREQ) {
        UiV2Radio_Snapshot s;
        UiV2Radio_GetSnapshot(&s);
        if (s.freq_lock || UiV2Radio_IsTx()) { return; }
        const int64_t f = (int64_t)s.freq_hz + (int64_t)delta * (int64_t)(s.tuning_step_hz ? s.tuning_step_hz : 10u);
        if (f > 1000000 && f < 32000000) { UiV2Radio_SetFreqHz((uint32_t)f); }
        return;
    }
    S.row = ((S.row + (delta > 0 ? 1 : -1)) + MSG_COUNT) % MSG_COUNT;
    S.dirty_body = true;
}

static bool tx_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    if (y >= WIDGET_SOFTKEY_Y) {
        const int i = (x - 1) / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < WIDGET_SOFTKEY_COUNT && tx_key(kmap[i], hold);
    }
    if (y >= ROW_Y && y < ROW_Y + MSG_COUNT * ROW_H) {                          /* only F1 transmits; a second touch on one of yours edits it */
        const int r = (y - ROW_Y) / ROW_H;
        if (r == S.row && r >= MSG_FIXED) { return tx_key(BUTTON_F3_PRESSED, false); }
        S.row = r; S.dirty_body = true;
        return true;
    }
    if (y < 19) {
        if (UiV2Radio_IsTx()) { stop_tx(); }
        else if (x >= 76 && x < 172) { UiV2_BandNext(); }
        else if (x >= 172 && x < 280) { UiV2Radio_NextDemodMode(0u); }
        return true;
    }
    if (y >= 174 && y < 196) { return tx_key(BUTTON_F2_PRESSED, hold); }
    return false;
}

const Screen Texts_Screen = {
    .name = "TEXTOS", .enter = tx_enter, .exit = tx_exit, .draw_full = tx_draw, .update = tx_update, .on_key = tx_key, .on_enc = tx_enc
};

void TextsScreen_RegisterTouch(void) { Screen_SetTouchHandler(&Texts_Screen, tx_touch); }
