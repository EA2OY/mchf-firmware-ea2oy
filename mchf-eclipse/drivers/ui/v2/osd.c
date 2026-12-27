/* EA2OY fork - UI v2 Icom-style value popup (OSD / toast). GPLv3. */
#include "osd.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include <string.h>

#define OSD_MAX_LINE 36

static struct {
    bool     visible;
    bool     is_msg;
    uint8_t  event;
    char     label[14];
    char     value[18];
    char     line1[OSD_MAX_LINE];
    char     line2[OSD_MAX_LINE];
    int      bar;
    uint32_t expire_ms;
} o;

static int s_pop_y = 79;
int  Osd_Y(void)     { return s_pop_y; }
void Osd_SetY(int y) { s_pop_y = y; }

void Osd_Reset(void)
{
    memset(&o, 0, sizeof o);
    o.bar = -1;
}

static void copy_n(char* dst, size_t cap, const char* src)
{
    size_t n = 0;
    while (src && n + 1 < cap && src[n] != '\0') { dst[n] = src[n]; n++; }
    dst[n] = '\0';
}

void Osd_Show(const char* label, const char* value, int bar_pct, uint32_t now_ms)
{
    if (bar_pct > 100) { bar_pct = 100; }
    if (bar_pct < 0) { bar_pct = -1; }
    bool full = !o.visible || o.is_msg || strncmp(o.label, label ? label : "", sizeof o.label - 1) != 0 ||
                ((o.bar < 0) != (bar_pct < 0));
    bool changed = full || strncmp(o.value, value ? value : "", sizeof o.value - 1) != 0 || o.bar != bar_pct;
    o.is_msg = false;
    copy_n(o.label, sizeof o.label, label);
    copy_n(o.value, sizeof o.value, value);
    o.bar = bar_pct;
    o.visible = true;
    o.expire_ms = now_ms + OSD_SHOW_MS;
    if (full) {
        o.event = OSD_EV_FULL;
    } else if (changed && o.event != OSD_EV_FULL) {
        o.event = OSD_EV_VALUE;
    }
}

void Osd_ShowMsg(const char* text, uint32_t now_ms)
{
    const char* nl = text ? strchr(text, '\n') : NULL;
    size_t n1 = text ? (nl ? (size_t)(nl - text) : strlen(text)) : 0;
    if (n1 >= sizeof o.line1) { n1 = sizeof o.line1 - 1; }
    if (n1 > 0) { memcpy(o.line1, text, n1); }
    o.line1[n1] = '\0';
    copy_n(o.line2, sizeof o.line2, nl ? nl + 1 : "");
    o.is_msg = true;
    o.bar = -1;
    o.label[0] = '\0';
    o.value[0] = '\0';
    o.visible = true;
    o.expire_ms = now_ms + OSD_MSG_MS;
    o.event = OSD_EV_FULL;
}

void Osd_Tick(uint32_t now_ms)
{
    if (o.visible && (int32_t)(now_ms - o.expire_ms) >= 0) {
        o.visible = false;
        o.event = OSD_EV_EXPIRED;
    }
}

bool Osd_Visible(void)
{
    return o.visible;
}

uint8_t Osd_TakeEvent(void)
{
    uint8_t e = o.event;
    o.event = OSD_EV_NONE;
    return e;
}

static void draw_bar(const GfxTheme* t)
{
    const int bx = POP_X + 10, bw = POP_W - 20, by = POP_Y + POP_H - 12, bh = 6;
    int fill = (bw * (o.bar < 0 ? 0 : o.bar)) / 100;
    if (fill > 0) { Gfx_Fill(bx, by, fill, bh, t->accent); }
    if (fill < bw) { Gfx_Fill(bx + fill, by, bw - fill, bh, t->panel_alt); }
}

void Osd_Draw(bool full)
{
    if (!o.visible) { return; }
    const GfxTheme* t = Gfx_Theme();
    if (full) {
        Gfx_RRectAA(POP_X, POP_Y, POP_W, POP_H, 6, o.is_msg ? t->warn : t->accent, t->panel_alt);
        Gfx_RRectAA(POP_X + 1, POP_Y + 1, POP_W - 2, POP_H - 2, 5, t->panel, o.is_msg ? t->warn : t->accent);
    }
    if (o.is_msg) {
        const bool two = o.line2[0] != '\0';
        const int y1 = two ? POP_Y + 5 : POP_Y + (POP_H - Gfx_Font12.height) / 2;
        Gfx_TextFixedField(POP_X + 6, y1, POP_W - 12, o.line1, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_CENTER);
        if (two) {
            Gfx_TextFixedField(POP_X + 6, POP_Y + 5 + Gfx_Font12.height + 3, POP_W - 12, o.line2,
                               &Gfx_Font12, t->text, t->panel, GFX_ALIGN_CENTER);
        }
        return;
    }
    const bool bar = o.bar >= 0;
    const int ly = bar ? POP_Y + 6 : POP_Y + (POP_H - Gfx_Font10.height) / 2;
    const int vy = bar ? POP_Y + 4 : POP_Y + (POP_H - Gfx_Font16.height) / 2;
    if (full) {
        Gfx_TextFixedField(POP_X + 10, ly, 82, o.label, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);
    }
    Gfx_TextFixedField(POP_X + POP_W - 10 - 100, vy, 100, o.value, &Gfx_Font16, t->text, t->panel, GFX_ALIGN_RIGHT);
    if (bar) { draw_bar(t); }
}
