/* gen_ft2.c — EA2OY P5 test tool: standalone FT2 signal generator.
 *
 * Synthesizes a GENUINE FT2 transmission (FT2 = FT4 at double symbol rate):
 *   4-GFSK, 4 tones, tone spacing 41.6667 Hz (h = 1.0), 41.667 baud,
 *   NSPS = 288 samples/symbol @ 12 kHz, symbol period 24 ms,
 *   105 channel symbols = 2 ramp + 4x(4 Costas sync) + 3x29 data (FT4 frame),
 *   LDPC(174,91) + CRC-14, 77-bit payload, FT4 XOR sequence,
 *   continuous-phase GFSK, Gaussian BT = 1.0, raised-cosine envelope ramps.
 *
 * Reuses the production encoder chain (Ftx_PackMessage + ft4_encode) so the
 * frame bits are exactly the firmware's; only the modulator is local.
 * Output: 16-bit mono 12 kHz WAV (signal starts at sample 0).
 *
 * Usage: gen_ft2 [-out FILE] [-carrier HZ] [-amp N] [message...]
 * Default message: "CQ EA2OY FN31"; default out: out/test_ft2.wav
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ftx.h"
#include "ft8lib/encode.h"
#include "ft8lib/constants.h"
#include "ft8lib/message.h"

#define GEN_FS       12000.0                 /* sample rate (Hz)              */
#define GEN_SPB      ((int)(FT2_SYMBOL_PERIOD * GEN_FS))   /* 288 samples/sym */
#define GEN_NSYM     FT4_NN                  /* 105 channel symbols           */
#define GEN_BT       1.0f                    /* Gaussian BT (FT4_BT)          */
#define GEN_GK       5.336446f               /* pi*sqrt(2/ln2), ftx_tx.c      */
#define GEN_RAMP     (GEN_SPB / 8)           /* 36 samples, ftx_tx.c convention */
#define GEN_TOTAL    48000                   /* file length: 4.0 s >= 156 blocks (RX capture needs 3.744 s) */
#define GEN_SPACING  (GEN_FS / GEN_SPB)      /* 41.6667 Hz tone spacing       */

/* Gaussian-smoothed rectangular pulse, unit symbol width, centered at 0 (ftx_tx.c build_pulse) */
static double gpulse(double t)
{
    double a1 = GEN_GK * GEN_BT * (t + 0.5);
    double a2 = GEN_GK * GEN_BT * (t - 0.5);
    return 0.5 * (erf(a1) - erf(a2));
}

static void put_le16(unsigned char* p, unsigned v) { p[0] = (unsigned char)(v & 0xFF); p[1] = (unsigned char)((v >> 8) & 0xFF); }
static void put_le32(unsigned char* p, unsigned long v) { for (int i = 0; i < 4; ++i) p[i] = (unsigned char)((v >> (8 * i)) & 0xFF); }

static bool write_wav16(const char* path, const short* s, int n)
{
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    unsigned char h[44];
    int data_bytes = n * 2;
    memcpy(h, "RIFF", 4);
    put_le32(h + 4, (unsigned long)(36 + data_bytes));
    memcpy(h + 8, "WAVE", 4);
    memcpy(h + 12, "fmt ", 4);
    put_le32(h + 16, 16);
    put_le16(h + 20, 1);            /* PCM */
    put_le16(h + 22, 1);            /* mono */
    put_le32(h + 24, (unsigned long)GEN_FS);
    put_le32(h + 28, (unsigned long)GEN_FS * 2);
    put_le16(h + 32, 2);
    put_le16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    put_le32(h + 40, (unsigned long)data_bytes);
    fwrite(h, 1, 44, f);
    for (int i = 0; i < n; ++i)
    {
        unsigned short u = (unsigned short)s[i];
        fputc(u & 0xFF, f);
        fputc(u >> 8, f);
    }
    fclose(f);
    return true;
}

int main(int argc, char** argv)
{
    const char* out = "out/test_ft2.wav";
    double carrier = 1500.0;   /* on-bin: 1500 / 41.6667 = 36.0 exactly */
    int amp = 30000;
    const char* msg = NULL;

    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "-out") == 0 && i + 1 < argc) out = argv[++i];
        else if (strcmp(argv[i], "-carrier") == 0 && i + 1 < argc) carrier = atof(argv[++i]);
        else if (strcmp(argv[i], "-amp") == 0 && i + 1 < argc) amp = atoi(argv[++i]);
        else if (msg == NULL) msg = argv[i];
    }
    if (!msg) msg = "CQ EA2OY FN31";

    /* 1) pack message -> 77-bit payload (10 bytes), round-trip check */
    uint8_t payload[FTX_PAYLOAD_LENGTH_BYTES];
    if (!Ftx_PackMessage(msg, payload))
    {
        fprintf(stderr, "ERROR: Ftx_PackMessage failed for '%s'\n", msg);
        return 1;
    }
    char back[FTX_MSG_LEN];
    bool rt_ok = Ftx_UnpackMessage(payload, back);
    printf("msg      : %s\n", msg);
    printf("payload  :");
    for (int i = 0; i < 10; ++i) printf(" %02X", payload[i]);
    printf("\nroundtrip: %s (%s)\n", back, (rt_ok && strcmp(back, msg) == 0) ? "exact" : "DIFFERS!");

    /* 2) FT4/FT2 encode: XOR seq + CRC-14 + LDPC(174,91) + gray map -> 105 tones */
    uint8_t tones[GEN_NSYM];
    ft4_encode(payload, tones);

    /* self-check: Costas sync blocks at 1-4, 34-37, 67-70, 100-103; ramps at 0, 104 */
    int struct_ok = (tones[0] == 0 && tones[104] == 0);
    for (int m = 0; m < 4 && struct_ok; ++m)
        for (int k = 0; k < 4; ++k)
            if (tones[1 + 33 * m + k] != kFT4_Costas_pattern[m][k]) struct_ok = 0;
    printf("frame    : %d symbols (2 ramp + 16 sync + 87 data), structure %s\n", GEN_NSYM, struct_ok ? "OK" : "BROKEN!");
    if (!struct_ok) return 2;

    /* 3) continuous-phase GFSK modulation @ NSPS 288, spacing 41.6667 Hz, BT 1.0 */
    static short pcm[GEN_TOTAL];
    double spacing = GEN_SPACING;
    double w0 = 2.0 * M_PI * carrier / GEN_FS;      /* phase increment per sample (carrier) */
    double phase = 0.0;
    int n_sig = GEN_NSYM * GEN_SPB;                 /* 30240 samples = 2.52 s */

    for (int n = 0; n < GEN_TOTAL; ++n)
    {
        double dev = 0.0;
        if (n < n_sig)
        {
            double tau = (double)n / (double)GEN_SPB;   /* time in symbol units */
            int k0 = (int)ceil(tau - 2.0); if (k0 < 0) k0 = 0;
            int k1 = (int)floor(tau + 1.0); if (k1 > GEN_NSYM - 1) k1 = GEN_NSYM - 1;
            for (int k = k0; k <= k1; ++k)
                dev += (double)tones[k] * gpulse(tau - (double)k - 0.5);
            dev *= spacing;
        }
        phase += w0 + 2.0 * M_PI * dev / GEN_FS;
        if (phase > 2.0 * M_PI) phase -= 2.0 * M_PI * floor(phase / (2.0 * M_PI));

        double env = 1.0;
        if (n < GEN_RAMP)
        {
            double x = M_PI * 0.5 * (double)n / (double)GEN_RAMP;
            env = sin(x) * sin(x);
        }
        else if (n >= n_sig - GEN_RAMP)
        {
            double x = M_PI * 0.5 * (double)(n_sig - 1 - n) / (double)GEN_RAMP;
            env = sin(x) * sin(x);
        }
        double v = (n < n_sig) ? amp * env * sin(phase) : 0.0;
        if (v > 32767.0) v = 32767.0;
        if (v < -32768.0) v = -32768.0;
        pcm[n] = (short)lround(v);
    }

    if (!write_wav16(out, pcm, GEN_TOTAL))
    {
        fprintf(stderr, "ERROR: cannot write %s\n", out);
        return 3;
    }

    printf("modul    : 4-GFSK spacing %.4f Hz (h=%.3f), rate %.3f baud, NSPS %d @ %.0f Hz\n",
           spacing, spacing * FT2_SYMBOL_PERIOD, 1.0 / FT2_SYMBOL_PERIOD, GEN_SPB, GEN_FS);
    printf("carrier  : %.1f Hz (bin %.2f), ramp %d samples, BT %.1f\n", carrier, carrier / spacing, GEN_RAMP, (double)GEN_BT);
    printf("signal   : %d samples (%.3f s) at sample 0; file %d samples (%.2f s)\n",
           n_sig, n_sig / GEN_FS, GEN_TOTAL, (double)GEN_TOTAL / GEN_FS);
    printf("wrote    : %s\n", out);
    return 0;
}