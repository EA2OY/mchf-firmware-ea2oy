/* EA2OY fork - receive-only applications: WSPR receiver, NCDXF/IARU beacons, DSC. GPLv3. See listen_apps.h. */
#ifndef GFX_SIM
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "listen_apps.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "menu_v2.h"
#include "overlay.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include "gfx_fonts_gen.h"
#include "timesync.h"
#include "wspr_rx.h"
#include "ibp.h"
#include "dsc.h"
#include "ftx_geo.h"
#include "digitext.h"
#include "digitext_view.h"
#include <stdio.h>
#include <string.h>

enum { TAP_NONE = 0, TAP_WSPR, TAP_IBP, TAP_DSC };
static volatile uint8_t s_tap;
static void*            s_mem;          /* IBP or DSC work area */

#define IBP_TONE_HZ 1000u

void Listen_IsrRx12k(const float* x, int n)
{
    switch (s_tap) {
    case TAP_WSPR: WsprRx_IsrRx12k(x, n); break;
    case TAP_IBP:  Ibp_Isr(s_mem, x, (uint32_t)n, (float)IBP_TONE_HZ); break;
    case TAP_DSC:  dsc_decoder_isr((dsc_decoder_t*)s_mem, x, n); break;
    default: break;
    }
}

static int softkey_at(int x, int y)
{
    const int k = x / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
    return (y >= WIDGET_SOFTKEY_Y && k < WIDGET_SOFTKEY_COUNT) ? k : -1;
}

static uint8_t key_index(uint8_t key)
{
    static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
    for (uint8_t i = 0; i < 5u; i++) { if (k[i] == key) { return i; } }
    return 0xFFu;
}

static void hhmmss(uint64_t utc_ms, char out[12])
{
    const uint32_t s = (uint32_t)((utc_ms / 1000u) % 86400u);
    snprintf(out, 12, "%02u:%02u:%02u", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u), (unsigned)(s % 60u));
}

static void header(const char* name, const char* mid, const char* right, uint8_t right_state)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    int x = 4 + Widget_PillState(4, 2, 15, name, &Gfx_Font10, WPILL_ACCENT, t->panel) + 6;
    const int w = Widget_PillWidth(right, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - w - 4, 2, 15, right, &Gfx_Font10, right_state, t->panel);
    Gfx_TextFixedField(x, 3, GFX_SCR_W - w - 8 - x, mid, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
}

/* ================================================================ WSPR receiver */

#define WSPR_BANDS 9u
static const uint32_t k_wspr_dial[WSPR_BANDS] = {
    1836600u, 3568600u, 7038600u, 10138700u, 14095600u, 18104600u, 21094600u, 24924600u, 28124600u
};
static const char* const k_wspr_band[WSPR_BANDS] = { "160", "80", "40", "30", "20", "17", "15", "12", "10" };

#define W_ROWS   10
#define W_ROW_H  17
#define W_LIST_Y 36

typedef struct {
    char     call[12];
    char     grid[7];
    int8_t   dbm, snr, drift;
    int16_t  hz10;
    uint16_t minute;        /* of the day */
    uint8_t  band;
} Line;

static struct {
    bool     open, dirty, hop, sum;  /* sum: the summary per band is shown */
    uint8_t  band, heard_band;       /* on the dial; of the slot being stored or decoded */
    uint8_t  max;                    /* lines that fit in the memory left over */
    uint16_t minute;                 /* of the slot stored */
    uint16_t head, count;            /* ring of lines, newest last */
    int16_t  back;                   /* lines scrolled back */
    uint16_t last_n;                 /* stations of the last slot */
    uint64_t slot;                   /* last slot started */
    uint32_t drawn;
    Line*    l;
} W;

static uint8_t wspr_band_of(uint32_t hz)
{
    for (uint8_t i = 0; i < WSPR_BANDS; i++) {
        if (hz + 500000u > k_wspr_dial[i] && hz < k_wspr_dial[i] + 500000u) { return i; }
    }
    return 4u;
}

void WsprRxApp_SetDial(uint32_t hz) { W.band = wspr_band_of(hz); }

static void wspr_restart(void)       /* what is stored belongs to another band: wait for the next slot */
{
    s_tap = TAP_NONE;
    W.slot = Timesync_NowMs() / 120000u;
    if (Timesync_NowMs() % 120000u < 10000u) { W.slot--; }
    WsprRx_Stop();
    W.dirty = true;
}

void WsprRxApp_BandChanged(uint32_t hz)
{
    W.band = wspr_band_of(hz);
    if (W.open) { wspr_restart(); }
}

static void wspr_enter(void)
{
    uint32_t b1 = 0u, b2 = 0u;
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_LISTEN, k_wspr_dial[W.band]);
    uint8_t* m1 = (uint8_t*)Overlay_Acquire(OVL_FTX, &b1);
    void* m2 = Overlay_GetFtxSram(&b2);
    const uint32_t used = (WsprRx_Bytes() + 7u) & ~7u;
    W.open = WsprRx_Init(m2, b2, m1, b1) && b1 >= used + 4u * sizeof(Line);
    W.l = (Line*)(void*)(m1 + used);
    const uint32_t fit = W.open ? (b1 - used) / (uint32_t)sizeof(Line) : 0u;
    W.max = (uint8_t)(fit > 200u ? 200u : fit);
    W.heard_band = 0xFFu;
    W.head = W.count = W.last_n = 0u;
    W.back = 0;
    W.dirty = true;
    if (W.open) { wspr_restart(); }
}

static void wspr_exit(void)
{
    s_tap = TAP_NONE;
    WsprRx_Close();
    W.open = false;
    Overlay_Release(OVL_FTX);
    UiV2Radio_RestoreSavedMode();
}

static void wspr_add(const WsprSpot* s)
{
    Line* l = &W.l[(W.head + W.count) % W.max];
    if (W.count < W.max) { W.count++; } else { W.head = (uint16_t)((W.head + 1u) % W.max); }
    memset(l, 0, sizeof *l);
    snprintf(l->call, sizeof l->call, "%.11s", s->call);
    snprintf(l->grid, sizeof l->grid, "%.6s", s->grid);
    l->dbm = s->dbm; l->snr = s->snr; l->drift = s->drift; l->hz10 = s->hz10;
    l->minute = W.minute;
    l->band = W.heard_band;
    W.last_n++;
    if (W.back > 0 && W.back + W_ROWS < W.count) { W.back++; }      /* the lines being read stay in place */
    W.dirty = true;
}

static void wspr_draw_list(void)
{
    const GfxTheme* t = Gfx_Theme();
    for (int r = 0; r < W_ROWS; r++) {
        const int y = W_LIST_Y + r * W_ROW_H;
        const uint16_t bg = (r & 1) ? t->panel : t->bg;
        Gfx_Fill(0, y, GFX_SCR_W, W_ROW_H, bg);
        const int first = (int)W.count > W_ROWS ? (int)W.count - W_ROWS - W.back : 0;
        if (first + r >= (int)W.count) { continue; }
        const Line* l = &W.l[(W.head + first + r) % W.max];
        char s[16];
        uint32_t km = 0u;
        uint16_t az = 0u;
        snprintf(s, sizeof s, "%02u%02u", (unsigned)(l->minute / 60u % 100u), (unsigned)(l->minute % 60u));
        Gfx_Text(3, y + 2, s, &Gfx_Font10, t->text_dim, bg, GFX_ALIGN_LEFT);
        Gfx_Text(60, y + 2, k_wspr_band[l->band % WSPR_BANDS], &Gfx_Font10, t->text_dim, bg, GFX_ALIGN_RIGHT);
        snprintf(s, sizeof s, "%d", l->snr);
        Gfx_Text(92, y + 2, s, &Gfx_Font10, l->snr >= -10 ? t->ok : t->text, bg, GFX_ALIGN_RIGHT);
        Gfx_Text(102, y + 1, l->call, &Gfx_Font12, t->accent, bg, GFX_ALIGN_LEFT);
        Gfx_Text(186, y + 2, l->grid, &Gfx_Font10, t->text, bg, GFX_ALIGN_LEFT);
        snprintf(s, sizeof s, "%d", l->dbm);
        Gfx_Text(252, y + 2, s, &Gfx_Font10, t->text_dim, bg, GFX_ALIGN_RIGHT);
        if (Ftx_GridDistanceBearing(UiV2_GetGrid(), l->grid, &km, &az)) {
            snprintf(s, sizeof s, "%lukm", (unsigned long)km);
            Gfx_Text(GFX_SCR_W - 3, y + 2, s, &Gfx_Font10, t->text, bg, GFX_ALIGN_RIGHT);
        }
    }
    if (!W.count) {
        Gfx_Text(160, 100, W.open ? "Cada turno dura 2 minutos" : "Sin memoria", &Gfx_Font12, t->text_dim, t->bg, GFX_ALIGN_CENTER);
    }
}

/* one row per band: stations heard, the best one and the farthest */
static void wspr_draw_summary(void)
{
    const GfxTheme* t = Gfx_Theme();
    for (int b = 0; b < (int)WSPR_BANDS; b++) {
        const int y = W_LIST_Y + b * W_ROW_H;
        const uint16_t bg = b == W.band ? t->pill_on : (b & 1) ? t->panel : t->bg, fg = b == W.band ? t->pill_text : t->text;
        int n = 0;
        const Line *best = NULL, *far = NULL;
        uint32_t far_km = 0u;
        char s[24];
        for (int i = 0; i < (int)W.count; i++) {
            const Line* l = &W.l[(W.head + i) % W.max];
            uint32_t km = 0u;
            uint16_t az;
            int k = 0;
            if (l->band != b) { continue; }
            if (!best || l->snr > best->snr) { best = l; }
            if (Ftx_GridDistanceBearing(UiV2_GetGrid(), l->grid, &km, &az) && km > far_km) { far_km = km; far = l; }
            while (k < i && (W.l[(W.head + k) % W.max].band != b || strcmp(W.l[(W.head + k) % W.max].call, l->call) != 0)) { k++; }
            n += k == i;                                          /* its first time on this band */
        }
        Gfx_Fill(0, y, GFX_SCR_W, W_ROW_H, bg);
        snprintf(s, sizeof s, "%s m", k_wspr_band[b]);
        Gfx_Text(6, y + 2, s, &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
        snprintf(s, sizeof s, "%d", n);
        Gfx_Text(78, y + 1, n ? s : "-", &Gfx_Font12, n ? fg : t->text_dim, bg, GFX_ALIGN_RIGHT);
        if (best) {
            snprintf(s, sizeof s, "%s %d", best->call, best->snr);
            Gfx_Text(92, y + 2, s, &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
        }
        if (far) {
            snprintf(s, sizeof s, "%s %lukm", far->call, (unsigned long)far_km);
            Gfx_Text(GFX_SCR_W - 3, y + 2, s, &Gfx_Font10, fg, bg, GFX_ALIGN_RIGHT);
        }
    }
    Gfx_Fill(0, W_LIST_Y + (int)WSPR_BANDS * W_ROW_H, GFX_SCR_W, W_ROW_H, t->bg);
    Gfx_Text(160, W_LIST_Y + (int)WSPR_BANDS * W_ROW_H + 3, "Toca una banda para escucharla", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_CENTER);
}

static void wspr_draw_header(void)
{
    char clk[12], mid[48];
    const char* st = "ESPERA";
    uint8_t pill = WPILL_OFF;
    const WsprRxState s = WsprRx_State();
    hhmmss(Timesync_NowMs(), clk);
    if (s == WSPR_RX_LISTENING) { st = "OYE"; pill = WPILL_OK; }
    else if (s == WSPR_RX_FULL || s == WSPR_RX_DECODING) { st = "DESCIFRA"; pill = WPILL_WARN; }
    snprintf(mid, sizeof mid, "%s m%s  %s  %u%%  ult. %u", k_wspr_band[W.band], W.hop ? " (SALTO)" : "", clk,
             (unsigned)WsprRx_ProgressPct(), (unsigned)W.last_n);
    header("WSPR RX", mid, st, pill);
}

static void wspr_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    const char* sk[WIDGET_SOFTKEY_COUNT] = { "BANDA+", "SALTO", W.sum ? "LISTA" : "RESUMEN", W.sum ? "BORRAR" : "TX", "SALIR" };
    Gfx_Fill(0, 0, GFX_SCR_W, WIDGET_SOFTKEY_Y, t->bg);
    wspr_draw_header();
    if (W.sum) {
        Gfx_Text(6, 21, "BANDA", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
        Gfx_Text(78, 21, "EST.", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
        Gfx_Text(92, 21, "MAS FUERTE", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
        Gfx_Text(GFX_SCR_W - 3, 21, "MAS LEJOS", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
        wspr_draw_summary();
        Widget_SoftKeys(sk, W.hop ? 2u : 0u, &Gfx_Font10);
        W.dirty = false;
        return;
    }
    Gfx_Text(3, 21, "UTC", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
    Gfx_Text(60, 21, "m", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
    Gfx_Text(92, 21, "dB", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
    Gfx_Text(102, 21, "ESTACION", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
    Gfx_Text(186, 21, "LOC", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
    Gfx_Text(252, 21, "dBm", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
    wspr_draw_list();
    Widget_SoftKeys(sk, W.hop ? 2u : 0u, &Gfx_Font10);
    W.dirty = false;
}

static void wspr_step(void)
{
    const uint64_t now = Timesync_NowMs();
    const uint64_t slot = now / 120000u;
    const uint32_t in = (uint32_t)(now % 120000u);
    const WsprRxState st = WsprRx_State();
    if (st == WSPR_RX_FULL) {
        W.last_n = 0u;
        WsprRx_Decode();
    } else if (st == WSPR_RX_DECODING) {
        WsprSpot s;
        if (WsprRx_Step(8000u, UiV2Radio_NowUs, &s)) { wspr_add(&s); }
    }
    /* The next slot starts to be stored when the decode ends, 8 s late at most: the message begins at second 1, and
     * losing 7 s of its 111 costs 0.3 dB. */
    const bool busy = WsprRx_State() == WSPR_RX_DECODING && in < 8000u;
    if (slot != W.slot && !busy && in < 12000u && st != WSPR_RX_LISTENING) {
        W.slot = slot;
        if (W.hop && W.heard_band != 0xFFu) {
            W.band = (uint8_t)((W.band + 1u) % WSPR_BANDS);
            UiV2Radio_SetFreqHz(k_wspr_dial[W.band]);
        }
        W.heard_band = W.band;
        W.minute = (uint16_t)(now / 60000u % 1440u);
        WsprRx_Begin(in);
        s_tap = TAP_WSPR;
        W.dirty = true;
    }
}

static void wspr_update(void)
{
    if (W.open) { wspr_step(); }
    if (W.dirty) { wspr_draw_full(); W.drawn = (uint32_t)(Timesync_NowMs() / 1000u); return; }
    const uint32_t s = (uint32_t)(Timesync_NowMs() / 1000u);
    if (s != W.drawn) { W.drawn = s; wspr_draw_header(); }
}

static void wspr_scroll(int d)
{
    const int most = (int)W.count > W_ROWS ? (int)W.count - W_ROWS : 0;
    int b = W.back + d;
    b = b < 0 ? 0 : b > most ? most : b;
    if (b != W.back && !W.sum) { W.back = (int16_t)b; wspr_draw_list(); }
}

static void wspr_set_band(int b)
{
    W.band = (uint8_t)((b + (int)WSPR_BANDS) % (int)WSPR_BANDS);
    UiV2Radio_SetFreqHz(k_wspr_dial[W.band]);
    wspr_restart();
}

static bool wspr_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key_index(key)) {
    case 0:
        wspr_set_band(W.band + 1);
        return true;
    case 1: W.hop = !W.hop; W.dirty = true; return true;
    case 2: W.sum = !W.sum; W.dirty = true; return true;
    case 3:
        if (!W.sum) { Screen_Switch(&WsprBeacon_Screen); return true; }
        W.head = W.count = 0u; W.back = 0; W.dirty = true;
        return true;
    case 4: UiV2_ReturnToMain(); return true;
    default: return false;
    }
}

static void wspr_on_enc(uint8_t enc, int delta) {
    if (!delta) { return; }
    if (enc == UIV2_ENC2) { wspr_set_band(W.band + (delta > 0 ? 1 : -1)); } else { wspr_scroll(-delta); }
}

static bool wspr_on_touch(int x, int y, bool hold)
{
    static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
    const int i = softkey_at(x, y);
    if (i >= 0) { return wspr_on_key(k[i], hold); }
    if (y < 19) {                                                 /* band, or the state: other band in each turn */
        if (x < 230) { wspr_set_band(W.band + 1); } else { (void)wspr_on_key(k[1], false); }
        return true;
    }
    if (y < W_LIST_Y) { return wspr_on_key(k[2], false); }        /* the titles: list <-> summary */
    if (W.sum) {
        const int b = (y - W_LIST_Y) / W_ROW_H;
        if (b < (int)WSPR_BANDS && b != W.band) { wspr_set_band(b); }
        return true;
    }
    if (y < WIDGET_SOFTKEY_Y) { wspr_scroll(y < 120 ? 5 : -5); return true; }
    return false;
}

const Screen WsprRx_Screen = {
    .name = "WSPR RX", .enter = wspr_enter, .exit = wspr_exit, .draw_full = wspr_draw_full,
    .update = wspr_update, .on_key = wspr_on_key, .on_enc = wspr_on_enc
};

/* ================================================================ NCDXF/IARU beacons */

#define DB_NONE  (-128)     /* its turn has not been heard */
#define DB_LOST  (-127)     /* its turn passed and it was not there */
#define I_TOP    54
#define I_ROW    18

static struct {
    bool     open, dirty, cycle;
    bool     whole;                 /* this turn has been heard from its start, on one band */
    uint8_t  band, now;             /* now: the beacon of this turn */
    uint64_t turn;
    uint32_t t0;
    uint32_t drawn;
    int8_t   db[IBP_N][IBP_BANDS];
    char     note[44];
    int8_t   ask;                   /* beacon touched: its data on top for a while; -1 = none */
    uint32_t ask_s;
} I = { .cycle = true, .ask = -1 };

static void ibp_tune(uint8_t band)
{
    I.band = band;
    I.whole = false;
    UiV2Radio_SetFreqHz(Ibp_Hz[band] - IBP_TONE_HZ);
}

static void ibp_enter(void)
{
    uint32_t b1 = 0u, b2 = 0u;
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_LISTEN, Ibp_Hz[I.band] - IBP_TONE_HZ);
    (void)Overlay_Acquire(OVL_FTX, &b1);
    s_mem = Overlay_GetFtxSram(&b2);
    I.open = s_mem && b2 >= Ibp_Bytes();
    if (I.open) { Ibp_Init(s_mem); s_tap = TAP_IBP; }
    memset(I.db, DB_NONE, sizeof I.db);
    I.turn = Timesync_NowMs() / 10000u;
    I.now = (uint8_t)Ibp_Turn((uint32_t)(I.turn % 18u) * 10u, I.band);
    I.whole = false;
    I.note[0] = '\0';
    I.dirty = true;
}

static void ibp_exit(void)
{
    s_tap = TAP_NONE;
    I.open = false;
    Overlay_Release(OVL_FTX);
    UiV2Radio_RestoreSavedMode();
}

static void ibp_draw_cell(uint8_t k, uint8_t b)
{
    const GfxTheme* t = Gfx_Theme();
    const int x0 = k < 9u ? 2 : 162, y = I_TOP + (k % 9u) * I_ROW;
    const int8_t v = I.db[k][b];
    char s[6];
    uint16_t bg = t->panel, fg = t->text_dim;
    if (v > DB_LOST) {
        snprintf(s, sizeof s, "%d", v);
        bg = v >= 0 ? t->ok : v >= -10 ? t->accent : t->warn;
        fg = t->bg;
    } else {
        snprintf(s, sizeof s, "%s", v == DB_LOST ? "-" : "");
    }
    Gfx_Fill(x0 + 56 + b * 20, y, 19, I_ROW - 2, bg);
    Gfx_Text(x0 + 56 + b * 20 + 9, y + 1, s, &Gfx_Font10, fg, bg, GFX_ALIGN_CENTER);
}

static void ibp_draw_name(uint8_t k)
{
    const GfxTheme* t = Gfx_Theme();
    const bool on = k == I.now;
    const int x0 = k < 9u ? 2 : 162, y = I_TOP + (k % 9u) * I_ROW;
    const uint16_t bg = on ? t->accent : t->bg;
    Gfx_Fill(x0, y, 54, I_ROW - 2, bg);
    Gfx_Text(x0 + 2, y + 1, Ibp_List[k].call, &Gfx_Font10, on ? t->on_accent : t->text, bg, GFX_ALIGN_LEFT);
}

static void ibp_draw_top(void)
{
    const GfxTheme* t = Gfx_Theme();
    char s[52], clk[12];
    uint32_t km = 0u;
    uint16_t az = 0u;
    hhmmss(Timesync_NowMs(), clk);
    snprintf(s, sizeof s, "%lu.%03lu  %s", (unsigned long)(Ibp_Hz[I.band] / 1000000u), (unsigned long)(Ibp_Hz[I.band] / 1000u % 1000u), clk);
    header("BALIZAS", s, I.cycle ? "5 BANDAS" : "FIJA", I.cycle ? WPILL_OK : WPILL_OFF);
    if (I.ask >= 0 && (uint32_t)(Timesync_NowMs() / 1000u) - I.ask_s > 10u) { I.ask = -1; }
    const uint8_t w = I.ask >= 0 ? (uint8_t)I.ask : I.now;
    if (Ftx_GridDistanceBearing(UiV2_GetGrid(), Ibp_List[w].grid, &km, &az)) {
        snprintf(s, sizeof s, "%s %s  %lu km  %u gr", Ibp_List[w].call, Ibp_List[w].name, (unsigned long)km, (unsigned)az);
    } else {
        snprintf(s, sizeof s, "%s %s", Ibp_List[w].call, Ibp_List[w].name);
    }
    Gfx_TextFixedField(4, 21, 180, s, &Gfx_Font10, t->accent, t->bg, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(186, 21, 132, I.open ? I.note : "Sin memoria", &Gfx_Font10, t->text, t->bg, GFX_ALIGN_RIGHT);
}

static void ibp_draw_full(void)
{
    static const char* const sk[WIDGET_SOFTKEY_COUNT] = { "BANDA+", "5 BANDAS", "BORRAR", "BANDA-", "SALIR" };
    static const char* const mhz[IBP_BANDS] = { "14", "18", "21", "24", "28" };
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, WIDGET_SOFTKEY_Y, t->bg);
    ibp_draw_top();
    for (int c = 0; c < 2; c++) {
        for (int b = 0; b < (int)IBP_BANDS; b++) {
            Gfx_Text((c ? 162 : 2) + 56 + b * 20 + 9, 38, mhz[b], &Gfx_Font10, b == (int)I.band ? t->accent : t->text_dim, t->bg, GFX_ALIGN_CENTER);
        }
    }
    for (uint8_t k = 0; k < IBP_N; k++) {
        ibp_draw_name(k);
        for (uint8_t b = 0; b < IBP_BANDS; b++) { ibp_draw_cell(k, b); }
    }
    Widget_SoftKeys(sk, I.cycle ? 2u : 0u, &Gfx_Font10);
    I.dirty = false;
}

static void ibp_step(void)
{
    const uint64_t now = Timesync_NowMs(), turn = now / 10000u;
    const uint32_t in = (uint32_t)(now % 10000u), sec = (uint32_t)(turn % 18u) * 10u;
    if (turn != I.turn) {
        const uint8_t old = I.now;
        I.turn = turn;
        if (I.cycle) { ibp_tune((uint8_t)(turn % IBP_BANDS)); }     /* 5 and 18 have no common factor: all in 15 min */
        I.now = (uint8_t)Ibp_Turn(sec, I.band);
        I.t0 = Ibp_Now(s_mem) - in / 20u;
        I.whole = in < 600u;
        if (!I.dirty) { ibp_draw_name(old); ibp_draw_name(I.now); }
        if (I.cycle) { I.dirty = true; }
    }
    if (I.whole && in >= 7300u) {
        int32_t db = 0, ms = 0;
        float like = 0.0f;
        I.whole = false;
        const int yes = Ibp_Look(s_mem, I.t0, I.now, &db, &ms, &like);
        db = db > 60 ? 60 : db < -40 ? -40 : db;
        I.db[I.now][I.band] = (int8_t)(yes ? db : DB_LOST);
        if (yes) { snprintf(I.note, sizeof I.note, "%s: %d dB", Ibp_List[I.now].call, (int)db); }
        if (!I.dirty) { ibp_draw_cell(I.now, I.band); ibp_draw_top(); }
    }
}

static void ibp_update(void)
{
    if (I.open) { ibp_step(); }
    const uint32_t s = (uint32_t)(Timesync_NowMs() / 1000u);
    if (I.dirty) { I.drawn = s; ibp_draw_full(); return; }
    if (s != I.drawn) { I.drawn = s; ibp_draw_top(); }
}

static void ibp_set_band(int b)
{
    I.cycle = false;
    ibp_tune((uint8_t)((b + (int)IBP_BANDS) % (int)IBP_BANDS));
    I.now = (uint8_t)Ibp_Turn((uint32_t)(I.turn % 18u) * 10u, I.band);
    I.dirty = true;
}

static void ibp_on_enc(uint8_t enc, int delta) { (void)enc; if (delta) { ibp_set_band(I.band + (delta > 0 ? 1 : -1)); } }

static bool ibp_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key_index(key)) {
    case 0:
        ibp_set_band(I.band + 1);
        return true;
    case 1: I.cycle = !I.cycle; I.dirty = true; return true;
    case 2: memset(I.db, DB_NONE, sizeof I.db); I.note[0] = '\0'; I.dirty = true; return true;
    case 3: ibp_set_band(I.band - 1); return true;
    case 4: UiV2_ReturnToMain(); return true;
    default: return false;
    }
}

static bool ibp_on_touch(int x, int y, bool hold)
{
    static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
    const int i = softkey_at(x, y);
    if (i >= 0)  { return ibp_on_key(k[i], hold); }
    if (y < 19)  { if (x < 220) { ibp_set_band(I.band + 1); } else { (void)ibp_on_key(k[1], false); } return true; }
    if (y < 36)  { return false; }
    const int cx = x < 160 ? x - 2 : x - 162, row = (y - I_TOP) / I_ROW;
    if (cx >= 56 && cx < 156) { ibp_set_band((cx - 56) / 20); return true; }                        /* a column: its band */
    if (cx >= 0 && cx < 56 && y >= I_TOP && row < 9) {                                              /* a name: where it is */
        I.ask = (int8_t)(row + (x < 160 ? 0 : 9));
        I.ask_s = (uint32_t)(Timesync_NowMs() / 1000u);
        ibp_draw_top();
        return true;
    }
    return false;
}

const Screen Ibp_Screen = {
    .name = "BALIZAS", .enter = ibp_enter, .exit = ibp_exit, .draw_full = ibp_draw_full,
    .update = ibp_update, .on_key = ibp_on_key, .on_enc = ibp_on_enc
};

void ListenApps_RegisterTouch(void)
{
    Screen_SetTouchHandler(&WsprRx_Screen, wspr_on_touch);
    Screen_SetTouchHandler(&Ibp_Screen, ibp_on_touch);
}

/* ================================================================ DSC */

static struct { bool open; uint32_t channel, shown_ms; } D;

static void put_line(const char* s)
{
    while (*s) { DigiText_Put(*s++); }
    DigiText_Put('\n');
}

static void dsc_heard(const dsc_message_t* m, void* user)
{
    (void)user;
    char l[DSC_LINES][39], h[40], clk[12];
    uint32_t cls = DSC_ROUTINE;
    const uint32_t n = Dsc_Text(m, D.channel, l, &cls);
    hhmmss(Timesync_NowMs(), clk);
    DigiText_Put('\n');
    snprintf(h, sizeof h, "%s%.5s  %lu.%lu kHz", cls == DSC_DISTRESS ? "*** " : "- ", Timesync_Source() == TSRC_NONE ? "--:--" : clk,
             (unsigned long)(D.channel / 1000u), (unsigned long)(D.channel / 100u % 10u));
    put_line(h);
    for (uint32_t i = 0; i < n && i < DSC_LINES; i++) { put_line(l[i]); }
}

static void dsc_restart(void)
{
    s_tap = TAP_NONE;
    (void)dsc_decoder_init(s_mem, (float)DSC_CENTRE_HZ, dsc_heard, NULL);
    s_tap = TAP_DSC;
    char s[40];
    snprintf(s, sizeof s, "Canal %lu.%lu kHz (BAND: otro)", (unsigned long)(D.channel / 1000u), (unsigned long)(D.channel / 100u % 10u));
    put_line(s);
}

bool DscApp_IsOpen(void) { return D.open; }

bool DscApp_Open(uint32_t dial_hz)
{
    uint32_t b1 = 0u, b2 = 0u;
    if (D.open) { return true; }
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_LISTEN, dial_hz);
    (void)Overlay_Acquire(OVL_FTX, &b1);
    s_mem = Overlay_GetFtxSram(&b2);
    D.open = true;
    if (!s_mem || b2 < dsc_decoder_bytes()) { DscApp_Close(); return false; }
    D.channel = dial_hz + DSC_CENTRE_HZ;
    dsc_restart();
    return true;
}

void DscApp_Close(void)
{
    if (!D.open) { return; }
    s_tap = TAP_NONE;
    D.open = false;
    Overlay_Release(OVL_FTX);
    UiV2Radio_RestoreSavedMode();
}

void DscApp_Step(uint32_t dial_hz)
{
    if (!D.open) { return; }
    if (dial_hz + DSC_CENTRE_HZ != D.channel) {         /* another channel: half a call of the old one is of no use */
        D.channel = dial_hz + DSC_CENTRE_HZ;
        dsc_restart();
    }
    dsc_decoder_t* d = (dsc_decoder_t*)s_mem;
    for (int i = 0; i < 6 && dsc_decoder_step(d) > 0; i++) { }
    const uint32_t ms = UiV2Radio_NowMs();
    if ((uint32_t)(ms - D.shown_ms) >= 250u) {
        float off = 0.0f;
        const float q = dsc_decoder_level(d, &off);
        D.shown_ms = ms;
        DigiTextView_SetMetrics(100.0f, q > 0.6f ? (int)off : 0, q * 100.0f, q > 0.6f);
    }
}
