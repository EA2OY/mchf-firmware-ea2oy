/* EA2OY P9: host test of the NAVTEX / SITOR-B decoder.
 * Generates 100 baud, 170 Hz shift FSK audio at 12 kHz with CCIR 476 + DX/RX 280 ms interleaving,
 * frequency offset, inverted polarity, AWGN noise, and bit/burst errors.
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "testutil.h"
#include "../../mchf-eclipse/drivers/digimodes/common/digitext.h"
#include "../../mchf-eclipse/drivers/digimodes/navtex/navtex.h"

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
    const char* msg =
        "ZCZC LA01\n"
        "141200 UTC DEC\n"
        "GALE WARNING METAREA 2.\n"
        "SW WINDS 35 KT IN BAY OF BISCAY 45-30N 004-15W.\n"
        "NNNN\n";

    uint8_t slots[2048];
    int nslots = build_sitor_slots(slots, 2048, msg, 18);
    size_t cap = (size_t)nslots * 7 * SPB + 4096;
    float* buf = (float*)malloc(cap * sizeof(float));
    char dec[2048];
    int fail = 0;

    /* 1. Clean nominal 1700 Hz */
    tu_seed(1);
    size_t n = synth_fsk(buf, cap, slots, nslots, 1700.0, 170.0, 0, 100.0, -1, -1);
    Navtex_Init();
    DigiText_Clear();
    run_decoder(buf, n, dec, sizeof(dec));
    char hdr[16] = {0};
    Navtex_LastHeader(hdr);
    printf("[1] Clean 1700 Hz: locked=%d msgs=%u hdr='%s' errs=%u\n",
           Navtex_IsLocked(), (unsigned)Navtex_MsgCount(), hdr, (unsigned)Navtex_ErrorCount());
    if (!strstr(dec, "GALE WARNING METAREA 2.") || !strstr(dec, "45-30N 004-15W.") ||
        strcmp(hdr, "LA01") != 0 || Navtex_MsgCount() != 1 || Navtex_ErrorCount() != 0)
    {
        printf("FAIL [1]: dec='%s'\n", dec);
        fail++;
    }

    /* 2. Frequency offset (+35 Hz) + AWGN SNR +8 dB */
    tu_seed(2);
    n = synth_fsk(buf, cap, slots, nslots, 1735.0, 170.0, 0, 8.0, -1, -1);
    Navtex_Init();
    DigiText_Clear();
    run_decoder(buf, n, dec, sizeof(dec));
    printf("[2] +35 Hz @ 8 dB: locked=%d tracked_fc=%.1f Hz off=%+d Hz msgs=%u errs=%u\n",
           Navtex_IsLocked(), Navtex_CenterHz(), Navtex_TuningOffsetHz(),
           (unsigned)Navtex_MsgCount(), (unsigned)Navtex_ErrorCount());
    if (!strstr(dec, "BAY OF BISCAY") || Navtex_TuningOffsetHz() < 20 || Navtex_ErrorCount() > 1)
    {
        printf("FAIL [2]: dec='%s'\n", dec);
        fail++;
    }

    /* 3. Inverted polarity + -30 Hz offset + AWGN 10 dB */
    tu_seed(3);
    n = synth_fsk(buf, cap, slots, nslots, 1670.0, 170.0, 1, 10.0, -1, -1);
    Navtex_Init();
    DigiText_Clear();
    run_decoder(buf, n, dec, sizeof(dec));
    printf("[3] Inverted -30 Hz @ 10 dB: locked=%d tracked_fc=%.1f Hz msgs=%u errs=%u\n",
           Navtex_IsLocked(), Navtex_CenterHz(), (unsigned)Navtex_MsgCount(), (unsigned)Navtex_ErrorCount());
    if (!strstr(dec, "GALE WARNING METAREA 2.") || Navtex_ErrorCount() > 1)
    {
        printf("FAIL [3]: dec='%s'\n", dec);
        fail++;
    }

    /* 4. DX/RX FEC recovery: corrupt one DX slot (3 bits) and a different RX slot (1 bit) + strict framing */
    tu_seed(4);
    n = synth_fsk(buf, cap, slots, nslots, 1700.0, 170.0, 0, 12.0, 50, 75);
    Navtex_Init();
    Navtex_SetStrictFraming(true);
    DigiText_Clear();
    run_decoder(buf, n, dec, sizeof(dec));
    printf("[4] FEC test: fec_recovered=%u errs=%u in_msg=%d\n",
           (unsigned)Navtex_FecRecoveredCount(), (unsigned)Navtex_ErrorCount(), Navtex_InMessage());
    if (!strstr(dec, "ZCZC LA01") || !strstr(dec, "NNNN") ||
        Navtex_FecRecoveredCount() < 2 || Navtex_ErrorCount() != 0 || Navtex_InMessage())
    {
        printf("FAIL [4]: dec='%s'\n", dec);
        fail++;
    }

    free(buf);
    printf("NAVTEX RESULT: %s\n", fail ? "FAIL" : "PASS");
    return fail ? 1 : 0;
}
