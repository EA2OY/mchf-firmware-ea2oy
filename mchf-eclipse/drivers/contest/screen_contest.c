/* EA2OY fork - CONCURSO screen. GPLv3.
 *
 *   Phone:            F1 F2 F3 play VOZ1.WAV VOZ2.WAV VOZ3.WAV from the USB stick; held, they repeat it
 *   CW, RTTY, PSK:    F1 CQ, F2 exchange, F3 TU (and next number)
 *   F4 next number (held: text of the exchange)      F5 leaves; on air, stops
 *   ENC2 selects a setting, ENC3 changes it, the big knob tunes the radio.
 *
 * A message only repeats if its key is held, and any key, the PTT or the dial ends it (see voice_tx.c). */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "radio_management.h"
#include "uhsdr_digi_buffer.h"
#include "screen_contest.h"
#include "contest.h"
#include "text_tx.h"
#include "voice_tx.h"
#include "screen_voice.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "log_fs.h"
#include "menu_v2.h"
#include "station_id.h"
#include "text_edit.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

enum { ROW_NUM = 0, ROW_KIND, ROW_TEXT, ROW_CUT, ROW_VOICE, ROW_COUNT };
#define ROW_Y 52
#define ROW_H 20
enum { K_VOICE = 0, K_TEXT, K_NONE };

static struct {
    int      row;
    bool     dirty, dirty_body;
    uint32_t freq, ms;
    uint8_t  kind, tx, usb;
    bool     voice;
    char     msg[40];
} S;

static uint8_t mode_kind(void)
{
    if (TextTx_Mode()) { return K_TEXT; }
    return (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB || ts.dmod_mode == DEMOD_AM || ts.dmod_mode == DEMOD_FM) ? K_VOICE : K_NONE;
}

static void say(const char* m) { snprintf(S.msg, sizeof(S.msg), "%s", m); S.dirty_body = true; }

static void cs_draw_body(void)
{
    const GfxTheme* t = Gfx_Theme();
    const contest_t* c = Contest_Get();
    char b[48], ex[CONTEST_TEXT_LEN + 1];
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);

    snprintf(b, sizeof(b), "%lu.%03lu.%02lu", (unsigned long)(s.freq_hz / 1000000u),
             (unsigned long)((s.freq_hz / 1000u) % 1000u), (unsigned long)((s.freq_hz / 10u) % 100u));
    Gfx_TextFixedField(110, 2, 110, b, &Gfx_Font12, t->accent, t->panel, GFX_ALIGN_LEFT);
    Widget_PillState(GFX_SCR_W - 38, 2, 14, S.tx ? " TX " : " RX ", &Gfx_Font10, S.tx ? WPILL_ALERT : WPILL_OK, t->panel);

    Contest_Exchange(ex, ts.dmod_mode == DEMOD_CW);
    Gfx_TextFixedField(14, 30, 90, "Se envia:", &Gfx_Font12, t->text_dim, t->panel, GFX_ALIGN_LEFT);
    snprintf(b, sizeof(b), "%s %s", ts.dmod_mode == DEMOD_CW ? "5NN" : S.kind == K_VOICE ? "59" : "599", ex);
    Gfx_TextFixedField(108, 27, 190, b, &Gfx_Font16, t->ok, t->panel, GFX_ALIGN_LEFT);

    static const char* const name[ROW_COUNT] = { "Numero", "Intercambio", "Texto fijo", "Cifras cortas en CW", "Mensajes de voz" };
    for (int i = 0; i < ROW_COUNT; i++) {
        const uint16_t bg = i == S.row ? t->accent : t->panel_alt, fg = i == S.row ? t->on_accent : t->text;
        const int y = ROW_Y + i * ROW_H;
        Gfx_Fill(10, y, 300, ROW_H - 2, bg);
        switch (i) {
        case ROW_NUM:  snprintf(b, sizeof(b), "-  %03u  +", (unsigned)c->serial); break;
        case ROW_KIND: snprintf(b, sizeof(b), "%s", c->use_text ? "TEXTO FIJO" : "NUMERO"); break;
        case ROW_TEXT: snprintf(b, sizeof(b), "%s", c->text[0] ? c->text : "(toca para escribir)"); break;
        case ROW_CUT:  snprintf(b, sizeof(b), "%s", c->cut ? "SI (T y N)" : "NO"); break;
        default:       snprintf(b, sizeof(b), "GRABAR / AJUSTES"); break;
        }
        Gfx_TextFixedField(18, y + 2, 150, name[i], &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
        Gfx_TextFixedField(172, y + 1, 130, b, &Gfx_Font12, fg, bg, GFX_ALIGN_RIGHT);
    }
    if (S.kind == K_VOICE) {
        if (VoiceTx_Active())       { snprintf(b, sizeof(b), "Transmitiendo voz: %u%%%s", (unsigned)VoiceTx_Percent(), VoiceTx_Repeating() ? "  (se repite)" : ""); }
        else if (VoiceTx_Repeating()) { snprintf(b, sizeof(b), "Repite en %u s. Cualquier tecla lo para", (unsigned)((VoiceTx_PauseMs() + 999u) / 1000u)); }
        else                        { snprintf(b, sizeof(b), "%s", S.usb ? "F1-F3 transmite. Mantener: repite" : "Sin USB: no hay mensajes de voz"); }
    } else {
        snprintf(b, sizeof(b), "%s", S.kind == K_TEXT ? "F1 CQ  F2 intercambio  F3 TU y siguiente" : "Pon SSB, CW, RTTY o PSK para transmitir");
    }
    Gfx_TextFixedField(14, 156, 292, b, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(14, 174, 292, S.msg, &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_LEFT);

    const bool stop = S.tx || VoiceTx_Repeating();
    const char* voice[WIDGET_SOFTKEY_COUNT] = { "VOZ 1", "VOZ 2", "VOZ 3", "NUM +1", stop ? "PARAR" : "SALIR" };
    const char* text[WIDGET_SOFTKEY_COUNT]  = { "CQ", "INTERC.", "TU", "NUM +1", S.tx ? "PARAR" : "SALIR" };
    Widget_SoftKeys(S.kind == K_TEXT ? text : voice, stop ? (1u << 4) : 0u, &Gfx_Font10);
    S.dirty_body = false;
}

static void cs_draw(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, "CONCURSO", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
    Gfx_RRectAA(4, 23, 312, 172, 5, t->panel, t->bg);
    S.dirty = false;
    cs_draw_body();
}

static void cs_enter(void)
{
    S.dirty = true;
    S.msg[0] = '\0';
    S.kind = mode_kind();
    S.tx = UiV2Radio_IsTx();
    S.usb = (uint8_t)LogFs_IsMounted();
}

static void stop_tx(void)
{
    if (VoiceTx_Busy()) { VoiceTx_Stop(); return; }
    DigiModes_TxBufferReset();
    if (UiV2Radio_IsTx()) { UiV2Radio_TxStop(); }
}

static void cs_exit(void) { if (UiV2Radio_IsTx() || VoiceTx_Busy()) { stop_tx(); } }

static void cs_update(void)
{
    const uint32_t now = UiV2Radio_NowMs();
    if ((uint32_t)(now - S.ms) >= 200u) {
        S.ms = now;
        const uint8_t k = mode_kind(), tx = UiV2Radio_IsTx(), usb = (uint8_t)LogFs_IsMounted();
        if (k != S.kind || tx != S.tx || usb != S.usb || df.tune_new != S.freq || VoiceTx_Busy() || S.voice) { S.dirty_body = true; }
        S.voice = VoiceTx_Busy();
        S.kind = k; S.tx = tx; S.usb = usb; S.freq = df.tune_new;
        const voice_err_t e = VoiceTx_LastError();
        if (e != VT_OK) { say(VoiceTx_ErrText(e)); }
    }
    if (S.dirty) { cs_draw(); } else if (S.dirty_body) { cs_draw_body(); }
}

static bool send_text(const char* s)
{
    const char* e = TextTx_Send(s);
    say(e ? e : "");
    return e == NULL;
}

static void send_message(int n)
{
    const char* me = UiV2_GetCallsign();
    char x[CONTEST_TEXT_LEN + 1], b[64];
    const bool cw = ts.dmod_mode == DEMOD_CW;
    if (!Station_CallValid(me)) { UiV2_OpenCallGridEditor(false, &Contest_Screen); return; }
    Contest_Exchange(x, cw);
    switch (n) {
    case 1:  snprintf(b, sizeof(b), "CQ TEST %s %s TEST ", me, me); break;
    case 2:  snprintf(b, sizeof(b), cw ? "5NN %s " : "599 %s %s ", x, x); break;
    default: snprintf(b, sizeof(b), "TU %s TEST ", me); break;
    }
    if (send_text(b) && n == 3) { Contest_Advance(); }
}

static bool text_done(const char* s)
{
    if (!Contest_SetText(s)) { return false; }
    Contest_SetUseText(s[0] != '\0');
    return true;
}

static bool cs_key(uint8_t key, bool hold)
{
    if (key == BUTTON_F5_PRESSED) {
        if (UiV2Radio_IsTx() || VoiceTx_Busy()) { stop_tx(); } else { UiV2_ReturnToMain(); }
        return true;
    }
    const int n = key == BUTTON_F1_PRESSED ? 1 : key == BUTTON_F2_PRESSED ? 2 : key == BUTTON_F3_PRESSED ? 3 : 0;
    if (key == BUTTON_F4_PRESSED) {
        if (!hold) { Contest_Advance(); S.dirty_body = true; }
        else if (!UiV2Radio_IsTx()) { TextEdit_Open("TEXTO DEL INTERCAMBIO", Contest_Get()->text, CONTEST_TEXT_LEN, true, text_done, &Contest_Screen); }
        return true;
    }
    if (!n) { return false; }
    S.kind = mode_kind();
    if (S.kind == K_VOICE) {
        const voice_err_t e = hold ? VoiceTx_Repeat(n) : VoiceTx_Play(n);
        say(VoiceTx_ErrText(e));
    } else if (S.kind == K_TEXT && !UiV2Radio_IsTx()) {
        send_message(n);
    }
    return true;
}

static void cs_enc(uint8_t enc, int delta)
{
    if (enc == UIV2_ENCFREQ) {
        if (UiV2Radio_IsTx() || VoiceTx_Active()) { return; }
        UiV2Radio_Snapshot s;
        UiV2Radio_GetSnapshot(&s);
        if (s.freq_lock) { return; }
        const int32_t step = (int32_t)(s.tuning_step_hz ? s.tuning_step_hz : 10u);
        const int64_t f = (int64_t)s.freq_hz + (int64_t)delta * step;
        if (f > 1000000 && f < 32000000) { UiV2Radio_SetFreqHz((uint32_t)f); }
        return;
    }
    if (enc == UIV2_ENC2) {
        S.row = ((S.row + (delta > 0 ? 1 : -1)) + ROW_COUNT) % ROW_COUNT;
    } else {
        const contest_t* c = Contest_Get();
        switch (S.row) {
        case ROW_NUM:  Contest_SetSerial((int)c->serial + delta); break;
        case ROW_KIND: Contest_SetUseText(!c->use_text); if (!c->text[0]) { say("Escribe antes el texto (mantener F4)"); } break;
        case ROW_CUT:  Contest_SetCut(!c->cut); break;
        case ROW_VOICE: if (!UiV2Radio_IsTx()) { VoiceScreen_Open(&Contest_Screen); } return;
        default:       say("Mantener F4 para escribir el texto"); break;
        }
    }
    S.dirty_body = true;
}

static bool cs_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    if (y >= WIDGET_SOFTKEY_Y) {
        const int i = (x - 1) / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < WIDGET_SOFTKEY_COUNT && cs_key(kmap[i], hold);
    }
    if (y < 19) {                                                 /* the frequency: next band; TX: stop */
        if (S.tx || VoiceTx_Busy()) { stop_tx(); } else if (x >= 104 && x < 224) { UiV2_BandNext(); }
        return true;
    }
    if (y >= 23 && y < ROW_Y) { return cs_key(BUTTON_F4_PRESSED, true); }      /* what is sent: write it */
    if (y >= ROW_Y && y < ROW_Y + ROW_COUNT * ROW_H) {
        const int r = (y - ROW_Y) / ROW_H;
        S.row = r;                                                /* one touch does it; the number: right half +, left half - */
        S.dirty_body = true;
        if (r == ROW_TEXT) { return cs_key(BUTTON_F4_PRESSED, true); }
        cs_enc(UIV2_ENC3, r == ROW_NUM && x < 160 ? -1 : 1);
        return true;
    }
    return false;
}

const Screen Contest_Screen = {
    .name = "CONCURSO", .enter = cs_enter, .exit = cs_exit, .draw_full = cs_draw, .update = cs_update, .on_key = cs_key, .on_enc = cs_enc
};

void ContestScreen_RegisterTouch(void) { Screen_SetTouchHandler(&Contest_Screen, cs_touch); }
