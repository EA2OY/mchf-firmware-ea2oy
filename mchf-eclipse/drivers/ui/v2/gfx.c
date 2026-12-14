/* EA2OY fork - UI v2 graphics layer on top of UiLcdHy28_* (no framebuffer). GPLv3.
 *
 * Everything is drawn against a known flat background colour, so anti-aliasing is done
 * by blending against that colour (no GRAM read-back). Text/icon rows are composed in
 * one small static line buffer and pushed with UiLcdHy28_BulkPixel_PutBuffer. */
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_icon.h"
#include "gfx_lcd.h"

static uint16_t linebuf[GFX_SCR_W];   /* 640 bytes: the only RAM used by this module */

/* ---------- colour helpers ---------- */

uint16_t Gfx_Blend16(uint16_t fg, uint16_t bg, uint8_t a)
{
    if (a == 0)  { return bg; }
    if (a >= 15) { return fg; }
    int fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb = fg & 31;
    int br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
    int r = br + ((fr - br) * a + (fr >= br ? 7 : -7)) / 15;
    int g = bgc + ((fgc - bgc) * a + (fgc >= bgc ? 7 : -7)) / 15;
    int b = bb + ((fb - bb) * a + (fb >= bb ? 7 : -7)) / 15;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void blend_table(uint16_t* t, uint16_t fg, uint16_t bg)
{
    for (int a = 0; a < 16; a++) { t[a] = Gfx_Blend16(fg, bg, (uint8_t)a); }
}

/* ---------- solid primitives ---------- */

void Gfx_Fill(int x, int y, int w, int h, uint16_t c)
{
    int x1 = x + w, y1 = y + h;
    if (x < 0) { x = 0; }
    if (y < 0) { y = 0; }
    if (x1 > GFX_SCR_W) { x1 = GFX_SCR_W; }
    if (y1 > GFX_SCR_H) { y1 = GFX_SCR_H; }
    if (x1 <= x || y1 <= y) { return; }
    UiLcdHy28_DrawFullRect((unsigned short)x, (unsigned short)y,
                           (unsigned short)(y1 - y), (unsigned short)(x1 - x), c);
}

void Gfx_HLine(int x, int y, int w, uint16_t c) { Gfx_Fill(x, y, w, 1, c); }
void Gfx_VLine(int x, int y, int h, uint16_t c) { Gfx_Fill(x, y, 1, h, c); }

void Gfx_Blit(int x, int y, int w, int h, const uint16_t* px)
{
    if (w <= 0 || h <= 0 || px == 0) { return; }
    int cx0 = x < 0 ? 0 : x, cy0 = y < 0 ? 0 : y;
    int cx1 = x + w > GFX_SCR_W ? GFX_SCR_W : x + w, cy1 = y + h > GFX_SCR_H ? GFX_SCR_H : y + h;
    if (cx1 <= cx0 || cy1 <= cy0) { return; }
    UiLcdHy28_BulkPixel_OpenWrite((unsigned short)cx0, (unsigned short)(cx1 - cx0),
                                  (unsigned short)cy0, (unsigned short)(cy1 - cy0));
    for (int row = cy0; row < cy1; row++) {
        UiLcdHy28_BulkPixel_PutBuffer((uint16_t*)(uintptr_t)(px + (row - y) * w + (cx0 - x)),
                                      (uint32_t)(cx1 - cx0));
    }
    UiLcdHy28_BulkPixel_CloseWrite();
}

/* ---------- rounded rectangles ---------- */

#define RR_MAX 8

/* Coverage (0..15) of the corner pixel (i,j), i,j in 0..r-1 counted from the outer corner,
 * for a circle of radius r centred at (r,r). 4x4 sub-sampling in integer arithmetic. */
static uint8_t corner_cov(int i, int j, int r)
{
    int n = 0;
    for (int sy = 0; sy < 4; sy++) {
        int dy = r * 8 - (j * 8 + sy * 2 + 1);
        for (int sx = 0; sx < 4; sx++) {
            int dx = r * 8 - (i * 8 + sx * 2 + 1);
            if (dx * dx + dy * dy <= r * r * 64) { n++; }
        }
    }
    return (uint8_t)((n * 15 + 8) / 16);
}

static int clamp_radius(int w, int h, int r)
{
    if (r > RR_MAX) { r = RR_MAX; }
    if (r > w / 2) { r = w / 2; }
    if (r > h / 2) { r = h / 2; }
    return r < 0 ? 0 : r;
}

void Gfx_RRectAA(int x, int y, int w, int h, int r, uint16_t c, uint16_t bg)
{
    r = clamp_radius(w, h, r);
    if (w <= 0 || h <= 0) { return; }
    if (r == 0) { Gfx_Fill(x, y, w, h, c); return; }
    uint16_t tab[16];
    uint8_t cov[RR_MAX][RR_MAX];
    blend_table(tab, c, bg);
    for (int j = 0; j < r; j++) {
        for (int i = 0; i < r; i++) { cov[j][i] = corner_cov(i, j, r); }
    }
    if (h > 2 * r) { Gfx_Fill(x, y + r, w, h - 2 * r, c); }
    for (int side = 0; side < 2; side++) {
        for (int j = 0; j < r; j++) {
            int yy = side == 0 ? y + j : y + h - 1 - j;
            if (yy < 0 || yy >= GFX_SCR_H) { continue; }
            /* compose the row into linebuf (clipped to the screen) */
            int x0 = x < 0 ? 0 : x, x1 = x + w > GFX_SCR_W ? GFX_SCR_W : x + w;
            if (x1 <= x0) { continue; }
            for (int px = x0; px < x1; px++) {
                int rel = px - x, a;
                if (rel < r) { a = cov[j][rel]; }
                else if (rel >= w - r) { a = cov[j][w - 1 - rel]; }
                else { a = 15; }
                linebuf[px - x0] = tab[a];
            }
            UiLcdHy28_BulkPixel_OpenWrite((unsigned short)x0, (unsigned short)(x1 - x0),
                                          (unsigned short)yy, 1);
            UiLcdHy28_BulkPixel_PutBuffer(linebuf, (uint32_t)(x1 - x0));
            UiLcdHy28_BulkPixel_CloseWrite();
        }
    }
}

/* Non-AA variant: pixels with coverage >= 50% only, drawn as one fill per corner row. */
void Gfx_RRect(int x, int y, int w, int h, int r, uint16_t c)
{
    r = clamp_radius(w, h, r);
    if (w <= 0 || h <= 0) { return; }
    if (r == 0) { Gfx_Fill(x, y, w, h, c); return; }
    if (h > 2 * r) { Gfx_Fill(x, y + r, w, h - 2 * r, c); }
    for (int j = 0; j < r; j++) {
        int s = 0;
        while (s < r && corner_cov(s, j, r) < 8) { s++; }
        Gfx_Fill(x + s, y + j, w - 2 * s, 1, c);
        Gfx_Fill(x + s, y + h - 1 - j, w - 2 * s, 1, c);
    }
}

/* ---------- 4 bpp bitmap rows ---------- */

/* Composite one row of a 4 bpp bitmap into linebuf[] at column px0 (relative to the buffer
 * start, may be negative / run past the end: clipped to [0,len)). */
static void put_row4(const uint8_t* row, int w, int px0, int len, const uint16_t* tab)
{
    int c0 = 0, c1 = w;
    if (px0 < 0) { c0 = -px0; }
    if (px0 + c1 > len) { c1 = len - px0; }
    for (int c = c0; c < c1; c++) {
        uint8_t b = row[c >> 1];
        uint8_t a = (c & 1) ? (b & 15) : (b >> 4);
        if (a) { linebuf[px0 + c] = tab[a]; }
    }
}

/* ---------- text ---------- */

static const GfxGlyph* glyph_of(const GfxFont* f, unsigned char ch)
{
    if (ch < f->first || ch > f->last) { return 0; }
    return &f->glyphs[ch - f->first];
}

int Gfx_TextWidth(const char* s, const GfxFont* f)
{
    int w = 0;
    if (!s || !f) { return 0; }
    for (; *s; s++) {
        const GfxGlyph* g = glyph_of(f, (unsigned char)*s);
        if (g) { w += g->adv; }
    }
    return w;
}

/* Draw a run inside the field (fx, fy, fw x font height); the text starts at fx + tx.
 * The whole field is one LCD window, composed row by row. */
static void draw_run(int fx, int fy, int fw, int tx, const char* s, const GfxFont* f,
                     uint16_t fg, uint16_t bg)
{
    int fh = f->height;
    int x0 = fx < 0 ? 0 : fx, x1 = fx + fw > GFX_SCR_W ? GFX_SCR_W : fx + fw;
    int y0 = fy < 0 ? 0 : fy, y1 = fy + fh > GFX_SCR_H ? GFX_SCR_H : fy + fh;
    if (x1 <= x0 || y1 <= y0) { return; }
    int len = x1 - x0;
    uint16_t tab[16];
    blend_table(tab, fg, bg);

    UiLcdHy28_BulkPixel_OpenWrite((unsigned short)x0, (unsigned short)len,
                                  (unsigned short)y0, (unsigned short)(y1 - y0));
    for (int y = y0; y < y1; y++) {
        int line = y - fy;
        for (int i = 0; i < len; i++) { linebuf[i] = bg; }
        int pen = fx + tx - x0;   /* pen position relative to linebuf[0] */
        for (const char* p = s; *p && pen < len; p++) {
            const GfxGlyph* g = glyph_of(f, (unsigned char)*p);
            if (!g) { continue; }
            if (g->w) {
                int gx = pen + g->xoff;
                if (gx < len && gx + g->w > 0) {
                    const uint8_t* row = f->data + g->off + line * ((g->w + 1) >> 1);
                    put_row4(row, g->w, gx, len, tab);
                }
            }
            pen += g->adv;
        }
        UiLcdHy28_BulkPixel_PutBuffer(linebuf, (uint32_t)len);
    }
    UiLcdHy28_BulkPixel_CloseWrite();
}

static int align_offset(int avail, int tw, uint8_t align)
{
    if (align == GFX_ALIGN_CENTER) { return (avail - tw) / 2; }
    if (align == GFX_ALIGN_RIGHT)  { return avail - tw; }
    return 0;
}

int Gfx_Text(int x, int y, const char* s, const GfxFont* f, uint16_t fg, uint16_t bg, uint8_t align)
{
    if (!s || !f) { return 0; }
    int tw = Gfx_TextWidth(s, f);
    if (tw <= 0) { return 0; }
    int x0 = x;
    if (align == GFX_ALIGN_CENTER) { x0 = x - tw / 2; }
    else if (align == GFX_ALIGN_RIGHT) { x0 = x - tw; }
    /* glyph bitmaps may overhang the advance box by their bearings: widen the field */
    int lo = 0, hi = 0, pen = 0;
    for (const char* p = s; *p; p++) {
        const GfxGlyph* g = glyph_of(f, (unsigned char)*p);
        if (!g) { continue; }
        if (g->w) {
            if (pen + g->xoff < lo) { lo = pen + g->xoff; }
            if (pen + g->xoff + g->w > hi) { hi = pen + g->xoff + g->w; }
        }
        pen += g->adv;
    }
    if (hi < tw) { hi = tw; }
    draw_run(x0 + lo, y, hi - lo, -lo, s, f, fg, bg);
    return tw;
}

int Gfx_TextFixedField(int x, int y, int w, const char* s, const GfxFont* f,
                       uint16_t fg, uint16_t bg, uint8_t align)
{
    if (!f || w <= 0) { return 0; }
    int tw = s ? Gfx_TextWidth(s, f) : 0;
    draw_run(x, y, w, align_offset(w, tw, align), s ? s : "", f, fg, bg);
    return tw;
}

/* ---------- icons ---------- */

void Gfx_Icon(int x, int y, const GfxIcon* ic, uint16_t fg, uint16_t bg)
{
    if (!ic || ic->w == 0 || ic->h == 0) { return; }
    int x0 = x < 0 ? 0 : x, x1 = x + ic->w > GFX_SCR_W ? GFX_SCR_W : x + ic->w;
    int y0 = y < 0 ? 0 : y, y1 = y + ic->h > GFX_SCR_H ? GFX_SCR_H : y + ic->h;
    if (x1 <= x0 || y1 <= y0) { return; }
    uint16_t tab[16];
    blend_table(tab, fg, bg);
    int stride = (ic->w + 1) >> 1;
    UiLcdHy28_BulkPixel_OpenWrite((unsigned short)x0, (unsigned short)(x1 - x0),
                                  (unsigned short)y0, (unsigned short)(y1 - y0));
    for (int yy = y0; yy < y1; yy++) {
        for (int i = 0; i < x1 - x0; i++) { linebuf[i] = bg; }
        put_row4(ic->data + (yy - y) * stride, ic->w, x - x0, x1 - x0, tab);
        UiLcdHy28_BulkPixel_PutBuffer(linebuf, (uint32_t)(x1 - x0));
    }
    UiLcdHy28_BulkPixel_CloseWrite();
}
