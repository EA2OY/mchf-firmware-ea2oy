/* loopback_ft2.c — EA2OY P5 test tool: FT2 TX loopback proof.
 *
 * Drives the REAL firmware TX generator for a full slot and captures the raw
 * 48 kHz ISR samples into a WAV, to be decoded by wav_decode -ft2:
 *
 *   Ftx_Start(FT2) -> Ftx_QueueTx(msg) -> Ftx_SlotStart(0) [parity 0]
 *   -> Ftx_TxStart(0) -> Ftx_IsrTxSample48k() x slot samples -> WAV
 *
 * No standalone synthesis: the WAV is exactly what the firmware ISR would
 * feed to the transmitter. If wav_decode -ft2 decodes the known message
 * back, the FT2 TX timing + Gaussian pulse + tone mapping are proven.
 *
 * Structural checks (printed): 500 ms leading silence, signal window
 * [0.5 s, 0.5 s + nsym*sps/48000], TX done before slot end. With the old
 * FT4 timing (2304 sps) the FT2 signal would overrun the 3.75 s slot and
 * these checks fail.
 *
 * Usage: loopback_ft2 [-proto ft2|ft4|ft8] [-msg TEXT] [-carrier HZ] [-out FILE]
 * Defaults: proto=ft2, msg="CQ EA2OY FN31", carrier=1500, out=out/loopback_ft2.wav
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ftx.h"
#include "ft8lib/constants.h"
#include "ft8lib/message.h"

#define LB_FS 48000

static LARGE_INTEGER g_qpc_freq;

static uint32_t host_now_us(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint32_t)((now.QuadPart * 1000000LL) / g_qpc_freq.QuadPart);
}

static int g_fails = 0;
#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL (%s:%d): %s\n", __FILE__, __LINE__, #cond); \
        ++g_fails; \
    } \
} while (0)

static void put_le16(unsigned char* p, unsigned v) { p[0] = (unsigned char)(v & 0xFF); p[1] = (unsigned char)((v >> 8) & 0xFF); }
static void put_le32(unsigned char* p, unsigned long v) { for (int i = 0; i < 4; ++i) p[i] = (unsigned char)((v >> (8 * i)) & 0xFF); }

static bool write_wav48(const char* path, const int16_t* s, int n)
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
    put_le32(h + 24, LB_FS);
    put_le32(h + 28, (unsigned long)LB_FS * 2);
    put_le16(h + 32, 2);
    put_le16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    put_le32(h + 40, (unsigned long)data_bytes);
    fwrite(h, 1, 44, f);
    fwrite(s, 2, (size_t)n, f);
    fclose(f);
    return true;
}

int main(int argc, char** argv)
{
    QueryPerformanceFrequency(&g_qpc_freq);

    ftx_proto_t proto = FTX_FT2;
    const char* msg = "CQ EA2OY FN31";
    uint16_t carrier = 1500;               /* on-bin for FT2: 1500 / 41.6667 = 36.0 */
    const char* out = "out/loopback_ft2.wav";

    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "-proto") == 0 && i + 1 < argc)
        {
            const char* v = argv[++i];
            proto = (strcmp(v, "ft4") == 0) ? FTX_FT4 : (strcmp(v, "ft8") == 0) ? FTX_FT8 : FTX_FT2;
        }
        else if (strcmp(argv[i], "-msg") == 0 && i + 1 < argc) msg = argv[++i];
        else if (strcmp(argv[i], "-carrier") == 0 && i + 1 < argc) carrier = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "-out") == 0 && i + 1 < argc) out = argv[++i];
    }

    /* Expected TX geometry (mirrors ftx_tx.c Ftx_QueueTx; checks only) */
    uint32_t slot_ms = (proto == FTX_FT2) ? FTX_SLOT_MS_FT2 : (proto == FTX_FT4) ? FTX_SLOT_MS_FT4 : FTX_SLOT_MS_FT8;
    uint32_t sps, nsym;
    if (proto == FTX_FT2) { nsym = FT4_NN; sps = (uint32_t)(FT2_SYMBOL_PERIOD * (float)LB_FS + 0.5f); }
    else if (proto == FTX_FT4) { nsym = FT4_NN; sps = 2304u; }
    else { nsym = FT8_NN; sps = 7680u; }
    uint32_t delay_n = FTX_TX_DELAY_MS * (LB_FS / 1000u);   /* 24000 samples = 0.5 s */
    uint32_t total_n = nsym * sps;
    uint32_t slot_n = slot_ms * (LB_FS / 1000u);

    printf("proto=%s msg='%s' carrier=%u Hz\n",
           proto == FTX_FT2 ? "FT2" : proto == FTX_FT4 ? "FT4" : "FT8", msg, (unsigned)carrier);
    printf("expect: sps=%u nsym=%u -> signal %u..%u samples (%.3f s) in %u-sample slot (%.2f s)\n",
           (unsigned)sps, (unsigned)nsym, (unsigned)delay_n, (unsigned)(delay_n + total_n),
           (double)total_n / LB_FS, (unsigned)slot_n, (double)slot_n / LB_FS);

    /* payload preview (same packing Ftx_QueueTx does internally) */
    uint8_t payload[FTX_PAYLOAD_LENGTH_BYTES];
    if (Ftx_PackMessage(msg, payload))
    {
        printf("payload:");
        for (int i = 0; i < FTX_PAYLOAD_LENGTH_BYTES; ++i) printf(" %02X", payload[i]);
        printf("\n");
    }
    else
    {
        printf("ERROR: Ftx_PackMessage failed\n");
        return 1;
    }

    Ftx_SetTimeSource(host_now_us);
    uint32_t needed = Ftx_MemNeeded(proto, NULL);
    void* mem = malloc(needed);
    CHECK(mem != NULL);
    CHECK(Ftx_StartEx(proto, mem, needed, NULL, 0));

    /* --- drive the real TX exactly like the firmware integration --- */
    CHECK(Ftx_QueueTx(msg, carrier, 0));          /* parity 0 -> even slots */
    CHECK(Ftx_TxFreq() == carrier);
    CHECK(!Ftx_TxDue());                          /* not due before a slot start */
    Ftx_SlotStart(0);                             /* slot boundary, parity 0 */
    CHECK(Ftx_TxDue());
    CHECK(Ftx_TxStart(0));                        /* 0 ms into slot -> 0.5 s delay */
    CHECK(Ftx_TxActive());

    int16_t* buf = (int16_t*)malloc(sizeof(int16_t) * (size_t)slot_n);
    CHECK(buf != NULL);
    int nonzero = 0, early_viol = 0;
    uint32_t first_nz = 0xFFFFFFFFu, last_nz = 0;
    for (uint32_t i = 0; i < slot_n; ++i)
    {
        int16_t v = Ftx_IsrTxSample48k();
        buf[i] = v;
        if (v != 0)
        {
            ++nonzero;
            if (first_nz == 0xFFFFFFFFu) first_nz = i;
            last_nz = i;
            if (i < delay_n) ++early_viol;
        }
    }
    CHECK(!Ftx_TxActive());                       /* signal fits inside the slot */

    /* structural timing checks */
    CHECK(early_viol == 0);                       /* 0.5 s leading silence */
    CHECK(first_nz >= delay_n && first_nz < delay_n + 256u);
    CHECK(last_nz + 256u > delay_n + total_n && last_nz <= delay_n + total_n);
    printf("got   : first_nz=%u (expect >=%u), last_nz=%u (expect <%u), nonzero=%d\n",
           (unsigned)first_nz, (unsigned)delay_n, (unsigned)last_nz,
           (unsigned)(delay_n + total_n), nonzero);

    CHECK(write_wav48(out, buf, (int)slot_n));
    printf("wrote : %s (%u samples @ %d Hz, %.2f s)\n", out, (unsigned)slot_n, LB_FS, (double)slot_n / LB_FS);
    printf("decode: wav_decode%s %s\n", proto == FTX_FT2 ? " -ft2" : proto == FTX_FT4 ? " -ft4" : "", out);

    free(buf);
    Ftx_Stop();
    free(mem);
    printf("%s (%d failures)\n", g_fails ? "LOOPBACK FAILED" : "LOOPBACK TX OK", g_fails);
    return g_fails ? 1 : 0;
}