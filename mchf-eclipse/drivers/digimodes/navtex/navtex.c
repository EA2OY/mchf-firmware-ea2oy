/* EA2OY fork - NAVTEX / SITOR-B (CCIR 476 / ITU-R M.476) decoder. GPLv3. Original code.
 *
 * Signal chain:
 *   ISR  : complex mixer at fc (default 1700 Hz), decimate by 10 -> 1200 Hz complex I/Q into SPSC ring
 *   main : Navtex_Step() consumes 1200 Hz I/Q:
 *          - 12-sample (10 ms = 1 bit at 100 baud) matched filters at -85 Hz (mark) and +85 Hz (space)
 *          - Decision-directed frequency discriminator AFC (+/-60 Hz capture/track)
 *          - Zero-crossing bit-clock PLL (12 samples/bit)
 *          - 7-bit CCIR 476 framing + auto-polarity + DX/RX 280 ms (5-slot) FEC + 1-bit soft repair
 *          - ZCZC .. NNNN message framing + live text output via DigiText_Put()
 */
#include "navtex.h"
#include "../common/digitext.h"
#include <math.h>
#include <string.h>

#define NV_FS_IN        12000.0f
#define NV_DECIM        10
#define NV_FS           1200.0f
#define NV_SPB          12              /* samples per bit at 1200 Hz (100 baud) */
#define NV_SHIFT_HZ     85.0f           /* +/-85 Hz = 170 Hz shift */
#define NV_TWO_PI       6.2831853f
#define NV_IQ_RING      256u            /* power of two (~213 ms) */
#define NV_IQ_MASK      (NV_IQ_RING - 1u)
#define NV_DEF_FC       1700.0f
#define NV_AFC_MAX_OFF  60.0f

/* CCIR 476 7-bit constants (LSB first transmitted, 4 ones / 3 zeros) */
#define CCIR_SIA        0x0Fu           /* Idle signal alpha */
#define CCIR_SIB        0x33u           /* Phasing signal beta */
#define CCIR_FIGS       0x36u
#define CCIR_LTRS       0x5Au
#define CCIR_SP         0x5Cu
#define CCIR_RPT        0x66u           /* Repetition / phasing signal 2 */
#define CCIR_BLK        0x6Au
#define CCIR_LF         0x6Cu
#define CCIR_CR         0x78u

#define NV_HIST 256
typedef struct {
    uint8_t code;
    char    ltr;
    char    fig;
} CcirEntry;

/* Complete 35-code CCIR 476 / ITU-R M.476 table (all 4-of-7 codes in 0x00..0x7F). */
static const CcirEntry ccir_tbl[35] = {
    { 0x0Fu, 0,   0   }, /* SIA (alpha) */
    { 0x17u, 'J', '\a'}, /* BEL */
    { 0x1Bu, 'F', '!' },
    { 0x1Du, 'C', ':' },
    { 0x1Eu, 'K', '(' },
    { 0x27u, 'W', '2' },
    { 0x2Bu, 'Y', '6' },
    { 0x2Du, 'P', '0' },
    { 0x2Eu, 'Q', '1' },
    { 0x33u, 0,   0   }, /* SIB (beta) */
    { 0x35u, 'G', '&' },
    { 0x36u, 0,   0   }, /* FIGS */
    { 0x39u, 'M', '.' },
    { 0x3Au, 'X', '/' },
    { 0x3Cu, 'V', '=' },
    { 0x47u, 'A', '-' },
    { 0x4Bu, 'S', '\''},
    { 0x4Du, 'I', '8' },
    { 0x4Eu, 'U', '7' },
    { 0x53u, 'D', 0   }, /* ENQ/WRU in ITA2 */
    { 0x55u, 'R', '4' },
    { 0x56u, 'E', '3' },
    { 0x59u, 'N', ',' },
    { 0x5Au, 0,   0   }, /* LTRS */
    { 0x5Cu, ' ', ' ' }, /* SP */
    { 0x63u, 'Z', '+' },
    { 0x65u, 'L', ')' },
    { 0x66u, 0,   0   }, /* RPT */
    { 0x69u, 'H', '#' },
    { 0x6Au, 0,   0   }, /* BLK */
    { 0x6Cu, '\n','\n'}, /* LF */
    { 0x71u, 'O', '9' },
    { 0x72u, 'B', '?' },
    { 0x74u, 'T', '5' },
    { 0x78u, '\r','\r'}  /* CR */
};

#if (defined(STM32F4) || defined(STM32F407xx)) && !defined(P9_HOST_TEST)
#include "overlay.h"
#define NAVTEX_SHARED_SRAM 1
#endif
#define NAVTEX_WS_MAGIC 0x4E415631u
#define SLOT_HIST 8u
#define SLOT_MASK (SLOT_HIST - 1u)

typedef struct {
    uint32_t          magic;
    int               init_done;
    int8_t            ccir_lut[128];    /* maps 7-bit code -> index in ccir_tbl, or -1 */

    /* ISR side */
    float             nco_c, nco_s, nco_cr, nco_sr;
    float             dec_i, dec_q;
    int               dec_n;
    volatile float    iq_i[NV_IQ_RING], iq_q[NV_IQ_RING];
    volatile uint32_t iq_w;
    volatile float    pend_cr, pend_sr;
    volatile int      pend_flag;

    /* NCO / AFC */
    float    nom_fc;
    float    cur_fc;
    bool     hold;
    int      inv_cfg;                   /* -1 auto, 0 normal, 1 inverted */
    bool     strict_framing;

    /* 1200 Hz matched filter & timing */
    uint32_t iq_r;
    float    win_i[NV_SPB], win_q[NV_SPB];
    int      win_w;
    int      win_fill;
    float    ref_cos[NV_SPB], ref_sin[NV_SPB];
    float    prev_soft;
    float    bit_ph;
    float    sig_env;                   /* EMA of |lo|+|hi| */
    float    noise_env;                 /* EMA of min(|lo|,|hi|) */
    float    snr_db;

    /* AFC accumulator */
    float    prev_zi, prev_zq;
    float    afc_re, afc_im;
    int      afc_cnt;

    /* Bit & CCIR 476 sync */
    uint8_t  bit_sh[7];                 /* 7 candidate phase shift registers */
    int      score_n[7], score_i[7];
    uint8_t  prev_n[7], prev_i[7];

    bool     locked;
    float ev[7][2];              /* EA2OY: how well each bit phase (and polarity) fits, always tracked */
    float hist[NV_HIST];         /* EA2OY: last soft bits, to read them again after changing phase */
    uint32_t hist_n;
    float adv[7];                /* EA2OY: words won by each phase against the locked one */
    float lock_ok;
    int replay;
    bool     inverted;
    int      lock_phase;
    int      bit_mod;
    int      bad_slots;

    /* 7-bit word & soft bits */
    uint8_t  cur_word;
    float    cur_soft[7];
    int      cur_bit_idx;

    /* DX/RX interleaving (5 slots = 280 ms separation) */
    uint32_t slot_idx;
    uint8_t  slot_word[SLOT_HIST];
    float    slot_soft[SLOT_HIST][7];
    float    slot_qual[SLOT_HIST];
    bool     slot_valid[SLOT_HIST];
    int      dx_parity;                 /* -1 unknown, 0 even slots are DX, 1 odd slots are DX */
    int      par_votes[2];

    /* ITA2 / NAVTEX framing */
    bool     figs;
    bool     in_msg;
    bool     hdr_reading;
    int      hdr_len;
    char     hdr_cur[16];
    char     last_hdr[16];
    char     tail4[4];
    bool     pending_cr;
    uint32_t msg_count;
    uint32_t err_count;
    uint32_t fec_rec_count;
} NavtexWs;

static float s_nv_nom_fc = NV_DEF_FC;
static bool  s_nv_hold   = false;
static int   s_nv_inv    = -1;
static bool  s_nv_strict = false;

#ifndef NAVTEX_SHARED_SRAM
static NavtexWs s_nv_storage;
#endif

static inline NavtexWs* nv_ws(void)
{
#ifdef NAVTEX_SHARED_SRAM
    uint32_t bytes = 0u;
    void* p = Overlay_GetFtxSram(&bytes);
    return (p && bytes >= (uint32_t)sizeof(NavtexWs)) ? (NavtexWs*)p : NULL;
#else
    return &s_nv_storage;
#endif
}

static inline bool nv_ready(const NavtexWs* W)
{
#ifdef NAVTEX_SHARED_SRAM
    return W && Overlay_Owner() != OVL_FTX && W->magic == NAVTEX_WS_MAGIC && W->init_done;
#else
    return W && W->init_done;
#endif
}

#define N (*W)

static void set_nco_now(NavtexWs* W, float hz)
{
    const float w = NV_TWO_PI * hz / NV_FS_IN;
    W->nco_cr = cosf(w);
    W->nco_sr = sinf(w);
}

void Navtex_IsrRx12k(const float* x, int n)
{
    NavtexWs* W = nv_ws();
    if (!nv_ready(W)) { return; }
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

        if (++dn == NV_DECIM)
        {
            dn = 0;
            const uint32_t w = W->iq_w;
            W->iq_i[w & NV_IQ_MASK] = ai * (2.0f / (float)NV_DECIM);
            W->iq_q[w & NV_IQ_MASK] = aq * (2.0f / (float)NV_DECIM);
            W->iq_w = w + 1u;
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

static uint8_t popcount7(uint8_t v)
{
    uint8_t c = 0;
    for (int i = 0; i < 7; i++) { c = (uint8_t)(c + ((v >> i) & 1u)); }
    return c;
}

static void apply_fc(NavtexWs* W, float hz)
{
    const float lo = N.nom_fc - NV_AFC_MAX_OFF;
    const float hi = N.nom_fc + NV_AFC_MAX_OFF;
    if (hz < lo) { hz = lo; }
    if (hz > hi) { hz = hi; }
    if (hz < 300.0f) { hz = 300.0f; }
    if (hz > 2700.0f) { hz = 2700.0f; }
    N.cur_fc = hz;
    const float w = NV_TWO_PI * hz / NV_FS_IN;
    W->pend_cr = cosf(w);
    W->pend_sr = sinf(w);
    W->pend_flag = 1;
}

static void reset_sync_state(NavtexWs* W)
{
    memset(N.bit_sh, 0, sizeof(N.bit_sh));
    memset(N.score_n, 0, sizeof(N.score_n));
    memset(N.score_i, 0, sizeof(N.score_i));
    memset(N.prev_n, 0, sizeof(N.prev_n));
    memset(N.prev_i, 0, sizeof(N.prev_i));
    N.locked = false;
    N.lock_phase = 0;
    N.bad_slots = 0;
    N.cur_word = 0;
    N.cur_bit_idx = 0;
    N.slot_idx = 0;
    memset(N.slot_valid, 0, sizeof(N.slot_valid));
    N.dx_parity = -1;
    N.par_votes[0] = 0;
    N.par_votes[1] = 0;
    N.figs = false;
    N.in_msg = false;
    N.hdr_reading = false;
    N.hdr_len = 0;
    N.pending_cr = false;
    memset(N.tail4, 0, sizeof(N.tail4));
}

void Navtex_Init(void)
{
#ifdef NAVTEX_SHARED_SRAM
    if (Overlay_Owner() == OVL_FTX) { return; }
#endif
    NavtexWs* W = nv_ws();
    if (!W) { return; }
    memset(W, 0, sizeof(*W));
    for (int i = 0; i < 128; i++) { W->ccir_lut[i] = -1; }
    for (int i = 0; i < 35; i++) { W->ccir_lut[ccir_tbl[i].code] = (int8_t)i; }

    N.nom_fc = s_nv_nom_fc;
    N.cur_fc = s_nv_nom_fc;
    N.hold = s_nv_hold;
    N.inv_cfg = s_nv_inv;
    N.strict_framing = s_nv_strict;

    for (int k = 0; k < NV_SPB; k++)
    {
        const float ang = NV_TWO_PI * NV_SHIFT_HZ * (float)k / NV_FS;
        N.ref_cos[k] = cosf(ang);
        N.ref_sin[k] = sinf(ang);
    }

    W->nco_c = 1.0f;
    W->nco_s = 0.0f;
    set_nco_now(W, N.nom_fc);
    reset_sync_state(W);
    W->init_done = 1;
    W->magic = NAVTEX_WS_MAGIC;
}

void Navtex_Reset(void)
{
    Navtex_Init();
}

void Navtex_SetCenterHz(float hz)
{
    if (hz < 400.0f) { hz = 400.0f; }
    if (hz > 2500.0f) { hz = 2500.0f; }
    s_nv_nom_fc = hz;
    NavtexWs* W = nv_ws();
    if (nv_ready(W)) {
        N.nom_fc = hz;
        apply_fc(W, hz);
    }
}

float Navtex_CenterHz(void)            { NavtexWs* W = nv_ws(); return nv_ready(W) ? N.cur_fc : s_nv_nom_fc; }
void  Navtex_Hold(bool hold)           { s_nv_hold = hold; NavtexWs* W = nv_ws(); if (nv_ready(W)) { N.hold = hold; } }
void  Navtex_SetInverted(int inv)      { s_nv_inv = (inv < 0) ? -1 : (inv ? 1 : 0); NavtexWs* W = nv_ws(); if (nv_ready(W)) { N.inv_cfg = s_nv_inv; } }
void  Navtex_SetStrictFraming(bool st) { s_nv_strict = st; NavtexWs* W = nv_ws(); if (nv_ready(W)) { N.strict_framing = st; } }
bool  Navtex_IsLocked(void)            { NavtexWs* W = nv_ws(); return nv_ready(W) && N.locked; }
bool  Navtex_InMessage(void)           { NavtexWs* W = nv_ws(); return nv_ready(W) && N.in_msg; }
float Navtex_Snr(void)                 { NavtexWs* W = nv_ws(); return nv_ready(W) ? N.snr_db : 0.0f; }
int   Navtex_TuningOffsetHz(void)      { NavtexWs* W = nv_ws(); if (!nv_ready(W)) { return 0; } return (int)(N.cur_fc - N.nom_fc + (N.cur_fc >= N.nom_fc ? 0.5f : -0.5f)); }
uint32_t Navtex_MsgCount(void)         { NavtexWs* W = nv_ws(); return nv_ready(W) ? N.msg_count : 0u; }
uint32_t Navtex_ErrorCount(void)       { NavtexWs* W = nv_ws(); return nv_ready(W) ? N.err_count : 0u; }
uint32_t Navtex_FecRecoveredCount(void){ NavtexWs* W = nv_ws(); return nv_ready(W) ? N.fec_rec_count : 0u; }

void Navtex_LastHeader(char out[16])
{
    if (!out) { return; }
    NavtexWs* W = nv_ws();
    if (!nv_ready(W)) { out[0] = '\0'; return; }
    memcpy(out, N.last_hdr, 16);
}

uint8_t Navtex_EncodeCcir476(char ch, bool* need_figs)
{
    if (ch >= 'a' && ch <= 'z') { ch = (char)(ch - 'a' + 'A'); }
    if (ch == ' ' || ch == '\r' || ch == '\n')
    {
        for (int i = 0; i < 35; i++)
        {
            if (ccir_tbl[i].ltr == ch) { return ccir_tbl[i].code; }
        }
    }
    for (int i = 0; i < 35; i++)
    {
        if (ccir_tbl[i].ltr == ch && ch != 0)
        {
            if (need_figs) { *need_figs = false; }
            return ccir_tbl[i].code;
        }
    }
    for (int i = 0; i < 35; i++)
    {
        if (ccir_tbl[i].fig == ch && ch != 0)
        {
            if (need_figs) { *need_figs = true; }
            return ccir_tbl[i].code;
        }
    }
    return 0;
}

/* Attempt 1-bit soft repair on a 7-bit word with weight 3 or 5. */
static bool try_soft_repair(NavtexWs* W, uint8_t w, const float soft[7], uint8_t* fixed_out)
{
    const uint8_t pc = popcount7(w);
    if (pc != 3u && pc != 5u) { return false; }
    const uint8_t target_bit = (pc == 3u) ? 0u : 1u;
    int best_b = -1;
    float best_mag = 1e30f;
    for (int b = 0; b < 7; b++)
    {
        if (((w >> b) & 1u) == target_bit)
        {
            const float m = fabsf(soft[b]);
            if (m < best_mag) { best_mag = m; best_b = b; }
        }
    }
    if (best_b < 0) { return false; }
    *fixed_out = (uint8_t)(w ^ (1u << best_b));
    return W->ccir_lut[*fixed_out] >= 0;
}

static void emit_decoded_char(NavtexWs* W, char ch)
{
    /* Track sliding 4-char window for ZCZC / NNNN framing */
    N.tail4[0] = N.tail4[1];
    N.tail4[1] = N.tail4[2];
    N.tail4[2] = N.tail4[3];
    N.tail4[3] = ch;

    if (N.hdr_reading)
    {
        if (ch == ' ' || ch == '\r' || ch == '\n')
        {
            if (N.hdr_len > 0)
            {
                N.hdr_cur[N.hdr_len] = '\0';
                memcpy(N.last_hdr, N.hdr_cur, 16);
                N.hdr_reading = false;
            }
        }
        else if (N.hdr_len < 12)
        {
            N.hdr_cur[N.hdr_len++] = ch;
        }
        else
        {
            N.hdr_cur[12] = '\0';
            memcpy(N.last_hdr, N.hdr_cur, 16);
            N.hdr_reading = false;
        }
    }

    if (N.tail4[0] == 'Z' && N.tail4[1] == 'C' && N.tail4[2] == 'Z' && N.tail4[3] == 'C')
    {
        const bool was_in = N.in_msg;
        N.in_msg = true;
        N.hdr_reading = true;
        N.hdr_len = 0;
        N.msg_count++;
        DigiText_PutStatus(NAVTEX_EVT_MSG_START, (int16_t)N.msg_count);
        if (N.strict_framing && !was_in)
        {
            DigiText_Put('Z');
            DigiText_Put('C');
            DigiText_Put('Z');
        }
    }
    else if (N.in_msg && N.tail4[0] == 'N' && N.tail4[1] == 'N' && N.tail4[2] == 'N' && N.tail4[3] == 'N')
    {
        if (!N.strict_framing || N.in_msg) { DigiText_Put(ch); }
        N.in_msg = false;
        N.hdr_reading = false;
        DigiText_PutStatus(NAVTEX_EVT_MSG_END, (int16_t)N.err_count);
        return;
    }

    if (!N.strict_framing || N.in_msg)
    {
        DigiText_Put(ch);
    }
}

static void process_ccir_word(NavtexWs* W, uint8_t code)
{
    if (code == CCIR_SIA || code == CCIR_SIB || code == CCIR_RPT || code == CCIR_BLK)
    {
        return;
    }
    if (code == CCIR_LTRS) { N.figs = false; return; }
    if (code == CCIR_FIGS) { N.figs = true;  return; }
    if (code == CCIR_CR)
    {
        N.pending_cr = true;
        return;
    }
    if (code == CCIR_LF)
    {
        N.pending_cr = false;
        emit_decoded_char(W, '\n');
        return;
    }
    if (N.pending_cr)
    {
        N.pending_cr = false;
        emit_decoded_char(W, '\n');
    }

    const int8_t idx = W->ccir_lut[code & 0x7Fu];
    if (idx < 0) { return; }
    const char ch = N.figs ? ccir_tbl[idx].fig : ccir_tbl[idx].ltr;
    if (ch != 0) { emit_decoded_char(W, ch); }
}

static void on_slot_received(NavtexWs* W, uint8_t word, const float soft[7])
{
    const uint32_t cur = N.slot_idx;
    const uint32_t ci = cur & SLOT_MASK;
    const bool valid = (popcount7(word) == 4u) && (W->ccir_lut[word] >= 0);

    float q = 0.0f;
    for (int i = 0; i < 7; i++)
    {
        q += fabsf(soft[i]);
        N.slot_soft[ci][i] = soft[i];
    }
    N.slot_word[ci] = word;
    N.slot_valid[ci] = valid;
    N.slot_qual[ci] = q;

    if (valid) { N.bad_slots = 0; }
    else if (++N.bad_slots >= 20 || (N.slot_idx >= 28u && N.ev[N.lock_phase][N.inverted ? 1 : 0] < 0.38f))   /* EA2OY: random words give 0.27 */
    {
        reset_sync_state(W);
        DigiText_PutStatus(NAVTEX_EVT_SYNC, 0);
        return;
    }

    if (cur >= 5u)
    {
        const uint32_t di = (cur - 5u) & SLOT_MASK;
        const uint32_t pi = (cur - 1u) & SLOT_MASK;
        const uint8_t dw = N.slot_word[di];
        const bool dv = N.slot_valid[di];

        /* Detect DX/RX parity from phasing (SIA/RPT) or DX==RX data correlation */
        const int rx_p = (int)(cur & 1u);
        const int dx_p = rx_p ^ 1;
        if (valid && word == CCIR_RPT && N.slot_valid[pi] && N.slot_word[pi] == CCIR_SIA)
        {
            N.par_votes[dx_p] += 3;
        }
        else if (dv && valid && dw == word && dw != CCIR_SIA && dw != CCIR_RPT)
        {
            N.par_votes[dx_p] += 2;
        }
        if (N.par_votes[0] + N.par_votes[1] > 40) { N.par_votes[0] /= 2; N.par_votes[1] /= 2; }     /* EA2OY: forget old votes */
        if (N.par_votes[0] >= 4 && N.par_votes[0] > N.par_votes[1] + 2) { N.dx_parity = 0; }
        else if (N.par_votes[1] >= 4 && N.par_votes[1] > N.par_votes[0] + 2) { N.dx_parity = 1; }

        /* When cur is an RX slot (cur & 1 != dx_parity), decode the (DX=cur-5, RX=cur) pair */
        if (N.dx_parity >= 0 && (int)(cur & 1u) != N.dx_parity)
        {
            if (dv && valid)
            {
                if (dw == word)
                {
                    process_ccir_word(W, dw);
                }
                else
                {
                    /* Disagreement between two valid 4B/3S codes: pick higher soft confidence */
                    process_ccir_word(W, N.slot_qual[di] >= N.slot_qual[ci] ? dw : word);
                }
            }
            else if (dv)
            {
                N.fec_rec_count++;
                process_ccir_word(W, dw);
            }
            else if (valid)
            {
                N.fec_rec_count++;
                process_ccir_word(W, word);
            }
            else
            {
                /* Both DX and RX failed 4B/3S check: try 1-bit soft repair */
                uint8_t fx_d = 0, fx_r = 0;
                const bool ok_d = try_soft_repair(W, dw, N.slot_soft[di], &fx_d);
                const bool ok_r = try_soft_repair(W, word, N.slot_soft[ci], &fx_r);
                if (ok_d && ok_r && fx_d == fx_r)
                {
                    N.fec_rec_count++;
                    process_ccir_word(W, fx_d);
                }
                else if (ok_d && !ok_r)
                {
                    N.fec_rec_count++;
                    process_ccir_word(W, fx_d);
                }
                else if (ok_r && !ok_d)
                {
                    N.fec_rec_count++;
                    process_ccir_word(W, fx_r);
                }
                else
                {
                    N.err_count++;
                    emit_decoded_char(W, '*');
                }
            }
        }
    }

    N.slot_idx++;
}

static void locked_bit(NavtexWs* W, float soft)
{
    /* Locked: assemble 7-bit character LSB-first */
    const float s_adj = N.inverted ? -soft : soft;
    const uint8_t bit = (s_adj >= 0.0f) ? 1u : 0u;
    N.cur_word = (uint8_t)((N.cur_word >> 1) | (bit << 6));
    N.cur_soft[N.cur_bit_idx] = s_adj;
    if (++N.cur_bit_idx == 7)
    {
        N.cur_bit_idx = 0;
        on_slot_received(W, N.cur_word, N.cur_soft);
        N.cur_word = 0;
    }
}

/* EA2OY: during phasing (or in noise) the first phase that looks right can be the wrong one, and random words are valid often
 * enough to stay there for a whole message. Every phase keeps being compared; a clearly better one takes over and the last
 * bits are read again with it. Called when a word of phase p has just ended. */
static void watch_phase(NavtexWs* W, int p)
{
    uint8_t w = 0;
    for (int i = 0; i < 7; i++)
    {
        w = (uint8_t)((w >> 1) | ((N.hist[(N.hist_n - 7u + (uint32_t)i) % NV_HIST] >= 0.0f) ? 0x40u : 0u));
    }
    for (int inv = 0; inv < 2; inv++)
    {
        const uint8_t v = inv ? (uint8_t)(w ^ 0x7Fu) : w;
        const float ok = (popcount7(v) == 4u && W->ccir_lut[v] >= 0) ? 1.0f : 0.0f;
        N.ev[p][inv] += (ok - N.ev[p][inv]) * (1.0f / 16.0f);
        if (inv == (N.inverted ? 1 : 0))
        {
            if (p == N.lock_phase) { N.lock_ok = ok; }
            N.adv[p] += ok - N.lock_ok;
            if (N.adv[p] < 0.0f || p == N.lock_phase || !N.locked) { N.adv[p] = 0.0f; }
        }
    }
    if (!N.locked || N.hist_n < NV_HIST) { return; }
    /* one bit off, most words are still valid: the average is not enough, count who fails more */
    const bool wins = N.adv[p] >= 4.0f && N.ev[p][N.inverted ? 1 : 0] > 0.75f;
    const int inv = wins ? (N.inverted ? 1 : 0) : (N.ev[p][1] > N.ev[p][0] && N.inv_cfg != 0) || N.inv_cfg == 1;
    if ((p == N.lock_phase && inv == (N.inverted ? 1 : 0)) || (!wins && (N.ev[p][inv] < 0.75f ||
        N.ev[N.lock_phase][N.inverted ? 1 : 0] > 0.60f || N.ev[p][inv] < N.ev[N.lock_phase][N.inverted ? 1 : 0] + 0.30f))) { return; }
    N.lock_phase = p;
    memset(N.adv, 0, sizeof(N.adv));
    N.inverted = inv != 0;
    N.bad_slots = 0;
    N.cur_word = 0;
    N.cur_bit_idx = 0;
    N.slot_idx = 0;
    memset(N.slot_valid, 0, sizeof(N.slot_valid));
    N.dx_parity = -1;
    N.par_votes[0] = 0;
    N.par_votes[1] = 0;
    N.figs = false;
    N.replay = 1;
}

static void on_bit(NavtexWs* W, float soft)
{
    const uint8_t b_raw = (soft >= 0.0f) ? 1u : 0u;
    const int phase = N.bit_mod;

    N.hist[N.hist_n++ % NV_HIST] = soft;
    watch_phase(W, phase);
    if (N.replay)
    {
        N.replay = 0;
        N.bit_mod = (N.bit_mod + 1) % 7;
        for (uint32_t i = NV_HIST / 7u * 7u; i && N.locked; i--) { locked_bit(W, N.hist[(N.hist_n - i) % NV_HIST]); }
        return;
    }

    if (!N.locked)
    {
        for (int p = 0; p < 7; p++)
        {
            N.bit_sh[p] = (uint8_t)((N.bit_sh[p] >> 1) | (b_raw << 6));
            if (N.bit_mod == p)
            {
                const uint8_t wn = N.bit_sh[p];
                const uint8_t wi = (uint8_t)(wn ^ 0x7Fu);

                if (N.inv_cfg != 1)
                {
                    if (popcount7(wn) == 4u)
                    {
                        N.score_n[p]++;
                        if ((wn == CCIR_RPT && N.prev_n[p] == CCIR_SIA) ||
                            (wn == CCIR_SIA && N.prev_n[p] == CCIR_RPT))
                        {
                            N.score_n[p] += 2;
                        }
                    }
                    else if (N.score_n[p] > 0) { N.score_n[p] -= 2; if (N.score_n[p] < 0) { N.score_n[p] = 0; } }
                    N.prev_n[p] = wn;
                    if (N.score_n[p] >= 6)
                    {
                        N.locked = true;
                        N.inverted = false;
                        N.lock_phase = p;
                        N.cur_bit_idx = 0;
                        N.cur_word = 0;
                        DigiText_PutStatus(NAVTEX_EVT_SYNC, 1);
                        break;
                    }
                }
                if (N.inv_cfg != 0)
                {
                    if (popcount7(wi) == 4u)
                    {
                        N.score_i[p]++;
                        if ((wi == CCIR_RPT && N.prev_i[p] == CCIR_SIA) ||
                            (wi == CCIR_SIA && N.prev_i[p] == CCIR_RPT))
                        {
                            N.score_i[p] += 2;
                        }
                    }
                    else if (N.score_i[p] > 0) { N.score_i[p] -= 2; if (N.score_i[p] < 0) { N.score_i[p] = 0; } }
                    N.prev_i[p] = wi;
                    if (N.score_i[p] >= 6)
                    {
                        N.locked = true;
                        N.inverted = true;
                        N.lock_phase = p;
                        N.cur_bit_idx = 0;
                        N.cur_word = 0;
                        DigiText_PutStatus(NAVTEX_EVT_SYNC, 1);
                        break;
                    }
                }
            }
        }
        N.bit_mod = (N.bit_mod + 1) % 7;
        return;
    }

    N.bit_mod = (N.bit_mod + 1) % 7;
    locked_bit(W, soft);
}

static void process_iq1200(NavtexWs* W, float zi, float zq)
{
    N.win_i[N.win_w] = zi;
    N.win_q[N.win_w] = zq;
    N.win_w = (N.win_w + 1) % NV_SPB;
    if (N.win_fill < NV_SPB)
    {
        N.win_fill++;
        N.prev_zi = zi;
        N.prev_zq = zq;
        return;
    }

    /* Correlate 12-sample window at -85 Hz (mark -> +85 Hz baseband) and +85 Hz (space -> -85 Hz baseband) */
    float lo_i = 0.0f, lo_q = 0.0f;
    float hi_i = 0.0f, hi_q = 0.0f;
    for (int k = 0; k < NV_SPB; k++)
    {
        const int ix = (N.win_w + k) % NV_SPB;
        const float si = N.win_i[ix];
        const float sq = N.win_q[ix];
        const float rc = N.ref_cos[k];
        const float rs = N.ref_sin[k];
        lo_i += si * rc + sq * rs;
        lo_q += sq * rc - si * rs;
        hi_i += si * rc - sq * rs;
        hi_q += sq * rc + si * rs;
    }
    const float mag_lo = sqrtf(lo_i * lo_i + lo_q * lo_q) * (1.0f / (float)NV_SPB);
    const float mag_hi = sqrtf(hi_i * hi_i + hi_q * hi_q) * (1.0f / (float)NV_SPB);
    const float soft = mag_lo - mag_hi;

    /* Track signal and noise levels for SNR & transition gating */
    const float mx = (mag_lo > mag_hi) ? mag_lo : mag_hi;
    const float mn = (mag_lo < mag_hi) ? mag_lo : mag_hi;
    N.sig_env   += (mx - N.sig_env) * 0.01f;
    N.noise_env += (mn - N.noise_env) * 0.01f;
    if (N.noise_env > 1e-9f)
    {
        const float snr = (N.sig_env * N.sig_env) / (N.noise_env * N.noise_env);
        N.snr_db = 10.0f * log10f(snr > 1e-3f ? snr : 1e-3f);
    }

    /* Decision-directed AFC from instantaneous phase step derotated by +/-85 Hz */
    const float d_re = zi * N.prev_zi + zq * N.prev_zq;
    const float d_im = zq * N.prev_zi - zi * N.prev_zq;
    N.prev_zi = zi;
    N.prev_zq = zq;
    if (mx > 1.5f * mn && mx > 0.35f * N.sig_env)
    {
        const float rc1 = N.ref_cos[1];
        const float rs1 = N.ref_sin[1];
        if (mag_lo >= mag_hi)
        {
            /* Expected +85 Hz in z: multiply dz by e^{-j w1} */
            N.afc_re += d_re * rc1 + d_im * rs1;
            N.afc_im += d_im * rc1 - d_re * rs1;
        }
        else
        {
            /* Expected -85 Hz in z: multiply dz by e^{+j w1} */
            N.afc_re += d_re * rc1 - d_im * rs1;
            N.afc_im += d_im * rc1 + d_re * rs1;
        }
        if (++N.afc_cnt >= 120)
        {
            if (!N.hold)
            {
                float df = -atan2f(N.afc_im, N.afc_re) * (NV_FS / NV_TWO_PI);
                if (df > 25.0f) { df = 25.0f; }
                if (df < -25.0f) { df = -25.0f; }
                apply_fc(W, N.cur_fc + 0.20f * df);
            }
            N.afc_re = 0.0f;
            N.afc_im = 0.0f;
            N.afc_cnt = 0;
        }
    }

    /* Zero-crossing bit clock recovery (ideal zero-crossing at bit_ph == 6.0) */
    N.bit_ph += 1.0f;
    if ((N.prev_soft > 0.0f && soft <= 0.0f) || (N.prev_soft < 0.0f && soft >= 0.0f))
    {
        if (fabsf(N.prev_soft - soft) > 0.12f * N.sig_env)
        {
            const float denom = fabsf(N.prev_soft) + fabsf(soft) + 1e-12f;
            const float frac = fabsf(N.prev_soft) / denom;
            float err = (N.bit_ph - 1.0f + frac) - (0.5f * (float)NV_SPB);
            if (err < -5.4f) { err = 3.0f; }           /* EA2OY: half a bit away: always leave on the same side, or it stays there */
            if (err > 3.0f) { err = 3.0f; }
            if (err < -3.0f) { err = -3.0f; }
            N.bit_ph -= 0.10f * err;
        }
    }
    N.prev_soft = soft;

    if (N.bit_ph >= (float)NV_SPB)
    {
        N.bit_ph -= (float)NV_SPB;
        on_bit(W, soft);
    }
}

void Navtex_Step(uint32_t budget_us)
{
    NavtexWs* W = nv_ws();
    if (!W) { return; }
#ifdef NAVTEX_SHARED_SRAM
    if (Overlay_Owner() == OVL_FTX) { return; }
    if (W->magic != NAVTEX_WS_MAGIC || !W->init_done) { Navtex_Init(); }
#endif
    if (!W->init_done) { return; }
    uint32_t w = W->iq_w;
    uint32_t r = N.iq_r;
    if ((uint32_t)(w - r) > NV_IQ_RING) { r = w - NV_IQ_RING; }
    uint32_t max_samp = (budget_us / 4u) + 32u;
    while (r != w && max_samp--)
    {
        const float zi = W->iq_i[r & NV_IQ_MASK];
        const float zq = W->iq_q[r & NV_IQ_MASK];
        r++;
        process_iq1200(W, zi, zq);
    }
    N.iq_r = r;
}
