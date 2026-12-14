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

static int8_t ccir_lut[128];            /* maps 7-bit code -> index in ccir_tbl, or -1 */

/* ------------------------------------------------------------------ ISR side */
static float          nco_c, nco_s, nco_cr, nco_sr;
static float          dec_i, dec_q;
static int            dec_n;
static volatile float iq_i[NV_IQ_RING], iq_q[NV_IQ_RING];
static volatile uint32_t iq_w;
static volatile float pend_cr, pend_sr;
static volatile int   pend_flag;
static int            init_done;

static void set_nco_now(float hz)
{
    const float w = NV_TWO_PI * hz / NV_FS_IN;
    nco_cr = cosf(w);
    nco_sr = sinf(w);
}

void Navtex_IsrRx12k(const float* x, int n)
{
    if (!init_done) { return; }
    float c = nco_c, s = nco_s;
    float ai = dec_i, aq = dec_q;
    const float cr = nco_cr, sr = nco_sr;
    int dn = dec_n;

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
            const uint32_t w = iq_w;
            iq_i[w & NV_IQ_MASK] = ai * (2.0f / (float)NV_DECIM);
            iq_q[w & NV_IQ_MASK] = aq * (2.0f / (float)NV_DECIM);
            iq_w = w + 1u;
            ai = 0.0f;
            aq = 0.0f;

            const float k = 1.5f - 0.5f * (c * c + s * s);
            c *= k;
            s *= k;

            if (pend_flag)
            {
                nco_cr = pend_cr;
                nco_sr = pend_sr;
                pend_flag = 0;
            }
        }
    }
    dec_n = dn;
    nco_c = c;
    nco_s = s;
    dec_i = ai;
    dec_q = aq;
}

/* ------------------------------------------------------------------ main loop state */
#define SLOT_HIST 8u
#define SLOT_MASK (SLOT_HIST - 1u)

static struct {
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
} N;

static uint8_t popcount7(uint8_t v)
{
    uint8_t c = 0;
    for (int i = 0; i < 7; i++) { c = (uint8_t)(c + ((v >> i) & 1u)); }
    return c;
}

static void apply_fc(float hz)
{
    const float lo = N.nom_fc - NV_AFC_MAX_OFF;
    const float hi = N.nom_fc + NV_AFC_MAX_OFF;
    if (hz < lo) { hz = lo; }
    if (hz > hi) { hz = hi; }
    if (hz < 300.0f) { hz = 300.0f; }
    if (hz > 2700.0f) { hz = 2700.0f; }
    N.cur_fc = hz;
    const float w = NV_TWO_PI * hz / NV_FS_IN;
    pend_cr = cosf(w);
    pend_sr = sinf(w);
    pend_flag = 1;
}

static void reset_sync_state(void)
{
    memset(N.bit_sh, 0, sizeof(N.bit_sh));
    memset(N.score_n, 0, sizeof(N.score_n));
    memset(N.score_i, 0, sizeof(N.score_i));
    memset(N.prev_n, 0, sizeof(N.prev_n));
    memset(N.prev_i, 0, sizeof(N.prev_i));
    N.locked = false;
    N.lock_phase = 0;
    N.bit_mod = 0;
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
    for (int i = 0; i < 128; i++) { ccir_lut[i] = -1; }
    for (int i = 0; i < 35; i++) { ccir_lut[ccir_tbl[i].code] = (int8_t)i; }

    memset(&N, 0, sizeof(N));
    N.nom_fc = NV_DEF_FC;
    N.cur_fc = NV_DEF_FC;
    N.inv_cfg = -1;

    for (int k = 0; k < NV_SPB; k++)
    {
        const float ang = NV_TWO_PI * NV_SHIFT_HZ * (float)k / NV_FS;
        N.ref_cos[k] = cosf(ang);
        N.ref_sin[k] = sinf(ang);
    }

    nco_c = 1.0f;
    nco_s = 0.0f;
    set_nco_now(NV_DEF_FC);
    dec_i = 0.0f;
    dec_q = 0.0f;
    dec_n = 0;
    iq_w = 0;
    pend_flag = 0;
    reset_sync_state();
    init_done = 1;
}

void Navtex_Reset(void)
{
    const float fc = N.nom_fc;
    const bool hold = N.hold;
    const int inv = N.inv_cfg;
    const bool strict = N.strict_framing;
    Navtex_Init();
    N.nom_fc = fc;
    N.hold = hold;
    N.inv_cfg = inv;
    N.strict_framing = strict;
    apply_fc(fc);
}

void Navtex_SetCenterHz(float hz)
{
    if (hz < 400.0f) { hz = 400.0f; }
    if (hz > 2500.0f) { hz = 2500.0f; }
    N.nom_fc = hz;
    apply_fc(hz);
}

float Navtex_CenterHz(void)            { return N.cur_fc; }
void  Navtex_Hold(bool hold)           { N.hold = hold; }
void  Navtex_SetInverted(int inv)      { N.inv_cfg = (inv < 0) ? -1 : (inv ? 1 : 0); }
void  Navtex_SetStrictFraming(bool st) { N.strict_framing = st; }
bool  Navtex_IsLocked(void)            { return N.locked; }
bool  Navtex_InMessage(void)           { return N.in_msg; }
float Navtex_Snr(void)                 { return N.snr_db; }
int   Navtex_TuningOffsetHz(void)      { return (int)(N.cur_fc - N.nom_fc + (N.cur_fc >= N.nom_fc ? 0.5f : -0.5f)); }
uint32_t Navtex_MsgCount(void)         { return N.msg_count; }
uint32_t Navtex_ErrorCount(void)       { return N.err_count; }
uint32_t Navtex_FecRecoveredCount(void){ return N.fec_rec_count; }

void Navtex_LastHeader(char out[16])
{
    if (!out) { return; }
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
static bool try_soft_repair(uint8_t w, const float soft[7], uint8_t* fixed_out)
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
    return ccir_lut[*fixed_out] >= 0;
}

static void emit_decoded_char(char ch)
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

static void process_ccir_word(uint8_t code)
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
        emit_decoded_char('\n');
        return;
    }
    if (N.pending_cr)
    {
        N.pending_cr = false;
        emit_decoded_char('\n');
    }

    const int8_t idx = ccir_lut[code & 0x7Fu];
    if (idx < 0) { return; }
    const char ch = N.figs ? ccir_tbl[idx].fig : ccir_tbl[idx].ltr;
    if (ch != 0) { emit_decoded_char(ch); }
}

static void on_slot_received(uint8_t word, const float soft[7])
{
    const uint32_t cur = N.slot_idx;
    const uint32_t ci = cur & SLOT_MASK;
    const bool valid = (popcount7(word) == 4u) && (ccir_lut[word] >= 0);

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
    else if (++N.bad_slots >= 20)
    {
        reset_sync_state();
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
        if (N.par_votes[0] >= 4 && N.par_votes[0] > N.par_votes[1] + 2) { N.dx_parity = 0; }
        else if (N.par_votes[1] >= 4 && N.par_votes[1] > N.par_votes[0] + 2) { N.dx_parity = 1; }

        /* When cur is an RX slot (cur & 1 != dx_parity), decode the (DX=cur-5, RX=cur) pair */
        if (N.dx_parity >= 0 && (int)(cur & 1u) != N.dx_parity)
        {
            if (dv && valid)
            {
                if (dw == word)
                {
                    process_ccir_word(dw);
                }
                else
                {
                    /* Disagreement between two valid 4B/3S codes: pick higher soft confidence */
                    process_ccir_word(N.slot_qual[di] >= N.slot_qual[ci] ? dw : word);
                }
            }
            else if (dv)
            {
                N.fec_rec_count++;
                process_ccir_word(dw);
            }
            else if (valid)
            {
                N.fec_rec_count++;
                process_ccir_word(word);
            }
            else
            {
                /* Both DX and RX failed 4B/3S check: try 1-bit soft repair */
                uint8_t fx_d = 0, fx_r = 0;
                const bool ok_d = try_soft_repair(dw, N.slot_soft[di], &fx_d);
                const bool ok_r = try_soft_repair(word, N.slot_soft[ci], &fx_r);
                if (ok_d && ok_r && fx_d == fx_r)
                {
                    N.fec_rec_count++;
                    process_ccir_word(fx_d);
                }
                else if (ok_d && !ok_r)
                {
                    N.fec_rec_count++;
                    process_ccir_word(fx_d);
                }
                else if (ok_r && !ok_d)
                {
                    N.fec_rec_count++;
                    process_ccir_word(fx_r);
                }
                else
                {
                    N.err_count++;
                    emit_decoded_char('*');
                }
            }
        }
    }

    N.slot_idx++;
}

static void on_bit(float soft)
{
    const uint8_t b_raw = (soft >= 0.0f) ? 1u : 0u;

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

    /* Locked: assemble 7-bit character LSB-first */
    const float s_adj = N.inverted ? -soft : soft;
    const uint8_t bit = (s_adj >= 0.0f) ? 1u : 0u;
    N.cur_word = (uint8_t)((N.cur_word >> 1) | (bit << 6));
    N.cur_soft[N.cur_bit_idx] = s_adj;
    if (++N.cur_bit_idx == 7)
    {
        N.cur_bit_idx = 0;
        on_slot_received(N.cur_word, N.cur_soft);
        N.cur_word = 0;
    }
}

static void process_iq1200(float zi, float zq)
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
                apply_fc(N.cur_fc + 0.20f * df);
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
        if (fabsf(N.prev_soft - soft) > 0.25f * N.sig_env)
        {
            const float denom = fabsf(N.prev_soft) + fabsf(soft) + 1e-12f;
            const float frac = fabsf(N.prev_soft) / denom;
            float err = (N.bit_ph - 1.0f + frac) - (0.5f * (float)NV_SPB);
            if (err > 3.0f) { err = 3.0f; }
            if (err < -3.0f) { err = -3.0f; }
            N.bit_ph -= 0.20f * err;
        }
    }
    N.prev_soft = soft;

    if (N.bit_ph >= (float)NV_SPB)
    {
        N.bit_ph -= (float)NV_SPB;
        on_bit(soft);
    }
}

void Navtex_Step(uint32_t budget_us)
{
    if (!init_done) { return; }
    uint32_t w = iq_w;
    uint32_t r = N.iq_r;
    if ((uint32_t)(w - r) > NV_IQ_RING) { r = w - NV_IQ_RING; }
    uint32_t max_samp = (budget_us / 4u) + 32u;
    while (r != w && max_samp--)
    {
        const float zi = iq_i[r & NV_IQ_MASK];
        const float zq = iq_q[r & NV_IQ_MASK];
        r++;
        process_iq1200(zi, zq);
    }
    N.iq_r = r;
}
