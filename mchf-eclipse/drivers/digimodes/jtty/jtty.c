/* EA2OY fork - JTTY receiver and transmitter. GPLv3.
 *
 * RX: 12 kHz audio -> 6 kHz ring (2.7 s). Every quarter symbol an FFT row; the 13 sync symbols are looked for in
 * all the band at once. A candidate waits until its frame has arrived, then it is mixed to baseband from the ring,
 * tuned in time and frequency on the sync, and decoded (tail-biting Viterbi, two laps, CRC, message grammar).
 * TX: continuous phase 4-GFSK at 48 kHz, the same shape as WSJT-X (BT = 2, h = 1). */
#include "jtty.h"
#include "ftx_internal.h"
#include "ft8lib/monitor.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FS6             6000
#define SPS             192                     /* samples per symbol at 6 kHz */
#define FRAME6          (JTTY_FRAME_N * SPS)
#define HOP             48                      /* quarter symbol */
#define NFFT            384                     /* 15.625 Hz bins: two per tone */
#define BIN_HZ          15.625f
#define BIN0            13                      /* 203 Hz */
#define ROWS            64                      /* power of two, > 12 symbols of 4 rows */
#define RING6           16384u
#define HB_TAPS         63                      /* half band filter: only the odd taps count */
#define HB_PAIRS        16

#define DEC             12                      /* 6000 -> 500 Hz complex */
#define DEC_TAPS        48
#define SPB             16                      /* baseband samples per symbol */
#define BB_MARGIN       12
#define BB_N            (JTTY_FRAME_N * SPB + 2 * BB_MARGIN)

#define MAX_CAND        40
#ifndef COARSE_MIN
#define COARSE_MIN      0.42f                   /* share of the energy in the expected sync tones, noise = 0.25 */
#endif
#ifndef FINE_MIN
#define FINE_MIN        0.42f
#endif
#ifndef TRIES
#define TRIES           12
#endif

#define RX_SCALE        4.0f                    /* audio units to int16, as the FT8 receiver */
#ifndef JTTY_Q_MIN
#define JTTY_Q_MIN      0.36f                   /* share of the energy in the decoded tones, noise = 0.25 */
#endif

#define PULSE_Q         64
#define TX_SPS          1536u
#define TX_LEVEL        FTX_TX_LEVEL_DEFAULT
#define TX_LEAD         4800u                   /* 100 ms of silence while the radio changes to TX */
#define TX_RAMP         (TX_SPS / 8u)
#define TX_ABORT_N      240u

typedef struct {
    uint32_t start;                             /* 6 kHz sample of the first symbol */
    float    score;
    uint8_t  bin;
    uint8_t  forced;                            /* continuation of a message already on screen */
} cand_t;

typedef struct {
    uint32_t start;                             /* last frame decoded */
    float    hz;
    int8_t   line;                              /* index in lines[] */
    uint8_t  used;
} stream_t;

#define MAX_STREAMS     12

enum { TX_NONE = 0, TX_READY, TX_RUNNING, TX_RAMPDOWN };

typedef struct {
    uint32_t (*now_us)(void);
    int16_t* ring;
    volatile uint32_t wr;                       /* 6 kHz samples written */
    uint32_t base;                              /* oldest valid sample after a reset */
    float    hb[64];
    uint32_t hb_pos;
    float    hb_c[HB_PAIRS];

    uint32_t row;                               /* next FFT row (absolute) */
    uint32_t row0;                              /* first valid row */
    uint8_t  mag[ROWS][JTTY_BINS];
    uint8_t  spec[JTTY_BINS];
    float    spec_f[JTTY_BINS];
    uint32_t spec_seq;
    float    db2pow[256];
    monitor_t fft;
    float    fft_scratch[NFFT + 128];
    float    fft_tab[NFFT / 4 + 1];

    cand_t   cand[MAX_CAND];
    uint8_t  n_cand;
    float    dec_c[DEC_TAPS];
    float    bb[2 * BB_N];
    float    metric[2][JTTY_STATES];
    uint32_t decis[JTTY_DATA_N][JTTY_STATES / 32];
    uint8_t  reg_tone[2 * JTTY_STATES];

    stream_t stream[MAX_STREAMS];
    jtty_line_t line[JTTY_LINES];
    uint8_t  line_head, line_n;
    uint32_t line_id;
    jtty_stats_t st;

    volatile uint8_t tx_state;
    volatile uint8_t tx_abort;
    uint8_t  tones[JTTY_MAX_TONES + 2];
    float    pulse[3 * PULSE_Q + 2];
    uint32_t tx_nsym, tx_total, tx_k, tx_sym, tx_u, tx_phase, tx_lead, tx_left;
    uint16_t tx_hz;
} jtty_ctx_t;

static jtty_ctx_t* volatile s_j;

#if defined(__arm__)
_Static_assert(sizeof(jtty_ctx_t) + 8u <= 40960u, "JTTY does not fit in the shared 40 kB block");
#endif
uint32_t Jtty_Mem2Needed(void) { return (uint32_t)sizeof(jtty_ctx_t) + 8u; }
bool     Jtty_Running(void)    { return s_j != NULL; }

/* ---------------------------------------------------------------- set-up */

static float sinc_win(float x, float cut, float pos)    /* windowed sinc, pos -1..1 over the window */
{
    const float s = (fabsf(x) < 1e-6f) ? 2.0f * cut : sinf(2.0f * PI * cut * x) / (PI * x);
    return s * (0.54f + 0.46f * cosf(PI * pos));
}

static void set_pow_table(jtty_ctx_t* j)
{
    for (int i = 0; i < 256; i++) { j->db2pow[i] = powf(10.0f, 0.05f * (float)i - 12.0f); }
}

bool Jtty_Start(void* mem1, uint32_t bytes1, void* mem2, uint32_t bytes2, uint32_t (*now_us)(void))
{
    s_j = NULL;
    jtty_ctx_t* j = (jtty_ctx_t*)(((uintptr_t)mem2 + 7u) & ~(uintptr_t)7u);
    if (!mem1 || !mem2 || bytes1 < RING6 * 2u || bytes2 < Jtty_Mem2Needed()) { return false; }
    memset(j, 0, sizeof(*j));
    memset(mem1, 0, RING6 * 2u);
    j->ring = (int16_t*)mem1;
    j->now_us = now_us;
    /* 12 -> 6 kHz: taps at odd distances from the centre one, which is 0.5 */
    float sum = 0.0f;
    for (int i = 0; i < HB_PAIRS; i++) {
        const float d = (float)(2 * i + 1);
        j->hb_c[i] = sinc_win(d, 0.25f, d / 32.0f);
        sum += 2.0f * j->hb_c[i];
    }
    for (int i = 0; i < HB_PAIRS; i++) { j->hb_c[i] *= 0.5f / sum; }
    for (int i = 0; i < DEC_TAPS; i++) {
        const float d = (float)i - 0.5f * (DEC_TAPS - 1);
        j->dec_c[i] = sinc_win(d, 125.0f / FS6, d / (0.5f * DEC_TAPS));
    }
    sum = 0.0f;
    for (int i = 0; i < DEC_TAPS; i++) { sum += j->dec_c[i]; }
    for (int i = 0; i < DEC_TAPS; i++) { j->dec_c[i] /= sum; }
    set_pow_table(j);
    j->fft.nfft = NFFT;
    j->fft.fft_m = 128;
    j->fft.fft_p = 3;
    j->fft.costab = j->fft_tab;
    j->fft.scratch = j->fft_scratch;
    for (int i = 0; i <= NFFT / 4; i++) { j->fft_tab[i] = cosf(2.0f * PI * (float)i / NFFT); }
    arm_rfft_fast_init_f32(&j->fft.rfft, 128u);
    for (uint32_t r = 0; r < 2u * JTTY_STATES; r++) { j->reg_tone[r] = Jtty_RegTone(r); }
    for (int i = 0; i <= 3 * PULSE_Q; i++) {
        const float t = (float)i / PULSE_Q - 1.5f, k = 5.336446f * 2.0f;     /* pi sqrt(2 / ln 2) BT */
        j->pulse[i] = 0.5f * (erff(k * (t + 0.5f)) - erff(k * (t - 0.5f)));
    }
    s_j = j;
    return true;
}

void Jtty_Stop(void) { s_j = NULL; }

/* ---------------------------------------------------------------- audio interrupt */

void Jtty_IsrRx12k(const float* s, int n)
{
    jtty_ctx_t* j = s_j;
    if (!j) { return; }
    uint32_t p = j->hb_pos, wr = j->wr;
    for (int i = 0; i + 1 < n; i += 2) {
        j->hb[p++ & 63u] = s[i];
        j->hb[p++ & 63u] = s[i + 1];
        const uint32_t c = p - 1u - 31u;          /* centre of the 63 newest samples */
        float acc = 0.5f * j->hb[c & 63u];
        for (uint32_t k = 0; k < HB_PAIRS; k++) {
            const uint32_t d = 2u * k + 1u;
            acc += j->hb_c[k] * (j->hb[(c - d) & 63u] + j->hb[(c + d) & 63u]);
        }
        acc *= RX_SCALE;
        j->ring[wr++ & (RING6 - 1u)] = (int16_t)(acc > 32767.0f ? 32767.0f : acc < -32767.0f ? -32767.0f : acc);
    }
    j->hb_pos = p;
    j->wr = wr;
}

/* ---------------------------------------------------------------- spectrum and sync search */

static void add_cand(jtty_ctx_t* j, uint32_t start, int bin, float score, bool forced)
{
    int worst = -1;
    for (int i = 0; i < j->n_cand; i++) {
        cand_t* c = &j->cand[i];
        const int32_t dt = (int32_t)(start - c->start);
        const int df = bin - (int)c->bin;
        if (dt >= -2 * HOP && dt <= 2 * HOP && df >= -1 && df <= 1) {
            if (forced || (score > c->score && !c->forced)) {
                c->start = start; c->bin = (uint8_t)bin; c->score = score; c->forced = forced;
            }
            return;
        }
        if (worst < 0 || c->score < j->cand[worst].score) { worst = i; }
    }
    if (j->n_cand < MAX_CAND) { worst = j->n_cand++; }
    else if (j->cand[worst].score >= score) { return; }
    j->cand[worst] = (cand_t){ start, score, (uint8_t)bin, forced };
}

static void new_row(jtty_ctx_t* j)
{
    static const float inv_n = 2.0f / (float)NFFT;
    const uint32_t s0 = j->row * HOP;
    float* x = j->bb;                             /* free between frames: used as scratch */
    float* out = j->bb + NFFT;
    for (int i = 0; i < SPS; i++) { x[i] = (float)j->ring[(s0 + (uint32_t)i) & (RING6 - 1u)] * (inv_n / 32768.0f); }
    memset(x + SPS, 0, (NFFT - SPS) * sizeof(float));
    monitor_dft_bins(&j->fft, x, BIN0, BIN0 + JTTY_BINS, out);
    uint8_t* m = j->mag[j->row & (ROWS - 1u)];
    for (int i = 0; i < JTTY_BINS; i++) {
        const float p = out[2 * i] * out[2 * i] + out[2 * i + 1] * out[2 * i + 1];
        const float q = 20.0f * log10f(1e-12f + p) + 240.0f;
        m[i] = (uint8_t)(q < 0.0f ? 0.0f : q > 255.0f ? 255.0f : q);
        j->spec_f[i] += 0.04f * ((float)m[i] - j->spec_f[i]);
    }
    if ((j->row & 15u) == 0u) {
        for (int i = 0; i < JTTY_BINS; i++) { j->spec[i] = (uint8_t)j->spec_f[i]; }
        j->spec_seq++;
    }
    const uint32_t first = j->row - 4u * (JTTY_SYNC_N - 1);
    j->row++;
    if ((int32_t)(first - j->row0) < 0) { return; }
    const float* pw = j->db2pow;
    for (int b = 0; b < JTTY_BINS - 6; b++) {
        float sc = 0.0f;
        for (int k = 0; k < JTTY_SYNC_N; k++) {
            const uint8_t* r = j->mag[(first + 4u * (uint32_t)k) & (ROWS - 1u)] + b;
            sc += pw[r[2 * jtty_sync[k]]] / (pw[r[0]] + pw[r[2]] + pw[r[4]] + pw[r[6]]);
            if (k == 5 && sc < 6.0f * 0.30f) { break; }       /* most of the band ends here */
        }
        sc *= 1.0f / JTTY_SYNC_N;
        if (sc >= COARSE_MIN) { add_cand(j, first * HOP, b, sc, false); }
    }
}

/* ---------------------------------------------------------------- one frame */

/* mixes the frame to baseband: 0 Hz = centre of the four tones, 500 complex samples/s */
static void to_baseband(jtty_ctx_t* j, uint32_t start, float f_centre)
{
    const uint32_t s0 = start - BB_MARGIN * DEC - (DEC_TAPS - DEC) / 2;
    const uint32_t inc = (uint32_t)(f_centre * (4294967296.0f / FS6));
    for (int i = 0; i < BB_N; i++) {
        float re = 0.0f, im = 0.0f;
        const uint32_t a = s0 + (uint32_t)(i * DEC);
        uint32_t ph = (uint32_t)(i * DEC) * inc;
        for (int k = 0; k < DEC_TAPS; k++) {
            const float v = (float)j->ring[(a + (uint32_t)k) & (RING6 - 1u)] * j->dec_c[k];
            const uint32_t q = ph >> 22;
            re += v * ftx_sin_tab[(q + 256u) & 1023u];
            im -= v * ftx_sin_tab[q];
            ph += inc;
        }
        j->bb[2 * i] = re;
        j->bb[2 * i + 1] = im;
    }
}

typedef struct { float c[4][SPB], s[4][SPB]; } tone_tab_t;

static void set_tones(tone_tab_t* t, float df)
{
    for (int k = 0; k < 4; k++) {
        const float w = 2.0f * PI * ((((float)k - 1.5f) * 31.25f + df) / 500.0f);
        for (int i = 0; i < SPB; i++) {
            t->c[k][i] = cosf(w * (float)i);
            t->s[k][i] = sinf(w * (float)i);
        }
    }
}

static void sym_power(const jtty_ctx_t* j, const tone_tab_t* t, int sym, int dt, float p[4])
{
    const float* x = j->bb + 2 * (BB_MARGIN + dt + sym * SPB);
    for (int k = 0; k < 4; k++) {
        float re = 0.0f, im = 0.0f;
        for (int i = 0; i < SPB; i++) {
            re += x[2 * i] * t->c[k][i] + x[2 * i + 1] * t->s[k][i];
            im += x[2 * i + 1] * t->c[k][i] - x[2 * i] * t->s[k][i];
        }
        p[k] = re * re + im * im;
    }
}

static float sync_score(const jtty_ctx_t* j, const tone_tab_t* t, int dt)
{
    float good = 0.0f, p[4];
    for (int k = 0; k < JTTY_SYNC_N; k++) {
        sym_power(j, t, k, dt, p);
        good += p[jtty_sync[k]] / (p[0] + p[1] + p[2] + p[3] + 1e-9f);
    }
    return good * (1.0f / JTTY_SYNC_N);
}

/* ln I0(x), the reward of a tone of amplitude x under noise */
static float ln_i0(float x)
{
    if (x < 3.75f) {
        const float t = x * x * (1.0f / 14.0625f);
        return logf(1.0f + t * (3.5156229f + t * (3.0899424f + t * (1.2067492f + t * (0.2659732f + t * 0.0360768f)))));
    }
    return x - 0.5f * logf(6.2831853f * x) + 0.125f / x;
}

/* two laps of the trellis; candidates are the end states whose path closes on itself. true = info is good */
static bool viterbi(jtty_ctx_t* j, float L[JTTY_DATA_N][4], uint64_t* info, uint32_t* word, bool* eom)
{
    float *a = j->metric[0], *b = j->metric[1];
    memset(a, 0, sizeof(j->metric[0]));
    for (int lap = 0; lap < 2; lap++) {
        for (int k = 0; k < JTTY_DATA_N; k++) {
            const float* l = L[k];
            const uint8_t* rt = j->reg_tone;
            for (uint32_t w = 0; w < JTTY_STATES / 32; w++) {
                uint32_t bits = 0u;
                for (uint32_t i = 0; i < 32u; i++) {
                    const uint32_t ns = w * 32u + i, p0 = ns >> 1;     /* the register is the state plus a new bit */
                    const float m0 = a[p0] + l[rt[ns]], m1 = a[p0 + 256u] + l[rt[ns + 512u]];
                    if (m1 > m0) { bits |= 1u << i; b[ns] = m1; } else { b[ns] = m0; }
                }
                j->decis[k][w] = bits;
            }
            float* t = a; a = b; b = t;
        }
    }
    for (int tries = 0; tries < TRIES; tries++) {
        uint32_t best = 0u;
        for (uint32_t s = 1u; s < JTTY_STATES; s++) { if (a[s] > a[best]) { best = s; } }
        a[best] = -1e30f;
        uint64_t v = 0u;
        uint32_t s = best;
        for (int k = JTTY_DATA_N - 1; k >= 0; k--) {
            v |= (uint64_t)(s & 1u) << (JTTY_DATA_N - 1 - k);
            s = (s >> 1) | (((j->decis[k][s >> 5] >> (s & 31u)) & 1u) << 8);
        }
        if (s == best && Jtty_InfoToWord(v, word, eom)) { *info = v; return true; }
    }
    return false;
}

static float noise_power(const jtty_ctx_t* j, int bin)         /* lower quartile around the signal, as a mean */
{
    uint16_t h[256];
    memset(h, 0, sizeof(h));
    const int lo = (bin < 32) ? 0 : bin - 32, hi = (bin + 38 > JTTY_BINS) ? JTTY_BINS : bin + 38;
    for (uint32_t r = 0; r < ROWS; r += 4u) { for (int i = lo; i < hi; i++) { h[j->mag[r][i]]++; } }
    uint32_t acc = 0u;
    int q = 0;
    while (q < 255 && (acc += h[q]) < (uint32_t)(hi - lo) * (ROWS / 4) / 4u) { q++; }
    return j->db2pow[q] * 3.4761f;
}

static jtty_line_t* new_line(jtty_ctx_t* j, uint32_t utc_s)
{
    const uint8_t i = j->line_head;
    j->line_head = (uint8_t)((i + 1u) % JTTY_LINES);
    if (j->line_n < JTTY_LINES) { j->line_n++; }
    for (int k = 0; k < MAX_STREAMS; k++) { if (j->stream[k].line == (int8_t)i) { j->stream[k].used = 0u; } }
    memset(&j->line[i], 0, sizeof(j->line[i]));
    j->line[i].id = ++j->line_id;
    j->line[i].utc_s = utc_s;
    return &j->line[i];
}

static void append(jtty_line_t* l, const char* t, bool space)
{
    const size_t n = strlen(l->text);
    if (n < JTTY_MAX_CHARS) { snprintf(l->text + n, sizeof(l->text) - n, "%s%s", t, space ? " " : ""); }
}

/* a decoded frame joins the message it continues, or starts a new line */
static bool deliver(jtty_ctx_t* j, uint32_t start, float hz, int snr, uint32_t word, bool eom, uint32_t utc_s)
{
    stream_t* st = NULL;
    int gap = 0;
    for (int i = 0; i < MAX_STREAMS; i++) {
        stream_t* s = &j->stream[i];
        const int32_t dt = (int32_t)(start - s->start);
        if (!s->used || fabsf(hz - s->hz) > 16.0f) { continue; }
        if (dt > -300 && dt < 300 && fabsf(hz - s->hz) < 12.0f) { return false; }          /* the same frame again */
        for (int n = 1; n <= 3; n++) {
            const int32_t e = dt - n * FRAME6;
            if (e > -600 && e < 600 && j->line[s->line].open && fabsf(hz - s->hz) < 10.0f + 3.0f * (float)(n - 1)) {
                st = s;
                gap = n - 1;
            }
        }
    }
    jtty_line_t* l;
    if (st) {
        l = &j->line[st->line];
        if (gap) { append(l, "... ", false); }
    } else {
        l = new_line(j, utc_s);
        l->snr = -127;
        l->hz = (uint16_t)(hz + 0.5f);
        st = &j->stream[0];
        for (int i = 0; i < MAX_STREAMS; i++) {
            if (!j->stream[i].used) { st = &j->stream[i]; break; }
            if ((int32_t)(j->stream[i].start - st->start) < 0) { st = &j->stream[i]; }
        }
        st->line = (int8_t)(l - j->line);
        st->used = 1u;
    }
    char t[24];
    bool t5;
    Jtty_RenderWord(word, t, &t5);
    append(l, t, !t5);
    if (snr > l->snr) { l->snr = (int8_t)snr; }
    l->open = !eom;
    st->start = start;
    st->hz = hz;
    if (!eom) {
        const int b = (int)(hz / BIN_HZ + 0.5f) - BIN0;
        if (b >= 0 && b < JTTY_BINS - 6) { add_cand(j, start + FRAME6, b, 1.0f, true); }
    }
    return true;
}

static bool try_frame(jtty_ctx_t* j, const cand_t* c, uint32_t utc_s)
{
    const float f0 = (float)(BIN0 + c->bin) * BIN_HZ;
    tone_tab_t tt;
    to_baseband(j, c->start, f0 + 1.5f * 31.25f);

    /* time, then frequency, then time again, on the 13 known symbols */
    float best = 0.0f, df = 0.0f;
    int dt = 0;
    set_tones(&tt, 0.0f);
    for (int d = -6; d <= 6; d++) {
        const float s = sync_score(j, &tt, d);
        if (s > best) { best = s; dt = d; }
    }
    for (float step = 4.0f; step >= 1.0f; step *= 0.5f) {
        const float mid = df;
        for (int k = -2; k <= 2; k++) {
            if (k == 0) { continue; }
            set_tones(&tt, mid + step * (float)k);
            const float s = sync_score(j, &tt, dt);
            if (s > best) { best = s; df = mid + step * (float)k; }
        }
    }
    set_tones(&tt, df);
    const int mid = dt;
    for (int d = mid - 2; d <= mid + 2; d++) {
        const float s = (d < -BB_MARGIN || d > BB_MARGIN) ? 0.0f : sync_score(j, &tt, d);
        if (s > best) { best = s; dt = d; }
    }
    if (best < (c->forced ? 0.30f : FINE_MIN)) { return false; }
    j->st.tried++;

    float P[JTTY_DATA_N][4], good = 0.0f, bad = 0.0f, p[4];
    for (int k = 0; k < JTTY_SYNC_N; k++) {
        sym_power(j, &tt, k, dt, p);
        good += p[jtty_sync[k]];
        bad += p[0] + p[1] + p[2] + p[3] - p[jtty_sync[k]];
    }
    const float n0 = bad * (1.0f / (3 * JTTY_SYNC_N)) + 1e-9f;
    float es = good * (1.0f / JTTY_SYNC_N) - n0;
    if (es < n0) { es = n0; }
    if (es > 40.0f * n0) { es = 40.0f * n0; }
    float L[JTTY_DATA_N][4];
    const float g = 2.0f * sqrtf(es) / n0;
    for (int k = 0; k < JTTY_DATA_N; k++) {
        sym_power(j, &tt, JTTY_SYNC_N + k, dt, P[k]);
        for (int t = 0; t < 4; t++) { L[k][t] = ln_i0(g * sqrtf(P[k][t])); }
    }
    uint64_t info;
    uint32_t word;
    bool eom;
    if (!viterbi(j, L, &info, &word, &eom)) { return false; }

    /* the CRC lets one wrong frame in 4096 through: the decoded tones must also be the strong ones */
    uint8_t tones[JTTY_DATA_N];
    float q = 0.0f, sig = 0.0f;
    Jtty_InfoToTones(info, tones);
    for (int k = 0; k < JTTY_DATA_N; k++) {
        q += P[k][tones[k]] / (P[k][0] + P[k][1] + P[k][2] + P[k][3] + 1e-9f);
        sig += P[k][tones[k]];
    }
    q *= 1.0f / JTTY_DATA_N;
#ifdef JTTY_DEBUG
    printf("  cand %lu bin %d coarse %.2f fine %.2f q %.3f word %08lx\n", (unsigned long)c->start, c->bin, c->score, best, q, (unsigned long)word);
#endif
    if (q < JTTY_Q_MIN) { return false; }
    /* baseband power to the units of the FFT rows: both are 192-sample sums, the FFT scaled by 2/384/32768 */
    const float k_bb = (float)DEC * (2.0f / NFFT) / 32768.0f;
    const float ratio = sig * (1.0f / JTTY_DATA_N) * k_bb * k_bb / noise_power(j, c->bin) - 1.0f;
    float snr = 10.0f * log10f(ratio < 0.01f ? 0.01f : ratio) - 18.6f;     /* 80 bins of 31.25 Hz in 2500, trimmed with synthetic signals */
    snr = snr < -25.0f ? -25.0f : snr > 49.0f ? 49.0f : snr;
    j->st.frames++;
    return deliver(j, c->start + (uint32_t)(dt * DEC), f0 + df, (int)floorf(snr + 0.5f), word, eom, utc_s);
}

bool Jtty_Step(uint32_t utc_s)
{
    jtty_ctx_t* j = s_j;
    if (!j || j->tx_state >= TX_RUNNING) { return false; }
    const uint32_t t0 = j->now_us ? j->now_us() : 0u;
    bool changed = false;
    /* FFT rows first: they are cheap and must keep up */
    if ((int32_t)(j->wr - j->row * HOP) > (int32_t)(RING6 - 1024u)) {      /* the main loop was away: start again */
        Jtty_RxReset();
        j->st.dropped++;
    }
    int rows = 0;
    while (rows < 8 && (int32_t)(j->wr - (j->row * HOP + SPS)) >= 0) { new_row(j); rows++; }

    int pick = -1;
    if (rows < 8) {
        for (int i = 0; i < j->n_cand; i++) {
            const cand_t* c = &j->cand[i];
            const int32_t ready = (int32_t)(j->wr - (c->start + FRAME6 + (BB_MARGIN + 2) * DEC + DEC_TAPS));
            const int32_t left = (int32_t)(c->start + RING6 - 512u - BB_MARGIN * DEC - j->wr);
            if (ready < 0) { continue; }
            if (left < 0 || (int32_t)(c->start - BB_MARGIN * DEC - DEC_TAPS - j->base) < 0) {
                if (left < 0) { j->st.dropped++; }
                j->cand[i--] = j->cand[--j->n_cand];
                pick = -1;                                                  /* indexes moved: choose again next time */
                break;
            }
            if (pick < 0 || c->score > j->cand[pick].score) { pick = i; }
        }
    }
    if (pick >= 0) {
        const cand_t c = j->cand[pick];
        j->cand[pick] = j->cand[--j->n_cand];
        changed = try_frame(j, &c, utc_s);
        if (!changed && c.forced) {
            /* a missing frame: look for the next one, up to three */
            for (int i = 0; i < MAX_STREAMS; i++) {
                const stream_t* s = &j->stream[i];
                const int32_t dt = (int32_t)(c.start - s->start);
                if (s->used && j->line[s->line].open && dt > 600 && dt < 2 * FRAME6 + 600 &&
                    fabsf(s->hz - (float)(BIN0 + c.bin) * BIN_HZ) < 12.0f) {
                    add_cand(j, c.start + FRAME6, c.bin, 1.0f, true);
                    break;
                }
            }
        }
    }
    /* messages whose continuation never came */
    for (int i = 0; i < MAX_STREAMS; i++) {
        stream_t* s = &j->stream[i];
        if (s->used && (int32_t)(j->wr - s->start) > 5 * FRAME6 + 6000) {
            if (j->line[s->line].open) { j->line[s->line].open = 0u; changed = true; }
            s->used = 0u;
        }
    }
    if (j->now_us) {
        const uint32_t us = j->now_us() - t0;
        j->st.busy_us += us;
        if (us > j->st.max_us) { j->st.max_us = us; }
    }
    return changed;
}

void Jtty_RxReset(void)
{
    jtty_ctx_t* j = s_j;
    if (!j) { return; }
    j->base = j->wr;
    j->row = (j->wr + HOP - 1u) / HOP;
    j->row0 = j->row;
    j->n_cand = 0u;
    for (int i = 0; i < MAX_STREAMS; i++) {
        if (j->stream[i].used) { j->line[j->stream[i].line].open = 0u; }
        j->stream[i].used = 0u;
    }
}

int Jtty_LineCount(void) { return s_j ? s_j->line_n : 0; }

const jtty_line_t* Jtty_Line(int i)
{
    jtty_ctx_t* j = s_j;
    if (!j || i < 0 || i >= j->line_n) { return NULL; }
    return &j->line[(j->line_head + JTTY_LINES - j->line_n + i) % JTTY_LINES];
}

void Jtty_AddLine(const char* text, uint16_t hz, uint32_t utc_s)
{
    if (!s_j) { return; }
    jtty_line_t* l = new_line(s_j, utc_s);
    snprintf(l->text, sizeof(l->text), "%s", text);
    l->hz = hz;
    l->snr = -128;
}

void Jtty_ClearLines(void)
{
    jtty_ctx_t* j = s_j;
    if (!j) { return; }
    for (int i = 0; i < MAX_STREAMS; i++) { j->stream[i].used = 0u; }
    j->line_n = j->line_head = 0u;
}

const uint8_t* Jtty_Spectrum(uint32_t* seq)
{
    if (seq) { *seq = s_j ? s_j->spec_seq : 0u; }
    return s_j ? s_j->spec : NULL;
}

void Jtty_GetStats(jtty_stats_t* st)
{
    if (s_j) { *st = s_j->st; } else { memset(st, 0, sizeof(*st)); }
}

/* ---------------------------------------------------------------- transmitter */

bool Jtty_TxPrepare(const char* text, jtty_profile_t prof, uint16_t hz)
{
    jtty_ctx_t* j = s_j;
    if (!j || j->tx_state >= TX_RUNNING) { return false; }
    uint32_t w[JTTY_MAX_FRAMES];
    const int n = Jtty_Pack(text, prof, w, NULL);
    j->tx_state = TX_NONE;
    if (n <= 0) { return false; }
    const int ns = Jtty_WordsToTones(w, n, true, j->tones + 1);
    j->tones[0] = j->tones[1];                    /* the shape needs a neighbour at both ends */
    j->tones[ns + 1] = j->tones[ns];
    j->tx_nsym = (uint32_t)ns;
    j->tx_total = (uint32_t)ns * TX_SPS;
    j->tx_hz = hz < JTTY_F_MIN_HZ ? JTTY_F_MIN_HZ : hz > JTTY_F_MAX_HZ - 125 ? JTTY_F_MAX_HZ - 125 : hz;
    j->tx_state = TX_READY;
    return true;
}

uint32_t Jtty_TxMs(void) { return s_j ? s_j->tx_total / 48u : 0u; }

bool Jtty_TxStart(void)
{
    jtty_ctx_t* j = s_j;
    if (!j || j->tx_state != TX_READY) { return false; }
    j->tx_k = j->tx_sym = j->tx_u = j->tx_phase = 0u;
    j->tx_lead = TX_LEAD;
    j->tx_abort = 0u;
    j->tx_state = TX_RUNNING;
    return true;
}

bool Jtty_TxActive(void) { return s_j && s_j->tx_state >= TX_RUNNING; }

void Jtty_TxAbort(void)
{
    jtty_ctx_t* j = s_j;
    if (!j) { return; }
    if (j->tx_state == TX_READY) { j->tx_state = TX_NONE; }
    else if (j->tx_state == TX_RUNNING) { j->tx_abort = 1u; }
}

void Jtty_TxKill(void) { if (s_j) { s_j->tx_state = TX_NONE; s_j->tx_abort = 0u; } }

static float ramp(uint32_t pos, uint32_t len)      /* sin^2 from 0 to 1 */
{
    if (pos >= len) { return 1.0f; }
    const float s = ftx_sin_tab[(pos * 256u) / len];
    return s * s;
}

int16_t Jtty_IsrTxSample48k(void)
{
    jtty_ctx_t* j = s_j;
    if (!j || j->tx_state < TX_RUNNING) { return 0; }
    if (j->tx_abort && j->tx_state == TX_RUNNING) {
        j->tx_abort = 0u;
        if (j->tx_lead) { j->tx_state = TX_NONE; return 0; }
        j->tx_left = TX_ABORT_N;
        j->tx_state = TX_RAMPDOWN;
    }
    if (j->tx_lead) { j->tx_lead--; return 0; }
    if (j->tx_k >= j->tx_total) { j->tx_state = TX_NONE; return 0; }

    const float x = (float)j->tx_u * ((float)PULSE_Q / (float)TX_SPS);
    const uint32_t q = (uint32_t)x;
    const float fr = x - (float)q;
    const float* pl = j->pulse + q;
    const uint8_t* t = j->tones + j->tx_sym;
    const float dev = (float)t[0] * (pl[2 * PULSE_Q] + fr * (pl[2 * PULSE_Q + 1] - pl[2 * PULSE_Q]))
                    + (float)t[1] * (pl[PULSE_Q] + fr * (pl[PULSE_Q + 1] - pl[PULSE_Q]))
                    + (float)t[2] * (pl[0] + fr * (pl[1] - pl[0]));
    const uint32_t s = j->tx_phase >> 22;
    const float sf = (float)(j->tx_phase & 0x3FFFFFu) * (1.0f / 4194304.0f);
    float v = ftx_sin_tab[s] + sf * (ftx_sin_tab[s + 1u] - ftx_sin_tab[s]);
    j->tx_phase += (uint32_t)(((float)j->tx_hz + 31.25f * dev) * (4294967296.0f / 48000.0f));

    v *= ramp(j->tx_k, TX_RAMP) * ramp(j->tx_total - 1u - j->tx_k, TX_RAMP);
    if (j->tx_state == TX_RAMPDOWN) {
        v *= ramp(j->tx_left, TX_ABORT_N);
        if (j->tx_left-- == 0u) { j->tx_state = TX_NONE; return 0; }
    }
    j->tx_k++;
    if (++j->tx_u >= TX_SPS) { j->tx_u = 0u; j->tx_sym++; }
    return (int16_t)(v * (float)TX_LEVEL);
}
