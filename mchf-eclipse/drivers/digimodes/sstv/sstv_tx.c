/* EA2OY fork - SSTV transmitter modulator. GPLv3.  See sstv_tx.h.
 *
 * The timeline mirrors the RX mode table (sstv_modes.c) exactly: per period the
 * scans sit at off_ms..off_ms+len_ms relative to the sync anchor, pixel j of a
 * scan covers pl = len*12/px samples and is keyed at 1500 + 3.13725*level Hz
 * (the RX inverts level = (f-1500)*0.31875).  Sync = 1200 Hz for sync_ms.
 * Everything else is 1500 Hz (porch/black).
 *
 * VIS block (RX vis detector in sstv.c): leader 1900 (300 ms), break 1200
 * (10 ms), leader 1900 (300 ms), 1200 Hz gap (25 ms, makes leader-2 end
 * detectable and fills the RX mstart window), then 8 bit cells of 30 ms
 * (1100 Hz = 1, 2100 Hz = 0, LSB first, even parity in bit 7), 1500 Hz tail
 * up to the first sync anchor.  Bit-cell start defaults to 350 samples after
 * leader-2 end; the RX bit windows are vt0+360*(k+1.5)+-96 with
 * vt0 ~= leader2_end + demod_lag - 39, so any offset in ~[270,440] decodes.
 * For automatic (VIS-selected) reception the modulator places the first anchor
 * itself at vt0+3600+first_ms*12 (vt0 = leader2 end - 39, the RX placement);
 * an explicit first_anchor overrides it (the loopback harness calibrates it). */
#include "sstv_tx.h"
#include "sstv.h"
#include "sstv_modes.h"
#include <math.h>
#include <string.h>

#define TX_TWO_PI 6.28318530717959f
#define TX_FS     12000.0f
#define TX_MS(x)  ((x) * 12.0f)        /* ms -> samples @12 kHz */
#define TX_F0     1500.0f              /* level 0 (black / porch) */
#define TX_KZ     3.1372549f           /* Hz per level (800/255) */
#define TX_FSYNC  1200.0f
#define TX_FLEAD  1900.0f
#define TX_FBIT1  1100.0f
#define TX_FBIT0  2100.0f

/* VIS block, samples */
#define VIS_L1    3600.0f              /* leader 1900, 300 ms (RX wants >=1200) */
#define VIS_BRK   120.0f               /* break 1200, 10 ms (RX wants 36..400) */
#define VIS_L2    3600.0f              /* leader 1900, 300 ms */
#define VIS_GAP   300.0f               /* 1200 gap: leader-2 end detect + mstart window */
#define VIS_CELL  360.0f               /* 30 ms per bit */
#define VIS_NBIT  8.0f
#define VIS_TAIL  360.0f               /* 1500 Hz between last bit and first anchor */
#define VIS_BITDEF 350.0f              /* default bit-cell start after leader-2 end */

#define TX_TAIL    2880.0f             /* 240 ms of 1500 Hz after the last scan */
#define TX_PREROLL 600.0f              /* 50 ms of 1500 Hz when no VIS */

typedef struct {
    /* configuration */
    const Sstv_ModeDef_t* md;
    const uint16_t* img;
    Sstv_TxRowFn prov;     /* optional streaming row source (img == NULL) */
    void*         prov_ctx;
    uint16_t rows;
    bool     vis;
    float    amp;
    /* timeline (samples, frame t=0 is the first generated sample) */
    float pre;        /* pre-roll end */
    float vis_brk, vis_l2, vis_gap, vis_bits, vis_bitse;
    float a0;         /* first sync anchor */
    float T;          /* sync period */
    float lo;         /* period content start offset = min(minoff,0)*12 */
    float line0;      /* first sample of the line region (a0 + min(minoff,0)*12) */
    float frame_end;  /* end of the last scan of the last period */
    float total;      /* frame_end + tail */
    /* run state */
    float t;
    float ph;
} sstv_tx_t;

static sstv_tx_t* volatile g_tx;

uint32_t Sstv_TxBytes(void) { return (uint32_t)sizeof(sstv_tx_t) + 8u; }

static inline int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline uint8_t chan8(uint16_t v, int ch)   /* 5/6/5 -> 8 bit */
{
    if (ch == 0) { return (uint8_t)((int)(v >> 11) * 255 / 31); }
    if (ch == 1) { return (uint8_t)((int)((v >> 5) & 0x3Fu) * 255 / 63); }
    return (uint8_t)((int)(v & 0x1Fu) * 255 / 31);
}

/* Pixel read: flat buffer (prov == NULL — the original, bit-identical path) or
 * streaming row callback (row y -> 320 px, valid until the next call). */
static inline uint16_t tx_px(const sstv_tx_t* c, uint32_t idx)
{
    if (c->prov) {
        const uint16_t* rp = c->prov(c->prov_ctx, (uint16_t)(idx / SSTV_WIDTH));
        return rp ? rp[idx % SSTV_WIDTH] : 0u;
    }
    return c->img[idx];
}

/* Level (0..255) sent for mode channel 'chan' of image row p, column j.
 * SK_RGB: 0=G 1=B 2=R (mode table).
 * SK_PD:  0=Y(row 2p) 1=Cr(row 2p) 2=Cb(row 2p) 3=Y(row 2p+1); chroma is
 * shared by the line pair, exactly like the RX decoder uses it. */
static int tx_level(const sstv_tx_t* c, int chan, int p, int j)
{
    const Sstv_ModeDef_t* m = c->md;
    uint32_t idx;
    uint16_t v;
    int r, g, b;
    float yf;
    if (p < 0 || j < 0) { return 0; }
    /* PD: period p covers rows 2p (even) and 2p+1 (odd); chroma comes from row
     * 2p (the RX shares it across the pair).  SK_RGB: period p == row p. */
    idx = (uint32_t)((m->kind == SK_PD) ? 2 * p : p) * SSTV_WIDTH + (uint32_t)j;
    if (idx >= (uint32_t)c->rows * SSTV_WIDTH) { return 0; }
    v = tx_px(c, idx);
    r = (int)(v >> 11); r = r * 255 / 31;
    g = (int)((v >> 5) & 0x3Fu); g = g * 255 / 63;
    b = (int)(v & 0x1Fu); b = b * 255 / 31;
    if (m->kind == SK_RGB) {
        return chan == 0 ? g : (chan == 1 ? b : r);
    }
    /* SK_PD: studio-range BT.601; the RX ycc565() inverts this mapping */
    if (chan == 1 || chan == 2) {           /* chroma of row 2p */
        float cv = (chan == 1)
                 ? 128.0f + 0.439f * (float)r - 0.368f * (float)g - 0.071f * (float)b
                 : 128.0f - 0.148f * (float)r - 0.291f * (float)g + 0.439f * (float)b;
        return clampi((int)(cv + 0.5f), 16, 240);
    }
    {                                       /* Y: chan 0 -> row 2p, chan 3 -> row 2p+1 */
        uint32_t yi = (uint32_t)(2 * p + (chan == 3 ? 1 : 0)) * SSTV_WIDTH
                      + (uint32_t)j;
        uint16_t yv;
        if (yi >= (uint32_t)c->rows * SSTV_WIDTH) { return 16; }
        yv = tx_px(c, yi);
        r = (int)(yv >> 11); r = r * 255 / 31;
        g = (int)((yv >> 5) & 0x3Fu); g = g * 255 / 63;
        b = (int)(yv & 0x1Fu); b = b * 255 / 31;
        yf = 16.0f + 0.257f * (float)r + 0.504f * (float)g + 0.098f * (float)b;
        return clampi((int)(yf + 0.5f), 16, 235);
    }
}

static float tx_freq(sstv_tx_t* c, float t)
{
    const Sstv_ModeDef_t* m = c->md;
    int k;
    if (t < c->pre) { return TX_F0; }   /* 1500 Hz: keeps the RX VIS leader counter at 0 */
    if (c->vis && t < c->a0) {
        if (t < c->vis_brk) { return TX_FLEAD; }
        if (t < c->vis_l2)  { return TX_FSYNC; }
        if (t < c->vis_gap) { return TX_FLEAD; }
        if (t < c->vis_bits){ return TX_FSYNC; }
        if (t < c->vis_bitse) {
            int bit = (int)((t - c->vis_bits) / VIS_CELL);
            uint8_t code = m->vis;
            int ones = 0, val;
            for (k = 0; k < 7; k++) { ones += (code >> k) & 1; }
            val = (bit < 7) ? ((code >> bit) & 1) : (ones & 1);   /* even parity */
            return val ? TX_FBIT1 : TX_FBIT0;
        }
        return TX_F0;                      /* VIS tail up to the first anchor */
    }
    if (t < c->line0)  { return TX_F0; }
    if (t >= c->frame_end) { return (t < c->total) ? TX_F0 : 0.0f; }
    {
        float u = t - c->a0;
        /* period assignment: content of period p spans [p*T+lo, p*T+data_end];
         * lo = min(minoff,0) so pre-anchor scans (Scottie G/B) belong to the
         * period whose sync they precede */
        int p = (int)floorf((u - c->lo) / c->T);
        if (p < 0) { p = 0; }
        float tau = u - (float)p * c->T;
        /* sync pulse occupies tau in [0, sync_ms) — negative tau belongs to the
         * pre-anchor scans (Scottie G/B), never to the sync */
        if (tau >= 0.0f && tau < TX_MS(m->sync_ms)) { return TX_FSYNC; }
        for (k = 0; k < m->nscan; k++) {
            const Sstv_Scan_t* sc = &m->scan[k];
            float s0 = TX_MS(sc->off_ms);
            float s1 = s0 + TX_MS(sc->len_ms);
            if (tau >= s0 && tau < s1) {
                float pl = TX_MS(sc->len_ms) / (float)sc->px;
                int j = (int)((tau - s0) / pl);
                return TX_F0 + TX_KZ * (float)tx_level(c, sc->chan, p,
                                                       clampi(j, 0, sc->px - 1));
            }
        }
        return TX_F0;
    }
}

static bool tx_start_impl(void* mem, uint32_t bytes, int mode,
                          const uint16_t* img565, Sstv_TxRowFn prov, void* prov_ctx,
                          uint16_t rows, const Sstv_TxOpts_t* opts)
{
    sstv_tx_t* c;
    uintptr_t a;
    uint32_t pad;
    const Sstv_ModeDef_t* m;
    float minoff = 1e9f;
    int k;
    Sstv_TxOpts_t o;
    if (mem == 0 || (img565 == 0 && prov == 0) || mode < 0 || mode >= (int)SSTV_MODE_COUNT) { return false; }
    m = &Sstv_Modes[mode];
    if (m->kind != SK_RGB && m->kind != SK_PD) { return false; }   /* Robot: TODO */
    if (rows < m->lines) { return false; }
    a = ((uintptr_t)mem + 7u) & ~(uintptr_t)7u;
    pad = (uint32_t)(a - (uintptr_t)mem);
    if (bytes < pad + (uint32_t)sizeof(sstv_tx_t)) { return false; }
    memset(&o, 0, sizeof(o));
    if (opts) { o = *opts; }
    /* bit-cell start must land inside the RX window tolerance (~[270,440] after
     * leader-2 end); anything else (e.g. a memset 0) falls back to the default */
    if (o.vis_bit_off < 250.0f || o.vis_bit_off > 460.0f) { o.vis_bit_off = VIS_BITDEF; }
    if (o.amp <= 0.0f) { o.amp = 1.0f; }
    c = (sstv_tx_t*)a;
    memset(c, 0, sizeof(*c));
    c->md = m; c->img = img565; c->prov = prov; c->prov_ctx = prov_ctx;
    c->rows = rows; c->vis = o.vis; c->amp = o.amp;
    for (k = 0; k < m->nscan; k++) {
        if (m->scan[k].off_ms < minoff) { minoff = m->scan[k].off_ms; }
    }
    c->pre = o.vis ? 0.0f : (o.preroll_ms > 0.0f ? TX_MS(o.preroll_ms) : TX_PREROLL);
    c->T = TX_MS(m->period_ms);   /* must stay nominal: the RX stretches its decode
                                     windows by the measured period ratio (scale) */
    c->vis_brk   = c->pre + VIS_L1;
    c->vis_l2    = c->vis_brk + VIS_BRK;
    c->vis_gap   = c->vis_l2 + VIS_L2;
    c->vis_bits  = c->vis_gap + o.vis_bit_off;
    c->vis_bitse = c->vis_bits + VIS_NBIT * VIS_CELL;
    {
        /* scans may start before the anchor (Scottie: G/B precede the sync),
         * so the line region starts at a0 + min(minoff,0) — never after a0,
         * or the sync pulses (tau=0) would be cut off */
        float mo = (minoff < 0.0f) ? minoff : 0.0f;
        c->lo = TX_MS(mo);
        if (o.first_anchor >= 0.0f) {
            c->a0 = o.first_anchor;
        } else if (o.vis) {
            /* RX-aligned first anchor: vt0 + 3600 + first_ms, with vt0 =
             * leader2 end - 39 (the RX vis_update placement).  leader2 ends at
             * vis_gap; the demod lag cancels because the sync pulse and the RX
             * expectation shift together in the RX timeline.  (Using vis_l2 —
             * the break end — instead of vis_gap put the anchor inside the
             * VIS leader and truncated leader2, so auto-VIS never locked.) */
            c->a0 = c->vis_gap - 39.0f + 3600.0f + TX_MS(m->first_ms);
        } else {
            c->a0 = c->pre - c->lo;
        }
        c->line0 = c->a0 + c->lo;
    }
    if (c->line0 < c->pre) { c->line0 = c->pre; }
    c->frame_end = c->a0 + (float)(m->periods - 1) * c->T + TX_MS(m->data_end_ms);
    c->total = c->frame_end + TX_TAIL;
    c->t = 0.0f; c->ph = 0.0f;
    g_tx = c;
    return true;
}

bool Sstv_TxStart(void* mem, uint32_t bytes, int mode,
                  const uint16_t* img565, uint16_t rows, const Sstv_TxOpts_t* opts)
{
    return tx_start_impl(mem, bytes, mode, img565, NULL, NULL, rows, opts);
}

bool Sstv_TxStartProv(void* mem, uint32_t bytes, int mode,
                      Sstv_TxRowFn cb, void* ctx, uint16_t rows, const Sstv_TxOpts_t* opts)
{
    if (cb == 0) { return false; }
    return tx_start_impl(mem, bytes, mode, NULL, cb, ctx, rows, opts);
}

void Sstv_TxStop(void) { g_tx = 0; }
bool Sstv_TxDone(void) { return g_tx != 0 && g_tx->t >= g_tx->total; }
uint32_t Sstv_TxFrameSamples(void) { return g_tx ? (uint32_t)g_tx->total : 0u; }
uint32_t Sstv_TxPos(void) { return g_tx ? (uint32_t)g_tx->t : 0u; }

int Sstv_TxGen(float* out, int n)
{
    sstv_tx_t* c = g_tx;
    int i;
    if (!c) {
        for (i = 0; i < n; i++) { out[i] = 0.0f; }
        return n;
    }
    for (i = 0; i < n; i++) {
        float f = tx_freq(c, c->t);
        c->ph += TX_TWO_PI * f / TX_FS;
        if (c->ph >= TX_TWO_PI) { c->ph -= TX_TWO_PI * floorf(c->ph / TX_TWO_PI); }
        out[i] = c->amp * cosf(c->ph);
        c->t += 1.0f;
    }
    return n;
}