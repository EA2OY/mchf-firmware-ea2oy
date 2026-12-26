/* sstv_tx_vs_ref.c - EA2OY P5: our SSTV modulator against the INDEPENDENT encoder of tests/p8 (enc.c).
 *
 * The loopbacks prove TX only against our own receiver, so a mistake shared by both (or tolerated by the
 * receiver, like the old 2100 Hz "0" bit) passes. Here both signals are demodulated and their frequency is
 * compared sample by sample over VIS + the first lines. Exit code = failures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "sstv.h"
#include "sstv_tx.h"
#include "sstv_modes.h"
#include "../p8/enc.h"

#define N (12000 * 4)
static float g_tx[N], g_f1[N], g_f2[N];
static uint16_t g_img[320 * 616];

/* instantaneous frequency: quadrature mix to 1700 Hz, 3 ms Hann low-pass (rejects the image), phase step */
static void inst_freq(const float* s, int n, float* f)
{
    enum { W = 36 };
    const double tp = 6.283185307179586, w0 = tp * 1700.0 / 12000.0;
    static double bi[N], bq[N];
    double h[W], pi = 1, pq = 0;
    for (int i = 0; i < W; i++) { h[i] = 0.5 - 0.5 * cos(tp * (i + 0.5) / W); }
    for (int k = 0; k < n; k++) {
        double si = 0, sq = 0;
        bi[k] = s[k] * cos(w0 * k); bq[k] = -s[k] * sin(w0 * k);
        for (int i = 0; i < W && i <= k; i++) { si += h[i] * bi[k - i]; sq += h[i] * bq[k - i]; }
        f[k] = (float)(1700.0 + atan2(sq * pi - si * pq, si * pi + sq * pq) * 12000.0 / tp);
        pi = si; pq = sq;
    }
}

int main(void)
{
    static const int modes[] = { SSTV_MARTIN_M1, SSTV_MARTIN_M2, SSTV_SCOTTIE_S1, SSTV_SCOTTIE_S2, SSTV_PD90, SSTV_PD120,
                                 SSTV_PD50, SSTV_PD160, SSTV_PD180, SSTV_PD240, SSTV_PD290, SSTV_SCOTTIE_DX, SSTV_SC2_180 };
    int fails = 0;
    for (int m = 0; m < (int)(sizeof modes / sizeof modes[0]); m++) {
        int mode = modes[m], w, h;
        sstv_native_size(mode, &w, &h);
        img_t im; im.w = w; im.h = h; im.rgb = malloc((size_t)w * h * 3);
        for (int i = 0; i < w * h; i++) { im.rgb[i*3] = 132; im.rgb[i*3+1] = 65; im.rgb[i*3+2] = 197; }
        for (int i = 0; i < 320 * 616; i++) { g_img[i] = (uint16_t)((16 << 11) | (16 << 5) | 24); }   /* same flat colour */
        enc_t e; enc_init(&e, 0.0, 1.0);
        enc_sstv(&e, mode, &im, 1);
        void* mem = malloc(Sstv_TxBytes());
        Sstv_TxOpts_t o; memset(&o, 0, sizeof(o)); o.vis = true; o.amp = 1.0f; o.first_anchor = -1.0f;
        if (!Sstv_TxStart(mem, Sstv_TxBytes(), mode, g_img, Sstv_ModeHeight(mode), &o)) { printf("start failed\n"); return 99; }
        Sstv_TxGen(g_tx, N);
        inst_freq(g_tx, N, g_f1);
        /* the reference may start with silence: align on the first sample of its leader */
        size_t off = 0; while (off < e.n && fabsf(e.s[off]) < 0.01f) { off++; }
        int best = 0; double beste = 1e30;
        for (int d = 0; d <= 4; d++) {
            if ((long)off + d < 0) { continue; }
            inst_freq(e.s + off + d, 12000, g_f2);
            double err = 0; for (int k = 3700; k < 12000; k++) { double x = g_f1[k] - g_f2[k]; if (x > 900) x = 900; if (x < -900) x = -900; err += fabs(x); }
            if (err < beste) { beste = err; best = d; }
        }
        inst_freq(e.s + off + best, N, g_f2);
        int bad = 0, first = -1; double sum = 0;
        for (int k = 400; k < N; k++) {
            double x = fabs((double)g_f1[k] - g_f2[k]);
            sum += x > 900 ? 900 : x;
            if (x > 60.0) { bad++; if (first < 0) { first = k; } }
        }
        double pct = 100.0 * bad / (N - 400);
        int ok = pct < 1.5;
        printf("%-11s offset %+3d  mean |df| %5.1f Hz  >60 Hz: %.2f %% (first at %.1f ms)  %s\n", Sstv_ModeName(mode), best,
               sum / (N - 400), pct, first / 12.0, ok ? "OK" : "FAIL");
        fails += !ok;
        Sstv_TxStop(); free(mem); free(im.rgb); free(e.s);
    }
    printf("%s\n", fails ? "SSTV TX VS REFERENCE FAILED" : "SSTV TX VS REFERENCE OK");
    return fails;
}
