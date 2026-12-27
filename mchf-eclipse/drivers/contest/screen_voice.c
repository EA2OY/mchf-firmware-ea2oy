/* EA2OY fork - MENSAJES DE VOZ screen. GPLv3.
 *
 *   F1 records the selected message / ends the recording     F2 listens to it in the loudspeaker
 *   F3 throws the recording in progress away                 F4 held: deletes the file
 *   F5 leaves. ENC2 selects a row, ENC3 changes a setting (the microphone gain also while recording).
 *
 * Nothing here keys the radio, and the PTT is locked while recording. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "screen_voice.h"
#include "contest.h"
#include "voice_rec.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "log_fs.h"
#include "menu_v2.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

enum { ROW_PAUSE = VOICE_FILES, ROW_LEVEL, ROW_GAIN, ROW_COUNT };
#define ROW_Y 24
#define ROW_H 19
#define BAR_Y 142

static struct {
    int           row, sel;             /* row: cursor; sel: message the keys act on */
    int           secs[VOICE_FILES];
    bool          dirty, dirty_body, usb, rec, play;
    uint8_t       pk, clip;             /* level shown; clip: updates left with the warning on */
    uint32_t      ms;
    char          msg[40];
    const Screen* ret;
} S;

static void say(const char* m) { snprintf(S.msg, sizeof(S.msg), "%s", m); S.dirty_body = true; }

static void read_files(void)
{
    for (int i = 0; i < VOICE_FILES; i++) { S.secs[i] = VoiceTx_Seconds(i + 1); }
    S.dirty_body = true;
}

static void draw_bar(void)
{
    const GfxTheme* t = Gfx_Theme();
    const int w = S.rec ? S.pk * 2 : S.play ? VoiceTx_Percent() * 2 : 0;
    const uint16_t c = !S.rec ? t->accent : S.clip ? t->alert : S.pk >= 90u ? t->warn : t->ok;
    char b[24];
    Gfx_Fill(14, BAR_Y, w, 12, c);
    Gfx_Fill(14 + w, BAR_Y, 200 - w, 12, t->panel_alt);
    const uint32_t ds = VoiceRec_Ms() / 100u;
    if (S.rec) { snprintf(b, sizeof(b), "%lu.%lu s", (unsigned long)(ds / 10u), (unsigned long)(ds % 10u)); }
    else       { snprintf(b, sizeof(b), "%s", S.play ? "ESCUCHA" : ""); }
    Gfx_TextFixedField(222, BAR_Y - 1, 84, b, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_RIGHT);
    if (S.rec) {
        Gfx_TextFixedField(14, BAR_Y + 17, 292, S.clip ? "SATURA: baja la ganancia" : "Habla sin pulsar el PTT, sin llegar al final", &Gfx_Font10,
                           S.clip ? t->alert : t->text_dim, t->panel, GFX_ALIGN_LEFT);
    }
}

static void vs_draw_body(void)
{
    const GfxTheme* t = Gfx_Theme();
    const contest_t* c = Contest_Get();
    char a[24], b[24];
    Widget_PillState(GFX_SCR_W - 44, 2, 14, S.rec ? " REC " : "  RX  ", &Gfx_Font10, S.rec ? WPILL_ALERT : WPILL_OK, t->panel);
    for (int i = 0; i < ROW_COUNT; i++) {
        const uint16_t bg = i == S.row ? t->accent : t->panel_alt, fg = i == S.row ? t->on_accent : t->text;
        const int y = ROW_Y + 3 + i * ROW_H;
        if (i < VOICE_FILES) {
            snprintf(a, sizeof(a), "%cVOZ %d", i == S.sel ? '>' : ' ', i + 1);
            if (!S.usb)              { snprintf(b, sizeof(b), "SIN USB"); }
            else if (S.secs[i] < 0)  { snprintf(b, sizeof(b), "vacio"); }
            else if (S.secs[i] == 0) { snprintf(b, sizeof(b), "WAV no valido"); }
            else                     { snprintf(b, sizeof(b), "%d s", S.secs[i]); }
        } else if (i == ROW_PAUSE) {
            snprintf(a, sizeof(a), " Repetir: pausa");
            snprintf(b, sizeof(b), "-  %u s  +", (unsigned)c->voice_pause_s);
        } else if (i == ROW_LEVEL) {
            snprintf(a, sizeof(a), " Nivel al transmitir");
            snprintf(b, sizeof(b), "-  %u %%  +", (unsigned)c->voice_level);
        } else {
            snprintf(a, sizeof(a), " Ganancia de micro");
            snprintf(b, sizeof(b), "-  %u  +", (unsigned)ts.tx_gain[TX_AUDIO_MIC]);
        }
        Gfx_Fill(10, y, 300, ROW_H - 2, bg);
        Gfx_TextFixedField(14, y + 2, 170, a, &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
        Gfx_TextFixedField(190, y + 1, 114, b, &Gfx_Font12, fg, bg, GFX_ALIGN_RIGHT);
    }
    draw_bar();
    if (!S.rec) {
        Gfx_TextFixedField(14, BAR_Y + 17, 292, "Transmitir: en CONCURSO, F1-F3 (mantener repite)", &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);
    }
    Gfx_TextFixedField(14, BAR_Y + 34, 292, S.msg, &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_LEFT);
    const char* sk[WIDGET_SOFTKEY_COUNT] = { S.rec ? "PARAR" : "GRABAR", S.rec ? "" : S.play ? "PARAR" : "ESCUCHAR", S.rec ? "ANULAR" : "", S.rec ? "" : "BORRAR", "SALIR" };
    Widget_SoftKeys(sk, S.rec ? 1u : S.play ? 2u : 0u, &Gfx_Font10);
    S.dirty_body = false;
}

static void vs_draw(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, "MENSAJES DE VOZ", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
    Gfx_RRectAA(4, 22, 312, 194, 5, t->panel, t->bg);
    S.dirty = false;
    vs_draw_body();
}

static void vs_enter(void)
{
    S.usb = LogFs_IsMounted();
    S.rec = S.play = false;
    S.msg[0] = '\0';
    S.dirty = true;
    read_files();
}

static void vs_exit(void)
{
    VoiceRec_Stop(false);
    VoiceTx_Stop();
}

static void vs_update(void)
{
    const uint32_t now = UiV2Radio_NowMs();
    if ((uint32_t)(now - S.ms) >= 100u) {
        S.ms = now;
        const bool usb = LogFs_IsMounted(), rec = VoiceRec_Active(), play = VoiceTx_Listening();
        if (usb != S.usb || rec != S.rec || play != S.play) {
            const bool reread = usb != S.usb || (S.rec && !rec);
            S.usb = usb; S.rec = rec; S.play = play;
            S.dirty_body = true;
            if (reread) { read_files(); }
        }
        voice_err_t e = VoiceRec_LastError();
        if (e == VT_OK) { e = VoiceTx_LastError(); }
        if (e != VT_OK) { say(VoiceTx_ErrText(e)); }
        if (rec) {
            bool clip;
            const uint8_t l = VoiceRec_Level(&clip);
            S.pk = l > S.pk ? l : (uint8_t)(S.pk > 6u ? S.pk - 6u : 0u);
            if (S.pk < l) { S.pk = l; }
            S.clip = clip ? 10u : S.clip ? (uint8_t)(S.clip - 1u) : 0u;
        }
        if ((rec || play) && !S.dirty && !S.dirty_body) { draw_bar(); }
    }
    if (S.dirty) { vs_draw(); } else if (S.dirty_body) { vs_draw_body(); }
}

static bool vs_key(uint8_t key, bool hold)
{
    const bool rec = VoiceRec_Active();
    voice_err_t e = VT_OK;
    switch (key) {
    case BUTTON_F1_PRESSED:
        S.msg[0] = '\0';
        if (rec) { VoiceRec_Stop(true); }
        else {
            VoiceTx_Stop();
            S.pk = S.clip = 0u;
            e = VoiceRec_Start(S.sel + 1);
        }
        break;
    case BUTTON_F2_PRESSED:
        if (rec) { return true; }
        S.msg[0] = '\0';
        e = VoiceTx_Listen(S.sel + 1);
        break;
    case BUTTON_F3_PRESSED:
        if (rec) { VoiceRec_Stop(false); say("Grabacion anulada"); }
        return true;
    case BUTTON_F4_PRESSED:
        if (rec) { return true; }
        if (!hold) { say("Mantener F4 para borrar el mensaje"); return true; }
        if (VoiceTx_Busy()) { VoiceTx_Stop(); }
        if (S.usb && S.secs[S.sel] >= 0) {
            char n[12];
            snprintf(n, sizeof(n), "VOZ%d.WAV", S.sel + 1);
            LogFs_Remove(n);
            read_files();
            say(S.secs[S.sel] < 0 ? "Mensaje borrado" : "No se ha podido borrar");
        }
        return true;
    case BUTTON_F5_PRESSED:
        Screen_Switch(S.ret);
        return true;
    default:
        return rec;                     /* no other key does anything while recording */
    }
    if (e != VT_OK) { say(VoiceTx_ErrText(e)); }
    S.dirty_body = true;
    return true;
}

static void vs_enc(uint8_t enc, int delta)
{
    if (enc != UIV2_ENC3) {
        S.row = ((S.row + (delta > 0 ? 1 : -1)) + ROW_COUNT) % ROW_COUNT;
        if (S.row < VOICE_FILES && !VoiceRec_Active() && !VoiceTx_Busy()) { S.sel = S.row; }
    } else if (S.row == ROW_PAUSE) {
        Contest_SetVoicePause((int)Contest_Get()->voice_pause_s + delta);
    } else if (S.row == ROW_LEVEL) {
        Contest_SetVoiceLevel((int)Contest_Get()->voice_level + delta * 10);
    } else if (S.row == ROW_GAIN) {
        const int g = (int)ts.tx_gain[TX_AUDIO_MIC] + delta;
        ts.tx_gain[TX_AUDIO_MIC] = (uint8_t)(g < MIC_GAIN_MIN ? MIC_GAIN_MIN : g > MIC_GAIN_MAX ? MIC_GAIN_MAX : g);
        VoiceRec_GainChanged();
    }
    S.dirty_body = true;
}

static bool vs_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    if (y >= WIDGET_SOFTKEY_Y) {
        const int i = (x - 1) / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < WIDGET_SOFTKEY_COUNT && vs_key(kmap[i], hold);
    }
    const int r = (y - ROW_Y - 2) / ROW_H;
    if (y < ROW_Y + 2 || r >= ROW_COUNT) { return false; }
    if (r == S.row && r < VOICE_FILES) { return vs_key(BUTTON_F2_PRESSED, false); }                 /* second touch: listen to it */
    S.row = r;
    if (r >= VOICE_FILES) { vs_enc(UIV2_ENC3, x >= 160 ? 1 : -1); return true; }                    /* right half +, left half - */
    if (r < VOICE_FILES && !VoiceRec_Active() && !VoiceTx_Busy()) { S.sel = r; }
    S.dirty_body = true;
    return true;
}

const Screen Voice_Screen = {
    .name = "VOZ", .enter = vs_enter, .exit = vs_exit, .draw_full = vs_draw, .update = vs_update, .on_key = vs_key, .on_enc = vs_enc
};

void VoiceScreen_Open(const Screen* return_to) { S.ret = return_to; Screen_Switch(&Voice_Screen); }
void VoiceScreen_RegisterTouch(void) { Screen_SetTouchHandler(&Voice_Screen, vs_touch); }
