/* EA2OY fork - new CW decoder. GPLv3. Original code (generic DSP + ITU-R M.1677 Morse table).
 *
 * Signal chain
 *   ISR  : per sample  - complex mixer with a free running NCO at the locked tone, integrate & dump over
 *                        30 samples -> envelope magnitude at 400 Hz ("tick", 2.5 ms)
 *                      - Goertzel bank 300..1200 Hz in 50 Hz steps over 240-sample blocks, power averaged
 *   main : Cw2_Step    - tone search / lock / slow retune from the averaged Goertzel powers
 *                      - envelope smoothing (window follows the dot length), mark/space means,
 *                        threshold with hysteresis and run-length debounce
 *                      - adaptive dot length, element/char/word gap classification, Morse lookup
 */
#include "cw2.h"
#include "../common/digitext.h"
#include <math.h>
#include <string.h>
#ifdef CW2_TRACE
#include <stdio.h>
#include <stdlib.h>
#endif

#ifdef CW2_TEST_HOOKS
float cw2_tune[8];
#define TV(i, d) (cw2_tune[i] != 0.0f ? cw2_tune[i] : (d))
#else
#define TV(i, d) (d)
#endif
#define CW2_FS       12000.0f
#define TWO_PI_F     6.2831853f
#define TICK_N       30            /* samples per envelope tick (400 Hz) */
#define TICKS_PER_BLK 8            /* Goertzel block = 240 samples */
#define NB           19            /* bins: 300 .. 1200 Hz, 50 Hz apart */
#define K0           6
#define BIN_HZ       50.0f
#define ENV_N        256u          /* ISR -> Step ring (power of two), 640 ms */
#define ENV_MASK     (ENV_N - 1u)
#define SM_N         32            /* smoothing history */
#define DISP_N       CW2_ENV_DISPLAY_LEN
#define WARM_N       400           /* ticks of warm-up after a lock (1 s) */

#if (defined(STM32F4) || defined(STM32F407xx)) && !defined(P9_HOST_TEST)
#include "overlay.h"
#define CW2_SHARED_SRAM 1
#endif
#define CW2_WS_MAGIC 0x43573231u

typedef struct {
    /* tone tracking */
    bool     locked, hold;
    float    f_lock;
    uint32_t last_blk;
    int      cand_bin, cand_cnt, switch_cnt, nosig_cnt;
    /* envelope */
    uint32_t env_r;
    float    hist_i[SM_N], hist_q[SM_N];
    int      hist_w;
    int      warm;                    /* ticks left of warm-up after a lock */
    int      skip;                    /* ticks to ignore right after a retune */
    float    wi[WARM_N], wq[WARM_N];
    float    zpi, zpq;                /* previous tick (for the frequency discriminator) */
    float    afc_re, afc_im; int afc_n;
    int      last_space;              /* duration of the space before the current mark */
    float    e_long;                  /* envelope smoothed over ~1 dot (low noise, for level tracking) */
    float    hs;                      /* slowly decaying copy of hi, for the signal-present gate */
    float    hi, sp;                  /* leaky peak of the smoothed envelope / mean level in space */
    int      state;                   /* 0 space, 1 mark */
    int      t_state;                 /* ticks in current state */
    int      flip;                    /* consecutive ticks on the other side of the threshold */
    /* timing */
    float    dot;                     /* ticks */
    float    cgap;                    /* mean char gap (ticks) */
    int      nmarks;
    uint16_t code;
    int      nel;
    bool     sig_ok;                  /* mark level clearly above the noise */
    bool     char_pending;            /* elements collected, char not emitted yet */
    bool     word_done;
    bool     text_started;
    /* display */
    uint8_t  disp[DISP_N];
    uint32_t disp_w;
    int      disp_div;
    float    snr_db;
    uint32_t ticks_total;
} Cw2State;

/* ------------------------------------------------------------------ Morse table */
typedef struct { const char* pat; const char* txt; } MorseDef;
static const MorseDef morse_defs[] = {
    {".-","A"},{"-...","B"},{"-.-.","C"},{"-..","D"},{".","E"},{"..-.","F"},{"--.","G"},{"....","H"},
    {"..","I"},{".---","J"},{"-.-","K"},{".-..","L"},{"--","M"},{"-.","N"},{"---","O"},{".--.","P"},
    {"--.-","Q"},{".-.","R"},{"...","S"},{"-","T"},{"..-","U"},{"...-","V"},{".--","W"},{"-..-","X"},
    {"-.--","Y"},{"--..","Z"},
    {"-----","0"},{".----","1"},{"..---","2"},{"...--","3"},{"....-","4"},{".....","5"},
    {"-....","6"},{"--...","7"},{"---..","8"},{"----.","9"},
    {".-.-.-","."},{"--..--",","},{"..--..","?"},{".----.","'"},{"-.-.--","!"},{"-..-.","/"},
    {"---...",":"},{"-.-.-.",";"},{"-....-","-"},{"..--.-","_"},{".-..-.","\""},{"...-..-","$"},{".--.-.","@"},
    {".-.-.","<AR>"},{"...-.-","<SK>"},{"-...-","<BT>"},{"-.--.","<KN>"},{".-...","<AS>"},
    {"...---...","<SOS>"},{"........","<ERR>"}
};
#define N_MORSE ((int)(sizeof(morse_defs) / sizeof(morse_defs[0])))

typedef struct {
    uint32_t          magic;
    int               init_done;
    /* ISR side */
    float             nco_c, nco_s, nco_cr, nco_sr;
    float             acc_i, acc_q;
    int               tick_n, blk_ticks;
    float             g1[NB], g2[NB], gcoef[NB];
    float             gpow[NB];
    volatile uint32_t blk_total;
    volatile float    env_ri[ENV_N], env_rq[ENV_N];
    volatile uint32_t env_w;
    volatile float    pend_cr, pend_sr;
    volatile int      pend_flag;
    /* main loop side */
    uint16_t          morse_code[N_MORSE];
    Cw2State          s;
    float             warm_ms[WARM_N];
} Cw2Ws;

static bool s_cw2_hold;
#ifndef CW2_SHARED_SRAM
static Cw2Ws s_cw2_storage;
#endif

static inline Cw2Ws* cw2_ws(void)
{
#ifdef CW2_SHARED_SRAM
    uint32_t bytes = 0u;
    void* p = Overlay_GetFtxSram(&bytes);
    return (p && bytes >= (uint32_t)sizeof(Cw2Ws)) ? (Cw2Ws*)p : NULL;
#else
    return &s_cw2_storage;
#endif
}

static inline bool cw2_ready(const Cw2Ws* W)
{
#ifdef CW2_SHARED_SRAM
    return W && Overlay_Owner() != OVL_FTX && W->magic == CW2_WS_MAGIC && W->init_done;
#else
    return W && W->init_done;
#endif
}

static void set_nco_now(Cw2Ws* W, float hz)
{
    float w = TWO_PI_F * hz / CW2_FS;
    W->nco_cr = cosf(w);
    W->nco_sr = sinf(w);
}

void Cw2_IsrRx12k(const float* x, int n)
{
    Cw2Ws* W = cw2_ws();
    if (!cw2_ready(W)) { return; }

    float c = W->nco_c, s = W->nco_s;
    float ai = W->acc_i, aq = W->acc_q;
    const float cr = W->nco_cr, sr = W->nco_sr;
    int tn = W->tick_n;

    for (int i = 0; i < n; i++)
    {
        const float v = x[i];
        ai += v * c;
        aq += v * s;
        const float nc = c * cr - s * sr;
        s = s * cr + c * sr;
        c = nc;
        for (int b = 0; b < NB; b++)
        {
            const float g0 = v + W->gcoef[b] * W->g1[b] - W->g2[b];
            W->g2[b] = W->g1[b];
            W->g1[b] = g0;
        }
        if (++tn == TICK_N)
        {
            tn = 0;
            const float ti = ai * (2.0f / (float)TICK_N);
            const float tq = aq * (2.0f / (float)TICK_N);
            ai = 0.0f; aq = 0.0f;
            const float k = 1.5f - 0.5f * (c * c + s * s);   /* keep |phasor| = 1 */
            c *= k; s *= k;
            const uint32_t w = W->env_w;
            W->env_ri[w & ENV_MASK] = ti;
            W->env_rq[w & ENV_MASK] = tq;
            W->env_w = w + 1u;
            if (++W->blk_ticks == TICKS_PER_BLK)
            {
                W->blk_ticks = 0;
                for (int b = 0; b < NB; b++)
                {
                    const float p = W->g1[b] * W->g1[b] + W->g2[b] * W->g2[b] - W->gcoef[b] * W->g1[b] * W->g2[b];
                    W->gpow[b] += (p - W->gpow[b]) * 0.04f;
                    W->g1[b] = 0.0f; W->g2[b] = 0.0f;
                }
                W->blk_total++;
            }
            if (W->pend_flag)
            {
                W->nco_cr = W->pend_cr; W->nco_sr = W->pend_sr;
                W->pend_flag = 0;
                /* the const copies above are refreshed at the next call */
            }
        }
    }
    W->tick_n = tn;
    W->nco_c = c; W->nco_s = s;
    W->acc_i = ai; W->acc_q = aq;
}

static void morse_build(Cw2Ws* W)
{
    for (int i = 0; i < N_MORSE; i++)
    {
        uint16_t c = 1;
        for (const char* p = morse_defs[i].pat; *p; p++) { c = (uint16_t)((c << 1) | (*p == '-' ? 1u : 0u)); }
        W->morse_code[i] = c;
    }
}

static void emit_str(const char* s) { while (*s) { DigiText_Put(*s++); } }

/* ------------------------------------------------------------------ main loop side */
#define DOT_MIN   8.0f             /* ticks; 50 WPM = 9.6 */
#define DOT_MAX   110.0f           /* 5 WPM = 96 */
#define TICK_MS   2.5f

#define S (W->s)

static void state_reset_timing(Cw2Ws* W)
{
    S.dot = 1200.0f / 18.0f / TICK_MS;
    S.cgap = 3.0f * S.dot;
    S.nmarks = 0;
    S.code = 1; S.nel = 0;
    S.char_pending = false; S.word_done = true;
    S.state = 0; S.t_state = 0; S.flip = 0;
}

static void apply_tone(Cw2Ws* W, float hz)
{
    const float w = TWO_PI_F * hz / CW2_FS;
    if (!W->init_done) { return; }
    W->pend_cr = cosf(w);
    W->pend_sr = sinf(w);
    W->pend_flag = 1;
    S.f_lock = hz;
}

static void lock_to(Cw2Ws* W, float hz)
{
    apply_tone(W, hz);
    S.locked = true;
    S.warm = WARM_N;
    S.skip = 3;
    S.hi = 0.0f; S.sp = 0.0f;
    S.nosig_cnt = 0; S.switch_cnt = 0;
    state_reset_timing(W);
}

void Cw2_Init(void)
{
#ifdef CW2_SHARED_SRAM
    if (Overlay_Owner() == OVL_FTX) { return; }
#endif
    Cw2Ws* W = cw2_ws();
    if (!W) { return; }
    memset(W, 0, sizeof(*W));
    for (int b = 0; b < NB; b++)
    {
        W->gcoef[b] = 2.0f * cosf(TWO_PI_F * (float)(K0 + b) / 240.0f);
    }
    morse_build(W);
    W->nco_c = 1.0f; W->nco_s = 0.0f;
    set_nco_now(W, 700.0f);
    S.hold = s_cw2_hold;
    state_reset_timing(W);
    S.dot = 1200.0f / 18.0f / TICK_MS;
    W->init_done = 1;
    W->magic = CW2_WS_MAGIC;
}

void Cw2_Reset(void)
{
    Cw2Ws* W = cw2_ws();
    if (!cw2_ready(W)) { Cw2_Init(); return; }
    const bool hold = s_cw2_hold;
    for (int b = 0; b < NB; b++) { W->g1[b] = 0.0f; W->g2[b] = 0.0f; W->gpow[b] = 0.0f; }
    memset(&S, 0, sizeof(S));
    S.hold = hold;
    S.env_r = W->env_w;
    S.last_blk = W->blk_total;
    state_reset_timing(W);
}

void Cw2_Hold(bool hold)
{
    s_cw2_hold = hold;
    Cw2Ws* W = cw2_ws();
    if (cw2_ready(W)) { S.hold = hold; }
}

void Cw2_SetTone(float hz)
{
    if (hz < 200.0f) { hz = 200.0f; }
    if (hz > 2000.0f) { hz = 2000.0f; }
    Cw2Ws* W = cw2_ws();
    if (!cw2_ready(W)) { Cw2_Init(); }
    if (cw2_ready(W)) { lock_to(W, hz); }
}

float Cw2_Wpm(void)      { Cw2Ws* W = cw2_ws(); return (cw2_ready(W) && S.locked) ? (1200.0f / (S.dot * TICK_MS)) : 0.0f; }
float Cw2_ToneHz(void)   { Cw2Ws* W = cw2_ws(); return (cw2_ready(W) && S.locked) ? S.f_lock : 0.0f; }
float Cw2_Snr(void)      { Cw2Ws* W = cw2_ws(); return cw2_ready(W) ? S.snr_db : 0.0f; }
bool  Cw2_IsLocked(void) { Cw2Ws* W = cw2_ws(); return cw2_ready(W) && S.locked; }

int Cw2_GetEnvelope(uint8_t* out, int n)
{
    if (n > DISP_N) { n = DISP_N; }
    if (n <= 0) { return 0; }
    Cw2Ws* W = cw2_ws();
    if (!cw2_ready(W)) {
        memset(out, 0, (size_t)n);
        return n;
    }
    const uint32_t w = S.disp_w;
    for (int i = 0; i < n; i++)
    {
        const uint32_t back = (uint32_t)(n - i);   /* n..1 samples back */
        out[i] = (w >= back) ? S.disp[(w - back) % DISP_N] : 0;
    }
    return n;
}

/* ---- tone tracking, called every 5 Goertzel blocks (100 ms) */
static void tone_track(Cw2Ws* W)
{
    float p[NB], srt[NB];
    int kmax = 0;
    for (int b = 0; b < NB; b++)
    {
        p[b] = W->gpow[b]; srt[b] = p[b];
        if (p[b] > p[kmax]) { kmax = b; }
    }
    for (int i = 1; i < NB; i++)                 /* insertion sort for the median */
    {
        float v = srt[i]; int j = i - 1;
        while (j >= 0 && srt[j] > v) { srt[j + 1] = srt[j]; j--; }
        srt[j + 1] = v;
    }
    const float med = srt[NB / 2];
    const bool valid = (p[kmax] > 1e-12f) && (p[kmax] > 3.0f * med);

    float fc = BIN_HZ * (float)(K0 + kmax);
    if (kmax > 0 && kmax < NB - 1)
    {
        const float a = sqrtf(p[kmax - 1]), bm = sqrtf(p[kmax]), c = sqrtf(p[kmax + 1]);
        const float den = a - 2.0f * bm + c;
        if (den < -1e-20f)
        {
            float d = 0.5f * (a - c) / den;
            if (d > 0.5f) { d = 0.5f; }
            if (d < -0.5f) { d = -0.5f; }
            fc += d * BIN_HZ;
        }
    }

    if (!S.locked)
    {
        if (valid && S.cand_bin >= kmax - 1 && S.cand_bin <= kmax + 1) { S.cand_cnt++; }
        else { S.cand_cnt = valid ? 1 : 0; }
        S.cand_bin = kmax;
        if (valid && S.cand_cnt >= 3) { lock_to(W, fc); S.cand_cnt = 0; }
        return;
    }

    /* locked */
    int lb = (int)((S.f_lock - BIN_HZ * (float)K0) / BIN_HZ + 0.5f);
    if (lb < 0) { lb = 0; }
    if (lb > NB - 1) { lb = NB - 1; }
    const float plock = p[lb];
    const bool lock_ok = plock > 2.0f * med;
    S.nosig_cnt = lock_ok ? 0 : S.nosig_cnt + 1;

    if (!S.hold)
    {
        const float df = fc - S.f_lock;
        if (valid && (df > 75.0f || df < -75.0f) && p[kmax] > 2.0f * plock)
        {
            if (++S.switch_cnt >= 30) { lock_to(W, fc); return; }    /* 3 s of a stronger tone elsewhere */
        }
        else
        {
            S.switch_cnt = 0;
        }
        if (S.nosig_cnt >= 50)                                   /* 5 s without the tone: search again */
        {
            S.locked = false; S.cand_cnt = 0; S.snr_db = 0.0f;
        }
    }
}

/* ---- text output */
static void flush_char(Cw2Ws* W)
{
    if (!S.char_pending) { return; }
    S.char_pending = false;
    const uint16_t code = S.code;
    S.code = 1; S.nel = 0;
    if (!S.sig_ok) { return; }
    for (int i = 0; i < N_MORSE; i++)
    {
        if (W->morse_code[i] == code) { emit_str(morse_defs[i].txt); S.word_done = false; S.text_started = true; return; }
    }
    DigiText_Put('*');
    S.word_done = false; S.text_started = true;
}

static void clampf(float* v, float lo, float hi)
{
    if (*v < lo) { *v = lo; }
    if (*v > hi) { *v = hi; }
}

/* returns ticks to add to the following space (a rejected glitch is merged into the gap) */
static int on_mark_end(Cw2Ws* W, int dur)
{
#ifdef CW2_TRACE
    printf("[t%u]M%d(dot%.1f) ", (unsigned)S.ticks_total, dur, S.dot);
#endif
    const float d = (float)dur;
    if (S.nmarks >= 6 && d < 0.5f * S.dot) { return dur + S.last_space; }
    if (d > 14.0f * S.dot) { S.code = 1; S.nel = 0; S.char_pending = false; return 0; }   /* carrier / key-down */
    const bool dah = d > 2.0f * S.dot;
    const float rate = (S.nmarks < 8) ? 0.4f : 0.12f;
    S.nmarks++;
    S.dot += ((dah ? d / 3.0f : d) - S.dot) * rate;
    clampf(&S.dot, DOT_MIN, DOT_MAX);
    if (S.nel < 10)
    {
        S.code = (uint16_t)((S.code << 1) | (dah ? 1u : 0u));
        S.nel++;
        S.char_pending = true;
    }
    else { S.char_pending = false; S.code = 1; S.nel = 0; DigiText_Put('*'); }
    return 0;
}

static float word_threshold(Cw2Ws* W)
{
    float wthr = 5.0f * S.dot;
    if (1.7f * S.cgap > wthr) { wthr = 1.7f * S.cgap; }
    return wthr;
}

static void on_space_end(Cw2Ws* W, int dur)
{
#ifdef CW2_TRACE
    printf("S%d ", dur);
#endif
    const float d = (float)dur;
    if (!S.char_pending && S.text_started == false) { return; }
    if (d < 2.0f * S.dot)
    {
        if (d > 0.5f * S.dot) { S.dot += (d - S.dot) * 0.05f; clampf(&S.dot, DOT_MIN, DOT_MAX); }
    }
    else if (d < word_threshold(W))
    {
        S.cgap += (d - S.cgap) * 0.2f;
    }
}

static void space_progress(Cw2Ws* W)
{
    /* called each tick while in space state: emit char / word space live */
    const float t = (float)S.t_state;
    if (S.char_pending && t >= 2.0f * S.dot) { flush_char(W); }
    const float wthr = word_threshold(W);
    if (!S.char_pending && !S.word_done && S.text_started && t >= wthr)
    {
        DigiText_Put(' ');
        S.word_done = true;
    }
}

/* decision stage: smoothed envelope value e -> threshold, debounce, run lengths, text */
static void decide(Cw2Ws* W, float e)
{
    const float span = S.hi - S.sp;
    const float thr = S.sp + TV(1, 0.38f) * span;
    const float hyst = TV(3, 0.06f) * span;
    S.t_state++;
#ifdef CW2_TRACE
    if (S.ticks_total > (unsigned)atoi(getenv("T0")) && S.ticks_total < (unsigned)atoi(getenv("T0")) + 400) printf("%u:%.2f/%.2f/%d ", (unsigned)S.ticks_total, e, thr, S.state);
#endif

    if (S.hi > S.hs) { S.hs = S.hi; } else { S.hs -= (S.hs - S.hi) * 0.0005f; }
    S.sig_ok = (S.hs > TV(6, 1.6f) * S.sp) && (S.hi > TV(7, 1.5f) * S.sp);     /* contrast gate: do not print decoded noise */
    const bool want_mark = (S.state == 0) ? (e > thr + hyst) : !(e < thr - hyst);
    if (want_mark != (S.state == 1))
    {
        S.flip++;
        int mint = (int)(S.dot * TV(2, 0.25f));
        if (mint < 2) { mint = 2; }
        if (S.flip >= mint)
        {
            const int old_dur = S.t_state - S.flip;
            int extra = 0;
            if (S.state == 1) { extra = on_mark_end(W, old_dur); }
            else { on_space_end(W, old_dur); S.last_space = old_dur; }
            S.state = want_mark ? 1 : 0;
            S.t_state = S.flip + extra;
            S.flip = 0;
        }
    }
    else { S.flip = 0; }

    /* levels: space = mean of the envelope while in space, mark = leaky peak hold (follows QSB) */
    if (S.e_long > S.hi) { S.hi += (S.e_long - S.hi) * TV(4, 0.08f); }
    else if (S.state == 1 && (float)S.t_state >= S.dot) { S.hi -= (S.hi - S.e_long) * TV(5, 0.03f); }
    else { S.hi -= (S.hi - S.sp) * 0.0012f; }
    if (S.state == 0)
    {
        if ((float)S.t_state >= 0.4f * S.dot) { S.sp += (e - S.sp) * 0.006f; }
        space_progress(W);
    }
    if (S.hi < S.sp * 1.25f) { S.hi = S.sp * 1.25f; }

    if (S.sp > 1e-9f)
    {
        const float m = 0.85f * S.hi;
        const float r = (m * m - S.sp * S.sp) / (S.sp * S.sp);
        S.snr_db = 10.0f * log10f(r > 1e-3f ? r : 1e-3f);
    }

    /* display envelope, 100 Hz */
    if (++S.disp_div >= 4)
    {
        S.disp_div = 0;
        float v = (span > 1e-12f) ? (e - S.sp) / span * 200.0f : 0.0f;
        if (v < 0.0f) { v = 0.0f; }
        if (v > 255.0f) { v = 255.0f; }
        S.disp[S.disp_w % DISP_N] = (uint8_t)v;
        S.disp_w++;
    }
}

/* coherent smoothing: complex sums over the last M ticks; returns |sum|/M */
static float smooth_push(Cw2Ws* W, float ti, float tq)
{
    S.hist_i[S.hist_w] = ti;
    S.hist_q[S.hist_w] = tq;
    S.hist_w = (S.hist_w + 1) % SM_N;
    int M = (int)(S.dot * TV(0, 0.85f));
    if (M < 1) { M = 1; }
    if (M > 14) { M = 14; }
    int M2 = (int)(S.dot);
    if (M2 < M) { M2 = M; }
    if (M2 > 18) { M2 = 18; }
    float si = 0.0f, sq = 0.0f, li = 0.0f, lq = 0.0f;
    for (int i = 1; i <= M2; i++)
    {
        const int ix = (S.hist_w - i + SM_N) % SM_N;
        li += S.hist_i[ix]; lq += S.hist_q[ix];
        if (i <= M) { si += S.hist_i[ix]; sq += S.hist_q[ix]; }
    }
    S.e_long = sqrtf(li * li + lq * lq) / (float)M2;
    return sqrtf(si * si + sq * sq) / (float)M;
}

static void kmeans2(const float* v, int n, float* c0, float* c1)
{
    float lo = v[0], hi = v[0];
    for (int i = 1; i < n; i++)
    {
        if (v[i] < lo) { lo = v[i]; }
        if (v[i] > hi) { hi = v[i]; }
    }
    float a = lo, b = hi;
    for (int it = 0; it < 10; it++)
    {
        float s0 = 0.0f, s1 = 0.0f; int n0 = 0, n1 = 0;
        const float mid = 0.5f * (a + b);
        for (int i = 0; i < n; i++)
        {
            if (v[i] > mid) { s1 += v[i]; n1++; } else { s0 += v[i]; n0++; }
        }
        if (n0) { a = s0 / (float)n0; }
        if (n1) { b = s1 / (float)n1; }
    }
    *c0 = a; *c1 = b;
}

/* coherent |sum of k ticks ending at i| / k over the stored warm-up ticks */
static void warm_env(Cw2Ws* W, float* out, int k)
{
    for (int i = 0; i < WARM_N; i++)
    {
        float a = 0.0f, b = 0.0f; int n = 0;
        for (int j = 0; j < k && j <= i; j++) { a += S.wi[i - j]; b += S.wq[i - j]; n++; }
        out[i] = sqrtf(a * a + b * b) / (float)n;
    }
}

/* frequency offset (Hz) of the tone relative to the NCO from phase steps between consecutive ticks;
 * only ticks flagged as mark take part. */
static float afc_hz(float re, float im)
{
    return -atan2f(im, re) / (TWO_PI_F * TICK_MS * 0.001f);   /* z = I + jQ rotates by -2 pi df T per tick */
}

/* end of warm-up: initial levels, frequency correction and dot length from the stored raw ticks,
 * then replay them through the decoder so that nothing is lost */
static void warm_finish(Cw2Ws* W)
{
    float* ms = W->warm_ms;
    float c0, c1;
    /* 1. non-coherent 3-tick envelope -> mark/space split */
    for (int i = 0; i < WARM_N; i++)
    {
        float sum = 0.0f; int k = 0;
        for (int j = 0; j < 3 && j <= i; j++) { sum += sqrtf(S.wi[i - j] * S.wi[i - j] + S.wq[i - j] * S.wq[i - j]); k++; }
        ms[i] = sum / (float)k;
    }
    kmeans2(ms, WARM_N, &c0, &c1);
    float mid = 0.5f * (c0 + c1);
    /* 2. residual frequency from the mark ticks, then derotate the stored ticks */
    {
        float re = 0.0f, im = 0.0f;
        for (int i = 1; i < WARM_N; i++)
        {
            if (ms[i] > mid && ms[i - 1] > mid)
            {
                re += S.wi[i] * S.wi[i - 1] + S.wq[i] * S.wq[i - 1];
                im += S.wq[i] * S.wi[i - 1] - S.wi[i] * S.wq[i - 1];
            }
        }
        float df = afc_hz(re, im);
        clampf(&df, -20.0f, 20.0f);
        const float dph = TWO_PI_F * df * TICK_MS * 0.001f;
        const float cr = cosf(dph), sr = sinf(dph);
        float pr = 1.0f, pi_ = 0.0f;                    /* e^{+j dph n} cancels the -dph per tick rotation */
        for (int i = 0; i < WARM_N; i++)
        {
            const float zi = S.wi[i] * pr - S.wq[i] * pi_;
            const float zq = S.wq[i] * pr + S.wi[i] * pi_;
            S.wi[i] = zi; S.wq[i] = zq;
            const float npr = pr * cr - pi_ * sr;
            pi_ = pi_ * cr + pr * sr;
            pr = npr;
        }
        if (!S.hold) { apply_tone(W, S.f_lock + df); }
    }
    /* 3. coherent 4-tick envelope -> run lengths -> dot */
    warm_env(W, ms, 4);
    kmeans2(ms, WARM_N, &c0, &c1);
    mid = 0.5f * (c0 + c1);
    {
        int runs[96]; int nr = 0;
        int cur = 0, st = ms[0] > mid; bool first = true;
        for (int i = 0; i < WARM_N && nr < 96; i++)
        {
            const int sv = ms[i] > mid;
            if (sv == st) { cur++; }
            else
            {
                if (!first && cur >= 5) { runs[nr++] = cur; }   /* first run is partial; very short ones are glitches */
                first = false; st = sv; cur = 1;
            }
        }
        if (nr >= 5)
        {
            for (int i = 1; i < nr; i++)
            {
                const int v = runs[i]; int j = i - 1;
                while (j >= 0 && runs[j] > v) { runs[j + 1] = runs[j]; j--; }
                runs[j + 1] = v;
            }
            S.dot = (float)runs[nr / 3];
            clampf(&S.dot, DOT_MIN, DOT_MAX);
        }
    }
    /* 4. levels from the envelope at the final window length */
    {
        int M = (int)(S.dot * TV(0, 0.85f));
        if (M < 1) { M = 1; }
        if (M > 14) { M = 14; }
        warm_env(W, ms, M);
        kmeans2(ms, WARM_N, &c0, &c1);
    }
    S.nmarks = 0;
    S.cgap = 3.0f * S.dot;
    S.sp = c0;
    S.hi = c1;
    S.hs = c1;
    if (S.hi < S.sp * 1.25f) { S.hi = S.sp * 1.25f; }
    memset(S.hist_i, 0, sizeof(S.hist_i));
    memset(S.hist_q, 0, sizeof(S.hist_q));
    S.hist_w = 0;
    S.t_state = 0; S.flip = 0; S.state = 0;
    S.afc_re = 0.0f; S.afc_im = 0.0f; S.afc_n = 0;
    S.zpi = S.wi[WARM_N - 1]; S.zpq = S.wq[WARM_N - 1];
    for (int i = 0; i < WARM_N; i++) { decide(W, smooth_push(W, S.wi[i], S.wq[i])); }
}

static void process_tick(Cw2Ws* W, float ti, float tq)
{
    S.ticks_total++;
    if (S.warm > 0)
    {
        S.wi[WARM_N - S.warm] = ti;
        S.wq[WARM_N - S.warm] = tq;
        S.warm--;
        if (S.warm == 0) { warm_finish(W); }
        return;
    }
    /* continuous AFC from the phase step between consecutive mark ticks */
    if (S.state == 1)
    {
        S.afc_re += ti * S.zpi + tq * S.zpq;
        S.afc_im += tq * S.zpi - ti * S.zpq;
        if (++S.afc_n >= 80)
        {
            if (!S.hold)
            {
                float df = afc_hz(S.afc_re, S.afc_im);
                clampf(&df, -8.0f, 8.0f);
                apply_tone(W, S.f_lock + 0.5f * df);
            }
            S.afc_re = 0.0f; S.afc_im = 0.0f; S.afc_n = 0;
        }
    }
    S.zpi = ti; S.zpq = tq;
    decide(W, smooth_push(W, ti, tq));
}

void Cw2_Step(uint32_t budget_us)
{
    Cw2Ws* W = cw2_ws();
    if (!W) { return; }
#ifdef CW2_SHARED_SRAM
    if (Overlay_Owner() == OVL_FTX) { return; }
    if (W->magic != CW2_WS_MAGIC || !W->init_done) { Cw2_Init(); }
#endif
    if (!W->init_done) { return; }
    /* tone search / tracking */
    if ((uint32_t)(W->blk_total - S.last_blk) >= 5u)
    {
        S.last_blk = W->blk_total;
        tone_track(W);
    }

    uint32_t w = W->env_w;
    uint32_t r = S.env_r;
    if ((uint32_t)(w - r) > ENV_N) { r = w - ENV_N; }       /* overrun: skip oldest */
    uint32_t maxticks = budget_us + 16u;
    while (r != w && maxticks--)
    {
        const float ti = W->env_ri[r & ENV_MASK], tq = W->env_rq[r & ENV_MASK];
        r++;
        if (S.skip > 0) { S.skip--; }
        else if (S.locked) { process_tick(W, ti, tq); }
    }
    S.env_r = r;
    if (!S.locked && S.char_pending) { flush_char(W); }
}

#ifdef CW2_TEST_HOOKS
void Cw2_DebugLevels(float* sp, float* hi, float* dot)
{
    Cw2Ws* W = cw2_ws();
    if (!cw2_ready(W)) { *sp = *hi = *dot = 0.0f; return; }
    *sp = S.sp; *hi = S.hi; *dot = S.dot;
}
#endif
