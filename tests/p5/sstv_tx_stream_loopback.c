/* sstv_tx_stream_loopback.c — EA2OY P5 test tool: SSTV TX STREAMING chain proof.
 *
 * Full firmware-path simulation on PC:
 *   BMP file (24-bit, 320-wide)  --FatFs shim-->  sstv_tx_feed streaming row
 *   provider (2-row cache)  -->  12 kHz modulator  -->  int16 ring  -->
 *   Sstv_TxIsrSample48k (48 kHz, 4x linear interp)  -->  decimate-by-4 (t=0
 *   taps reproduce the exact 12 kHz samples)  -->  UNMODIFIED SSTV RX
 *   (Sstv_IsrRx12k + Sstv_Step + line_cb)  -->  image compared to source.
 *
 * Unlike sstv_tx_loopback.c (modulator floats -> RX), this exercises the actual
 * firmware feed: file streaming, ring, ISR resampler, auto-VIS anchor (the
 * modulator's own first_anchor=-1, no harness calibration) and VIS emission.
 *
 * Cases: Martin M1, Scottie S1, PD 90, PD 120 (auto-VIS; row 0 skipped — known
 * RX quirk: it is free-run decoded before its pixel data arrives).
 * Also: ListDir filtering + rejection of non-320-wide BMPs.
 *
 * Usage: sstv_tx_stream_loopback [-case NAME]   (default: all). Exit = fails.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "sstv.h"
#include "sstv_tx.h"
#include "sstv_tx_feed.h"
#include "sstv_modes.h"
#include "ff.h"                    /* shim: shim_ff_set_fakedir */

#define W      320
#define MAXH   496
#define FEED_N 960                 /* < RX ring 2048-64: no overruns */
#define MEAN_GATE 1.5              /* mean abs err (0..255 levels), smooth image */

static int g_fails = 0;
#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("  FAIL (%s:%d): %s\n", __FILE__, __LINE__, #cond); \
        ++g_fails; \
    } \
} while (0)

/* ---------------------------------------------------------------- capture */
typedef struct {
    uint16_t row[MAXH][W];
    uint8_t  got[MAXH];
    uint16_t n;
} cap_t;

static cap_t g_cap;

static void line_cb(void* ctx, uint16_t y, const uint16_t* px, uint16_t w)
{
    cap_t* c = (cap_t*)ctx;
    if (y < MAXH && w == W) {
        memcpy(c->row[y], px, (size_t)W * sizeof(uint16_t));
        c->got[y] = 1u;
    }
    c->n++;
}

/* --------------------------------------------------------- synthetic image */
static uint16_t g_src[MAXH * W];

/* smooth pattern (gated proof): R ramp, G inverted ramp, B triangle */
static void make_image(int h)
{
    int x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < W; x++) {
            int r = x * 255 / (W - 1);
            int g = 255 - y * 255 / (h - 1);
            int t = x % 160;
            int b = (t < 80) ? t * 255 / 79 : (159 - t) * 255 / 79;
            g_src[(size_t)y * W + x] = (uint16_t)((((r >> 3) & 31) << 11)
                                                 | (((g >> 2) & 63) << 5)
                                                 | ((b >> 3) & 31));
        }
    }
}

/* ------------------------------------------------------------- BMP writer */
static void put32(unsigned char* p, uint32_t v)
{
    p[0] = (unsigned char)(v & 0xff); p[1] = (unsigned char)((v >> 8) & 0xff);
    p[2] = (unsigned char)((v >> 16) & 0xff); p[3] = (unsigned char)((v >> 24) & 0xff);
}

/* 24-bit bottom-up BMP, width px (only 320 passes the feed validation) */
static void write_bmp(const char* name, int width, int h)
{
    FILE* f = fopen(name, "wb");
    unsigned char hdr[54];
    unsigned char line[1920];
    int y, x;
    uint32_t rowbytes = (uint32_t)width * 3u;
    uint32_t rowpad = (rowbytes + 3u) & ~3u;
    CHECK(f != NULL);
    if (!f) { return; }
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    put32(hdr + 2, 54u + rowpad * (uint32_t)h);
    put32(hdr + 10, 54u);
    put32(hdr + 14, 40u);
    put32(hdr + 18, (uint32_t)width);
    put32(hdr + 22, (uint32_t)h);          /* +h = bottom-up */
    hdr[26] = 1;
    hdr[28] = 24;
    put32(hdr + 34, rowpad * (uint32_t)h);
    fwrite(hdr, 1, 54, f);
    for (y = h - 1; y >= 0; y--) {
        memset(line, 0, rowpad);
        for (x = 0; x < width; x++) {
            uint16_t v = (width == W) ? g_src[(size_t)y * W + x] : 0x7BEFu;
            int r5 = (v >> 11) & 31, g6 = (v >> 5) & 63, b5 = v & 31;
            line[x*3 + 0] = (unsigned char)((b5 * 255) / 31);   /* B */
            line[x*3 + 1] = (unsigned char)((g6 * 255) / 63);   /* G */
            line[x*3 + 2] = (unsigned char)((r5 * 255) / 31);   /* R */
        }
        fwrite(line, 1, rowpad, f);
    }
    fclose(f);
}

/* ------------------------------------------------------------ comparison */
static void cmp_case(int h, int skip_row0)
{
    int y, x, ch, rows = 0, delivered = 0;
    double sum = 0.0;
    int maxe = 0;
    for (y = 0; y < h; y++) {
        if (!g_cap.got[y]) { continue; }
        delivered++;
        if (skip_row0 && y == 0) { continue; }
        rows++;
        for (x = 0; x < W; x++) {
            uint16_t a = g_src[(size_t)y * W + x];
            uint16_t b = g_cap.row[y][x];
            for (ch = 0; ch < 3; ch++) {
                int va = (ch == 0) ? (int)(a >> 11) * 255 / 31
                        : (ch == 1) ? (int)((a >> 5) & 63) * 255 / 63
                        : (int)(a & 31) * 255 / 31;
                int vb = (ch == 0) ? (int)(b >> 11) * 255 / 31
                        : (ch == 1) ? (int)((b >> 5) & 63) * 255 / 63
                        : (int)(b & 31) * 255 / 31;
                int d = va - vb;
                if (d < 0) { d = -d; }
                sum += (double)d;
                if (d > maxe) { maxe = d; }
            }
        }
    }
    double mean = rows > 0 ? sum / (double)(rows * W * 3) : 1e9;
    printf("  rows delivered: %d/%d (compared %d)  mean err %.2f/255  max %d\n",
           delivered, h, rows, mean, maxe);
    CHECK(delivered == h);
    CHECK(mean <= MEAN_GATE);
}

/* ----------------------------------------------------------------- cases */
static int run_case(int mode, const char* tag)
{
    int h = (int)Sstv_ModeHeight(mode);
    void* rxmem;
    float z[FEED_N];
    uint32_t guard = 0;
    int fails0 = g_fails;

    printf("--- case: %s (mode=%d, h=%d, auto-VIS, streamed BMP) ---\n", tag, mode, h);
    if (h > MAXH) { printf("  SKIP\n"); return 0; }
    make_image(h);
    write_bmp("TEST.BMP", W, h);

    memset(&g_cap, 0, sizeof(g_cap));
    rxmem = malloc(Sstv_WorkBytes());
    CHECK(rxmem != NULL);
    if (!rxmem) { return 1; }
    CHECK(Sstv_Start(rxmem, Sstv_WorkBytes(), line_cb, &g_cap));
    /* NO Sstv_ForceMode: the RX must auto-detect via the emitted VIS */

    CHECK(Sstv_TxFeedStartStream(mode, "TEST.BMP", (uint16_t)h));

    /* pump (main loop) + drain the ISR at 48 kHz, decimate by 4 (t=0 taps) */
    while (Sstv_TxFeedActive() && guard < 4000000u) {
        float buf[FEED_N];
        int j = 0, k;
        Sstv_TxFeedPump();
        for (k = 0; k < 4 * 256; k++) {
            int16_t s = Sstv_TxIsrSample48k();
            if ((k & 3) == 0) { buf[j++] = (float)s / 32768.0f; }
        }
        if (j > 0) { Sstv_IsrRx12k(buf, j); }
        Sstv_Step(0xFFFFFFFFu);
        guard++;
        if (getenv("SSTV_TXDBG") && ((guard % 2000u) == 0u || guard <= 60u)) {
            Sstv_Status_t d;
            Sstv_Status(&d);
            printf("    [dbg] it=%u pos=%u rx: st=%d mode=%d vis=%u line=%u locked=%u missed=%u\n",
                   (unsigned)guard, (unsigned)Sstv_TxPos(), (int)d.state, (int)d.mode,
                   (unsigned)d.vis, (unsigned)d.line, (unsigned)d.locked, (unsigned)d.missed);
        }
    }
    /* let the RX finish on silence */
    memset(z, 0, sizeof(z));
    for (int i = 0; i < 4; i++) {
        Sstv_IsrRx12k(z, FEED_N);
        Sstv_Step(0xFFFFFFFFu);
    }

    CHECK(!Sstv_TxFeedActive());
    {
        Sstv_Status_t d;
        Sstv_Status(&d);
        printf("  RX final: st=%d mode=%d vis=%u line=%u/%u locked=%u missed=%u\n",
               (int)d.state, (int)d.mode, (unsigned)d.vis, (unsigned)d.line,
               (unsigned)d.lines_total, (unsigned)d.locked, (unsigned)d.missed);
    }
    printf("  pump iterations: %u  underruns: %lu  io errs: %lu\n",
           (unsigned)guard, (unsigned long)Sstv_TxFeedUnderruns(),
           (unsigned long)Sstv_TxFeedIoErrs());
    /* underruns are a tail artifact of this harness (it keeps draining the
     * ring after the modulator reached the frame end; hold-last = porch). */
    CHECK(Sstv_TxFeedUnderruns() <= 4096u);
    CHECK(Sstv_TxFeedIoErrs() == 0u);
    Sstv_TxFeedStop();
    cmp_case(h, 1);               /* row 0: known auto-VIS free-run quirk */
    free(rxmem);
    return g_fails - fails0;
}

/* direct modulator -> RX (bypass the feed): isolates feed-chain vs modulator */
static int run_case_direct(int mode, const char* tag)
{
    int h = (int)Sstv_ModeHeight(mode);
    void* rxmem;
    void* txmem;
    float buf[FEED_N];
    float z[FEED_N];
    uint32_t total, guard = 0;
    int fails0 = g_fails;

    printf("--- case: %s DIRECT (mode=%d, h=%d, auto-VIS anchor, no feed) ---\n", tag, mode, h);
    make_image(h);
    memset(&g_cap, 0, sizeof(g_cap));
    rxmem = malloc(Sstv_WorkBytes());
    txmem = malloc(Sstv_TxBytes());
    CHECK(rxmem && txmem);
    if (!rxmem || !txmem) { return 1; }
    CHECK(Sstv_Start(rxmem, Sstv_WorkBytes(), line_cb, &g_cap));
    Sstv_TxOpts_t o;
    memset(&o, 0, sizeof(o));
    o.vis = true; o.amp = 1.0f; o.first_anchor = -1.0f;
    CHECK(Sstv_TxStart(txmem, Sstv_TxBytes(), mode, g_src, (uint16_t)h, &o));
    total = Sstv_TxFrameSamples();
    while (Sstv_TxPos() < total && guard < total / 512u + 1000u) {
        uint32_t n = total - Sstv_TxPos();
        if (n > FEED_N) { n = FEED_N; }
        Sstv_TxGen(buf, (int)n);
        Sstv_IsrRx12k(buf, (int)n);
        Sstv_Step(0xFFFFFFFFu);
        guard++;
    }
    memset(z, 0, sizeof(z));
    for (int i = 0; i < 4; i++) { Sstv_IsrRx12k(z, FEED_N); Sstv_Step(0xFFFFFFFFu); }
    Sstv_TxStop();
    {
        Sstv_Status_t d;
        Sstv_Status(&d);
        printf("  RX final: st=%d mode=%d vis=%u line=%u/%u missed=%u\n",
               (int)d.state, (int)d.mode, (unsigned)d.vis, (unsigned)d.line,
               (unsigned)d.lines_total, (unsigned)d.missed);
    }
    cmp_case(h, 1);
    free(rxmem); free(txmem);
    return g_fails - fails0;
}

static int run_fs_checks(void)
{
    static const char* const names[6] = { "SYSTEM~1", "SUB", "TEST.BMP", "NOTES.TXT", "IMG.BMP", "HID.BMP" };
    static const uint8_t attrs[6] = { AM_DIR | AM_HID | AM_SYS, AM_DIR, 0, 0, 0, AM_HID };
    SstvTx_DirEntry ent[8];
    int n;
    uint16_t w = 0, rows = 0;

    printf("--- case: filesystem (ListDir filter + BMP validation) ---\n");
    shim_ff_set_fakedir(names, attrs, 6);
    n = SstvTx_ListDir("", 2, ent, 8);     /* paging: skips SUB and TEST.BMP */
    CHECK(n == 1 && strcmp(ent[0].name, "IMG.BMP") == 0);
    n = SstvTx_ListDir("", 0, ent, 8);
    CHECK(n == 3);                /* SUB + 2 BMPs; NOTES.TXT and hidden/system entries filtered */
    if (n == 3) {
        CHECK(ent[0].is_dir == 1 && strcmp(ent[0].name, "SUB") == 0);
        CHECK(ent[1].is_dir == 0 && strcmp(ent[1].name, "TEST.BMP") == 0);
        CHECK(ent[2].is_dir == 0 && strcmp(ent[2].name, "IMG.BMP") == 0);
    }
    /* 320-wide valid header */
    make_image(256);
    write_bmp("TEST.BMP", W, 256);
    CHECK(SstvTx_BmpInfo("TEST.BMP", &w, &rows) && w == 320 && rows == 256);
    /* non-320-wide must be rejected (info + stream start) */
    write_bmp("BAD.BMP", 160, 256);
    CHECK(!SstvTx_BmpInfo("BAD.BMP", &w, &rows));
    CHECK(!Sstv_TxFeedStartStream(SSTV_MARTIN_M1, "BAD.BMP", 256));
    CHECK(!Sstv_TxFeedStartStream(SSTV_MARTIN_M1, "NOPE.BMP", 256));
    printf("  ListDir=%d  info(320)=%s  reject(160)=%s\n", n,
           SstvTx_BmpInfo("TEST.BMP", &w, &rows) ? "ok" : "BAD",
           SstvTx_BmpInfo("BAD.BMP", &w, &rows) ? "LEAK" : "ok");
    return 0;
}

int main(int argc, char** argv)
{
    const char* sel = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-case") == 0 && i + 1 < argc) { sel = argv[++i]; }
    }
    if (!sel || strcmp(sel, "all") == 0) {
        run_fs_checks();
        run_case(SSTV_MARTIN_M1, "Martin M1");
        run_case(SSTV_SCOTTIE_S1, "Scottie S1");
        run_case(SSTV_PD90, "PD 90");
        run_case(SSTV_PD120, "PD 120");
    } else if (strcmp(sel, "m1") == 0)   { run_case(SSTV_MARTIN_M1, "Martin M1"); }
    else if (strcmp(sel, "m1direct") == 0) { run_case_direct(SSTV_MARTIN_M1, "Martin M1"); }
    else if (strcmp(sel, "s1") == 0)     { run_case(SSTV_SCOTTIE_S1, "Scottie S1"); }
    else if (strcmp(sel, "pd90") == 0)   { run_case(SSTV_PD90, "PD 90"); }
    else if (strcmp(sel, "pd120") == 0)  { run_case(SSTV_PD120, "PD 120"); }
    else if (strcmp(sel, "fs") == 0)     { run_fs_checks(); }
    else { printf("unknown case: %s\n", sel); return 2; }

    printf("%s: %d failure(s)\n", g_fails ? "FAILED" : "PASSED", g_fails);
    return g_fails;
}
