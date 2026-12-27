/* EA2OY fork - weather fax stations. GPLv3. See fax_app.h. The picture itself is SstvWefax_Screen. */
#include "fax_app.h"
#include "../../digimodes/wefax/fax_data.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "widgets.h"
#include "../../../hardware/uhsdr_keypad.h"
#include <stdio.h>
#include <string.h>

#define ROWS   8
#define ROW_H  22
#define TOP    22
#define NOTE_Y 202

static struct {
    void (*listen)(void);
    void (*leave)(void);
    uint8_t  sel, freq, first;      /* freq: index in the selected station */
    uint8_t  sched_first;
    bool     sched, dirty;
    uint16_t min;                   /* UTC minute of the day */
} F;

static int nfreq(int s) { int n = 0; while (n < FAX_FREQS && k_fax_st[s].f100[n]) { n++; } return n; }
static int def_freq(int s) { return nfreq(s) > 2 ? 1 : 0; }

void FaxApp_Init(void (*listen)(void), void (*leave)(void)) { F.listen = listen; F.leave = leave; }
void FaxApp_Load(uint16_t cfg)
{
    F.sel = (uint8_t)((cfg & 0xFFu) < FAX_STATIONS ? cfg & 0xFFu : 0u);
    F.freq = (uint8_t)(cfg >> 8);
    if (F.freq >= nfreq(F.sel)) { F.freq = 0u; }
}
uint16_t    FaxApp_Cfg(void)    { return (uint16_t)(F.sel | (F.freq << 8)); }
uint32_t    FaxApp_DialHz(void) { return k_fax_st[F.sel].f100[F.freq] * 100u - 1900u; }
const char* FaxApp_Call(void)   { return k_fax_st[F.sel].call; }
const char* FaxApp_Place(void)  { return k_fax_st[F.sel].place; }
const char* FaxApp_Note(void)   { return k_fax_st[F.sel].note; }
void        FaxApp_FreqStep(int dir) { const int n = nfreq(F.sel); F.freq = (uint8_t)((F.freq + (dir > 0 ? 1 : n - 1)) % n); F.dirty = true; }
void        FaxApp_SetTime(uint32_t m) { if (F.min != m) { F.min = (uint16_t)m; if (F.sched) { F.dirty = true; } } }

/* the table is ordered by station and by time: the maps of the selected one are [*first, *first + n) */
static int sched_range(int* first)
{
    int n = 0;
    *first = 0;
    for (int i = 0; i < FAX_SCHEDS; i++) {
        if ((k_fax_sched[i].sk >> 4) == k_fax_st[F.sel].sched) { if (n++ == 0) { *first = i; } }
    }
    return n;
}

static int wait_min(int i)
{
    const int m = k_fax_sched[i].hm / 100 * 60 + k_fax_sched[i].hm % 100 - F.min;
    return m < 0 ? m + 1440 : m;
}

static int nth_map(int n)           /* index in k_fax_sched, or -1 */
{
    int a, best = 0;
    const int cnt = sched_range(&a);
    if (n >= cnt) { return -1; }
    for (int i = 1; i < cnt; i++) { if (wait_min(a + i) < wait_min(a + best)) { best = i; } }
    return a + (best + n) % cnt;
}

static void map_text(int i, char* out, int cap)
{
    const fax_sched_t* h = &k_fax_sched[i];
    char ah[10] = "";
    if (h->ahead) { snprintf(ah, sizeof ah, " +%u h", h->ahead); }
    snprintf(out, (size_t)cap, "%02u:%02u  %s%s", h->hm / 100u, h->hm % 100u, k_fax_kind[h->sk & 15u], ah);
}

static void wait_text(int i, char* out, int cap)
{
    const int w = wait_min(i);
    if (w == 0)      { snprintf(out, (size_t)cap, "ahora"); }
    else if (w < 60) { snprintf(out, (size_t)cap, "en %d min", w); }
    else             { snprintf(out, (size_t)cap, "en %d h %02d", w / 60, w % 60); }
}

bool FaxApp_Next(int n, char* out, int cap)
{
    const int i = nth_map(n);
    char a[36], b[16];
    if (i < 0) { return false; }
    map_text(i, a, sizeof a);
    wait_text(i, b, sizeof b);
    snprintf(out, (size_t)cap, "%s, %s", a, b);
    return true;
}

/* ---------------------------------------------------------------- drawing */
#define FREQ_X 218
#define FREQ_W 94

static void row_bg(int r, uint16_t bg)
{
    Gfx_Fill(4, TOP + r * ROW_H, 312, ROW_H - 1, bg);
}

static void draw_station(int r)
{
    const GfxTheme* t = Gfx_Theme();
    const int i = F.first + r, y = TOP + r * ROW_H;
    const bool sel = i == F.sel;
    const uint16_t bg = sel ? t->accent : t->panel, fg = sel ? t->on_accent : t->text, dim = sel ? t->on_accent : t->text_dim;
    const fax_station_t* s = &k_fax_st[i];
    const uint32_t f = s->f100[sel ? F.freq : def_freq(i)];
    char b[16];
    row_bg(r, bg);
    Gfx_Text(10, y + 4, s->call, &Gfx_Font12, fg, bg, GFX_ALIGN_LEFT);
    Gfx_Text(62, y + 5, s->place, &Gfx_Font10, dim, bg, GFX_ALIGN_LEFT);
    Gfx_Text(210, y + 5, k_fax_zone[s->zone], &Gfx_Font10, dim, bg, GFX_ALIGN_RIGHT);
    snprintf(b, sizeof b, "%lu.%lu", (unsigned long)(f / 10u), (unsigned long)(f % 10u));
    if (nfreq(i) > 1) {                                         /* a button: another frequency */
        Gfx_RRectAA(FREQ_X, y + 2, FREQ_W, ROW_H - 5, 5, t->pill_on, bg);
        Gfx_Text(FREQ_X + 8, y + 5, b, &Gfx_Font10, t->pill_text, t->pill_on, GFX_ALIGN_LEFT);
        snprintf(b, sizeof b, "%d/%d", (sel ? F.freq : def_freq(i)) + 1, nfreq(i));
        Gfx_Text(FREQ_X + FREQ_W - 6, y + 5, b, &Gfx_Font10, t->pill_text, t->pill_on, GFX_ALIGN_RIGHT);
    } else {
        Gfx_Text(FREQ_X + 8, y + 5, b, &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
    }
}

static void draw_map(int r)
{
    const GfxTheme* t = Gfx_Theme();
    const int i = nth_map(F.sched_first + r), y = TOP + r * ROW_H;
    char b[40];
    if (i < 0) { row_bg(r, t->bg); return; }
    const uint16_t bg = (r & 1) ? t->panel_alt : t->panel;
    row_bg(r, bg);
    map_text(i, b, sizeof b);
    Gfx_Text(10, y + 4, b, &Gfx_Font12, t->text, bg, GFX_ALIGN_LEFT);
    wait_text(i, b, sizeof b);
    Gfx_Text(308, y + 5, b, &Gfx_Font10, wait_min(i) < 30 ? t->ok : t->text_dim, bg, GFX_ALIGN_RIGHT);
}

static void draw_scroll(int first, int count)
{
    const GfxTheme* t = Gfx_Theme();
    const int h = ROWS * ROW_H;
    Gfx_Fill(317, TOP, 3, h, t->panel_alt);
    if (count > ROWS) { Gfx_Fill(317, TOP + h * first / count, 3, h * ROWS / count, t->text_dim); }
}

static void draw_note(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[64];
    if (F.sched || !FaxApp_Next(0, b, sizeof b)) { snprintf(b, sizeof b, "%s", FaxApp_Note()); }
    Gfx_TextFixedField(6, NOTE_Y, 308, b, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
}

static void fax_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    int a;
    const int n = sched_range(&a);
    char b[48];
    Gfx_Fill(0, 0, GFX_SCR_W, 20, t->panel);
    Gfx_Fill(0, 20, GFX_SCR_W, 2, t->bg);
    Gfx_Fill(0, TOP, 4, ROWS * ROW_H, t->bg);
    Gfx_Fill(0, TOP + ROWS * ROW_H, GFX_SCR_W, GFX_SCR_H - TOP - ROWS * ROW_H, t->bg);
    if (F.sched) { snprintf(b, sizeof b, "%s %s: MAPAS DESDE AHORA", FaxApp_Call(), FaxApp_Place()); }
    else         { snprintf(b, sizeof b, "FAX: MAPAS DEL TIEMPO"); }
    Gfx_Text(6, 4, b, &Gfx_Font10, t->accent, t->panel, GFX_ALIGN_LEFT);
    snprintf(b, sizeof b, "%02u:%02uZ", F.min / 60u, F.min % 60u);
    Gfx_Text(314, 4, b, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_RIGHT);
    for (int r = 0; r < ROWS; r++) {
        if (F.sched) { draw_map(r); } else { draw_station(r); }
        Gfx_Fill(4, TOP + r * ROW_H + ROW_H - 1, 312, 1, t->bg);
    }
    if (F.sched && n == 0) { Gfx_Text(160, 100, "No se conoce su horario", &Gfx_Font12, t->text_dim, t->bg, GFX_ALIGN_CENTER); }
    draw_scroll(F.sched ? F.sched_first : F.first, F.sched ? n : FAX_STATIONS);
    draw_note();
    Widget_SoftKey(0, "OIR", WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(1, F.sched ? "SUBIR" : "FREC.+", (F.sched ? F.sched_first == 0 : nfreq(F.sel) < 2) ? WKEY_DISABLED : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(2, F.sched ? "BAJAR" : "HORARIO", F.sched && F.sched_first + ROWS >= n ? WKEY_DISABLED : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(3, F.sched ? "" : "ZONA", F.sched ? WKEY_DISABLED : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(4, F.sched ? "VOLVER" : "SALIR", WKEY_NORMAL, &Gfx_Font12);
    F.dirty = false;
}

/* ---------------------------------------------------------------- control */
static void select_st(int i)
{
    if (i < 0) { i = 0; }
    if (i >= FAX_STATIONS) { i = FAX_STATIONS - 1; }
    if (i != F.sel) { F.sel = (uint8_t)i; F.freq = (uint8_t)def_freq(i); }
    if (F.sel < F.first) { F.first = F.sel; }
    if (F.sel >= F.first + ROWS) { F.first = (uint8_t)(F.sel - ROWS + 1); }
    F.dirty = true;
}

static void sched_move(int d)
{
    int a;
    const int max = sched_range(&a) - ROWS;
    int f = F.sched_first + d;
    if (f > max) { f = max; }
    if (f < 0) { f = 0; }
    if (f != F.sched_first) { F.sched_first = (uint8_t)f; F.dirty = true; }
}

static bool fax_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: if (F.listen) { F.listen(); } return true;
    case BUTTON_F2_PRESSED: if (F.sched) { sched_move(-ROWS); } else { FaxApp_FreqStep(+1); } return true;
    case BUTTON_F3_PRESSED:
        if (F.sched) { sched_move(ROWS); } else { F.sched = true; F.sched_first = 0u; F.dirty = true; }
        return true;
    case BUTTON_F4_PRESSED:
        if (!F.sched) {                                          /* first station of the next zone */
            int i = F.sel;
            const uint8_t z = k_fax_st[i].zone;
            while (i < FAX_STATIONS && k_fax_st[i].zone == z) { i++; }
            i %= FAX_STATIONS;
            F.first = (uint8_t)(i > FAX_STATIONS - ROWS ? FAX_STATIONS - ROWS : i);
            select_st(i);
        }
        return true;
    case BUTTON_F5_PRESSED:
        if (F.sched) { F.sched = false; F.dirty = true; } else if (F.leave) { F.leave(); }
        return true;
    default: return false;
    }
}

static void fax_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    if (F.sched) { sched_move(delta > 0 ? 1 : -1); return; }
    if (enc == 2u) { FaxApp_FreqStep(delta); } else { select_st(F.sel + (delta > 0 ? 1 : -1)); }
}

static bool fax_on_touch(int x, int y, bool hold)
{
    if (y >= WIDGET_SOFTKEY_Y) {
        static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
        const int i = x / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < 5 && fax_on_key(k[i], hold);
    }
    if (y < TOP || y >= TOP + ROWS * ROW_H) { return false; }
    if (F.sched) { sched_move(y < TOP + ROWS * ROW_H / 2 ? -4 : 4); return true; }
    const int i = F.first + (y - TOP) / ROW_H;
    const bool same = i == F.sel;
    select_st(i);
    if (x >= FREQ_X - 4 && nfreq(i) > 1) { FaxApp_FreqStep(+1); }
    else if (same && F.listen)           { F.listen(); }          /* second touch: listen */
    return true;
}

static void fax_enter(void)  { F.sched = false; select_st(F.sel); }
static void fax_exit(void)   { }
static void fax_update(void) { if (F.dirty) { fax_draw_full(); } }

const Screen FaxList_Screen = { "FAX", fax_enter, fax_exit, fax_draw_full, fax_update, fax_on_key, fax_on_enc };
void FaxApp_RegisterTouch(void) { Screen_SetTouchHandler(&FaxList_Screen, fax_on_touch); }
