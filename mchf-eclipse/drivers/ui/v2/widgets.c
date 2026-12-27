/* EA2OY fork - UI v2 widgets. GPLv3. */
#include "widgets.h"

#define PILL_PAD 5

/* ---------------------------------------------------------------- Pill */

int Widget_PillWidth(const char* s, const GfxFont* f)
{
    return Gfx_TextWidth(s, f) + 2 * PILL_PAD;
}

int Widget_Pill(int x, int y, int h, const char* s, const GfxFont* f,
                uint16_t fg, uint16_t bg, uint16_t surround)
{
    int w = Widget_PillWidth(s, f);
    Gfx_RRectAA(x, y, w, h, h / 2 > 6 ? 6 : h / 2, bg, surround);
    Gfx_Text(x + w / 2, y + (h - f->height) / 2, s, f, fg, bg, GFX_ALIGN_CENTER);
    return w;
}

static void pill_colours(uint8_t state, uint16_t* fg, uint16_t* bg)
{
    const GfxTheme* t = Gfx_Theme();
    switch (state) {
    case WPILL_ON:     *fg = t->pill_text; *bg = t->pill_on; break;
    case WPILL_OK:     *fg = t->on_accent; *bg = t->ok;      break;
    case WPILL_WARN:   *fg = t->on_accent; *bg = t->warn;    break;
    case WPILL_ALERT:  *fg = t->pill_text; *bg = t->alert;   break;
    case WPILL_ACCENT: *fg = t->on_accent; *bg = t->accent;  break;
    default:           *fg = t->text_dim;  *bg = t->pill_off; break;
    }
}

int Widget_PillState(int x, int y, int h, const char* s, const GfxFont* f,
                     uint8_t state, uint16_t surround)
{
    uint16_t fg, bg;
    pill_colours(state, &fg, &bg);
    return Widget_Pill(x, y, h, s, f, fg, bg, surround);
}

/* ---------------------------------------------------------------- BarMeter */

#define SEG_OFF  0
#define SEG_LIT  1
#define SEG_PEAK 2

static int seg_x(const WBarMeter* m, int i) { return m->x + (i * m->w) / m->nseg; }

static int bar_h(const WBarMeter* m)
{
    return (m->marks && m->nmarks) ? m->h - (m->font->height + 1) : m->h;
}

/* number of lit segments for a value, and the peak segment index (-1 = none) */
static int lit_segs(const WBarMeter* m, int v)
{
    if (v < 0) { v = 0; }
    if (v > m->max) { v = m->max; }
    return (v * m->nseg + m->max / 2) / m->max;
}

static uint8_t seg_state(const WBarMeter* m, int i, int value, int peak)
{
    int lit = lit_segs(m, value);
    int pk = lit_segs(m, peak) - 1;
    if (i < lit) { return SEG_LIT; }
    if (i == pk && pk >= 0) { return SEG_PEAK; }
    return SEG_OFF;
}

static void draw_seg(const WBarMeter* m, int i, uint8_t st)
{
    const GfxTheme* t = Gfx_Theme();
    uint16_t c = t->panel_alt;
    if (st != SEG_OFF) {
        c = t->ok;
        if (m->warn_seg && i >= m->warn_seg) { c = t->warn; }
        if (m->alert_seg && i >= m->alert_seg) { c = t->alert; }
        if (st == SEG_PEAK) { c = t->text; }
    }
    int x0 = seg_x(m, i), x1 = seg_x(m, i + 1) - 1;
    Gfx_Fill(x0, m->y, x1 - x0, bar_h(m), c);
}

void Widget_BarMeter(WBarMeter* m, int value, int peak)
{
    const GfxTheme* t = Gfx_Theme();
    if (m->nseg == 0 || m->nseg > 64 || m->max <= 0) { return; }
    if (peak < value) { peak = value; }
    bool full = m->drawn_val < 0;
    if (full) {
        Gfx_Fill(m->x, m->y, m->w, m->h, t->bg);   /* frame: clears gaps and scale area */
        if (m->marks && m->nmarks && m->font) {
            int ty = m->y + bar_h(m) + 1;
            for (int k = 0; k < m->nmarks; k++) {
                int cx = m->x + (m->marks[k].pos * m->w) / m->max;
                Gfx_Text(cx, ty, m->marks[k].label, m->font, t->text_dim, t->bg, GFX_ALIGN_CENTER);
            }
        }
    }
    for (int i = 0; i < m->nseg; i++) {
        uint8_t ns = seg_state(m, i, value, peak);
        if (full || ns != seg_state(m, i, m->drawn_val, m->drawn_peak)) { draw_seg(m, i, ns); }
    }
    m->drawn_val = (int16_t)value;
    m->drawn_peak = (int16_t)peak;
}

/* ---------------------------------------------------------------- SoftKeys */

void Widget_SoftKey(int index, const char* label, uint8_t state, const GfxFont* f)
{
    const GfxTheme* t = Gfx_Theme();
    uint16_t bg = t->panel, fg = t->text;
    if (state == WKEY_ACTIVE)   { bg = t->accent; fg = t->on_accent; }
    if (state == WKEY_DISABLED || !label || !label[0]) { bg = t->panel_alt; fg = t->text_dim; }
    int x = 1 + index * (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
    Gfx_RRectAA(x, WIDGET_SOFTKEY_Y, WIDGET_SOFTKEY_W, WIDGET_SOFTKEY_H, 4, bg, t->bg);
    if (label && label[0]) {
        Gfx_Text(x + WIDGET_SOFTKEY_W / 2, WIDGET_SOFTKEY_Y + (WIDGET_SOFTKEY_H - f->height) / 2,
                 label, f, fg, bg, GFX_ALIGN_CENTER);
    }
}

void Widget_SoftKeys(const char* const labels[WIDGET_SOFTKEY_COUNT], uint8_t active_mask,
                     const GfxFont* f)
{
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) {
        Widget_SoftKey(i, labels[i], (active_mask >> i) & 1 ? WKEY_ACTIVE : WKEY_NORMAL, f);
    }
}

/* ---------------------------------------------------------------- ListView */

int Widget_ListViewScrollTo(const WListView* lv, int count, int first, int selected)
{
    if (selected < first) { first = selected; }
    if (selected >= first + lv->rows) { first = selected - lv->rows + 1; }
    if (first > count - lv->rows) { first = count - lv->rows; }
    return first < 0 ? 0 : first;
}

void Widget_ListViewRow(const WListView* lv, const char* const* items, const char* const* values,
                        int count, int first, int selected, int vrow)
{
    const GfxTheme* t = Gfx_Theme();
    int idx = first + vrow;
    int y = lv->y + vrow * lv->row_h;
    int tw = lv->w - 6;                       /* leave room for the scroll thumb */
    int ty = y + (lv->row_h - lv->font->height) / 2;
    if (idx >= count) {
        Gfx_Fill(lv->x, y, lv->w, lv->row_h, t->bg);
        return;
    }
    bool sel = idx == selected;
    uint16_t bg = sel ? t->accent : ((idx & 1) ? t->panel_alt : t->panel);
    uint16_t fg = sel ? t->on_accent : t->text;
    Gfx_Fill(lv->x, y, 4, lv->row_h, bg);     /* left padding */
    int lw = tw - 8 - lv->value_w;
    Gfx_TextFixedField(lv->x + 4, ty, lw, items[idx], lv->font, fg, bg, GFX_ALIGN_LEFT);
    if (lv->value_w > 0) {
        Gfx_TextFixedField(lv->x + 4 + lw, ty, lv->value_w, values ? values[idx] : "", lv->font,
                           sel ? t->on_accent : t->accent, bg, GFX_ALIGN_RIGHT);
    }
    Gfx_Fill(lv->x + tw - 4, y, 4, lv->row_h, bg);           /* right padding */
    /* rows are not repainted above/below the text: vertical padding */
    Gfx_Fill(lv->x + 4, y, lw + lv->value_w, ty - y, bg);
    int below = y + lv->row_h - (ty + lv->font->height);
    if (below > 0) { Gfx_Fill(lv->x + 4, ty + lv->font->height, lw + lv->value_w, below, bg); }
}

void Widget_ListView(const WListView* lv, const char* const* items, const char* const* values,
                     int count, int first, int selected)
{
    const GfxTheme* t = Gfx_Theme();
    for (int r = 0; r < lv->rows; r++) {
        Widget_ListViewRow(lv, items, values, count, first, selected, r);
    }
    /* scroll thumb: 4 px track at the right edge */
    int th = lv->rows * lv->row_h;
    int tx = lv->x + lv->w - 4;
    Gfx_Fill(tx, lv->y, 4, th, t->panel_alt);
    if (count > lv->rows) {
        int len = th * lv->rows / count;
        if (len < 6) { len = 6; }
        int pos = (th - len) * first / (count - lv->rows);
        Gfx_Fill(tx, lv->y + pos, 4, len, t->text_dim);
    }
}

/* ---------------------------------------------------------------- StatusBar */

#define SB_CLOCK_W WIDGET_CLOCK_W
#define SB_VOLT_W  WIDGET_VOLT_W

static const GfxFont* sb_font(void);

void Widget_StatusBarClock(const char* clock)
{
    const GfxTheme* t = Gfx_Theme();
    const GfxFont* f = sb_font();
    int x = GFX_SCR_W - 3 - SB_VOLT_W - 4 - SB_CLOCK_W;
    Gfx_TextFixedField(x, (WIDGET_STATUSBAR_H - f->height) / 2, SB_CLOCK_W, clock, f,
                       t->text, t->panel, GFX_ALIGN_RIGHT);
}

void Widget_StatusBar(const WPill* pills, int npills, const char* clock,
                      const char* volts, uint8_t volts_state)
{
    const GfxTheme* t = Gfx_Theme();
    const GfxFont* f = sb_font();
    int x = 3;
    Gfx_Fill(0, 0, GFX_SCR_W, 2, t->panel);                                   /* strips above/below pills */
    Gfx_Fill(0, WIDGET_STATUSBAR_H - 2, GFX_SCR_W, 2, t->panel);
    Gfx_Fill(0, 2, 3, WIDGET_STATUSBAR_H - 4, t->panel);
    for (int i = 0; i < npills; i++) {
        if (i) { Gfx_Fill(x, 2, 3, WIDGET_STATUSBAR_H - 4, t->panel); x += 3; }     /* same places as the touch zones */
        x += Widget_PillState(x, 2, WIDGET_STATUSBAR_H - 4, pills[i].text, f, pills[i].state, t->panel);
    }
    int right = GFX_SCR_W - 3 - SB_VOLT_W - 4 - SB_CLOCK_W;
    if (x < right) { Gfx_Fill(x, 2, right - x, WIDGET_STATUSBAR_H - 4, t->panel); }
    Gfx_Fill(right, 2, GFX_SCR_W - right, WIDGET_STATUSBAR_H - 4, t->panel);
    Widget_StatusBarClock(clock);
    uint16_t vc = volts_state == WPILL_ALERT ? t->alert : (volts_state == WPILL_WARN ? t->warn : t->text_dim);
    Gfx_TextFixedField(GFX_SCR_W - 3 - SB_VOLT_W, (WIDGET_STATUSBAR_H - f->height) / 2, SB_VOLT_W,
                       volts, f, vc, t->panel, GFX_ALIGN_RIGHT);
}

/* ---------------------------------------------------------------- ValueBar */

void Widget_ValueBar(int x, int y, int w, int h, int n, const char* const* labels,
                     const char* const* values, int active, const GfxFont* f)
{
    const GfxTheme* t = Gfx_Theme();
    if (n <= 0) { return; }
    int ty = y + (h - f->height) / 2;
    for (int i = 0; i < n; i++) {
        int cx0 = x + (i * w) / n, cx1 = x + ((i + 1) * w) / n - (i + 1 < n ? 2 : 0);
        int cw = cx1 - cx0;
        bool act = i == active;
        uint16_t bg = act ? t->accent : t->panel;
        int lw = Gfx_TextWidth(labels[i], f);
        Gfx_Fill(cx0, y, cw, ty - y, bg);
        Gfx_Fill(cx0, ty + f->height, cw, y + h - (ty + f->height), bg);
        Gfx_TextFixedField(cx0, ty, 6 + lw, labels[i], f, act ? t->on_accent : t->text_dim, bg, GFX_ALIGN_RIGHT);
        Gfx_Fill(cx0 + 6 + lw, ty, 6, f->height, bg);
        Gfx_TextFixedField(cx0 + 6 + lw + 6, ty, cw - 12 - lw, values[i], f, act ? t->on_accent : t->text,
                           bg, GFX_ALIGN_LEFT);
        if (i + 1 < n) { Gfx_Fill(cx1, y, 2, h, t->bg); }
    }
}

/* ---------------------------------------------------------------- font hook */

#include "gfx_fonts_gen.h"
static const GfxFont* sb_font(void) { return &Gfx_Font10; }
