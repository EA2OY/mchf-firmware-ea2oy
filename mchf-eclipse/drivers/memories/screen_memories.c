/* EA2OY fork - MEMORIAS screen. GPLv3.
 *
 *   knob / ENC2: list       F1 tune it (held: scan on/off for this one)    F2 store the current frequency here
 *   ENC3: scan threshold    F3 name (held: erase)    F4 SCAN / stop        F5 leaves
 *   Touch: first tap selects, second one tunes. While scanning, any key, knob or tap stops it. */
#include "screen_memories.h"
#include "memories.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "menu_v2.h"
#include "text_edit.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

#define Y_LIST 22
#define ROW_H  17
#define ROWS   10
#define Y_INFO 195

static struct {
    int      sel, first;
    bool     dirty, dirty_info, dirty_list;
    bool     erase_armed;                    /* second long press of F3 */
    bool     scanning;
    int16_t  thr;
    uint32_t freq_set;                       /* tuned by the scanner: anything else on the dial stops it */
    uint32_t info_ms;
    scan_t   scan;
    char     msg[40];
} S = { .thr = -85 };

static void say(const char* m) { snprintf(S.msg, sizeof(S.msg), "%s", m); S.dirty_info = true; }

static const char* mode_name(const mem_t* m)
{
    static const char* const d[] = { "USB", "LSB", "CW", "AM", "SAM", "FM" };
    if (m->dmod < 6u) { return d[m->dmod]; }
    switch (m->digi) {
    case UIV2_DIGI_RTTY: return "RTTY";
    case UIV2_DIGI_BPSK: return "PSK";
    default:             return "DIGI";
    }
}

static void draw_row(int r)
{
    const GfxTheme* t = Gfx_Theme();
    const int i = S.first + r, y = Y_LIST + r * ROW_H;
    const bool sel = i == S.sel;
    const uint16_t bg = sel ? t->accent : (r & 1) ? t->panel_alt : t->panel, fg = sel ? t->on_accent : t->text;
    char b[24];
    mem_t m;
    Gfx_Fill(0, y, GFX_SCR_W, ROW_H, bg);
    snprintf(b, sizeof(b), "%02d", i + 1);
    Gfx_TextFixedField(4, y + 3, 18, b, &Gfx_Font10, sel ? t->on_accent : t->text_dim, bg, GFX_ALIGN_LEFT);
    if (!Mem_Read(i, &m)) {
        Gfx_TextFixedField(26, y + 3, 100, "--", &Gfx_Font10, sel ? t->on_accent : t->text_dim, bg, GFX_ALIGN_LEFT);
        return;
    }
    Gfx_TextFixedField(26, y + 3, 112, m.name, &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
    snprintf(b, sizeof(b), "%lu.%03lu.%02lu", (unsigned long)(m.freq_hz / 1000000u),
             (unsigned long)((m.freq_hz / 1000u) % 1000u), (unsigned long)((m.freq_hz / 10u) % 100u));
    Gfx_TextFixedField(140, y + 3, 78, b, &Gfx_Font10, fg, bg, GFX_ALIGN_RIGHT);
    Gfx_TextFixedField(226, y + 3, 36, mode_name(&m), &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
    if (m.scan) { Gfx_TextFixedField(270, y + 3, 46, "SCAN", &Gfx_Font10, sel ? t->on_accent : t->ok, bg, GFX_ALIGN_LEFT); }
}

static void draw_list(void)
{
    if (S.sel < S.first) { S.first = S.sel; }
    if (S.sel >= S.first + ROWS) { S.first = S.sel - ROWS + 1; }
    for (int r = 0; r < ROWS; r++) { draw_row(r); }
    S.dirty_list = false;
}

static void draw_info(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[48];
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    if (S.scanning) {
        snprintf(b, sizeof(b), "%s  %d dBm", S.scan.held ? "SENAL" : "ESCANEANDO", (int)s.s_dbm);
        Gfx_TextFixedField(4, Y_INFO + 5, 190, b, &Gfx_Font10, S.scan.held ? t->ok : t->warn, t->bg, GFX_ALIGN_LEFT);
    } else {
        Gfx_TextFixedField(4, Y_INFO + 5, 190, S.msg, &Gfx_Font10, t->warn, t->bg, GFX_ALIGN_LEFT);
    }
    snprintf(b, sizeof(b), "-  Umbral %d  +", S.thr);
    Gfx_TextFixedField(200, Y_INFO + 5, 116, b, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
    S.dirty_info = false;
}

static void ms_draw(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, "MEMORIAS", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
    draw_list();
    draw_info();
    const char* sk[WIDGET_SOFTKEY_COUNT] = { "IR", "GUARDAR", "NOMBRE", S.scanning ? "PARAR" : "SCAN", "SALIR" };
    Widget_SoftKeys(sk, S.scanning ? (1u << 3) : 0u, &Gfx_Font10);
    S.dirty = false;
}

static void ms_enter(void) { S.dirty = true; S.scanning = false; S.erase_armed = false; }

static void scan_stop(void) { if (S.scanning) { S.scanning = false; S.dirty = true; S.msg[0] = '\0'; } }

static bool recall(int slot)
{
    mem_t m;
    if (!Mem_Read(slot, &m) || !UiV2Radio_Recall(m.freq_hz, m.dmod, m.digi, m.digi_lsb ? 1u : 0u)) { return false; }
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    S.freq_set = s.freq_hz;
    return true;
}

static void scan_start(void)
{
    uint32_t f[MEM_COUNT];
    for (int i = 0; i < MEM_COUNT; i++) { mem_t m; f[i] = (Mem_Read(i, &m) && m.scan) ? m.freq_hz : 0u; }
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    if (!Scan_Start(&S.scan, f, s.freq_hz, S.thr, UiV2Radio_NowMs())) { say("Marca al menos dos (mantener IR)"); return; }
    S.sel = S.scan.slot[S.scan.pos];
    S.scanning = recall(S.sel);
    S.dirty = true;
}

static void ms_update(void)
{
    if (S.scanning) {
        UiV2Radio_Snapshot s;
        UiV2Radio_GetSnapshot(&s);
        if (UiV2Radio_IsTx() || s.freq_hz != S.freq_set) {
            scan_stop();
        } else if (Scan_Step(&S.scan, s.s_dbm, UiV2Radio_NowMs())) {
            S.sel = S.scan.slot[S.scan.pos];
            if (!recall(S.sel)) { scan_stop(); }
            S.dirty_list = true;
        }
        if ((uint32_t)(UiV2Radio_NowMs() - S.info_ms) >= 250u) { S.info_ms = UiV2Radio_NowMs(); S.dirty_info = true; }
    }
    if (S.dirty) { ms_draw(); return; }
    if (S.dirty_list) { draw_list(); }
    if (S.dirty_info) { draw_info(); }
}

static void store(void)
{
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    mem_t m;
    if (!Mem_Read(S.sel, &m)) { m.scan = true; }                /* keeps the name and the mark of a used one */
    m.freq_hz = s.freq_hz;
    m.dmod = s.dmod_mode;
    m.digi = s.digital_mode;
    m.digi_lsb = UiV2Radio_IsDigiLsb() != 0u;
    if (!m.name[0]) { snprintf(m.name, sizeof(m.name), "%s %lu", mode_name(&m), (unsigned long)(m.freq_hz / 1000u)); }
    say(Mem_Write(S.sel, &m) ? "Guardada" : "No se pudo guardar");
    S.dirty_list = true;
}

static bool name_done(const char* text)
{
    mem_t m;
    if (!text[0] || !Mem_Read(S.sel, &m)) { return false; }
    memset(m.name, 0, sizeof(m.name));
    snprintf(m.name, sizeof(m.name), "%s", text);
    return Mem_Write(S.sel, &m);
}

static bool ms_key(uint8_t key, bool hold)
{
    if (S.scanning) {
        scan_stop();
        if (key != BUTTON_F5_PRESSED) { return true; }
    }
    const bool armed = S.erase_armed;
    S.erase_armed = false;
    if (key == BUTTON_F5_PRESSED) { UiV2_ReturnToMain(); return true; }
    if (UiV2Radio_IsTx()) { return true; }
    mem_t m;
    switch (key) {
    case BUTTON_F1_PRESSED:
        if (!Mem_Read(S.sel, &m)) { say("Vacia: GUARDAR copia el dial"); }
        else if (hold) { m.scan = !m.scan; (void)Mem_Write(S.sel, &m); S.dirty_list = true; }
        else { say(recall(S.sel) ? "Sintonizada" : "No se pudo"); }
        return true;
    case BUTTON_F2_PRESSED: store(); return true;
    case BUTTON_F3_PRESSED:
        if (!Mem_Read(S.sel, &m)) { say("Vacia"); }
        else if (!hold) { TextEdit_Open("NOMBRE DE LA MEMORIA", m.name, MEM_NAME_LEN, false, name_done, &Memories_Screen); }
        else if (!armed) { S.erase_armed = true; say("Mantener otra vez para BORRAR"); }
        else { say(Mem_Erase(S.sel) ? "Borrada" : "No se pudo"); S.dirty_list = true; }
        return true;
    case BUTTON_F4_PRESSED: scan_start(); return true;
    default: return false;
    }
}

static void ms_enc(uint8_t enc, int delta)
{
    S.erase_armed = false;
    if (enc == UIV2_ENC3) {
        int v = S.thr + delta * 2;
        S.thr = (int16_t)(v < -125 ? -125 : v > -30 ? -30 : v);
        S.scan.thr_dbm = S.thr;
        S.dirty_info = true;
        return;
    }
    if (S.scanning) { scan_stop(); return; }
    int i = S.sel + delta;
    S.sel = i < 0 ? 0 : i >= MEM_COUNT ? MEM_COUNT - 1 : i;
    S.msg[0] = '\0';
    S.dirty_list = S.dirty_info = true;
}

static bool ms_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    if (y >= WIDGET_SOFTKEY_Y) {
        const int i = (x - 1) / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < WIDGET_SOFTKEY_COUNT && ms_key(kmap[i], hold);
    }
    if (y >= Y_INFO && x >= 196) { ms_enc(UIV2_ENC3, x >= 258 ? 1 : -1); return true; }
    if (S.scanning) { scan_stop(); return true; }
    if (y >= Y_LIST && y < Y_LIST + ROWS * ROW_H) {
        const int i = S.first + (y - Y_LIST) / ROW_H;
        if (i == S.sel) { return ms_key(BUTTON_F1_PRESSED, hold); }
        S.sel = i;
        S.erase_armed = false;
        S.dirty_list = true;
        return true;
    }
    return false;
}

const Screen Memories_Screen = {
    .name = "MEMORIAS", .enter = ms_enter, .draw_full = ms_draw, .update = ms_update, .on_key = ms_key, .on_enc = ms_enc
};

void MemScreen_RegisterTouch(void) { Screen_SetTouchHandler(&Memories_Screen, ms_touch); }
