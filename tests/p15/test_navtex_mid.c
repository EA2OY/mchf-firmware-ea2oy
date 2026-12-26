/* EA2OY P15: NAVTEX entered in the middle of a message, or after noise (2.8 often locked on a wrong bit phase).
 * Generates 100 baud, 170 Hz shift FSK audio at 12 kHz with CCIR 476 + DX/RX 280 ms interleaving,
 * frequency offset, inverted polarity, AWGN noise, and bit/burst errors.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "testutil.h"
#include "digitext.h"
#include "navtex.h"

#define FS 12000
#define SPB 120 /* 100 baud at 12 kHz */

/* Build SITOR-B interleaved slot stream: phasing + message + trailing idle.
 * Returns number of 7-bit slots written to slots[]. */
static int build_sitor_slots(uint8_t* slots, int cap, const char* text, int phasing_pairs)
{
    uint8_t plain[1024];
    int np = 0;
    bool in_figs = false;

    /* Start in LTRS */
    plain[np++] = 0x5Au; /* LTRS */
    for (const char* p = text; *p && np < 1010; p++)
    {
        bool need_figs = false;
        if (*p == '\n') { plain[np++] = 0x78u; plain[np++] = 0x6Cu; continue; }
        if (*p == '\r') { plain[np++] = 0x78u; continue; }
        uint8_t code = Navtex_EncodeCcir476(*p, &need_figs);
        if (!code) { continue; }
        if (*p != ' ' && need_figs != in_figs)
        {
            plain[np++] = need_figs ? 0x36u : 0x5Au;
            in_figs = need_figs;
        }
        plain[np++] = code;
    }
    /* Pad tail with idle alpha */
    for (int i = 0; i < 6 && np < 1020; i++) { plain[np++] = 0x0Fu; }

    int ns = 0;
    for (int i = 0; i < phasing_pairs && ns + 2 <= cap; i++)
    {
        slots[ns++] = 0x0Fu; /* DX: SIA (alpha) */
        slots[ns++] = 0x66u; /* RX: RPT */
    }
    for (int k = 0; k < np + 3 && ns + 2 <= cap; k++)
    {
        slots[ns++] = (k < np) ? plain[k] : 0x0Fu;             /* DX[k] */
        slots[ns++] = (k >= 2 && k - 2 < np) ? plain[k - 2] : 0x66u; /* RX[k-2] -> 5 slots after DX[k-2] */
    }
    return ns;
}

static size_t synth_fsk(float* out, size_t cap, const uint8_t* slots, int nslots,
                        double fc_hz, double shift_hz, int inverted, double snr_db,
                        int corrupt_slot_a, int corrupt_slot_b)
{
    size_t n = 0;
    double ph = 0.0;
    double amp = 0.5;
    double sigma = (snr_db < 90.0) ? sqrt((amp * amp / 2.0) / pow(10.0, snr_db / 10.0) * (6000.0 / 300.0)) : 0.0;

    for (int s = 0; s < nslots; s++)
    {
        uint8_t w = slots[s];
        if (s == corrupt_slot_a) { w ^= 0x15u; } /* 3-bit burst in DX slot */
        if (s == corrupt_slot_b) { w ^= 0x04u; } /* 1-bit error in RX slot */
        for (int b = 0; b < 7; b++)
        {
            int bit = (w >> b) & 1;
            if (inverted) { bit ^= 1; }
            double f = bit ? (fc_hz - shift_hz * 0.5) : (fc_hz + shift_hz * 0.5);
            double dw = 2.0 * PI_D * f / FS;
            for (int k = 0; k < SPB && n < cap; k++)
            {
                out[n++] = (float)(amp * sin(ph) + sigma * tu_gauss());
                ph += dw;
                if (ph > 2.0 * PI_D) { ph -= 2.0 * PI_D; }
            }
        }
    }
    return n;
}

static void run_decoder(const float* buf, size_t n, char* out, int out_cap)
{
    int ol = 0;
    for (size_t i = 0; i + 8 <= n; i += 8)
    {
        Navtex_IsrRx12k(buf + i, 8);
        if (((i / 8) & 3) == 3)
        {
            Navtex_Step(1000);
            char tmp[64];
            int g = DigiText_Get(tmp, sizeof(tmp));
            for (int k = 0; k < g && ol < out_cap - 1; k++) { out[ol++] = tmp[k]; }
        }
    }
    for (int r = 0; r < 8; r++) { Navtex_Step(1000); }
    char tmp[128];
    int g = DigiText_Get(tmp, sizeof(tmp));
    for (int k = 0; k < g && ol < out_cap - 1; k++) { out[ol++] = tmp[k]; }
    out[ol] = '\0';
}


int main(void)
{
    static const char msg[] = "ZCZC LA01\n141200 UTC DEC\nGALE WARNING METAREA 2.\nSW WINDS 35 KT IN BAY OF BISCAY 45-30N 004-15W.\n"
                              "WIND BACKING SOUTH LATER WITH RAIN AND MODERATE VISIBILITY.\nNNNN\n";
    static const char key[] = "RAIN AND MODERATE VISIBILITY";
    static const double snr[3] = { 100, 8, 3 };
    static const int want[2][3] = { { 30, 30, 8 }, { 30, 30, 7 } };      /* of 30; 2.8: 30 30 1 / 25 24 1 */
    static char dec[4096];
    uint8_t sl[2048];
    const int ns = build_sitor_slots(sl, 2048, msg, 18);
    const size_t cap = (size_t)ns * 7 * SPB + 200000;
    float* b = malloc(cap * sizeof(float));
    float* c = malloc(cap * sizeof(float));
    int fails = 0;
    for (int mid = 0; mid < 2; mid++)
        for (int s = 0; s < 3; s++) {
            int ok = 0;
            for (int k = 0; k < 30; k++) {
                tu_seed(100 + k);
                srand(k * 77 + 5);
                size_t n = synth_fsk(b, cap, sl, ns, 1700 + (k % 7 - 3) * 8, 170, k & 1, snr[s], -1, -1), m = 0;
                if (!mid) {
                    const size_t q = 24000 + rand() % 50000;
                    for (size_t i = 0; i < q; i++) { c[m++] = (float)(0.5 * tu_gauss()); }
                    memcpy(c + m, b, n * sizeof(float));
                    m += n;
                } else {
                    const size_t q = (size_t)(36 * 7 + rand() % 600) * SPB + rand() % 120;
                    memcpy(c, b + q, (n - q) * sizeof(float));
                    m = n - q;
                }
                Navtex_Init();
                DigiText_Clear();
                run_decoder(c, m, dec, sizeof dec);
                if (strstr(dec, key)) { ok++; }
            }
            printf("NAVTEX %-16s SNR %3.0f: %d/30 (at least %d)\n", mid ? "mid-message" : "after noise", snr[s], ok, want[mid][s]);
            if (ok < want[mid][s]) { fails++; }
        }
    puts(fails ? "FAILED" : "ALL PASSED");
    return fails;
}
