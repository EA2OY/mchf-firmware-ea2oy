/* EA2OY fork - software UTC clock driven by the codec sample clock. GPLv3.
 *
 * The I2S block ISR adds the number of 48 kHz frames to a 64-bit counter (kept as two 32 bit
 * words, guarded by a sequence counter). Everything else is main-loop code: the UTC time is
 * frames/48 (ms) plus a signed offset which is changed by Set/Nudge only. */
#include "timesync.h"
#include "timesync_util.h"
#include "timesync_store.h"
#include <string.h>

#if defined(_MSC_VER)
  #include <intrin.h>
  #define TS_BARRIER() _ReadWriteBarrier()
#else
  #define TS_BARRIER() __asm volatile("" ::: "memory")
#endif

#ifdef TIMESYNC_HOST_TEST
void (*Timesync_TestHook)(void);                 /* called between the two word reads */
#define TS_HOOK() do { if (Timesync_TestHook != 0) { Timesync_TestHook(); } } while (0)
#else
#define TS_HOOK() do { } while (0)
#endif

/* ISR-written (seqlock protected) */
static volatile uint32_t g_seq;
static volatile uint32_t g_lo;
static volatile uint32_t g_hi;

/* main-loop state */
static int64_t  g_offset_ms;
static tsrc_t   g_src;
static uint16_t g_unc_ms;

void Timesync_Init(void)
{
    g_seq = 0; g_lo = 0; g_hi = 0;
    g_offset_ms = 0;
    g_src = TSRC_NONE;
    g_unc_ms = TIMESYNC_UNC_UNKNOWN;
    Timesync_DtReset();
}

void Timesync_IsrFrames(uint32_t n)
{
    g_seq = g_seq + 1u;
    TS_BARRIER();
    const uint32_t lo = g_lo + n;
    if (lo < n) { g_hi = g_hi + 1u; }
    g_lo = lo;
    TS_BARRIER();
    g_seq = g_seq + 1u;
}

uint64_t Timesync_FramesIsr(void)
{
    return ((uint64_t)g_hi << 32) | g_lo;
}

uint64_t Timesync_FramesNow(void)
{
    uint32_t s1, s2, lo, hi;
    unsigned tries = 0;
    do {
        s1 = g_seq;
        TS_BARRIER();
        lo = g_lo;
        TS_HOOK();
        hi = g_hi;
        TS_BARRIER();
        s2 = g_seq;
        tries++;
    } while ((s1 != s2 || (s1 & 1u) != 0u) && tries < 64u);
    return ((uint64_t)hi << 32) | lo;
}

uint64_t Timesync_FramesToMs(uint64_t frames)
{
    return (uint64_t)((int64_t)(frames / TIMESYNC_FRAMES_PER_MS) + g_offset_ms);
}

uint64_t Timesync_NowMs(void)
{
    return Timesync_FramesToMs(Timesync_FramesNow());
}

uint16_t Timesync_DefaultUncertainty(tsrc_t src)
{
    switch (src) {
    case TSRC_MANUAL: return 300;
    case TSRC_FT8:    return 200;
    case TSRC_RWM:    return 40;
    case TSRC_WWV:    return 50;
    case TSRC_CAT:    return 500;
    default:          return TIMESYNC_UNC_UNKNOWN;
    }
}

void Timesync_SetUnc(uint64_t utc_ms, tsrc_t src, uint16_t unc_ms)
{
    const uint64_t f = Timesync_FramesNow();
    g_offset_ms = (int64_t)utc_ms - (int64_t)(f / TIMESYNC_FRAMES_PER_MS);
    g_src = src;
    g_unc_ms = unc_ms;
}

void Timesync_Set(uint64_t utc_ms, tsrc_t src)
{
    Timesync_SetUnc(utc_ms, src, Timesync_DefaultUncertainty(src));
}

void Timesync_NudgeUnc(int32_t delta_ms, tsrc_t src, uint16_t unc_ms)
{
    g_offset_ms += delta_ms;
    g_src = src;
    g_unc_ms = unc_ms;
}

void Timesync_Nudge(int32_t delta_ms, tsrc_t src)
{
    const uint16_t unc = (src == g_src) ? g_unc_ms : Timesync_DefaultUncertainty(src);
    Timesync_NudgeUnc(delta_ms, src, unc);
}

void Timesync_AlignToQuarterMinute(void)
{
    const uint64_t t = Timesync_NowMs();
    const uint64_t q = ((t + 7500u) / 15000u) * 15000u;
    Timesync_SetUnc(q, TSRC_MANUAL, 300);
}

bool Timesync_IsSynced(void)            { return g_src >= TSRC_MANUAL; }
tsrc_t Timesync_Source(void)            { return g_src; }
uint16_t Timesync_UncertaintyMs(void)   { return g_unc_ms; }
bool Timesync_NeedsConfirmation(void)   { return g_src == TSRC_NONE || g_src == TSRC_EEPROM_EST; }

bool Timesync_CatSetUnix(uint32_t unix_seconds)
{
    uint64_t ms;
    if (!Tsu_UnixToMs(unix_seconds, &ms)) { return false; }
    Timesync_SetUnc(ms + 500u, TSRC_CAT, Timesync_DefaultUncertainty(TSRC_CAT));
    return true;
}

/* ---- persistent estimate: 16 bytes: "TSE1", utc_s LE32, src, 0 x5, crc16 LE ---- */
#define EST_MAGIC0 'T'
#define EST_LEN    16u

static uint16_t crc16_ccitt(const uint8_t *p, unsigned n)
{
    uint16_t crc = 0xFFFFu;
    while (n--) {
        crc ^= (uint16_t)((uint16_t)(*p++) << 8);
        for (int i = 0; i < 8; i++) {
            crc = (uint16_t)((crc & 0x8000u) ? (uint32_t)((crc << 1) ^ 0x1021u) : (uint32_t)(crc << 1));
        }
    }
    return crc;
}

void Timesync_SaveEstimate(void)
{
    if (g_src == TSRC_NONE) { return; }          /* nothing worth keeping */
    uint8_t r[EST_LEN];
    memset(r, 0, sizeof r);
    const uint32_t s = (uint32_t)(Timesync_NowMs() / 1000u);
    r[0] = EST_MAGIC0; r[1] = 'S'; r[2] = 'E'; r[3] = '1';
    r[4] = (uint8_t)s; r[5] = (uint8_t)(s >> 8); r[6] = (uint8_t)(s >> 16); r[7] = (uint8_t)(s >> 24);
    r[8] = (uint8_t)g_src;
    const uint16_t c = crc16_ccitt(r, 14);
    r[14] = (uint8_t)c; r[15] = (uint8_t)(c >> 8);
    (void)Tsstore_Write(TIMESYNC_EEPROM_ADDR, r, EST_LEN);
}

bool Timesync_LoadEstimate(void)
{
    uint8_t r[EST_LEN];
    if (Tsstore_Read(TIMESYNC_EEPROM_ADDR, r, EST_LEN) == 0) { return false; }
    if (r[0] != EST_MAGIC0 || r[1] != 'S' || r[2] != 'E' || r[3] != '1') { return false; }
    const uint16_t c = (uint16_t)(r[14] | ((uint16_t)r[15] << 8));
    if (c != crc16_ccitt(r, 14)) { return false; }
    const uint32_t s = (uint32_t)r[4] | ((uint32_t)r[5] << 8) | ((uint32_t)r[6] << 16) | ((uint32_t)r[7] << 24);
    if ((uint64_t)s * 1000u >= TSU_MAX_MS) { return false; }
    Timesync_SetUnc((uint64_t)s * 1000u, TSRC_EEPROM_EST, TIMESYNC_UNC_UNKNOWN);
    return true;
}
