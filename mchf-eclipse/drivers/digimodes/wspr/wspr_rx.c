/* EA2OY fork - WSPR-2 receiver. GPLv3.
 * Method of wsprd (K9AN / K1JT, WSJT-X, GPLv3) as rewritten for LINCE 7300: average spectrum -> candidates ->
 * coarse sync on a spectrogram -> fine coherent search of time, frequency and drift -> Fano decoder (K = 32, r = 1/2).
 *
 * What changes here is the memory. The F407 has 40 kB + 32 kB to spare, the original stores 2 x 179 kB:
 *  - 250 complex samples per second (+-104 Hz around 1500 Hz) instead of 375: a symbol is 170.67 samples, and the
 *    tones are exactly 3 bins of a 512-point FFT apart;
 *  - 8 bits a sample, with a common exponent for every 64 (0.26 s): 113.7 s are 57 kB;
 *  - no stored spectrogram: each candidate computes its own 22 bins again.
 * One slot only: it is decoded after its end, and the next one starts to be stored when that finishes. */
#include "wspr_rx.h"
#include <math.h>
#include <string.h>
#include "arm_math.h"
#include "arm_const_structs.h"

#define NS      28416          /* 113.664 s at 250 Hz */
#define NA      20480          /* of them in block a */
#define BLK     64             /* samples with the same exponent */
#define NBLK    (NS / BLK)
#define NF      512            /* 0.488 Hz a bin */
#define WIN     342            /* two symbols */
#define BINS    420            /* +-102.5 Hz */
#define HALF    (BINS / 2)
#define SYM     162
#define ROWS    330            /* half symbols */
#define NB      22             /* bins of a candidate: -10 .. +11 */
#define B0      10
#define CAND    40
#define T1      32
#define T2      120
#define MAXCYC  (81u * 8000u)
#define DELTA   60
#define R0_MIN  (-7)
#define R0_MAX  17

typedef struct { float f, snr, sync, drift; int32_t lag; } Cand;
typedef struct { uint32_t enc; int32_t gamma; int16_t m[4], tm[2]; uint32_t i; } Node;

typedef struct {
    int8_t   iq[NS - NA][2];
    int8_t   ex[NBLK];
    /* front end (ISR) */
    float    z1[2 * T1][2], z2[T2][2], acc[BLK][2], h1[T1], h2[T2 / 2];
    uint32_t p1, p2, k1, k2, mix;
    /* decoder */
    union {
        float fft[2 * NF];
        struct { Node node[82]; float soft[SYM]; } f;
    } u;
    union {
        struct { float sp[BINS], sm[BINS], srt[BINS]; } s;
        uint8_t amp[ROWS][NB];
    } v;
    Cand     c[CAND];
    float    noise, rms;
    uint32_t nc, k, row, nac;
    uint8_t  stage, pass, var, bits, try_;
    int8_t   df, j;
    Cand     base;
    Node*    n;
    int32_t  t;
    uint32_t cyc;
    struct { char call[14]; char grid[8]; } seen[24];
} Rx;

enum { S_AVG = 0, S_PICK, S_CAND, S_ROWS, S_COARSE, S_FINE, S_BITS, S_FANO, S_END };

static Rx* volatile s_w;
static int8_t (*s_a)[2];
static volatile uint32_t s_n;          /* samples stored */
static volatile uint8_t  s_state;

static const uint8_t sync_bits[SYM] = {
    1,1,0,0,0,0,0,0,1,0,0,0,1,1,1,0,0,0,1,0,0,1,0,1,1,1,1,0,0,0,0,0,0,0,1,0,0,1,0,1,0,0,0,0,0,0,1,0,1,1,0,0,1,1,
    0,1,0,0,0,1,1,0,1,0,0,0,0,1,1,0,1,0,1,0,1,0,1,0,0,1,0,0,1,0,1,1,0,0,0,1,1,0,1,0,1,0,0,0,1,0,0,0,0,0,1,0,0,1,
    0,0,1,1,1,0,1,1,0,0,1,1,0,1,0,0,0,1,1,1,0,0,0,0,0,1,0,1,0,0,1,1,0,0,0,0,0,0,0,1,1,0,1,0,1,1,0,0,0,1,1,0,0,0 };

/* start of symbol s, or of half symbol h */
static inline int32_t sym_at(int32_t s)  { return (s * 512 + 1) / 3; }
static inline int32_t half_at(int32_t h) { return (h * 256 + 1) / 3; }

static void lowpass(float* h, uint32_t taps, float fc_fs, uint32_t keep)
{
    float sum = 0.0f;
    for (uint32_t k = 0; k < taps; k++) {
        const float x = (float)k - (float)(taps - 1u) / 2.0f;
        const float v = sinf(6.2831853f * fc_fs * x) / x * (0.54f + 0.46f * cosf(6.2831853f * x / (float)taps));
        sum += v;
        if (k < keep) { h[k] = v; }
    }
    for (uint32_t k = 0; k < keep; k++) { h[k] /= sum; }
}

bool WsprRx_Init(void* a, uint32_t a_bytes, void* b, uint32_t b_bytes)
{
    s_w = NULL;
    s_state = WSPR_RX_IDLE;
    if (!a || !b || a_bytes < (uint32_t)NA * 2u || b_bytes < (uint32_t)sizeof(Rx)) { return false; }
    Rx* w = (Rx*)b;
    memset(w, 0, sizeof *w);
    lowpass(w->h1, T1, 300.0f / 12000.0f, T1);
    lowpass(w->h2, T2, 125.0f / 1500.0f, T2 / 2);        /* symmetric: half of it */
    s_a = (int8_t (*)[2])a;
    s_n = 0u;
    s_w = w;
    return true;
}

uint32_t WsprRx_Bytes(void) { return (uint32_t)sizeof(Rx); }
void WsprRx_Stop(void) { s_state = WSPR_RX_IDLE; s_n = 0u; }

void WsprRx_Close(void)
{
    s_state = WSPR_RX_IDLE;
    s_w = NULL;
}

void WsprRx_Begin(uint32_t late_ms)
{
    Rx* w = s_w;
    if (!w) { return; }
    s_state = WSPR_RX_IDLE;              /* the ISR stops storing */
    uint32_t n = (late_ms / 4u + BLK / 2u) / BLK * BLK;
    if (n >= (uint32_t)NS) { return; }
    memset(s_a, 0, (n < (uint32_t)NA ? n : (uint32_t)NA) * 2u);
    if (n > (uint32_t)NA) { memset(w->iq, 0, (n - (uint32_t)NA) * 2u); }
    memset(w->ex, 0, sizeof w->ex);
    w->nac = 0u;
    s_n = n;
    s_state = WSPR_RX_LISTENING;
}

/* 64 samples to 8 bits, with the exponent that fits the largest */
static void store_block(Rx* w, uint32_t n)
{
    float top = 1e-9f;
    for (uint32_t i = 0; i < BLK; i++) {
        const float a = fabsf(w->acc[i][0]), b = fabsf(w->acc[i][1]);
        if (a > top) { top = a; }
        if (b > top) { top = b; }
    }
    int e;
    (void)frexpf(top * (1.0f / 126.5f), &e);
    if (e < -100) { e = -100; }
    if (e > 100) { e = 100; }
    const float g = ldexpf(1.0f, -e);
    int8_t (*d)[2] = n < (uint32_t)NA ? s_a + n : w->iq + (n - (uint32_t)NA);
    for (uint32_t i = 0; i < BLK; i++) {
        const float a = w->acc[i][0] * g, b = w->acc[i][1] * g;
        d[i][0] = (int8_t)(a < 0.0f ? a - 0.5f : a + 0.5f);
        d[i][1] = (int8_t)(b < 0.0f ? b - 0.5f : b + 0.5f);
    }
    w->ex[n / BLK] = (int8_t)e;
}

void WsprRx_IsrRx12k(const float* x, int n)
{
    static const float ct[8] = { 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f, 0.0f, 0.70710678f };
    Rx* w = s_w;
    if (!w || s_state != WSPR_RX_LISTENING) { return; }
    for (int i = 0; i < n; i++) {
        const float re = x[i] * ct[w->mix], im = x[i] * ct[(w->mix + 2u) & 7u];      /* e^-jwt, 1500 Hz = fs / 8 */
        w->mix = (w->mix + 1u) & 7u;
        w->z1[w->p1][0] = w->z1[w->p1 + T1][0] = re;
        w->z1[w->p1][1] = w->z1[w->p1 + T1][1] = im;
        w->p1 = (w->p1 + 1u) & (T1 - 1u);
        if (++w->k1 < 8u) { continue; }
        w->k1 = 0u;
        float a = 0.0f, b = 0.0f;
        for (uint32_t k = 0; k < T1; k++) {
            a += w->h1[k] * w->z1[w->p1 + k][0];
            b += w->h1[k] * w->z1[w->p1 + k][1];
        }
        w->z2[w->p2][0] = a;
        w->z2[w->p2][1] = b;
        w->p2 = w->p2 + 1u == T2 ? 0u : w->p2 + 1u;
        if (++w->k2 < 6u) { continue; }
        w->k2 = 0u;
        a = b = 0.0f;
        uint32_t lo = w->p2, hi = w->p2;
        for (uint32_t k = 0; k < T2 / 2; k++) {
            hi = hi == 0u ? T2 - 1u : hi - 1u;
            a += w->h2[k] * (w->z2[lo][0] + w->z2[hi][0]);
            b += w->h2[k] * (w->z2[lo][1] + w->z2[hi][1]);
            lo = lo + 1u == T2 ? 0u : lo + 1u;
        }
        w->acc[w->nac][0] = a;
        w->acc[w->nac][1] = b;
        if (++w->nac < BLK) { continue; }
        w->nac = 0u;
        store_block(w, s_n);
        s_n += BLK;
        if (s_n >= (uint32_t)NS) { s_state = WSPR_RX_FULL; return; }
    }
}

WsprRxState WsprRx_State(void) { return (WsprRxState)s_state; }

uint8_t WsprRx_ProgressPct(void)
{
    const Rx* w = s_w;
    if (!w) { return 0u; }
    if (s_state != WSPR_RX_DECODING) { return (uint8_t)(s_n * 100u / (uint32_t)NS); }
    return w->stage <= S_PICK ? 0u : (uint8_t)(w->k * 100u / (w->nc ? w->nc : 1u));
}

/* one FFT of two symbols from sample a, with a sine window; result in u.fft */
static void spectrum(Rx* w, int32_t a)
{
    float* z = w->u.fft;
    const float cr = 0.99995781f, sr = 0.00918574f;        /* pi / WIN */
    float co = 0.99998945f, si = 0.00459292f;
    memset(z, 0, sizeof w->u.fft);
    for (int32_t k = 0; k < WIN; ) {
        const int32_t i = a + k;
        const int32_t left = BLK - (i & (BLK - 1)), n = left < WIN - k ? left : WIN - k;
        const bool in = i >= 0 && i < NS;
        const int8_t* q = !in ? NULL : i < NA ? s_a[i] : w->iq[i - NA];
        const float g = in ? ldexpf(1.0f, w->ex[i / BLK]) : 0.0f;
        for (int32_t e = k + n; k < e; k++) {
            if (in) { z[2 * k] = (float)*q++ * g * si; z[2 * k + 1] = (float)*q++ * g * si; }
            const float o = co * cr - si * sr;
            si = si * cr + co * sr;
            co = o;
        }
    }
    arm_cfft_f32(&arm_cfft_sR_f32_len512, z, 0, 1);
}

static inline float bin_pow(const Rx* w, int32_t b)      /* b: 0 .. BINS-1 */
{
    const float* z = w->u.fft + 2 * ((b - HALF + NF) & (NF - 1));
    return z[0] * z[0] + z[1] * z[1];
}

/* candidates of the average spectrum, the strongest first; the noise is its 30th percentile */
static void pick(Rx* w)
{
    float *sp = w->v.s.sp, *sm = w->v.s.sm, *srt = w->v.s.srt;
    for (int32_t b = 0; b < BINS; b++) {
        float s = 0.0f;
        for (int32_t k = -5; k <= 5; k++) {
            const int32_t j = b + k;
            s += sp[j < 0 ? 0 : j >= BINS ? BINS - 1 : j];
        }
        sm[b] = s;
        int32_t j = b;
        for (; j && srt[j - 1] > s; j--) { srt[j] = srt[j - 1]; }
        srt[j] = s;
    }
    w->noise = srt[BINS * 3 / 10] + 1e-20f;
    w->nc = 0u;
    for (int32_t b = B0; b + NB - B0 < BINS; b++) {
        const float v = sm[b];
        if (v < sm[b - 1] || v <= sm[b + 1] || v < 1.05f * w->noise) { continue; }
        uint32_t at = w->nc;
        while (at && w->c[at - 1u].snr < v) { at--; }
        if (at >= CAND) { continue; }
        if (w->nc < CAND) { w->nc++; }
        memmove(w->c + at + 1, w->c + at, (w->nc - 1u - at) * sizeof(Cand));
        w->c[at].snr = v;
        w->c[at].f = (float)b;
    }
}

/* coarse sync for one frequency: time (half symbols) and drift (+-4 Hz) */
static void coarse(Rx* w, Cand* c, int32_t df)
{
    for (int32_t dr = -4; dr <= 4; dr++) {
        int8_t at[SYM];
        for (int32_t s = 0; s < SYM; s++) {
            const float d = (float)dr * 0.5f * ((float)s - 81.0f) / 81.0f / 0.48828125f;
            at[s] = (int8_t)(B0 + df + (int32_t)(d < 0.0f ? d - 0.5f : d + 0.5f));
        }
        for (int32_t r0 = R0_MIN; r0 <= R0_MAX; r0++) {
            int32_t ss = 0, tot = 1;
            for (int32_t s = r0 < 0 ? (1 - r0) / 2 : 0; s < SYM; s++) {
                const int32_t r = r0 + 2 * s;
                if (r >= ROWS) { break; }
                const uint8_t* a = &w->v.amp[r][at[s]];
                const int32_t p = a[-1] + a[5], q = a[-4] + a[2];
                ss += sync_bits[s] ? p - q : q - p;
                tot += p + q;
            }
            const float v = (float)ss / (float)tot;
            if (v > c->sync) {
                c->sync = v;
                c->lag = half_at(r0 + 1);
                c->f = (w->base.f + (float)df + 0.5f - (float)HALF) * 0.48828125f;
                c->drift = (float)dr;
            }
        }
    }
}

/* Energy of each tone, coherent in a symbol. Returns the sync (-1 .. 1); soft: the soft bits */
static float demod(const Rx* w, const Cand* c, int32_t lag, float* soft)
{
    const float k = 6.2831853f / 250.0f;
    float ss = 0.0f, tot = 1e-20f;
    for (int32_t s = 0; s < SYM; s++) {
        const float fs = c->f + c->drift * 0.5f * ((float)s - 81.0f) / 81.0f;
        int32_t a = lag + sym_at(s), z = lag + sym_at(s + 1);
        if (a < 0) { a = 0; }
        if (z > NS) { z = NS; }
        const int32_t len = z - a;
        float iq[172][2], p[4];
        for (int32_t i = a, n = 0; i < z; ) {
            const int32_t e = (i / BLK + 1) * BLK < z ? (i / BLK + 1) * BLK : z;
            const float g = ldexpf(1.0f, w->ex[i / BLK]);
            const int8_t* q = i < NA ? s_a[i] : w->iq[i - NA];
            for (; i < e; i++, n++, q += 2) {
                iq[n][0] = (float)q[0] * g;
                iq[n][1] = (float)q[1] * g;
            }
        }
        for (uint32_t t = 0; t < 4u; t++) {
            const float dw = k * (fs + ((float)t - 1.5f) * 375.0f / 256.0f), cr = cosf(dw), sr = sinf(dw);
            float co = 1.0f, si = 0.0f, x = 0.0f, y = 0.0f;
            for (int32_t n = 0; n < len; n++) {
                const float i = iq[n][0], q = iq[n][1];
                x += i * co + q * si;
                y += q * co - i * si;
                const float o = co * cr - si * sr;
                si = si * cr + co * sr;
                co = o;
            }
            p[t] = sqrtf(x * x + y * y);
        }
        const float v = p[1] + p[3] - p[0] - p[2];
        ss += sync_bits[s] ? v : -v;
        tot += p[0] + p[1] + p[2] + p[3];
        if (soft) { soft[s] = sync_bits[s] ? p[3] - p[1] : p[2] - p[0]; }
    }
    return ss / tot;
}

/* ------------------------------------------------------------------ Fano */
static uint32_t parity(uint32_t x)
{
    x ^= x >> 16; x ^= x >> 8; x ^= x >> 4;
    return 0x6996u >> (x & 15u) & 1u;
}

static void arrive(Node* n, bool tail)
{
    const uint32_t s = parity(n->enc & 0xF2D05351u) << 1 | parity(n->enc & 0xE4613C47u);
    const int16_t a = n->m[s], b = n->m[3u ^ s];      /* the last bit changes both symbols */
    n->i = 0;
    if (tail || a > b) { n->tm[0] = a; n->tm[1] = b; }
    else               { n->tm[0] = b; n->tm[1] = a; n->enc++; }
}

static void fano_start(Rx* w)
{
    Node* nd = w->u.f.node;
    float bits[SYM], var = 1e-20f;
    for (uint32_t i = 0, p = 0; i < 256u; i++) {      /* undoes the bit-reversal interleaver */
        uint32_t j = i;
        j = (j & 0xF0u) >> 4 | (j & 15u) << 4;
        j = (j & 0xCCu) >> 2 | (j & 0x33u) << 2;
        j = (j & 0xAAu) >> 1 | (j & 0x55u) << 1;
        if (j < SYM) { bits[p++] = w->u.f.soft[j]; }
    }
    for (uint32_t i = 0; i < SYM; i++) { var += bits[i] * bits[i]; }
    const float k = 1.7f / sqrtf(var / (float)SYM);
    for (uint32_t i = 0; i < 81u; i++) {
        int32_t m[2][2];
        for (uint32_t h = 0; h < 2u; h++) {
            const float l = k * bits[2u * i + h];
            const float e = l > 20.0f ? 20.0f : l < -20.0f ? -20.0f : l;
            m[h][1] = (int32_t)(20.0f * (1.0f - 1.44269504f * logf(1.0f + expf(-e)) - 0.47f));
            m[h][0] = (int32_t)(20.0f * (1.0f - 1.44269504f * logf(1.0f + expf(e)) - 0.47f));
        }
        for (uint32_t s = 0; s < 4u; s++) { nd[i].m[s] = (int16_t)(m[0][s >> 1] + m[1][s & 1u]); }
    }
    nd->enc = 0u;
    nd->gamma = 0;
    arrive(nd, false);
    w->n = nd;
    w->t = 0;
    w->cyc = 0u;
}

/* some steps of the decoder. 1: decoded, -1: given up, 0: not yet */
static int fano_run(Rx* w, uint32_t steps, uint8_t msg[11])
{
    Node* const nd = w->u.f.node; Node* const last = nd + 80; Node* const tail = nd + 50;
    Node* n = w->n;
    int32_t t = w->t;
    while (steps--) {
        const int32_t g = n->gamma + n->tm[n->i];
        if (g >= t) {
            if (n->gamma < t + DELTA) { while (g >= t + DELTA) { t += DELTA; } }
            n[1].gamma = g;
            n[1].enc = n->enc << 1;
            if (n == last) {
                for (uint32_t b = 0; b < 10u; b++) { msg[b] = (uint8_t)nd[7u + 8u * b].enc; }
                msg[10] = (uint8_t)(nd[80].enc << 7);
                return 1;
            }
            n++;
            arrive(n, n >= tail);
            continue;
        }
        for (;;) {
            if (n == nd || n[-1].gamma < t) {
                t -= DELTA;
                if (n->i) { n->i = 0u; n->enc ^= 1u; }
                break;
            }
            if (--n < tail && n->i != 1u) { n->i = 1u; n->enc ^= 1u; break; }
        }
    }
    w->n = n;
    w->t = t;
    return 0;
}

/* ------------------------------------------------------------------ message */
static char ch37(uint32_t n) { return n < 10u ? (char)('0' + n) : n < 36u ? (char)('A' + n - 10u) : ' '; }

bool WsprRx_Unpack(const uint8_t m[11], WsprSpot* s)
{
    uint32_t n1 = (uint32_t)m[0] << 20 | (uint32_t)m[1] << 12 | (uint32_t)m[2] << 4 | m[3] >> 4;
    const uint32_t n2 = (uint32_t)(m[3] & 15u) << 18 | (uint32_t)m[4] << 10 | (uint32_t)m[5] << 2 | m[6] >> 6;
    const int32_t type = (int32_t)(n2 & 127u) - 64;
    char c[7], *p = s->call;
    if (n1 >= 262177560u || !(n1 | n2)) { return false; }
    c[5] = ch37(n1 % 27u + 10u); n1 /= 27u;
    c[4] = ch37(n1 % 27u + 10u); n1 /= 27u;
    c[3] = ch37(n1 % 27u + 10u); n1 /= 27u;
    c[2] = ch37(n1 % 10u); n1 /= 10u;
    c[1] = ch37(n1 % 36u); n1 /= 36u;
    c[0] = ch37(n1);
    c[6] = 0;
    memset(s->call, 0, sizeof s->call);
    memset(s->grid, 0, sizeof s->grid);
    if (type < 0) {                                   /* type 3: hashed call (15 bits) and 6-character locator */
        memcpy(s->call, "<...>", 5);
        s->grid[0] = c[5];
        memcpy(s->grid + 1, c, 5);
        s->dbm = (int8_t)(-type - 1);
        const char* g = s->grid;
        return g[0] >= 'A' && g[0] <= 'R' && g[1] >= 'A' && g[1] <= 'R' && g[2] >= '0' && g[2] <= '9' && g[3] >= '0' && g[3] <= '9'
            && g[4] >= 'A' && g[4] <= 'X' && g[5] >= 'A' && g[5] <= 'X' && s->dbm <= 60;
    }
    const int32_t u = type % 10;
    char call[7] = { 0 };
    uint32_t k = 0;
    for (uint32_t i = 0; i < 6u; i++) {
        if (c[i] != ' ') { call[k++] = c[i]; }
        else if (k && i > 0u && i < 5u && c[i + 1u] != ' ') { return false; }      /* a gap inside */
    }
    if (k < 3u || type > 62) { return false; }
    if (u == 0 || u == 3 || u == 7) {
        const uint32_t g = n2 >> 7;
        if (g >= 32400u) { return false; }
        const uint32_t lo = 179u - g / 180u, la = g % 180u;
        s->grid[0] = (char)('A' + lo / 10u); s->grid[1] = (char)('A' + la / 10u);
        s->grid[2] = (char)('0' + lo % 10u); s->grid[3] = (char)('0' + la % 10u);
        s->dbm = (int8_t)type;
        memcpy(s->call, call, 7);
        return true;
    }
    const int32_t add = u > 7 ? u - 7 : u > 3 ? u - 3 : u, dbm = type - add, v = dbm % 10;
    uint32_t n = (n2 >> 7) + 32768u * (uint32_t)(add - 1);
    if (dbm < 0 || (v != 0 && v != 3 && v != 7)) { return false; }
    s->dbm = (int8_t)dbm;
    if (n < 60000u) {
        if (n >= 37u * 37u * 37u) { return false; }
        const char a[3] = { ch37(n / 1369u), ch37(n / 37u % 37u), ch37(n % 37u) };
        for (uint32_t i = 0; i < 3u; i++) { if (a[i] != ' ') { *p++ = a[i]; } }
        *p++ = '/';
        memcpy(p, call, 7);
    } else {
        memcpy(p, call, k);
        p += k;
        *p++ = '/';
        n -= 60000u;
        if (n < 36u) { *p++ = ch37(n); }
        else if (n < 126u) { *p++ = (char)('0' + (n - 26u) / 10u); *p++ = (char)('0' + (n - 26u) % 10u); }
        else { return false; }
        *p = 0;
    }
    return true;
}

/* ------------------------------------------------------------------ decode, in pieces of about 10 ms at most */
void WsprRx_Decode(void)
{
    Rx* w = s_w;
    if (!w || s_state != WSPR_RX_FULL) { return; }
    memset(&w->v, 0, sizeof w->v);
    memset(w->seen, 0, sizeof w->seen);
    w->row = w->k = w->nc = 0u;
    w->stage = S_AVG;
    s_state = WSPR_RX_DECODING;
}

static bool is_new(Rx* w, const WsprSpot* s)
{
    for (uint32_t i = 0; i < sizeof w->seen / sizeof w->seen[0]; i++) {
        if (!w->seen[i].call[0]) {
            memcpy(w->seen[i].call, s->call, sizeof s->call);
            memcpy(w->seen[i].grid, s->grid, sizeof s->grid);
            return true;
        }
        if (!strcmp(w->seen[i].call, s->call) && !strcmp(w->seen[i].grid, s->grid)) { return false; }
    }
    return true;
}

static bool piece(Rx* w, WsprSpot* out)
{
    /* steps of the fine search: time (samples), frequency (Hz), drift (Hz) */
    static const float st[3][3] = { { 21.0f, 0.2f, 1.0f }, { 11.0f, 0.1f, 0.5f }, { 5.0f, 0.05f, 0.25f } };
    Cand* c = &w->c[w->k];
    switch (w->stage) {
    case S_AVG:                                            /* a spectrum every symbol */
        spectrum(w, sym_at((int32_t)w->row));
        for (int32_t b = 0; b < BINS; b++) { w->v.s.sp[b] += bin_pow(w, b); }
        if (sym_at((int32_t)++w->row) + WIN > NS) { w->stage = S_PICK; }
        break;
    case S_PICK:
        pick(w);
        w->k = 0u;
        w->stage = w->nc ? S_CAND : S_END;
        break;
    case S_CAND:
        if (w->k >= w->nc) { w->stage = S_END; break; }
        w->base = *c;
        /* scale: 4 x the mean amplitude of the noise of a bin, or what the signal needs. Only its ratios count */
        w->rms = 60.0f / sqrtf(c->snr / 11.0f / 166.0f + 1e-20f);
        w->row = 0u;
        w->stage = S_ROWS;
        break;
    case S_ROWS:
        spectrum(w, half_at((int32_t)w->row));
        for (int32_t b = 0; b < NB; b++) {
            const float a = sqrtf(bin_pow(w, (int32_t)w->base.f + b - B0)) * w->rms;
            w->v.amp[w->row][b] = (uint8_t)(a > 255.0f ? 255.0f : a);
        }
        if (++w->row >= ROWS) { c->sync = -1.0f; w->df = -2; w->stage = S_COARSE; }
        break;
    case S_COARSE:
        coarse(w, c, w->df);
        if (++w->df <= 2) { break; }
        if (c->sync < 0.07f) { w->k++; w->stage = S_CAND; break; }
        c->sync = -1.0f;
        w->pass = w->var = 0u;
        w->j = -2;
        w->base = *c;
        w->stage = S_FINE;
        break;
    case S_FINE: {
        Cand t = w->base;
        if (w->var == 0u) { t.lag += (int32_t)w->j * (int32_t)st[w->pass][0]; }
        if (w->var == 1u) { t.f += (float)w->j * st[w->pass][1]; }
        if (w->var == 2u) { t.drift += (float)w->j * st[w->pass][2]; }
        t.sync = demod(w, &t, t.lag, NULL);
        if (t.sync > c->sync) { *c = t; }
        if (++w->j <= 2) { break; }
        w->j = -2;
        w->base = *c;
        if (++w->var < 3u) { break; }
        w->var = 0u;
        if (++w->pass < 3u) { break; }
        if (c->sync < 0.10f) { w->k++; w->stage = S_CAND; break; }
        w->try_ = 0u;
        w->stage = S_BITS;
        break;
    }
    case S_BITS:                                           /* a few times around: the bits decide, not the sync */
        if (w->try_ >= 5u) { w->k++; w->stage = S_CAND; break; }
        w->base.lag = c->lag + (int32_t)((w->try_ + 1u) / 2u) * ((w->try_ & 1u) ? 8 : -8);
        (void)demod(w, c, w->base.lag, w->u.f.soft);
        fano_start(w);
        w->stage = S_FANO;
        break;
    case S_FANO: {
        uint8_t msg[11];
        const int r = fano_run(w, 8000u, msg);
        w->cyc += 8000u;
        if (r == 0 && w->cyc < MAXCYC) { break; }
        if (r != 1 || !WsprRx_Unpack(msg, out)) { w->try_++; w->stage = S_BITS; break; }
        const float q = c->snr / w->noise - 1.0f;          /* signal to noise in 11 bins -> 2500 Hz */
        const float db = 10.0f * log10f(q > 1e-3f ? q : 1e-3f) + 10.0f * log10f(11.0f * 0.48828125f / 2500.0f);
        out->snr = (int8_t)lroundf(db);
        out->drift = (int8_t)lroundf(c->drift);
        out->dt10 = (int16_t)lroundf(10.0f * ((float)w->base.lag / 250.0f - 1.0f));
        out->hz10 = (int16_t)lroundf(10.0f * c->f);
        w->k++;
        w->stage = S_CAND;
        return is_new(w, out);
    }
    default:
        s_state = WSPR_RX_DONE;
        break;
    }
    return false;
}

bool WsprRx_Step(uint32_t budget_us, uint32_t (*now_us)(void), WsprSpot* out)
{
    const uint32_t t0 = now_us ? now_us() : 0u;
    while (s_w && s_state == WSPR_RX_DECODING) {
        if (piece(s_w, out)) { return true; }
        if (now_us && (uint32_t)(now_us() - t0) >= budget_us) { break; }
    }
    return false;
}
