/* EA2OY fork - FENIX boot splash. GPLv3.
 * Based on UHSDR (DF8OE and contributors). Layout (320x240):
 *   rows   0..135  glow background + phoenix mark (96x96) + wordmark, composed line by line (stack line buffer)
 *   rows 136..239  flat background: tagline, info block, problem panel, progress bar + stage text
 * Animation: a cyan spectrum rises, collapses into the 7+7 wing bars, turns ember, cross-fades into the
 * phoenix sprite while the wordmark fades in. */
#include <stddef.h>
#include <string.h>
#include "splash.h"
#include "splash_assets_gen.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"

#define SCR_W        320
#define REGION_H     136          /* animated region: rows 0..135 */
#define LOGO_X       ((SCR_W - 96) / 2)
#define LOGO_Y       0
#define WORD_Y       95
#define GLOW_CX      160
#define GLOW_CY      50
#define GLOW_K       2268         /* 65536*256 / R^2 with R = 86 (vertical radius), x is halved */
#define N_EXTRA      25           /* extra spectrum bars per side, outside the wing bars */
#define N_BARS       (1 + 2 * (SPLASH_NBARS + N_EXTRA))
#define COMMON_BASE  74           /* baseline of the free spectrum (logo rows) */
#define ANIM_STEP    8            /* frame step when no clock is available (t units of 1/256) */

#define BG           GFX_RGB(8, 8, 16)
#define C_TAG        GFX_RGB(255, 190, 84)
#define C_TEXT       GFX_RGB(232, 236, 242)
#define C_DIM        GFX_RGB(128, 138, 152)
#define C_CYAN       GFX_RGB(43, 224, 242)
#define C_WARN       GFX_RGB(255, 176, 0)
#define C_ALERT      GFX_RGB(230, 50, 40)
#define C_PANEL_WARN GFX_RGB(44, 20, 6)
#define C_PANEL_INFO GFX_RGB(8, 34, 44)
#define C_TRACK      GFX_RGB(36, 40, 50)

#define TAG_Y        137
#define INFO_Y       154
#define PANEL_X      16
#define PANEL_Y      196
#define PANEL_W      288
#define PANEL_H      28
#define BAR_X        20
#define BAR_Y        232
#define BAR_W        170
#define BAR_H        3
#define STAGE_X      198
#define STAGE_Y      227
#define STAGE_W      102

static struct {
    SplashInfo info;
    bool    active;
    bool    problems;
    uint8_t nlines;               /* total entries logged (problems + notices) */
    uint8_t kind[2];              /* 0 problem, 1 notice (the two latest entries) */
    uint8_t num[2];
    char    line[2][52];
    int     pct;                  /* bar fill in px */
} S;

/* ------------------------------------------------------------------ helpers */

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void scat(char* d, size_t cap, const char* s)
{
    size_t n = strlen(d);
    if (!s) { return; }
    while (*s && n + 1 < cap) { d[n++] = *s++; }
    d[n] = 0;
}

/* shorten s (in place) with ".." until it fits maxw px */
static void fit(char* s, const GfxFont* f, int maxw)
{
    size_t n = strlen(s);
    while (n > 3 && Gfx_TextWidth(s, f) > maxw) {
        n--;
        s[n] = 0;
        s[n - 1] = '.';
        s[n - 2] = '.';
    }
}

static uint32_t hash8(uint32_t i, uint32_t k)
{
    uint32_t h = i * 0x9E3779B1u ^ (k * 0x85EBCA6Bu + 0x1234567u);
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h & 255u;
}

/* decelerating ease, u and result 0..256 */
static int ease(int u) { u = clampi(u, 0, 256); return (u * (512 - u)) >> 8; }
static int lerpi(int a, int b, int s) { return a + (((b - a) * s) >> 8); }

/* ------------------------------------------------------------------ RLE sprite decoder */

typedef struct { const uint8_t* p; } Dec;

static void dec_skip_row(Dec* d, const SplashSprite* s)
{
    int x = 0;
    while (x < s->w) { x += d->p[0]; d->p += 3; }
}

/* blend one sprite row into line[] at x0 with global alpha ga (0..15) */
static void dec_blend_row(Dec* d, const SplashSprite* s, uint16_t* line, int x0, int ga)
{
    int x = 0;
    while (x < s->w) {
        int run = d->p[0], a = d->p[2];
        if (a) {
            uint16_t c = s->pal[d->p[1]];
            int aa = (ga >= 15) ? a : (a * ga + 7) / 15;
            if (aa) {
                for (int k = 0; k < run; k++) {
                    int X = x0 + x + k;
                    if ((unsigned)X < SCR_W) { line[X] = Gfx_Blend16(c, line[X], (uint8_t)aa); }
                }
            }
        }
        x += run;
        d->p += 3;
    }
}

/* ------------------------------------------------------------------ background */

static const uint8_t bayer4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

/* elliptic ember glow (dithered), gain 0..16 */
static void bg_row(uint16_t* line, int y, int gain)
{
    const int GR = 120, GG = 46, GB = 12;       /* glow peak colour */
    const int BR = 8, BGG = 8, BB = 16;
    int dy = y - GLOW_CY;
    int dy2 = dy * dy;
    for (int x = 0; x < SCR_W; x++) {
        int dx = x - GLOW_CX;
        int q = (((dx * dx) >> 2) + dy2) * GLOW_K >> 16;
        if (q >= 256 || gain == 0) { line[x] = BG; continue; }
        int u = 256 - q;
        int g = ((u * u) >> 8) * gain >> 4;       /* 0..256 */
        int bt = bayer4[((y & 3) << 2) | (x & 3)];
        int r = (BR + (((GR - BR) * g) >> 8) + (bt >> 1)) >> 3;
        int gg = (BGG + (((GG - BGG) * g) >> 8) + (bt >> 2)) >> 2;
        int b = (BB + (((GB - BB) * g) >> 8) + (bt >> 1)) >> 3;
        line[x] = (uint16_t)((imin(r, 31) << 11) | (imin(gg, 63) << 5) | imin(b, 31));
    }
}

/* ------------------------------------------------------------------ animation frame */

typedef struct {
    int16_t cx[N_BARS];       /* bar centre x */
    uint8_t top[N_BARS];      /* first row of the bar */
    uint8_t bot[N_BARS];      /* row after the last */
    uint8_t half[N_BARS];     /* half width */
    uint8_t wing[N_BARS];     /* 1: wing bar (changes colour while morphing) */
} Bars;

static void bars_setup(Bars* B, int t)
{
    int rise = ease(clampi(t, 0, 96) * 256 / 96);
    int s = ease(clampi((t - 96) * 256 / 64, 0, 256));
    uint32_t key = (uint32_t)(clampi(t, 0, 96) >> 3);
    for (int b = 0; b < N_BARS; b++) {
        int dx, tgt_h, tgt_base, wing = 0, half = 1;
        if (b == 0) {
            dx = 0; half = 2; tgt_h = 0; tgt_base = COMMON_BASE;
        } else {
            int k = (b - 1) % (SPLASH_NBARS + N_EXTRA);
            int left = (b - 1) >= (SPLASH_NBARS + N_EXTRA);
            if (k < SPLASH_NBARS) {
                dx = splash_bar_dx[k];
                tgt_base = splash_bar_base[k];
                tgt_h = splash_bar_base[k] - splash_bar_tip[k];
                wing = 1;
            } else {
                dx = splash_bar_dx[SPLASH_NBARS - 1] + 5 * (k - SPLASH_NBARS + 1);
                tgt_base = COMMON_BASE;
                tgt_h = 0;
            }
            if (left) { dx = -dx; }
        }
        int adx = dx < 0 ? -dx : dx;
        int env = 66 - adx * 50 / 160;
        int n = (env * (102 + (int)((hash8((uint32_t)b, key) * 154u) >> 8))) >> 8;
        int h = (n * rise) >> 8;
        h = lerpi(h, tgt_h, s);
        int base = lerpi(COMMON_BASE, tgt_base, s);
        int bot = LOGO_Y + base;
        int top = bot - h;
        B->cx[b] = (int16_t)(GLOW_CX + dx);
        B->top[b] = (uint8_t)clampi(top, 0, 255);
        B->bot[b] = (uint8_t)clampi(bot, 0, 255);
        B->half[b] = (uint8_t)half;
        B->wing[b] = (uint8_t)wing;
        if (h <= 0) { B->top[b] = B->bot[b]; }
    }
}

static void render_rows(int y0, int y1, int t)
{
    uint16_t line[SCR_W];
    Bars B;
    int gain = 4 + ((t * 10) >> 8);
    int s = ease(clampi((t - 96) * 256 / 64, 0, 256));
    int mix = 15 - ((s * 15) >> 8);                       /* 15: cyan ... 0: ember */
    int la = t > 160 ? clampi((t - 160) * 15 / 96, 0, 15) : 0;   /* logo alpha */
    int ba = 15 - la;                                      /* bar alpha */
    int wa = t > 192 ? clampi((t - 192) * 15 / 64, 0, 15) : 0;   /* wordmark alpha */
    const SplashSprite* L = &splash_logo;
    const SplashSprite* Wd = &splash_word;
    int word_x = (SCR_W - Wd->w) / 2;
    Dec dl, dw;
    dl.p = L->rle;
    dw.p = Wd->rle;
    for (int r = 0; r < y0 - LOGO_Y && r < L->h; r++) { if (r >= 0) { dec_skip_row(&dl, L); } }
    for (int r = 0; r < y0 - WORD_Y && r < Wd->h; r++) { if (r >= 0) { dec_skip_row(&dw, Wd); } }
    if (ba > 0) { bars_setup(&B, t); }

    for (int y = y0; y < y1; y++) {
        bg_row(line, y, gain);
        if (ba > 0) {
            /* row colours: wing gradient (palette 0..31) and cyan gradient (96..127) of the logo palette */
            int yu = (y - LOGO_Y) * 100 / 96;
            int jw = clampi((yu - 16) * 31 / 60, 0, 31);
            int jc = 96 + clampi(yu * 31 / 100, 0, 31);
            uint16_t cc = L->pal[jc];
            uint16_t cw = Gfx_Blend16(cc, L->pal[jw], (uint8_t)mix);
            for (int b = 0; b < N_BARS; b++) {
                if (y < B.top[b] || y >= B.bot[b]) { continue; }
                uint16_t col = B.wing[b] ? cw : cc;
                int xa = B.cx[b] - B.half[b], xb = B.cx[b] + B.half[b];
                for (int x = imax(xa, 0); x <= xb && x < SCR_W; x++) {
                    line[x] = (ba >= 15) ? col : Gfx_Blend16(col, line[x], (uint8_t)ba);
                }
            }
        }
        if (y >= LOGO_Y && y < LOGO_Y + L->h) {
            if (la > 0) { dec_blend_row(&dl, L, line, LOGO_X, la); } else { dec_skip_row(&dl, L); }
        }
        if (y >= WORD_Y && y < WORD_Y + Wd->h) {
            if (wa > 0) { dec_blend_row(&dw, Wd, line, word_x, wa); } else { dec_skip_row(&dw, Wd); }
        }
        Gfx_Blit(0, y, SCR_W, 1, line);
    }
}

void Splash_RenderFrame(int t)
{
    render_rows(0, REGION_H, clampi(t, 0, 256));
}

void Splash_DrawIcon24(int x, int y, uint16_t bg)
{
    uint16_t line[24];
    const SplashSprite* ic = &splash_icon24;
    Dec d;
    d.p = ic->rle;
    for (int r = 0; r < ic->h; r++) {
        for (int i = 0; i < ic->w; i++) { line[i] = bg; }
        dec_blend_row(&d, ic, line, 0, 15);
        Gfx_Blit(x, y + r, ic->w, 1, line);
    }
}

/* ------------------------------------------------------------------ static text */

static void centered(int y, const GfxFont* f, const char* s, uint16_t fg, int fade)
{
    Gfx_Text(SCR_W / 2, y, s, f, Gfx_Blend16(fg, BG, (uint8_t)fade), BG, GFX_ALIGN_CENTER);
}

/* one line made of coloured segments, centred */
typedef struct { const char* s; uint16_t c; } Seg;

static void segments(int y, const GfxFont* f, const Seg* sg, int n, int fade)
{
    int w = 0;
    for (int i = 0; i < n; i++) { w += Gfx_TextWidth(sg[i].s, f); }
    int x = (SCR_W - w) / 2;
    for (int i = 0; i < n; i++) {
        x += Gfx_Text(x, y, sg[i].s, f, Gfx_Blend16(sg[i].c, BG, (uint8_t)fade), BG, GFX_ALIGN_LEFT);
    }
}

static void draw_info(int fade)
{
    char b[96];
    const SplashInfo* in = &S.info;
    centered(TAG_Y, &Gfx_Font12, "segunda vida para tu mcHF", C_TAG, fade);

    Seg s1[3] = { { "firmware ", C_DIM }, { "EA2OY", C_CYAN }, { "", C_TEXT } };
    char v[40] = "";
    if (in->fw_version && in->fw_version[0]) { scat(v, sizeof v, "  |  "); scat(v, sizeof v, in->fw_version); }
    s1[2].s = v;
    segments(INFO_Y, &Gfx_Font10, s1, 3, fade);

    b[0] = 0;
    scat(b, sizeof b, "based on UHSDR ");
    scat(b, sizeof b, in->uhsdr_version);
    scat(b, sizeof b, " (DF8OE et al.) | GPLv3");
    fit(b, &Gfx_Font10, 300);
    centered(INFO_Y + 13, &Gfx_Font10, b, C_DIM, fade);

    if (in->hw_line && in->hw_line[0]) {
        b[0] = 0;
        scat(b, sizeof b, in->hw_line);
        fit(b, &Gfx_Font10, 300);
        centered(INFO_Y + 26, &Gfx_Font10, b, C_DIM, fade);
    }
}

static void bar_draw(int from, int to)
{
    /* fill px [from,to) with the ember->gold gradient (wing palette of the logo), 5 px segments */
    for (int x = from; x < to; ) {
        int n = imin(5 - (x % 5), to - x);
        int j = clampi(x * 31 / BAR_W, 0, 31);
        Gfx_Fill(BAR_X + x, BAR_Y, n, BAR_H, splash_logo.pal[j]);
        x += n;
    }
}

static void stage_text(const char* s, uint16_t col)
{
    char b[40];
    b[0] = 0;
    scat(b, sizeof b, s);
    fit(b, &Gfx_Font10, STAGE_W);
    Gfx_TextFixedField(STAGE_X, STAGE_Y, STAGE_W, b, &Gfx_Font10, col, BG, GFX_ALIGN_LEFT);
}

/* ------------------------------------------------------------------ panel */

static void panel_draw(void)
{
    if (S.nlines == 0) { return; }
    bool warn = S.problems;
    uint16_t pbg = warn ? C_PANEL_WARN : C_PANEL_INFO;
    Gfx_RRectAA(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 4, pbg, BG);
    Gfx_Fill(PANEL_X + 1, PANEL_Y + 4, 3, PANEL_H - 8, warn ? C_ALERT : C_CYAN);
    int first = (S.nlines >= 2) ? 0 : 1;          /* slot 0 is only valid with two or more entries */
    for (int slot = first; slot < 2; slot++) {
        char b[60];
        b[0] = 0;
        scat(b, sizeof b, S.kind[slot] ? "i " : "! ");
        if (S.num[slot] >= 10) {
            char d[2] = { (char)('0' + S.num[slot] / 10 % 10), 0 };
            scat(b, sizeof b, d);
        }
        char d1[4] = { (char)('0' + S.num[slot] % 10), '.', ' ', 0 };
        scat(b, sizeof b, d1);
        scat(b, sizeof b, S.line[slot]);
        fit(b, &Gfx_Font10, PANEL_W - 14);
        Gfx_TextFixedField(PANEL_X + 8, PANEL_Y + 1 + (slot - first) * 13, PANEL_W - 12, b, &Gfx_Font10,
                           S.kind[slot] ? C_TEXT : C_WARN, pbg, GFX_ALIGN_LEFT);
    }
}

static void log_entry(const char* text, int kind)
{
    if (!S.active || !text) { return; }
    if (S.nlines >= 1) {                          /* keep the two latest entries: slot 1 is the newest */
        memcpy(S.line[0], S.line[1], sizeof S.line[0]);
        S.kind[0] = S.kind[1];
        S.num[0] = S.num[1];
    }
    size_t n = 0;
    for (; text[n] && n < sizeof S.line[1] - 1; n++) { S.line[1][n] = (text[n] == '\n') ? ' ' : text[n]; }
    S.line[1][n] = 0;
    S.kind[1] = (uint8_t)kind;
    if (S.nlines < 99) { S.nlines++; }
    S.num[1] = S.nlines;
    if (kind == 0) { S.problems = true; }
    panel_draw();
}

void Splash_LogProblem(const char* text) { log_entry(text, 0); }
void Splash_Notice(const char* text)     { log_entry(text, 1); }
bool Splash_HasProblems(void)            { return S.problems; }

/* ------------------------------------------------------------------ progress, begin, end */

void Splash_SetProgress(int pct, const char* stage)
{
    if (!S.active) { return; }
    int to = clampi(pct, 0, 100) * BAR_W / 100;
    if (to > S.pct) {
        bar_draw(S.pct, to);
    } else if (to < S.pct) {
        Gfx_Fill(BAR_X + to, BAR_Y, S.pct - to, BAR_H, C_TRACK);
    }
    S.pct = to;
    if (stage) { stage_text(stage, C_DIM); }
}

void Splash_SetSkip(bool (*skip)(void)) { S.info.skip = skip; }

static bool skipped(void)
{
    return S.info.skip && S.info.skip();
}

void Splash_Begin(const SplashInfo* info)
{
    memset(&S, 0, sizeof S);
    if (info) { S.info = *info; }
    S.active = true;

    render_rows(0, REGION_H, 0);
    Gfx_Fill(0, REGION_H, SCR_W, 240 - REGION_H, BG);
    if (S.info.backlight_on) { S.info.backlight_on(); }

    int ms = S.info.anim_ms > 1500 ? 1500 : S.info.anim_ms;
    if (ms > 0 && !skipped()) {
        if (S.info.now_ms) {
            uint32_t t0 = S.info.now_ms();
            for (;;) {
                uint32_t el = S.info.now_ms() - t0;
                int t = (int)((el * 256u) / (uint32_t)ms);
                if (t >= 256) { break; }
                Splash_RenderFrame(t);
                if (skipped()) { break; }
            }
        } else {
            for (int t = ANIM_STEP; t < 256; t += ANIM_STEP) {
                Splash_RenderFrame(t);
                if (skipped()) { break; }
            }
        }
    }
    Splash_RenderFrame(256);

    /* static block fades in (4 steps), then the empty progress bar */
    static const uint8_t fades[4] = { 4, 8, 12, 15 };
    int steps = (ms > 0) ? 4 : 1;
    for (int i = 4 - steps; i < 4; i++) { draw_info(fades[i]); }
    Gfx_Fill(BAR_X, BAR_Y, BAR_W, BAR_H, C_TRACK);
}

void Splash_End(uint32_t hold_ms)
{
    if (!S.active) { return; }
    Splash_SetProgress(100, NULL);
    if (S.problems) {
        stage_text("Check warnings", C_WARN);
    } else {
        stage_text("Starting up", C_TEXT);
    }
    if (hold_ms && S.info.delay_ms) {
        uint32_t left = hold_ms;
        while (left > 0) {
            uint32_t step = left > 20u ? 20u : left;
            S.info.delay_ms(step);
            left -= step;
            if (skipped()) { break; }
        }
    }
    S.active = false;
}
