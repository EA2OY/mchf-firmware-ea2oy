/* EA2OY P8 test signal encoders. Original code, GPLv3.
 * Timings are typed in here independently of the decoder tables (published SSTV
 * mode specifications) so that a wrong table entry is caught by the self-check in
 * test_main.c (total transmission time) and not hidden by a symmetric error. */
#include "enc.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FS 12000.0
#define TWO_PI 6.283185307179586

void enc_init(enc_t* e, double ppm, double amp)
{
    memset(e, 0, sizeof(*e));
    e->dt = 1.0 / (FS * (1.0 + ppm * 1e-6));
    e->amp = amp;
}

static void push(enc_t* e, float v)
{
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : (1u << 20);
        e->s = (float*)realloc(e->s, e->cap * sizeof(float));
    }
    e->s[e->n++] = v;
}

void enc_tone(enc_t* e, double hz, double ms)
{
    e->t_end += ms * 1e-3;
    while ((double)e->n * e->dt < e->t_end) {
        e->phase += TWO_PI * hz * e->dt;
        if (e->phase > 1e6) { e->phase = fmod(e->phase, TWO_PI); }
        push(e, (float)(e->amp * sin(e->phase)));
    }
}

void enc_silence(enc_t* e, double ms)
{
    e->t_end += ms * 1e-3;
    while ((double)e->n * e->dt < e->t_end) { push(e, 0.0f); }
}

/* ------------------------------------------------------------------ test image */
static uint32_t hash2(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9e3779b9u) * 40503u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return h;
}

img_t img_synth(int w, int h)
{
    img_t im; int x, y;
    static const uint8_t bars[8][3] = {
        {255,255,255},{255,255,0},{0,255,255},{0,255,0},{255,0,255},{255,0,0},{0,0,255},{0,0,0} };
    im.w = w; im.h = h; im.rgb = (uint8_t*)malloc((size_t)w * h * 3);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double u = (x + 0.5) / w, v = (y + 0.5) / h;
            uint8_t* p = im.rgb + ((size_t)y * w + x) * 3;
            if (v < 0.40) {                                   /* colour bars */
                int b = (int)(u * 8.0);
                p[0] = bars[b][0]; p[1] = bars[b][1]; p[2] = bars[b][2];
            } else if (v < 0.50) {                            /* grey ramp */
                p[0] = p[1] = p[2] = (uint8_t)(u * 255.0);
            } else if (v < 0.60) {                            /* colour sweep */
                p[0] = (uint8_t)(u * 255.0); p[1] = (uint8_t)((1.0 - u) * 255.0); p[2] = 128;
            } else {                                          /* text-like glyph cells */
                int cw = w / 64 > 0 ? w / 64 : 1;            /* sub-cell width */
                int ch = h / 48 > 0 ? h / 48 : 1;            /* sub-cell height */
                int cx = x / cw, cy = (y - (int)(0.6 * h)) / ch;
                int gx = cx / 6, gy = cy / 8;                 /* glyph index */
                int sx = cx % 6, sy = cy % 8;
                int on = 0;
                if (sx < 5 && sy < 7) {
                    uint32_t hh = hash2((uint32_t)gx, (uint32_t)gy);
                    if (hash2(hh, (uint32_t)(sx + 5 * sy)) & 4u) { on = 1; }
                    if (sy == 0 && (hh & 1u)) { on = 1; }     /* some horizontal strokes */
                    if (sx == 0 && (hh & 2u)) { on = 1; }
                }
                if (on) { p[0] = 20; p[1] = 20; p[2] = 90; }
                else    { p[0] = 235; p[1] = 235; p[2] = 200; }
            }
        }
    }
    return im;
}

void img_free(img_t* im) { free(im->rgb); im->rgb = NULL; }

static int pxv(const img_t* im, int x, int y, int c)
{
    if (x >= im->w) { x = im->w - 1; }
    if (y >= im->h) { y = im->h - 1; }
    return im->rgb[((size_t)y * im->w + x) * 3 + c];
}

/* studio range BT.601, 0..255 levels */
static double Yof(const img_t* im, int x, int y)
{
    double r = pxv(im, x, y, 0) / 255.0, g = pxv(im, x, y, 1) / 255.0, b = pxv(im, x, y, 2) / 255.0;
    return 16.0 + 65.481 * r + 128.553 * g + 24.966 * b;
}
static double Crof(const img_t* im, int x, int y)
{
    double r = pxv(im, x, y, 0) / 255.0, g = pxv(im, x, y, 1) / 255.0, b = pxv(im, x, y, 2) / 255.0;
    return 128.0 + 112.0 * r - 93.786 * g - 18.214 * b;
}
static double Cbof(const img_t* im, int x, int y)
{
    double r = pxv(im, x, y, 0) / 255.0, g = pxv(im, x, y, 1) / 255.0, b = pxv(im, x, y, 2) / 255.0;
    return 128.0 + (-37.797) * r - 74.203 * g + 112.0 * b;
}

static double lvl2hz(double l)
{
    if (l < 0.0) { l = 0.0; } if (l > 255.0) { l = 255.0; }
    return 1500.0 + l * 800.0 / 255.0;
}

/* kinds of per-pixel value */
typedef double (*pixfn)(const img_t*, int, int);
static double Rof(const img_t* im, int x, int y) { return pxv(im, x, y, 0); }
static double Grayof(const img_t* im, int x, int y)
{ return 0.299 * pxv(im, x, y, 0) + 0.587 * pxv(im, x, y, 1) + 0.114 * pxv(im, x, y, 2); }
static double Gof(const img_t* im, int x, int y) { return pxv(im, x, y, 1); }
static double Bof(const img_t* im, int x, int y) { return pxv(im, x, y, 2); }

/* scan of npx pixels sampling the image at 'iw' columns; avg2: average 2 columns and 2 rows */
static void scan(enc_t* e, const img_t* im, pixfn f, int y, int npx, int iw, int avgrows, double len_ms)
{
    int j;
    for (j = 0; j < npx; j++) {
        double acc = 0.0; int n = 0, xs = (int)((long)j * iw / npx), xe = (int)((long)(j + 1) * iw / npx);
        int x, yy;
        if (xe <= xs) { xe = xs + 1; }
        for (x = xs; x < xe; x++) {
            for (yy = y; yy < y + avgrows; yy++) { acc += f(im, x, yy); n++; }
        }
        enc_tone(e, lvl2hz(acc / n), len_ms / npx);
    }
}

typedef struct { const char* name; int vis, w, h; double total_s; } minfo_t;
static const minfo_t MI[15] = {
    { "Robot 36", 8, 320, 240, 36.0 },   { "Robot 72", 12, 320, 240, 72.0 },
    { "Martin M1", 44, 320, 256, 114.0 }, { "Martin M2", 40, 320, 256, 58.0 },
    { "Scottie S1", 60, 320, 256, 110.0 }, { "Scottie S2", 56, 320, 256, 71.0 },
    { "PD 90", 99, 320, 256, 90.0 },     { "PD 120", 95, 640, 496, 126.0 },
    { "PD 50", 93, 320, 256, 50.0 },     { "PD 160", 98, 512, 400, 161.0 },
    { "PD 180", 96, 640, 496, 187.0 },   { "PD 240", 97, 640, 496, 248.0 },
    { "PD 290", 94, 800, 616, 289.0 },   { "Scottie DX", 76, 320, 256, 269.0 },
    { "SC2-180", 55, 320, 256, 182.0 } };

void sstv_native_size(int mode, int* w, int* h) { *w = MI[mode].w; *h = MI[mode].h; }
double sstv_nominal_seconds(int mode) { return MI[mode].total_s; }

static void vis(enc_t* e, int code)
{
    int k, ones = 0;
    enc_tone(e, 1900, 300); enc_tone(e, 1200, 10); enc_tone(e, 1900, 300);
    enc_tone(e, 1200, 30);
    for (k = 0; k < 7; k++) { int b = (code >> k) & 1; ones += b; enc_tone(e, b ? 1100 : 1300, 30); }
    enc_tone(e, (ones & 1) ? 1100 : 1300, 30);     /* even parity */
    enc_tone(e, 1200, 30);
}

static void line_robot36(enc_t* e, const img_t* im, int y)
{
    enc_tone(e, 1200, 9); enc_tone(e, 1500, 3);
    scan(e, im, Yof, y, 320, 320, 1, 88.0);
    if ((y & 1) == 0) {
        enc_tone(e, 1500, 4.5); enc_tone(e, 1900, 1.5);
        scan(e, im, Crof, y, 160, 320, 2, 44.0);
    } else {
        enc_tone(e, 2300, 4.5); enc_tone(e, 1900, 1.5);
        scan(e, im, Cbof, y - 1, 160, 320, 2, 44.0);
    }
}

static void line_robot72(enc_t* e, const img_t* im, int y)
{
    enc_tone(e, 1200, 9); enc_tone(e, 1500, 3);
    scan(e, im, Yof, y, 320, 320, 1, 138.0);
    enc_tone(e, 1500, 4.5); enc_tone(e, 1900, 1.5);
    scan(e, im, Crof, y, 160, 320, 1, 69.0);
    enc_tone(e, 2300, 4.5); enc_tone(e, 1900, 1.5);
    scan(e, im, Cbof, y, 160, 320, 1, 69.0);
}

static void line_martin(enc_t* e, const img_t* im, int y, double sc)
{
    enc_tone(e, 1200, 4.862); enc_tone(e, 1500, 0.572);
    scan(e, im, Gof, y, 320, 320, 1, sc); enc_tone(e, 1500, 0.572);
    scan(e, im, Bof, y, 320, 320, 1, sc); enc_tone(e, 1500, 0.572);
    scan(e, im, Rof, y, 320, 320, 1, sc); enc_tone(e, 1500, 0.572);
}

static void line_scottie(enc_t* e, const img_t* im, int y, double sc)
{
    enc_tone(e, 1500, 1.5);
    scan(e, im, Gof, y, 320, 320, 1, sc); enc_tone(e, 1500, 1.5);
    scan(e, im, Bof, y, 320, 320, 1, sc);
    enc_tone(e, 1200, 9.0); enc_tone(e, 1500, 1.5);
    scan(e, im, Rof, y, 320, 320, 1, sc);
}

static void line_sc2(enc_t* e, const img_t* im, int y, double sc)
{
    enc_tone(e, 1200, 5.5225); enc_tone(e, 1500, 0.5);
    scan(e, im, Rof, y, 320, 320, 1, sc);
    scan(e, im, Gof, y, 320, 320, 1, sc);
    scan(e, im, Bof, y, 320, 320, 1, sc);
}

static void line_pd(enc_t* e, const img_t* im, int y, double sc)
{
    int w = im->w;
    enc_tone(e, 1200, 20.0); enc_tone(e, 1500, 2.08);
    scan(e, im, Yof, y, w, w, 1, sc);
    scan(e, im, Crof, y, w, w, 2, sc);
    scan(e, im, Cbof, y, w, w, 2, sc);
    scan(e, im, Yof, y + 1, w, w, 1, sc);
}

void enc_sstv(enc_t* e, int mode, const img_t* im, int with_vis)
{
    int y;
    if (with_vis) { vis(e, MI[mode].vis); }
    switch (mode) {
    case 0: for (y = 0; y < im->h; y++) { line_robot36(e, im, y); } break;
    case 1: for (y = 0; y < im->h; y++) { line_robot72(e, im, y); } break;
    case 2: for (y = 0; y < im->h; y++) { line_martin(e, im, y, 146.432); } break;
    case 3: for (y = 0; y < im->h; y++) { line_martin(e, im, y, 73.216); } break;
    case 4: enc_tone(e, 1200, 9.0);
            for (y = 0; y < im->h; y++) { line_scottie(e, im, y, 138.24); } break;
    case 5: enc_tone(e, 1200, 9.0);
            for (y = 0; y < im->h; y++) { line_scottie(e, im, y, 88.064); } break;
    case 6: for (y = 0; y < im->h; y += 2) { line_pd(e, im, y, 170.24); } break;
    case 7: for (y = 0; y < im->h; y += 2) { line_pd(e, im, y, 121.6); } break;
    case 13: enc_tone(e, 1200, 9.0);
            for (y = 0; y < im->h; y++) { line_scottie(e, im, y, 345.6); } break;
    case 14: for (y = 0; y < im->h; y++) { line_sc2(e, im, y, 235.0); } break;
    default: {
        /* milliseconds per pixel: PD50 0.286, PD160 0.382, PD180 0.286, PD240 0.382, PD290 0.286 */
        static const double px[5] = { 0.286, 0.382, 0.286, 0.382, 0.286 };
        for (y = 0; y < im->h; y += 2) { line_pd(e, im, y, px[mode - 8] * im->w); }
        break;
    }
    }
}

void enc_sstv_vis_only(enc_t* e, int mode)
{
    img_t im = img_synth(MI[mode].w, 8);
    enc_sstv(e, mode, &im, 1);
    img_free(&im);
}

/* ------------------------------------------------------------------ WEFAX */
static void sq_tone(enc_t* e, double hz, double ms)
{
    /* FM subcarrier alternating black (1500) / white (2300) at 'hz' */
    double half = 500.0 / hz, t = 0.0;
    int w = 0;
    while (t < ms - 1e-9) {
        double d = half; if (t + d > ms) { d = ms - t; }
        enc_tone(e, w ? 2300.0 : 1500.0, d);
        t += d; w ^= 1;
    }
}

void enc_wefax(enc_t* e, const img_t* im, int lpm, int phasing_lines, double tone_ms)
{
    double line_ms = 60000.0 / lpm;
    int y, i;
    sq_tone(e, 300.0, tone_ms);
    for (i = 0; i < phasing_lines; i++) {
        enc_tone(e, 1500, line_ms * 0.05);
        enc_tone(e, 2300, line_ms * 0.95);
    }
    for (y = 0; y < im->h; y++) {
        scan(e, im, Grayof, y, 1809, im->w, 1, line_ms);
    }
    sq_tone(e, 450.0, tone_ms);
    enc_tone(e, 1500, 500.0);
}
