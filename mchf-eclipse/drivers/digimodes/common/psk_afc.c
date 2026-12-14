/* EA2OY fork - PSK31/63/125 AFC & DBPSK Varicode demodulator. GPLv3. Original code.
 *
 * Signal chain:
 *   12 kHz audio -> complex mix at nominal fc (default 500 Hz) -> decimate by 12 -> 1000 Hz I/Q
 *   1000 Hz I/Q  -> 33-bin complex DFT (-80..+80 Hz, 5 Hz bins, 200 ms) for coarse acquisition & SNR
 *                -> 2nd-order Costas PLL for fine carrier/phase tracking (immune to 180 deg bit flips)
 *                -> matched boxcar + zero-crossing bit-clock PLL -> DBPSK -> Varicode -> DigiText_Put()
 */
#include "psk_afc.h"
#include "digitext.h"
#include <math.h>
#include <string.h>

#define PA_FS_IN        12000.0f
#define PA_DECIM        12              /* 12000 / 12 = 1000 Hz (null at 1000 Hz = 2 * 500 Hz image) */
#define PA_FS_BB        1000.0f
#define PA_TWO_PI       6.2831853f
#define PA_RING_N       256u            /* power of two */
#define PA_RING_MASK    (PA_RING_N - 1u)
#define PA_NBINS        65              /* -80 .. +80 Hz, 2.5 Hz step (5 Hz in 2*f = 1/0.2s) */
#define PA_BIN_STEP     2.5f
#define PA_BIN_F0       (-80.0f)
#define PA_DFT_N        200             /* 200 ms block -> 5 Hz resolution on z^2 (2.5 Hz on f) */
#define PA_MAX_SPB      48              /* max samples per bit at 1000 Hz (>= 32 for PSK31) */

/* Standard PSK31 Varicode table (ASCII 0..127, MSB-first bit pattern without trailing 00). */
static const uint16_t varicode_tbl[128] = {
    0x2ABu, 0x2DBu, 0x2EDu, 0x377u, 0x2EBu, 0x35Fu, 0x2EFu, 0x2FDu, /* 0..7   */
    0x2FFu, 0x0EFu, 0x01Du, 0x36Fu, 0x2DDu, 0x01Fu, 0x375u, 0x3ABu, /* 8..15  */
    0x2F7u, 0x2F5u, 0x3ADu, 0x3AFu, 0x35Bu, 0x36Bu, 0x36Du, 0x357u, /* 16..23 */
    0x37Bu, 0x37Du, 0x3B7u, 0x355u, 0x35Du, 0x3BBu, 0x2FBu, 0x37Fu, /* 24..31 */
    0x001u, 0x1FFu, 0x15Fu, 0x1F5u, 0x1DBu, 0x2D5u, 0x2BBu, 0x17Fu, /* 32..39 */
    0x0FBu, 0x0F7u, 0x16Fu, 0x1DFu, 0x075u, 0x035u, 0x057u, 0x1AFu, /* 40..47 */
    0x0B7u, 0x0BDu, 0x0EDu, 0x0FFu, 0x177u, 0x15Bu, 0x16Bu, 0x1ADu, /* 48..55 */
    0x1ABu, 0x1B7u, 0x0F5u, 0x1BDu, 0x1EDu, 0x055u, 0x1D7u, 0x2AFu, /* 56..63 */
    0x2BDu, 0x07Du, 0x0EBu, 0x0ADu, 0x0B5u, 0x077u, 0x0DBu, 0x0FDu, /* 64..71 */
    0x155u, 0x07Fu, 0x1FDu, 0x17Du, 0x0D7u, 0x0BBu, 0x0DDu, 0x0ABu, /* 72..79 */
    0x0D5u, 0x1DDu, 0x0AFu, 0x06Fu, 0x06Du, 0x157u, 0x1B5u, 0x15Du, /* 80..87 */
    0x175u, 0x17Bu, 0x2ADu, 0x1F7u, 0x1EFu, 0x1FBu, 0x2BFu, 0x16Du, /* 88..95 */
    0x17Fu, 0x00Bu, 0x05Fu, 0x02Fu, 0x02Du, 0x003u, 0x03Du, 0x05Bu, /* 96..103 */
    0x02Bu, 0x00Du, 0x1EBu, 0x0BFu, 0x01Bu, 0x03Bu, 0x00Fu, 0x007u, /* 104..111 */
    0x03Fu, 0x1BFu, 0x015u, 0x017u, 0x005u, 0x037u, 0x07Bu, 0x06Bu, /* 112..119 */
    0x0DFu, 0x05Du, 0x1D5u, 0x2B7u, 0x1BBu, 0x2B5u, 0x16Du, 0x3B5u  /* 120..127 */
};

#if (defined(STM32F4) || defined(STM32F407xx)) && !defined(P9_HOST_TEST)
#include "overlay.h"
#define PSK_SHARED_SRAM 1
#endif
#define PSK_WS_MAGIC 0x50534B31u

typedef struct {
    uint32_t          magic;
    int               init_done;
    /* ISR / frontend */
    float             nco_c, nco_s, nco_cr, nco_sr;
    float             dec_i, dec_q;
    int               dec_n;
    volatile float    pend_cr, pend_sr;
    volatile int      pend_flag;
    volatile float    bb_i[PA_RING_N], bb_q[PA_RING_N];
    volatile uint32_t bb_w;

    /* Main-loop state */
    float    nom_fc;
    float    baud;
    int      spb;                       /* samples per bit at 1000 Hz */
    bool     hold;
    bool     demod_en;

    /* Coarse DFT bank */
    float    rot_r[PA_NBINS], rot_i[PA_NBINS];
    float    dft_r[PA_NBINS], dft_i[PA_NBINS];
    float    dft_pow[PA_NBINS];
    int      dft_cnt;

    /* Tracking state */
    bool     locked;
    float    f_off;                     /* tracked offset from nom_fc (Hz) */
    float    snr_db;
    int      cand_bin;
    int      cand_cnt;
    int      nosig_cnt;
    int      switch_cnt;

    /* Costas PLL */
    float    pll_ph;                    /* radians */
    float    lp_i, lp_q;
    float    pwr_ema;

    /* Bit timing & DBPSK varicode */
    float    sym_buf[PA_MAX_SPB];
    int      sym_w;
    float    sym_sum;
    float    prev_sym;
    float    prev_bit_sym;
    float    bit_ph;
    float    sig_env;
    int      last_bit;
    uint32_t rx_word;
    bool     pending_cr;

    uint32_t bb_r;
} PskWs;

static float s_psk_nom_fc = 500.0f;
static float s_psk_baud   = 31.25f;
static bool  s_psk_hold   = false;
static bool  s_psk_demod  = true;

#ifndef PSK_SHARED_SRAM
static PskWs s_psk_storage;
#endif

static inline PskWs* psk_ws(void)
{
#ifdef PSK_SHARED_SRAM
    uint32_t bytes = 0u;
    void* p = Overlay_GetFtxSram(&bytes);
    return (p && bytes >= (uint32_t)sizeof(PskWs)) ? (PskWs*)p : NULL;
#else
    return &s_psk_storage;
#endif
}

static inline bool psk_ready(const PskWs* W)
{
#ifdef PSK_SHARED_SRAM
    return W && Overlay_Owner() != OVL_FTX && W->magic == PSK_WS_MAGIC && W->init_done;
#else
    return W && W->init_done;
#endif
}

#define P (*W)

static void set_isr_nco(PskWs* W, float hz, bool immediate)
{
    const float w = PA_TWO_PI * hz / PA_FS_IN;
    const float cr = cosf(w);
    const float sr = sinf(w);
    if (immediate)
    {
        W->nco_cr = cr;
        W->nco_sr = sr;
        W->pend_flag = 0;
    }
    else
    {
        W->pend_cr = cr;
        W->pend_sr = sr;
        W->pend_flag = 1;
    }
}

static char decode_varicode(uint32_t code)
{
    for (uint8_t c = 0; c < 128u; c++)
    {
        if (varicode_tbl[c] == code) { return (char)c; }
    }
    return '\0';
}

uint16_t PskAfc_EncodeVaricode(uint8_t ch)
{
    return (ch < 128u) ? varicode_tbl[ch] : 0u;
}

static void emit_varicode_char(PskWs* W, char ch)
{
    if (!P.demod_en || ch == '\0') { return; }
    if (ch == '\r') { P.pending_cr = true; return; }
    if (ch == '\n') { P.pending_cr = false; DigiText_Put('\n'); return; }
    if (P.pending_cr) { P.pending_cr = false; DigiText_Put('\n'); }
    if ((ch >= ' ' && ch <= '~') || ch == '\t') { DigiText_Put(ch); }
}

static void on_dbpsk_symbol(PskWs* W, float sym_i)
{
    const int bit = (P.prev_bit_sym * sym_i >= 0.0f) ? 1 : 0;
    P.prev_bit_sym = sym_i;

    if (!P.locked) { return; }

    if (P.last_bit == 0 && bit == 0 && P.rx_word != 0u)
    {
        const char ch = decode_varicode(P.rx_word >> 1);
        emit_varicode_char(W, ch);
        P.rx_word = 0u;
    }
    else
    {
        P.rx_word = (P.rx_word << 1) | (uint32_t)bit;
        if (P.rx_word > 0xFFFFu) { P.rx_word = 0u; }
    }
    P.last_bit = bit;
}

static void reset_demod_state(PskWs* W)
{
    P.pll_ph = 0.0f;
    P.lp_i = 0.0f;
    P.lp_q = 0.0f;
    P.pwr_ema = 0.0f;
    memset(P.sym_buf, 0, sizeof(P.sym_buf));
    P.sym_w = 0;
    P.sym_sum = 0.0f;
    P.prev_sym = 0.0f;
    P.prev_bit_sym = 0.0f;
    P.bit_ph = 0.0f;
    P.last_bit = 1;
    P.rx_word = 0u;
    P.pending_cr = false;
}

static void dft_block_done(PskWs* W)
{
    float p[PA_NBINS], srt[PA_NBINS];
    int kmax = 0;
    for (int b = 0; b < PA_NBINS; b++)
    {
        const float pb = P.dft_r[b] * P.dft_r[b] + P.dft_i[b] * P.dft_i[b];
        P.dft_pow[b] += (pb - P.dft_pow[b]) * 0.45f;
        p[b] = P.dft_pow[b];
        srt[b] = p[b];
        if (p[b] > p[kmax]) { kmax = b; }
        P.dft_r[b] = 0.0f;
        P.dft_i[b] = 0.0f;
    }

    /* Insertion sort for median noise floor */
    for (int i = 1; i < PA_NBINS; i++)
    {
        const float v = srt[i];
        int j = i - 1;
        while (j >= 0 && srt[j] > v) { srt[j + 1] = srt[j]; j--; }
        srt[j + 1] = v;
    }
    const float med = srt[PA_NBINS / 2];

    float df_peak = PA_BIN_F0 + PA_BIN_STEP * (float)kmax;
    if (kmax > 0 && kmax < PA_NBINS - 1)
    {
        const float a = sqrtf(p[kmax - 1]);
        const float bm = sqrtf(p[kmax]);
        const float c = sqrtf(p[kmax + 1]);
        const float den = a - 2.0f * bm + c;
        if (den < -1e-20f)
        {
            float d = 0.5f * (a - c) / den;
            if (d > 0.5f) { d = 0.5f; }
            if (d < -0.5f) { d = -0.5f; }
            df_peak += d * PA_BIN_STEP;
        }
    }

    const bool valid = (p[kmax] > 1e-18f) && (p[kmax] > 4.0f * med);

    if (!P.locked)
    {
        if (valid && P.cand_bin >= kmax - 1 && P.cand_bin <= kmax + 1) { P.cand_cnt++; }
        else { P.cand_cnt = valid ? 1 : 0; }
        P.cand_bin = kmax;

        if (valid && P.cand_cnt >= 2)
        {
            if (!P.hold) { P.f_off = df_peak; }
            P.locked = true;
            P.cand_cnt = 0;
            P.nosig_cnt = 0;
            P.switch_cnt = 0;
            reset_demod_state(W);
            DigiText_PutStatus(PSK_AFC_EVT_LOCK, 1);
        }
        return;
    }

    /* Locked: monitor SNR and loss of carrier */
    int lb = (int)((P.f_off - PA_BIN_F0) / PA_BIN_STEP + 0.5f);
    if (lb < 0) { lb = 0; }
    if (lb > PA_NBINS - 1) { lb = PA_NBINS - 1; }
    float plock = p[lb];
    if (lb > 0 && p[lb - 1] > plock) { plock = p[lb - 1]; }
    if (lb < PA_NBINS - 1 && p[lb + 1] > plock) { plock = p[lb + 1]; }

    if (med > 1e-20f)
    {
        const float r = plock / med;
        P.snr_db = 5.0f * log10f(r > 1e-3f ? r : 1e-3f);
    }

    if (plock > 2.5f * med && plock > 1e-18f)
    {
        P.nosig_cnt = 0;
    }
    else if (++P.nosig_cnt >= 15)
    {
        P.locked = false;
        P.snr_db = 0.0f;
        P.cand_cnt = 0;
        DigiText_PutStatus(PSK_AFC_EVT_LOCK, 0);
        return;
    }

    if (!P.hold)
    {
        const float delta = df_peak - P.f_off;
        if (valid && (delta > 8.0f || delta < -8.0f) && p[kmax] > 2.2f * plock)
        {
            if (++P.switch_cnt >= 4)
            {
                P.f_off = df_peak;
                P.switch_cnt = 0;
                reset_demod_state(W);
            }
        }
        else
        {
            P.switch_cnt = 0;
        }
    }
}

static void process_bb1000(PskWs* W, float zi, float zq)
{
    /* 1. Feed coarse DFT bank on squared baseband z^2 (removes 180 deg BPSK modulation) */
    const float z2_r = zi * zi - zq * zq;
    const float z2_i = 2.0f * zi * zq;
    for (int b = 0; b < PA_NBINS; b++)
    {
        const float nr = P.dft_r[b] * P.rot_r[b] - P.dft_i[b] * P.rot_i[b] + z2_r;
        const float ni = P.dft_i[b] * P.rot_r[b] + P.dft_r[b] * P.rot_i[b] + z2_i;
        P.dft_r[b] = nr;
        P.dft_i[b] = ni;
    }
    if (++P.dft_cnt >= PA_DFT_N)
    {
        P.dft_cnt = 0;
        dft_block_done(W);
    }

    if (!P.locked) { return; }

    /* 2. Fine Costas NCO mix: z * e^{+j pll_ph} */
    const float cp = cosf(P.pll_ph);
    const float sp = sinf(P.pll_ph);
    const float ib = zi * cp - zq * sp;
    const float qb = zq * cp + zi * sp;

    /* 1-pole baseband LPF scaled to baud rate */
    float alpha = PA_TWO_PI * P.baud / PA_FS_BB;
    if (alpha > 0.6f) { alpha = 0.6f; }
    P.lp_i += (ib - P.lp_i) * alpha;
    P.lp_q += (qb - P.lp_q) * alpha;

    /* Costas phase error normalized by EMA power (naturally gates out 0-bit envelope nulls) */
    const float pwr = P.lp_i * P.lp_i + P.lp_q * P.lp_q;
    P.pwr_ema += (pwr - P.pwr_ema) * 0.02f;
    if (P.pwr_ema > 1e-12f)
    {
        float err = -(P.lp_i * P.lp_q) / (P.pwr_ema + 1e-12f);
        if (err > 1.0f)  { err = 1.0f; }
        if (err < -1.0f) { err = -1.0f; }
        const float scale = P.baud / 31.25f;
        const float wn = PA_TWO_PI * 1.2f * scale;
        const float dt = 1.0f / PA_FS_BB;
        const float kp = 2.0f * 0.707f * wn * dt;
        const float ki_hz = wn * wn * dt * dt * (PA_FS_BB / PA_TWO_PI);

        if (!P.hold)
        {
            P.f_off += ki_hz * err;
            if (P.f_off > 85.0f)  { P.f_off = 85.0f; }
            if (P.f_off < -85.0f) { P.f_off = -85.0f; }
        }
        P.pll_ph += (P.f_off * dt) * PA_TWO_PI + kp * err;
    }
    else
    {
        P.pll_ph += (P.f_off / PA_FS_BB) * PA_TWO_PI;
    }
    if (P.pll_ph > PA_TWO_PI)  { P.pll_ph -= PA_TWO_PI; }
    if (P.pll_ph < -PA_TWO_PI) { P.pll_ph += PA_TWO_PI; }

    /* 3. Matched boxcar over spb samples on I channel & bit clock recovery */
    const int old_ix = (P.sym_w - P.spb + PA_MAX_SPB) % PA_MAX_SPB;
    P.sym_sum += ib - P.sym_buf[old_ix];
    P.sym_buf[P.sym_w] = ib;
    P.sym_w = (P.sym_w + 1) % PA_MAX_SPB;

    const float sym = P.sym_sum / (float)P.spb;
    const float env = fabsf(sym);
    P.sig_env += (env - P.sig_env) * 0.02f;

    P.bit_ph += 1.0f;
    if ((P.prev_sym > 0.0f && sym <= 0.0f) || (P.prev_sym < 0.0f && sym >= 0.0f))
    {
        if (fabsf(P.prev_sym - sym) > 0.15f * P.sig_env)
        {
            const float denom = fabsf(P.prev_sym) + fabsf(sym) + 1e-12f;
            const float frac = fabsf(P.prev_sym) / denom;
            float terr = (P.bit_ph - 1.0f + frac) - (0.5f * (float)P.spb);
            if (terr > 4.0f)  { terr = 4.0f; }
            if (terr < -4.0f) { terr = -4.0f; }
            P.bit_ph -= 0.15f * terr;
        }
    }
    P.prev_sym = sym;

    if (P.bit_ph >= (float)P.spb)
    {
        P.bit_ph -= (float)P.spb;
        on_dbpsk_symbol(W, sym);
    }
}

void PskAfc_Init(void)
{
#ifdef PSK_SHARED_SRAM
    if (Overlay_Owner() == OVL_FTX) { return; }
#endif
    PskWs* W = psk_ws();
    if (!W) { return; }
    memset(W, 0, sizeof(*W));
    P.nom_fc = s_psk_nom_fc;
    P.baud = s_psk_baud;
    int spb = (int)(PA_FS_BB / P.baud + 0.5f);
    if (spb < 4) { spb = 4; }
    if (spb > PA_MAX_SPB) { spb = PA_MAX_SPB; }
    P.spb = spb;
    P.hold = s_psk_hold;
    P.demod_en = s_psk_demod;

    for (int b = 0; b < PA_NBINS; b++)
    {
        const float f = 2.0f * (PA_BIN_F0 + PA_BIN_STEP * (float)b);
        const float w = PA_TWO_PI * f / PA_FS_BB;
        P.rot_r[b] = cosf(w);
        P.rot_i[b] = -sinf(w);
    }

    W->nco_c = 1.0f;
    W->nco_s = 0.0f;
    set_isr_nco(W, P.nom_fc, true);
    W->init_done = 1;
    W->magic = PSK_WS_MAGIC;
}

void PskAfc_Reset(void)
{
    PskAfc_Init();
}

void PskAfc_SetCenterHz(float hz)
{
    if (hz < 250.0f)  { hz = 250.0f; }
    if (hz > 2200.0f) { hz = 2200.0f; }
    s_psk_nom_fc = hz;
    PskWs* W = psk_ws();
    if (psk_ready(W)) {
        P.nom_fc = hz;
        set_isr_nco(W, hz, false);
    }
}

void PskAfc_SetBaud(float baud)
{
    if (baud < 20.0f)  { baud = 20.0f; }
    if (baud > 200.0f) { baud = 200.0f; }
    s_psk_baud = baud;
    PskWs* W = psk_ws();
    if (psk_ready(W)) {
        P.baud = baud;
        int spb = (int)(PA_FS_BB / baud + 0.5f);
        if (spb < 4) { spb = 4; }
        if (spb > PA_MAX_SPB) { spb = PA_MAX_SPB; }
        P.spb = spb;
        reset_demod_state(W);
    }
}

void  PskAfc_Hold(bool hold)         { s_psk_hold = hold; PskWs* W = psk_ws(); if (psk_ready(W)) { P.hold = hold; } }
void  PskAfc_EnableDemod(bool en)    { s_psk_demod = en; PskWs* W = psk_ws(); if (psk_ready(W)) { P.demod_en = en; } }
float PskAfc_FreqHz(void)            { PskWs* W = psk_ws(); return psk_ready(W) ? (P.nom_fc + P.f_off) : s_psk_nom_fc; }
float PskAfc_OffsetHz(void)          { PskWs* W = psk_ws(); return (psk_ready(W) && P.locked) ? P.f_off : 0.0f; }
int   PskAfc_TuningOffsetHz(void)    { const float o = PskAfc_OffsetHz(); return (int)(o + (o >= 0.0f ? 0.5f : -0.5f)); }
float PskAfc_Baud(void)              { return s_psk_baud; }
float PskAfc_Snr(void)               { PskWs* W = psk_ws(); return psk_ready(W) ? P.snr_db : 0.0f; }
bool  PskAfc_IsLocked(void)          { PskWs* W = psk_ws(); return psk_ready(W) && P.locked; }

void PskAfc_IsrRx12k(const float* x, int n)
{
    PskWs* W = psk_ws();
    if (!psk_ready(W)) { return; }
    float c = W->nco_c, s = W->nco_s;
    float ai = W->dec_i, aq = W->dec_q;
    const float cr = W->nco_cr, sr = W->nco_sr;
    int dn = W->dec_n;

    for (int i = 0; i < n; i++)
    {
        const float v = x[i];
        ai += v * c;
        aq += v * s;
        const float nc = c * cr - s * sr;
        s = s * cr + c * sr;
        c = nc;

        if (++dn == PA_DECIM)
        {
            dn = 0;
            const uint32_t w = W->bb_w;
            W->bb_i[w & PA_RING_MASK] = ai * (2.0f / (float)PA_DECIM);
            W->bb_q[w & PA_RING_MASK] = aq * (2.0f / (float)PA_DECIM);
            W->bb_w = w + 1u;
            ai = 0.0f;
            aq = 0.0f;

            const float k = 1.5f - 0.5f * (c * c + s * s);
            c *= k;
            s *= k;

            if (W->pend_flag)
            {
                W->nco_cr = W->pend_cr;
                W->nco_sr = W->pend_sr;
                W->pend_flag = 0;
            }
        }
    }
    W->dec_n = dn;
    W->nco_c = c;
    W->nco_s = s;
    W->dec_i = ai;
    W->dec_q = aq;
}

void PskAfc_Step(uint32_t budget_us)
{
    PskWs* W = psk_ws();
    if (!W) { return; }
#ifdef PSK_SHARED_SRAM
    if (Overlay_Owner() == OVL_FTX) { return; }
    if (W->magic != PSK_WS_MAGIC || !W->init_done) { PskAfc_Init(); }
#endif
    if (!W->init_done) { return; }
    uint32_t w = W->bb_w;
    uint32_t r = P.bb_r;
    if ((uint32_t)(w - r) > PA_RING_N) { r = w - PA_RING_N; }
    uint32_t max_samp = (budget_us / 4u) + 32u;
    while (r != w && max_samp--)
    {
        const float zi = W->bb_i[r & PA_RING_MASK];
        const float zq = W->bb_q[r & PA_RING_MASK];
        r++;
        process_bb1000(W, zi, zq);
    }
    P.bb_r = r;
}

void PskAfc_ProcessSample(float sample)
{
    PskWs* W = psk_ws();
    if (!psk_ready(W)) { PskAfc_Init(); }
    PskAfc_IsrRx12k(&sample, 1);
    PskAfc_Step(100u);
}
