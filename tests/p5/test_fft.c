/* Checks the mixed radix FFT of monitor.c (CMSIS arm_rfft_fast_f32 based) against a direct DFT. EA2OY P5. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "monitor.h"

static int run(ftx_protocol_t proto, int freq_osr)
{
    monitor_config_t cfg = { 200.0f, 2700.0f, 12000, 1, freq_osr, proto };
    size_t wfb, scb, tbb;
    if (!monitor_mem_size(&cfg, &wfb, &scb, &tbb)) { printf("mem_size failed\n"); return 1; }
    monitor_t me;
    void* wf = malloc(wfb); float* sc = malloc(scb); float* tb = malloc(tbb);
    if (!monitor_init(&me, &cfg, wf, sc, tb)) { printf("init failed\n"); return 1; }
    int n = me.nfft;
    double* x = malloc(sizeof(double) * n);
    float* xf = malloc(sizeof(float) * n);
    srand(7);
    for (int i = 0; i < n; ++i) { x[i] = (rand() / (double)RAND_MAX) * 2 - 1; xf[i] = (float)x[i]; }
    int k0 = 3, k1 = n / 2;
    float* out = malloc(sizeof(float) * 2 * (k1 - k0));
    monitor_dft_bins(&me, xf, k0, k1, out);
    double maxerr = 0, maxmag = 0;
    for (int k = k0; k < k1; k += 1)
    {
        double re = 0, im = 0;
        for (int i = 0; i < n; ++i)
        {
            double a = -2.0 * 3.14159265358979323846 * ((double)((long long)i * k % n)) / n;
            re += x[i] * cos(a); im += x[i] * sin(a);
        }
        double e = hypot(re - out[2 * (k - k0)], im - out[2 * (k - k0) + 1]);
        if (e > maxerr) maxerr = e;
        if (hypot(re, im) > maxmag) maxmag = hypot(re, im);
    }
    printf("fft proto=%d nfft=%d P=%d M=%d freq_osr=%d: max abs err %.3g (max |X| %.3g) %s\n", (int)proto, n, me.fft_p, me.fft_m, freq_osr, maxerr, maxmag, maxerr < 1e-3 * maxmag ? "OK" : "FAIL");
    return maxerr < 1e-3 * maxmag ? 0 : 1;
}

int main(void)
{
    int bad = 0;
    bad += run(FTX_PROTOCOL_FT8, 1);
    bad += run(FTX_PROTOCOL_FT8, 2);
    bad += run(FTX_PROTOCOL_FT4, 1);
    bad += run(FTX_PROTOCOL_FT4, 2);
    printf(bad ? "FFT TEST FAILED\n" : "FFT TEST PASSED\n");
    return bad;
}
