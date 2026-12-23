/* sstv_probe.c — diagnostic: feed short segments of TX frames to the real RX
 * and trace its state/line/vis behaviour. Not a pass/fail test; used to find
 * timing/locking issues while developing sstv_tx.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "sstv.h"
#include "sstv_tx.h"
#include "sstv_modes.h"
#include "fm_demod.h"

#define W 320
static uint16_t g_src[496 * W];
static uint32_t g_pos = 0;
static int g_first_cb = -1;

static void line_cb(void* ctx, uint16_t y, const uint16_t* px, uint16_t w)
{
    (void)ctx; (void)px; (void)w;
    if (g_first_cb < 0) {
        g_first_cb = (int)y;
        printf("    first line_cb: y=%u at pos=%u\n", (unsigned)y, (unsigned)g_pos);
    }
}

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

int main(int argc, char** argv)
{
    int mode = (argc > 1) ? atoi(argv[1]) : SSTV_SCOTTIE_S1;
    int use_vis = (argc > 2) ? atoi(argv[2]) : 0;
    int force = (argc > 3) ? atoi(argv[3]) : 1;
    uint32_t limit = (argc > 4) ? (uint32_t)atoi(argv[4]) : 40000u;
    int h = (int)Sstv_ModeHeight(mode);
    Sstv_TxOpts_t o;
    void *rxmem, *txmem;
    float buf[128];
    uint32_t guard = 0;
    Sstv_Status_t st;
    int prev_state = -1;

    make_image(h);
    /* histdump mode: replicate the RX front-end (Sfm -> median3 -> clamp -> hist)
     * over the first N samples and print mean freq over the G/B/R scan windows. */
    if (argc > 5 && strcmp(argv[argc - 1], "histdump") == 0) {
        uint32_t ns = (uint32_t)atoi(argv[4]);
        float* audio;
        Sfm_t fm;
        float f1 = 1900.0f, f2 = 1900.0f;
        int16_t* hist;
        uint32_t n = 0, i;
        float a = (mode == SSTV_PD90 || mode == SSTV_PD120)
                ? 600.0f + 63.0f * 8436.48f      /* PD90 period-63 anchor */
                : 3936.0f;                        /* Scottie S1 sync0 */
        uint8_t* m2 = (uint8_t*)malloc((size_t)Sstv_TxBytes() + 8);
        memset(&o, 0, sizeof(o));
        o.vis = use_vis ? true : false;
        o.amp = 1.0f;
        o.first_anchor = -1.0f;
        Sstv_TxStart(m2, Sstv_TxBytes() + 8, mode, g_src, (uint16_t)h, &o);
        audio = (float*)malloc((size_t)ns * sizeof(float));
        Sstv_TxGen(audio, (int)ns);
        Sfm_Init(&fm, 12000.0f, 1800.0f, 1200.0f);
        hist = (int16_t*)malloc(8192u * sizeof(int16_t));
        for (i = 0; i < 8192u; i++) { hist[i] = (int16_t)(1900.0f * 4.0f); }
        for (i = 0; i < ns; i++) {
            float f = Sfm_Process(&fm, audio[i]);
            float t, m3;
            if (f1 > f2) { t = f1; f1 = f2; f2 = t; }
            m3 = f1;
            if (f2 < f1) { m3 = f2; } else { m3 = f1; }
            /* median3(f2,f1,f): sort f2,f1 then clamp with f */
            {
                float x = f2, y = f1, z = f;
                if (x > y) { t = x; x = y; y = t; }
                if (y > z) { y = z; }
                m3 = x > y ? x : y;
            }
            f2 = f1; f1 = f;
            if (m3 < 800.0f) { m3 = 800.0f; } else if (m3 > 2800.0f) { m3 = 2800.0f; }
            hist[n & 8191u] = (int16_t)(int32_t)(m3 * 4.0f);
            n++;
        }
        printf("histdump: n=%u (anchor %.0f)\n", (unsigned)n, (double)a);
        {
            /* scan windows (Scottie: 3, PD: 4) */
            struct { const char* nm; float t0, t1; } w[4] = {
                { "G", a - 3336.0f, a - 1677.0f },
                { "B", a - 1659.0f, a },
                { "R", a + 126.0f, a + 1785.0f },
                { "", 0.0f, 0.0f }
            };
            int q, nw = 3;
            if (mode == SSTV_PD90 || mode == SSTV_PD120) {
                struct { const char* nm; float t0, t1; } wp[4] = {
                    { "Y0", a + 264.96f, a + 2307.84f },
                    { "Cr", a + 2307.84f, a + 4350.72f },
                    { "Cb", a + 4350.72f, a + 6393.60f },
                    { "Y1", a + 6393.60f, a + 8436.48f }
                };
                memcpy(w, wp, sizeof(wp));
                nw = 4;
            }
            for (q = 0; q < nw; q++) {
                uint32_t i0 = (uint32_t)((int32_t)a + (int32_t)floorf(w[q].t0 - a + 0.5f));
                uint32_t i1 = (uint32_t)((int32_t)a + (int32_t)floorf(w[q].t1 - a + 0.5f));
                uint32_t k;
                double sum = 0.0;
                for (k = i0; k <= i1; k++) { sum += (double)hist[k & 8191u] * 0.25; }
                printf("  %s window hist mean f = %.1f Hz (n-idx check: %u)\n",
                       w[q].nm, sum / (double)(i1 - i0 + 1u),
                       (unsigned)(n - i1 - 1u));
            }
        }
        free(audio); free(hist);
        return 0;
    }
    /* dumpfreq mode: print the TX audio's local frequency profile (zero-crossing
     * estimate per 128-sample window) for [START,END) — verifies the modulator */
    if (argc > 5 && strcmp(argv[argc - 1], "dumpfreq") == 0) {
        uint32_t a = (uint32_t)atoi(argv[4]), b = (uint32_t)atoi(argv[5]);
        uint32_t total, i, w;
        float* audio;
        uint8_t* m2 = (uint8_t*)malloc((size_t)Sstv_TxBytes() + 8);
        memset(&o, 0, sizeof(o));
        o.vis = use_vis ? true : false;
        o.amp = 1.0f;
        o.first_anchor = -1.0f;
        Sstv_TxStart(m2, Sstv_TxBytes() + 8, mode, g_src, (uint16_t)h, &o);
        total = Sstv_TxFrameSamples();
        if (b > total) { b = total; }
        audio = (float*)malloc((size_t)b * sizeof(float));
        Sstv_TxGen(audio, (int)b);
        printf("dumpfreq [%u,%u) of %u:\n", (unsigned)a, (unsigned)b, (unsigned)total);
        for (w = a / 128u; (w + 1u) * 128u <= b; w++) {
            uint32_t s = w * 128u, zc = 0;
            float f;
            for (i = s + 1; i < s + 128u; i++) {
                if ((audio[i - 1] < 0.0f) != (audio[i] < 0.0f)) { zc++; }
            }
            f = (float)zc * 12000.0f / 256.0f;
            if (w * 128u >= a) {
                printf("  %6u: f~%6.0f", (unsigned)(w * 128u), (double)f);
                if ((w & 7u) == 7u) { printf("\n"); }
            }
        }
        printf("\n");
        free(audio);
        return 0;
    }
    rxmem = malloc(Sstv_WorkBytes());
    txmem = malloc(Sstv_TxBytes());
    Sstv_Start(rxmem, Sstv_WorkBytes(), line_cb, NULL);
    memset(&o, 0, sizeof(o));
    o.vis = use_vis ? true : false;
    o.amp = 1.0f;
    o.first_anchor = -1.0f;
    if (use_vis && !force) {
        /* crude calibrated anchor for the probe: same formula as the harness */
        o.first_anchor = 7320.0f + 44.0f - 39.0f + 3600.0f + Sstv_Modes[mode].first_ms * 12.0f;
    }
    Sstv_TxStart(txmem, Sstv_TxBytes(), mode, g_src, (uint16_t)h, &o);
    if (force) { Sstv_ForceMode(mode); }
    printf("probe: mode=%d vis=%d force=%d limit=%u\n", mode, use_vis, force, (unsigned)limit);
    while (g_pos < limit && guard < limit / 64u + 100u) {
        uint32_t n = limit - g_pos;
        if (n > 128u) { n = 128u; }
        Sstv_TxGen(buf, (int)n);
        Sstv_IsrRx12k(buf, (int)n);
        g_pos += n;
        Sstv_Step(0xFFFFFFFFu);
        guard++;
        Sstv_Status(&st);
        if ((int)st.state != prev_state || (guard & 15u) == 0u) {
            printf("  pos=%6u state=%d mode=%d vis=%u line=%u missed=%u ppm=%d\n",
                   (unsigned)g_pos, (int)st.state, (int)st.mode, (unsigned)st.vis,
                   (unsigned)st.line, (unsigned)st.missed, (int)st.clock_ppm);
            prev_state = (int)st.state;
        }
    }
    free(rxmem);
    free(txmem);
    return 0;
}