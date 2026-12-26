/* EA2OY fork - help for the FT8 operator (see ftx_ops.h). GPLv3. */
#include "ftx_ops.h"
#include "ftx_cty.h"
#include "log_util.h"
#include <string.h>

/* ================================================================ countries */

#define CTY_MAX   352u                                  /* the table has 340 */
static uint8_t s_cty[QB_COUNT][CTY_MAX / 8u];           /* row 0 (QB_OTHER): on any band */
static bool    s_cty_ready, s_cty_any;

void FtxCty_Clear(void)
{
    memset(s_cty, 0, sizeof(s_cty));
    s_cty_ready = s_cty_any = false;
}

void FtxCty_SetReady(bool ready) { s_cty_ready = ready; }
bool FtxCty_Ready(void)          { return s_cty_ready; }

void FtxCty_Worked(const char* call, uint8_t band)
{
    const int e = Ftx_LookupEntity(call);
    if (e < 0 || e >= (int)CTY_MAX) { return; }
    s_cty_any = true;
    s_cty[0][e >> 3] |= (uint8_t)(1u << (e & 7));
    if (band < QB_COUNT) { s_cty[band][e >> 3] |= (uint8_t)(1u << (e & 7)); }
}

ftx_cty_new_t FtxCty_Status(const char* call, uint8_t band)
{
    if (!s_cty_ready || !s_cty_any) { return FTX_CTY_KNOWN; }
    const int e = Ftx_LookupEntity(call);
    if (e < 0 || e >= (int)CTY_MAX) { return FTX_CTY_KNOWN; }
    const uint8_t m = (uint8_t)(1u << (e & 7));
    if (!(s_cty[0][e >> 3] & m)) { return FTX_CTY_NEW; }
    return (band < QB_COUNT && !(s_cty[band][e >> 3] & m)) ? FTX_CTY_NEW_BAND : FTX_CTY_KNOWN;
}

/* ================================================================ watched stations */

static char s_watch[FTX_WATCH_MAX][FTX_WATCH_LEN + 1];
static int  s_nwatch;
static bool s_watch_dirty;

static bool watch_text(const char* in, char out[FTX_WATCH_LEN + 1])
{
    int n = 0, letters = 0;
    if (!in) { return false; }
    for (; *in; in++) {
        char c = *in;
        if (c == '<' || c == '>') { continue; }
        if (c >= 'a' && c <= 'z') { c = (char)(c - 32); }
        const bool l = c >= 'A' && c <= 'Z';
        if ((!l && !(c >= '0' && c <= '9') && c != '/') || n >= FTX_WATCH_LEN) { return false; }
        letters += l;
        out[n++] = c;
    }
    out[n] = '\0';
    return n >= 2 && letters > 0;
}

static bool is_whole(const char* t)
{
    int last = -1, n = 0;
    for (; t[n]; n++) {
        if (t[n] >= '0' && t[n] <= '9') { last = n; }
    }
    return last >= 1 && last < n - 1;                   /* a figure that is not the first character, and letters after it */
}

static int watch_find(const char* t)
{
    for (int i = 0; i < s_nwatch; i++) {
        if (!strcmp(s_watch[i], t)) { return i; }
    }
    return -1;
}

bool FtxWatch_Has(const char* text)
{
    char t[FTX_WATCH_LEN + 1];
    return watch_text(text, t) && watch_find(t) >= 0;
}

bool FtxWatch_Is(const char* call)
{
    char t[FTX_WATCH_LEN + 1];
    if (!s_nwatch || !watch_text(call, t)) { return false; }
    for (int i = 0; i < s_nwatch; i++) {
        if (!strcmp(s_watch[i], t) || (!is_whole(s_watch[i]) && !strncmp(s_watch[i], t, strlen(s_watch[i])))) { return true; }
    }
    return false;
}

bool FtxWatch_Toggle(const char* text)
{
    char t[FTX_WATCH_LEN + 1];
    if (!watch_text(text, t)) { return false; }
    const int i = watch_find(t);
    if (i >= 0) {
        memmove(s_watch[i], s_watch[i + 1], (size_t)(s_nwatch - i - 1) * sizeof(s_watch[0]));
        s_nwatch--;
    } else {
        if (s_nwatch >= FTX_WATCH_MAX) { return false; }
        memcpy(s_watch[s_nwatch++], t, sizeof(t));
    }
    s_watch_dirty = true;
    return true;
}

int         FtxWatch_Count(void)    { return s_nwatch; }
const char* FtxWatch_Get(int i)     { return i >= 0 && i < s_nwatch ? s_watch[i] : ""; }
void        FtxWatch_Clear(void)    { s_nwatch = 0; s_watch_dirty = false; }
bool        FtxWatch_TakeDirty(void) { const bool d = s_watch_dirty; s_watch_dirty = false; return d; }

/* ================================================================ free place */

static uint8_t s_over[2][FTX_SPOT_CELLS];               /* half dB above the median */
static bool    s_heard[2];

void FtxSpot_Clear(void)
{
    memset(s_over, 0, sizeof(s_over));
    s_heard[0] = s_heard[1] = false;
}

void FtxSpot_Heard(uint8_t p, const uint8_t n[FTX_SPOT_CELLS])
{
    uint8_t o[FTX_SPOT_CELLS];
    int k = 0;
    p &= 1u;
    for (int i = FTX_SPOT_MIN / 50; i < FTX_SPOT_MAX / 50 + 4; i++) {
        if (n[i]) {                                     /* sorted, for the median */
            int j = k++;
            for (; j && o[j - 1] > n[i]; j--) { o[j] = o[j - 1]; }
            o[j] = n[i];
        }
    }
    const int med = k ? o[k / 2] : 0;
    for (int i = 0; i < FTX_SPOT_CELLS; i++) {          /* 1.5 dB: what noise moves by itself */
        s_over[p][i] = (uint8_t)((int)n[i] > med + 3 ? (int)n[i] - med - 3 : 0);
    }
    s_heard[p] = true;
}

void FtxSpot_Signal(uint8_t p, int hz, int width)
{
    p &= 1u;
    for (int c = hz / 50; c <= (hz + width) / 50; c++) {
        if (c >= 0 && c < FTX_SPOT_CELLS && s_over[p][c] < 100u) { s_over[p][c] = 100u; }
    }
}

bool FtxSpot_Known(uint8_t p) { return s_heard[p & 1u]; }

uint16_t FtxSpot_Find(uint8_t p, int width, uint16_t near_hz, uint16_t from_hz)
{
    p &= 1u;
    int from = from_hz > FTX_SPOT_MIN ? from_hz : FTX_SPOT_MIN;
    int want = near_hz < from ? from : near_hz > FTX_SPOT_MAX - width ? FTX_SPOT_MAX - width : near_hz;
    if (!s_heard[p]) { return (uint16_t)want; }
    int best = want, dist = 1 << 20;
    unsigned cost = ~0u;
    for (int f = from; f + width <= FTX_SPOT_MAX; f += 25) {
        unsigned c = 0;
        for (int k = (f - 25) / 50; k <= (f + width + 25) / 50; k++) {      /* 25 Hz of air on each side */
            if (k >= 0 && k < FTX_SPOT_CELLS && s_over[p][k] > c) { c = s_over[p][k]; }
        }
        const int d = f > want ? f - want : want - f;
        if (c < cost || (c == cost && d < dist)) { cost = c; dist = d; best = f; }
    }
    return (uint16_t)best;
}
