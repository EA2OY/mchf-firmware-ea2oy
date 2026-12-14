/* EA2OY P9: host test of PSK31/63/125 AFC & DBPSK Varicode demodulator. */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "testutil.h"
#include "../../mchf-eclipse/drivers/digimodes/common/digitext.h"
#include "../../mchf-eclipse/drivers/digimodes/common/psk_afc.h"

#define FS 12000

/* Synthesize raised-cosine DBPSK Varicode at 12 kHz */
static size_t synth_psk(float* out, size_t cap, const char* text, double baud,
                        double fc_hz, double drift_hz_s, double snr_db)
{
    int spb = (int)(FS / baud + 0.5);
    int bits[4096];
    int nb = 0;

    /* Preamble: ~0.8 s of idle zeros (phase reversals) */
    int pre = (int)(0.8 * baud);
    for (int i = 0; i < pre && nb < 4096; i++) { bits[nb++] = 0; }

    for (const char* p = text; *p && nb < 4060; p++)
    {
        uint16_t vc = PskAfc_EncodeVaricode((uint8_t)*p);
        if (!vc) { continue; }
        /* Find highest set bit */
        int top = 15;
        while (top > 0 && !((vc >> top) & 1u)) { top--; }
        for (int b = top; b >= 0; b--) { bits[nb++] = (vc >> b) & 1u; }
        bits[nb++] = 0;
        bits[nb++] = 0;
    }
    /* Postamble: 0.4 s ones */
    int post = (int)(0.4 * baud);
    for (int i = 0; i < post && nb < 4096; i++) { bits[nb++] = 1; }

    double amp = 0.5;
    double sigma = (snr_db < 90.0) ? sqrt((amp * amp / 2.0) / pow(10.0, snr_db / 10.0) * (6000.0 / 300.0)) : 0.0;
    double ph = 0.0;
    int sign = 1;
    size_t n = 0;

    for (int bi = 0; bi < nb; bi++)
    {
        int next_sign = (bits[bi] == 0) ? -sign : sign;
        for (int k = 0; k < spb && n < cap; k++)
        {
            double env = 1.0;
            if (next_sign != sign)
            {
                /* Cosine transition centered at middle or across bit */
                env = cos(PI_D * (double)k / (double)spb);
            }
            double t = (double)n / FS;
            double f = fc_hz + drift_hz_s * t;
            ph += 2.0 * PI_D * f / FS;
            if (ph > 2.0 * PI_D) { ph -= 2.0 * PI_D; }
            out[n++] = (float)(amp * (double)sign * env * cos(ph) + sigma * tu_gauss());
        }
        sign = next_sign;
    }
    return n;
}

static void run_psk(const float* buf, size_t n, char* dec, int cap)
{
    int dl = 0;
    for (size_t i = 0; i + 8 <= n; i += 8)
    {
        PskAfc_IsrRx12k(buf + i, 8);
        if (((i / 8) & 3) == 3)
        {
            PskAfc_Step(1000);
            char tmp[64];
            int g = DigiText_Get(tmp, sizeof(tmp));
            for (int k = 0; k < g && dl < cap - 1; k++) { dec[dl++] = tmp[k]; }
        }
    }
    for (int r = 0; r < 8; r++) { PskAfc_Step(1000); }
    char tmp[64];
    int g = DigiText_Get(tmp, sizeof(tmp));
    for (int k = 0; k < g && dl < cap - 1; k++) { dec[dl++] = tmp[k]; }
    dec[dl] = '\0';
}

int main(void)
{
    const char* msg = "CQ CQ DE EA2OY EA2OY PSE K";
    size_t cap = FS * 25;
    float* buf = (float*)malloc(cap * sizeof(float));
    char dec[1024];
    int fail = 0;

    /* 1. BPSK31 at +42 Hz offset + AWGN 8 dB */
    tu_seed(101);
    size_t n = synth_psk(buf, cap, msg, 31.25, 542.0, 0.0, 8.0);
    PskAfc_Init();
    PskAfc_SetCenterHz(500.0f);
    PskAfc_SetBaud(31.25f);
    DigiText_Clear();
    run_psk(buf, n, dec, sizeof(dec));
    printf("[1] PSK31 +42 Hz @ 8 dB: locked=%d freq=%.2f Hz (err=%.2f) snr=%.1f dB dec='%s'\n",
           PskAfc_IsLocked(), PskAfc_FreqHz(), PskAfc_FreqHz() - 542.0f, PskAfc_Snr(), dec);
    if (!PskAfc_IsLocked() || fabsf(PskAfc_FreqHz() - 542.0f) > 2.5f || !strstr(dec, "CQ CQ DE EA2OY EA2OY PSE K"))
    {
        printf("FAIL [1]\n"); fail++;
    }

    /* 2. BPSK31 at -55 Hz offset with +0.8 Hz/s drift */
    tu_seed(102);
    n = synth_psk(buf, cap, msg, 31.25, 445.0, 0.8, 12.0);
    double end_f = 445.0 + 0.8 * ((double)n / FS);
    PskAfc_Reset();
    DigiText_Clear();
    run_psk(buf, n, dec, sizeof(dec));
    printf("[2] PSK31 -55 Hz + drift: locked=%d freq=%.2f Hz (target %.2f) dec='%s'\n",
           PskAfc_IsLocked(), PskAfc_FreqHz(), end_f, dec);
    if (!PskAfc_IsLocked() || fabsf(PskAfc_FreqHz() - (float)end_f) > 3.0f || !strstr(dec, "EA2OY EA2OY PSE K"))
    {
        printf("FAIL [2]\n"); fail++;
    }

    /* 3. BPSK63 at +30 Hz offset @ 10 dB */
    tu_seed(103);
    n = synth_psk(buf, cap, msg, 62.5, 530.0, 0.0, 10.0);
    PskAfc_Init();
    PskAfc_SetBaud(62.5f);
    DigiText_Clear();
    run_psk(buf, n, dec, sizeof(dec));
    printf("[3] PSK63 +30 Hz @ 10 dB: locked=%d freq=%.2f Hz dec='%s'\n",
           PskAfc_IsLocked(), PskAfc_FreqHz(), dec);
    if (!PskAfc_IsLocked() || fabsf(PskAfc_FreqHz() - 530.0f) > 3.0f || !strstr(dec, "CQ CQ DE EA2OY EA2OY PSE K"))
    {
        printf("FAIL [3]\n"); fail++;
    }

    /* 4. BPSK125 at -25 Hz offset @ 12 dB */
    tu_seed(104);
    n = synth_psk(buf, cap, msg, 125.0, 475.0, 0.0, 12.0);
    PskAfc_Init();
    PskAfc_SetBaud(125.0f);
    DigiText_Clear();
    run_psk(buf, n, dec, sizeof(dec));
    printf("[4] PSK125 -25 Hz @ 12 dB: locked=%d freq=%.2f Hz dec='%s'\n",
           PskAfc_IsLocked(), PskAfc_FreqHz(), dec);
    if (!PskAfc_IsLocked() || fabsf(PskAfc_FreqHz() - 475.0f) > 4.0f || !strstr(dec, "CQ CQ DE EA2OY EA2OY PSE K"))
    {
        printf("FAIL [4]\n"); fail++;
    }

    /* 5. Hold freezes tracked frequency */
    float held_f = PskAfc_FreqHz();
    PskAfc_Hold(true);
    n = synth_psk(buf, cap, "TEST", 125.0, 520.0, 0.0, 20.0);
    run_psk(buf, n, dec, sizeof(dec));
    printf("[5] Hold test: before=%.2f after=%.2f\n", held_f, PskAfc_FreqHz());
    if (fabsf(PskAfc_FreqHz() - held_f) > 0.01f)
    {
        printf("FAIL [5]\n"); fail++;
    }

    free(buf);
    printf("PSK_AFC RESULT: %s\n", fail ? "FAIL" : "PASS");
    return fail ? 1 : 0;
}
