/* EA2OY fork - SSTV receiver core. Original code, GPLv3.
 *
 * Signal path (main loop, Sstv_Step):
 *   ring (filled by ISR) -> Sfm_Process (FM demod, Hz) -> median-of-3 -> hist[] (int16, 0.25 Hz)
 *   hist feeds (a) VIS detector (5 ms sliding mean), (b) 1200 Hz sync pulse tracker,
 *   (c) line decoder which integrates pixel windows directly out of hist[] (random access).
 * All state lives in the caller supplied work buffer; the only static data is a pointer. */
#include "sstv.h"
#include "sstv_modes.h"
#include "fm_demod.h"
#include "fskid.h"
#include <math.h>
#include <string.h>

#define FS_HZ          12000.0f
#define RING_N         2048u
#define HIST_N         (SSTV_HIST_BYTES / 2u)     /* a whole line of Scottie DX is 12604 */
#define ID_WAIT        60000u               /* the callsign may come up to 5 s after the picture */
#define RING_M         (RING_N - 1u)
#define HIST_M         (HIST_N - 1u)
#define MS(x)          ((x) * 12.0f)        /* ms -> samples */
#define HQ             4.0f                 /* hist units per Hz */
#define MISS_MAX       12u
#define HUNT_N         16
#define COST_SAMPLE_US 3u                   /* cost model when no clock is installed */
#define COST_LINE_US   1500u

typedef struct {
    /* ISR <-> main */
    volatile uint32_t head;
    uint32_t tail;
    volatile uint32_t overruns;
    Sstv_LineCb cb;
    void* cbctx;
    uint32_t (*clock)(void);
    float fullscale;
    /* demod */
    Sfm_t fm;
    float f1, f2;            /* previous raw frequencies for the median */
    uint32_t n;              /* samples stored in hist */
    int32_t sum8, sum60;     /* running sums of hist (0.25 Hz units) */
    /* state */
    uint8_t state;
    int8_t  forced;
    int8_t  mode;
    uint8_t vis_last;
    uint8_t hunting;
    uint32_t image_id;
    /* VIS detector */
    uint8_t vs;
    uint32_t vcnt, vmiss, vt, vt0;
    /* sync tracker */
    uint8_t sr_act, sr_new;
    uint32_t sr_start, sr_gap, sr_c_int;
    float sr_c_frac;
    /* line tracker */
    uint8_t lp;              /* 0 wait anchor, 1 wait data */
    uint8_t good, missed, since;
    uint16_t idx;            /* period index */
    uint16_t rows_done;
    uint32_t a_int, e_int, ready;
    float a_frac, e_frac;
    uint32_t m_int;          /* last measured anchor */
    float m_frac;
    uint32_t hunt_int[HUNT_N];    /* last pulses heard while hunting; 0: none */
    float hunt_frac[HUNT_N];
    uint8_t hunt_k;
    float scale;
    uint8_t par_off, have_even;
    uint16_t even_y;
    /* buffers */
    uint8_t  r36y[SSTV_WIDTH];
    uint8_t  r36c[SSTV_WIDTH / 2u];
    uint8_t  scan[SSTV_MAXSCAN][SSTV_WIDTH];
    uint16_t rows[2][SSTV_WIDTH];
    float    ring[RING_N];
    Fskid_t  id;
    uint32_t id_left;        /* samples still to listen for the callsign */
    char     id_call[FSKID_MAX + 1u];
    int16_t* hist;           /* HIST_N */
} sstv_t;

static sstv_t* volatile g_s;   /* the only static data: pointer into the work buffer */

/* VIS detector states */
enum { VS_LEAD1 = 0, VS_BREAK, VS_LEAD2, VS_WAIT };
enum { LP_ANCHOR = 0, LP_DATA };

uint32_t Sstv_WorkBytes(void) { return (uint32_t)sizeof(sstv_t) + SSTV_HIST_BYTES + 16u; }

const char* Sstv_ModeName(int m)
{
    return (m >= 0 && m < (int)SSTV_MODE_COUNT) ? Sstv_Modes[m].name : "";
}
uint16_t Sstv_ModeHeight(int m)
{
    return (m >= 0 && m < (int)SSTV_MODE_COUNT) ? Sstv_Modes[m].lines : 0u;
}

/* ------------------------------------------------------------------ helpers */
static inline float fabs_f(float x) { return x < 0.0f ? -x : x; }

static void pos_add(uint32_t* ip, float* fp, float d)
{
    float t = *fp + d;
    float fl = floorf(t);
    *ip += (uint32_t)(int32_t)fl;
    *fp = t - fl;
}

static float pos_diff(uint32_t ai, float af, uint32_t bi, float bf)
{
    return (float)(int32_t)(ai - bi) + (af - bf);
}

static float median3(float a, float b, float c)
{
    float t;
    if (a > b) { t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return a > b ? a : b;
}

/* ------------------------------------------------------------------ colour */
static inline uint8_t clamp8(float v)
{
    if (v < 0.0f) { return 0u; }
    if (v > 255.0f) { return 255u; }
    return (uint8_t)(v + 0.5f);
}

static inline uint16_t pack565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((uint16_t)(r >> 3) << 11) | ((uint16_t)(g >> 2) << 5) | (uint16_t)(b >> 3));
}

static uint16_t ycc565(float y, float cr, float cb)
{
    float yy = 1.164f * (y - 16.0f);
    float r = yy + 1.596f * (cr - 128.0f);
    float g = yy - 0.813f * (cr - 128.0f) - 0.391f * (cb - 128.0f);
    float b = yy + 2.018f * (cb - 128.0f);
    return pack565(clamp8(r), clamp8(g), clamp8(b));
}

/* ------------------------------------------------------------------ pixel integration */
/* mean frequency (Hz) of hist over [t0,t1) in samples relative to 'base' */
static float hist_mean(const sstv_t* c, uint32_t base, float t0, float t1)
{
    int32_t ia = (int32_t)floorf(t0 + 0.5f);
    int32_t ib = (int32_t)floorf(t1 + 0.5f);
    int32_t i;
    float sum = 0.0f, ws = 0.0f;
    for (i = ia; i <= ib; i++) {
        float lo = (float)i - 0.5f, hi = (float)i + 0.5f, w;
        uint32_t idx = base + (uint32_t)i;
        if (lo < t0) { lo = t0; }
        if (hi > t1) { hi = t1; }
        w = hi - lo;
        if (w <= 0.0f) { continue; }
        if ((uint32_t)(c->n - idx - 1u) >= HIST_N - 2u) { continue; }   /* not available */
        sum += w * (float)c->hist[idx & HIST_M];
        ws += w;
    }
    return ws > 0.0f ? sum / (ws * HQ) : 1500.0f;
}

static void scan_decode(const sstv_t* c, const Sstv_Scan_t* sc, float s, uint8_t* out)
{
    float rel0 = c->a_frac + MS(sc->off_ms) * s;
    float pl = MS(sc->len_ms) * s / (float)sc->px;
    uint16_t j;
    for (j = 0; j < sc->px; j++) {
        float m = hist_mean(c, c->a_int, rel0 + pl * (float)j, rel0 + pl * (float)(j + 1u));
        out[j] = clamp8((m - 1500.0f) * 0.31875f);
    }
}

static float chroma_at(const uint8_t* ch, uint16_t j)   /* 160 -> 320 linear */
{
    float p = ((float)j + 0.5f) * 0.5f - 0.5f;
    int32_t i0 = (int32_t)floorf(p);
    float fr = p - (float)i0;
    int32_t i1 = i0 + 1;
    if (i0 < 0) { i0 = 0; }
    if (i1 < 0) { i1 = 0; }
    if (i0 > 159) { i0 = 159; }
    if (i1 > 159) { i1 = 159; }
    return (float)ch[i0] * (1.0f - fr) + (float)ch[i1] * fr;
}

static void emit_row(sstv_t* c, uint16_t y, const uint16_t* row)
{
    if (c->cb) { c->cb(c->cbctx, y, row, (uint16_t)SSTV_WIDTH); }
    c->rows_done++;
}

/* Decode the current period (anchor known) and deliver rows. */
static void do_line(sstv_t* c)
{
    const Sstv_ModeDef_t* m = &Sstv_Modes[c->mode];
    uint16_t j;
    uint8_t k;
    for (k = 0; k < m->nscan; k++) {
        scan_decode(c, &m->scan[k], c->scale, c->scan[m->scan[k].chan]);
    }
    switch (m->kind) {
    case SK_RGB:
        for (j = 0; j < SSTV_WIDTH; j++) {
            c->rows[0][j] = pack565(c->scan[2][j], c->scan[0][j], c->scan[1][j]);
        }
        emit_row(c, c->idx, c->rows[0]);
        break;
    case SK_ROBOT72:
        for (j = 0; j < SSTV_WIDTH; j++) {
            c->rows[0][j] = ycc565((float)c->scan[0][j], chroma_at(c->scan[1], j),
                                   chroma_at(c->scan[2], j));
        }
        emit_row(c, c->idx, c->rows[0]);
        break;
    case SK_PD:
        for (j = 0; j < SSTV_WIDTH; j++) {
            c->rows[0][j] = ycc565((float)c->scan[0][j], (float)c->scan[1][j], (float)c->scan[2][j]);
            c->rows[1][j] = ycc565((float)c->scan[3][j], (float)c->scan[1][j], (float)c->scan[2][j]);
        }
        emit_row(c, (uint16_t)(2u * c->idx), c->rows[0]);
        emit_row(c, (uint16_t)(2u * c->idx + 1u), c->rows[1]);
        break;
    case SK_ROBOT36:
    default: {
        /* the separator frequency tells even (1500 Hz, R-Y) from odd (2300 Hz, B-Y) lines */
        float sep = hist_mean(c, c->a_int, c->a_frac + MS(101.5f) * c->scale,
                              c->a_frac + MS(103.5f) * c->scale);
        uint8_t par = (uint8_t)((c->idx + c->par_off) & 1u);
        if (sep < 1650.0f) { par = 0u; c->par_off = (uint8_t)((0u - c->idx) & 1u); }
        else if (sep > 2150.0f) { par = 1u; c->par_off = (uint8_t)((1u - c->idx) & 1u); }
        if (par == 0u) {
            memcpy(c->r36y, c->scan[0], SSTV_WIDTH);
            memcpy(c->r36c, c->scan[1], SSTV_WIDTH / 2u);
            c->have_even = 1u;
        } else {
            int32_t y0 = (int32_t)c->idx - 1;
            if (y0 >= 0 && y0 + 1 < (int32_t)m->lines) {
                /* even line chroma (R-Y) is r36c, this line carries B-Y */
                for (j = 0; j < SSTV_WIDTH; j++) {
                    float cr = c->have_even ? chroma_at(c->r36c, j) : 128.0f;
                    float cb = chroma_at(c->scan[1], j);
                    c->rows[0][j] = ycc565((float)c->r36y[j], cr, cb);
                    c->rows[1][j] = ycc565((float)c->scan[0][j], cr, cb);
                }
                emit_row(c, (uint16_t)y0, c->rows[0]);
                emit_row(c, (uint16_t)(y0 + 1), c->rows[1]);
            }
            c->have_even = 0u;
        }
        break;
    }
    }
}

/* ------------------------------------------------------------------ run control */
static void run_begin(sstv_t* c, int mode, uint32_t t_img, uint8_t hunt)
{
    const Sstv_ModeDef_t* m = &Sstv_Modes[mode];
    c->mode = (int8_t)mode;
    c->hunting = hunt;
    c->state = hunt ? (uint8_t)SSTV_ST_SYNC : (uint8_t)SSTV_ST_SYNC;
    c->lp = LP_ANCHOR;
    c->good = 0u; c->missed = 0u; c->since = 0u;
    c->idx = 0u; c->rows_done = 0u;
    c->scale = 1.0f;
    c->par_off = 0u; c->have_even = 0u;
    c->sr_act = 0u; c->sr_new = 0u;
    memset(c->hunt_int, 0, sizeof c->hunt_int);
    c->e_int = t_img + (uint32_t)MS(m->first_ms);
    c->e_frac = 0.0f;
    if (!hunt) { c->image_id++; c->id_left = 0u; c->id_call[0] = '\0'; }     /* hunting: a new image at its first sync */
}

static void run_end(sstv_t* c, uint8_t finished)
{
    if (finished) { Fskid_Begin(&c->id); c->id_left = ID_WAIT; c->id_call[0] = '\0'; }
    c->state = finished ? (uint8_t)SSTV_ST_DONE : (uint8_t)SSTV_ST_IDLE;
    if (c->forced >= 0) {
        /* stay armed: hunt the next sync with the forced mode */
        run_begin(c, c->forced, 0u, 1u);
    }
}

/* a sync pulse run has just ended: compute its centre with a depth-weighted centroid */
static void sync_finished(sstv_t* c, uint32_t start, uint32_t end)
{
    const Sstv_ModeDef_t* m = &Sstv_Modes[c->mode];
    float S = MS(m->sync_ms);
    float len = (float)(end - start + 1u);
    uint32_t lo, hi, i;
    float sw = 0.0f, sx = 0.0f, cen;
    if (len < 0.55f * S || len > 1.8f * S) { return; }
    lo = start - 14u;
    hi = end + 2u;
    for (i = lo; i <= hi; i++) {
        float f = (float)c->hist[i & HIST_M] * (1.0f / HQ);
        float w = 1450.0f - f;
        if (w > 0.0f) { sw += w; sx += w * (float)(i - lo); }
    }
    if (sw < 1.0f) { return; }
    cen = sx / sw;
    c->sr_c_int = lo;
    c->sr_c_frac = 0.0f;
    pos_add(&c->sr_c_int, &c->sr_c_frac, cen);
    c->sr_new = 1u;
}

/* Without VIS one pulse says nothing (noise makes them, and so does the callsign after a picture): the image starts when
 * three come one line apart. Its beginning is still in hist: returns the line of the oldest pulse whose data are there,
 * and its position; -1: not yet. */
static int hunt_pulse(sstv_t* c, uint32_t* mi, float* mf)
{
    const Sstv_ModeDef_t* m = &Sstv_Modes[c->mode];
    const float T = MS(m->period_ms), tol = 0.005f * T + 6.0f;
    uint32_t pi[3];
    float pf[3];
    int line = 2, k, i;
    pi[2] = *mi; pf[2] = *mf;
    for (k = 1; k >= 0; k--) {
        for (i = 0; i < HUNT_N; i++) {
            if (c->hunt_int[i] && fabs_f(pos_diff(pi[k + 1], pf[k + 1], c->hunt_int[i], c->hunt_frac[i]) - T) <= tol) { break; }
        }
        if (i == HUNT_N) { break; }
        pi[k] = c->hunt_int[i]; pf[k] = c->hunt_frac[i];
    }
    c->hunt_int[c->hunt_k] = *mi; c->hunt_frac[c->hunt_k] = *mf;
    c->hunt_k = (uint8_t)((c->hunt_k + 1u) % HUNT_N);
    if (k >= 0) { return -1; }
    for (k = 1; k >= 0; k--) {
        const float before = m->scan[0].off_ms < 0.0f ? MS(-m->scan[0].off_ms) : 0.0f;
        if ((float)(c->n - pi[k]) + before < (float)HIST_N - 32.0f) { line = k; }
    }
    *mi = pi[line]; *mf = pf[line];
    memset(c->hunt_int, 0, sizeof c->hunt_int);
    return line;
}

static void run_anchor(sstv_t* c)
{
    const Sstv_ModeDef_t* m = &Sstv_Modes[c->mode];
    float S = MS(m->sync_ms);
    float T = MS(m->period_ms);
    float W = MS(c->good == 0u ? 25.0f : 8.0f + 2.0f * (float)c->missed);
    uint8_t take = 0u;
    uint32_t ai = c->e_int; float af = c->e_frac;
    float d = 0.0f;

    if (c->sr_new) {
        uint32_t mi = c->sr_c_int; float mf = c->sr_c_frac;
        c->sr_new = 0u;
        pos_add(&mi, &mf, -0.5f * S * c->scale);       /* centre -> start of pulse */
        if (c->hunting) {
            const int k = hunt_pulse(c, &mi, &mf);
            if (k >= 0) {
                ai = mi; af = mf; take = 1u;
                c->idx = (uint16_t)k;
                c->image_id++;
                c->sr_new = k < 2 ? 1u : 0u;       /* the pulse just heard belongs to a later line (or to this one) */
                c->m_int = mi; c->m_frac = mf; c->since = 0u;
            }
        } else {
            d = pos_diff(mi, mf, c->e_int, c->e_frac);
            if (fabs_f(d) <= W) {
                float beta = c->good >= 6u ? 0.5f : 1.0f;
                if (c->good > 0u) {
                    float r = pos_diff(mi, mf, c->m_int, c->m_frac) / (T * (float)(c->since + 1u));
                    float al = c->good < 5u ? 0.3f : 0.05f;
                    c->scale += al * (r - c->scale);
                    if (c->scale > 1.005f) { c->scale = 1.005f; }
                    if (c->scale < 0.995f) { c->scale = 0.995f; }
                }
                ai = c->e_int; af = c->e_frac;
                pos_add(&ai, &af, beta * d);
                c->m_int = mi; c->m_frac = mf; c->since = 0u;
                take = 1u;
            }
        }
        if (take) { c->missed = 0u; if (c->good < 250u) { c->good++; } }
    }
    if (!take && !c->hunting && (int32_t)(c->n - c->e_int) > (int32_t)(W + S + 40.0f)) {
        /* no pulse where expected: free-run (keeps position through fades) */
        take = 1u;
        c->missed++;
        c->since++;
        if (c->missed > MISS_MAX) { run_end(c, 0u); return; }
    }
    if (take) {
        c->a_int = ai; c->a_frac = af;
        c->hunting = 0u;
        c->state = (uint8_t)SSTV_ST_RECEIVING;
        c->e_int = ai; c->e_frac = af;
        pos_add(&c->e_int, &c->e_frac, T * c->scale);
        c->ready = ai + (uint32_t)(MS(m->data_end_ms) * c->scale) + 4u;
        c->lp = LP_DATA;
    }
}

static void run_data(sstv_t* c)
{
    const Sstv_ModeDef_t* m = &Sstv_Modes[c->mode];
    do_line(c);
    c->idx++;
    if (c->idx >= m->periods) { run_end(c, 1u); return; }
    c->lp = LP_ANCHOR;
}

/* ------------------------------------------------------------------ VIS */
static void vis_reset(sstv_t* c) { c->vs = VS_LEAD1; c->vcnt = 0u; c->vmiss = 0u; }
static void vis_fail(sstv_t* c) { vis_reset(c); if (c->state == SSTV_ST_VIS) { c->state = SSTV_ST_IDLE; } }

static void vis_decode(sstv_t* c)
{
    uint8_t bits[9], strange = 0u;
    float ref, mstart;
    int k, ones = 0, mode;
    uint8_t code = 0u;
    uint32_t t0 = c->vt0;
    mstart = hist_mean(c, t0, 180.0f - 96.0f, 180.0f + 96.0f);
    ref = (mstart > 1130.0f && mstart < 1270.0f) ? mstart : 1200.0f;
    for (k = 0; k < 8; k++) {
        float cc = 360.0f * ((float)k + 1.5f);
        float f = hist_mean(c, t0, cc - 96.0f, cc + 96.0f);
        bits[k] = (uint8_t)(f < ref ? 1u : 0u);
        ones += bits[k];
        if (f < 1000.0f || f > 1400.0f) { strange = 1u; }
    }
    /* A grey picture with its line syncs looks like leader, break and leader: in the middle of an image the start bit and
     * the eight cells must have their tones, or it would begin again and again. */
    if (c->state == SSTV_ST_RECEIVING && (strange || mstart <= 1130.0f || mstart >= 1270.0f)) { vis_reset(c); return; }
    vis_reset(c);
    if (ones & 1) { return; }                      /* even parity over 7 data bits + parity */
    for (k = 0; k < 7; k++) { code |= (uint8_t)(bits[k] << k); }
    c->vis_last = code;
    mode = Sstv_ModeFromVis(code);
    if (c->forced >= 0) { mode = c->forced; }
    if (mode < 0) { return; }
    run_begin(c, mode, t0 + (uint32_t)MS(300.0f), 0u);
}

static void vis_update(sstv_t* c)
{
    float m = (float)c->sum60 * (1.0f / 240.0f);
    uint8_t inl = (uint8_t)(m > 1750.0f && m < 2050.0f);
    uint32_t lead_min = (c->state == SSTV_ST_RECEIVING) ? 2400u : 1200u;
    switch (c->vs) {
    case VS_LEAD1:
        if (inl) { c->vcnt++; c->vmiss = 0u; }
        else if (m < 1450.0f && c->vcnt >= lead_min) {
            c->vs = VS_BREAK; c->vt = c->n; c->vcnt = 0u;
            if (c->state == SSTV_ST_IDLE) { c->state = SSTV_ST_VIS; }
        } else if (++c->vmiss > 40u) { c->vcnt = 0u; c->vmiss = 0u; }
        break;
    case VS_BREAK:
        if (inl) {
            uint32_t bl = c->n - c->vt;
            if (bl >= 36u && bl <= 400u) { c->vs = VS_LEAD2; c->vcnt = 1u; c->vmiss = 0u; }
            else { vis_fail(c); }
        } else if (c->n - c->vt > 600u) { vis_fail(c); }
        break;
    case VS_LEAD2:
        if (inl) { c->vcnt++; c->vmiss = 0u; }
        else if (m < 1450.0f && c->vcnt >= lead_min) {
            c->vt0 = c->n - 1u - 39u;
            c->vs = VS_WAIT;
        } else if (++c->vmiss > 40u) { vis_fail(c); }
        break;
    default:
        if (c->n >= c->vt0 + (uint32_t)MS(300.0f) + 120u) {
            uint8_t before = c->state;
            vis_decode(c);
            if (c->state == before && before == SSTV_ST_VIS) { c->state = SSTV_ST_IDLE; }
        }
        break;
    }
}

/* ------------------------------------------------------------------ per sample */
static void process_sample(sstv_t* c, float x)
{
    float f = Sfm_Process(&c->fm, x);
    float fm = median3(c->f2, c->f1, f);
    int32_t v;
    c->f2 = c->f1; c->f1 = f;
    if (c->id_left) { c->id_left = Fskid_Hear(&c->id, x, c->id_call) ? 0u : c->id_left - 1u; }
    if (fm < 800.0f) { fm = 800.0f; } else if (fm > 2800.0f) { fm = 2800.0f; }
    v = (int32_t)(fm * HQ);
    c->sum8 += v - (int32_t)c->hist[(c->n - 8u) & HIST_M];
    c->sum60 += v - (int32_t)c->hist[(c->n - 60u) & HIST_M];
    c->hist[c->n & HIST_M] = (int16_t)v;
    c->n++;

    vis_update(c);

    if (c->mode >= 0 && (c->state == SSTV_ST_SYNC || c->state == SSTV_ST_RECEIVING)) {
        /* 1200 Hz sync pulse tracker on the 8-sample mean */
        if (c->sum8 < (int32_t)(1380.0f * HQ * 8.0f)) {
            if (!c->sr_act) { c->sr_act = 1u; c->sr_start = c->n - 1u; }
            c->sr_gap = 0u;
        } else if (c->sr_act && c->sum8 > (int32_t)(1420.0f * HQ * 8.0f)) {
            if (++c->sr_gap >= 6u) {
                c->sr_act = 0u;
                sync_finished(c, c->sr_start, c->n - 1u - c->sr_gap);
            }
        }
        if (c->lp == LP_ANCHOR) { run_anchor(c); }
        else if ((int32_t)(c->n - c->ready) >= 0) { run_data(c); }
    }
}

/* ------------------------------------------------------------------ public API */
bool Sstv_Start(void* mem, uint32_t bytes, Sstv_LineCb line_cb, void* ctx)
{
    uintptr_t h = ((uintptr_t)mem + 7u) & ~(uintptr_t)7u;       /* the history first, the rest behind */
    uint32_t used = (uint32_t)(h - (uintptr_t)mem) + SSTV_HIST_BYTES;
    if (mem == 0 || bytes < used) { return false; }
    return Sstv_StartSplit((uint8_t*)mem + used, bytes - used, (void*)h, SSTV_HIST_BYTES, line_cb, ctx);
}

bool Sstv_StartSplit(void* mem, uint32_t bytes, void* hist, uint32_t hist_bytes, Sstv_LineCb line_cb, void* ctx)
{
    uintptr_t a = ((uintptr_t)mem + 7u) & ~(uintptr_t)7u;
    sstv_t* c;
    uint32_t pad = (uint32_t)(a - (uintptr_t)mem);
    if (mem == 0 || bytes < pad + (uint32_t)sizeof(sstv_t) || hist == 0 || hist_bytes < SSTV_HIST_BYTES) { return false; }
    g_s = 0;
    c = (sstv_t*)a;
    memset(c, 0, sizeof(*c));
    c->cb = line_cb; c->cbctx = ctx;
    c->hist = (int16_t*)hist;
    c->fullscale = 1.0f;
    c->forced = -1; c->mode = -1;
    c->scale = 1.0f;
    Sfm_Init(&c->fm, FS_HZ, 1800.0f, 1200.0f);
    c->f1 = c->f2 = 1900.0f;
    { uint32_t i; for (i = 0; i < HIST_N; i++) { c->hist[i] = (int16_t)(1900.0f * HQ); } }
    c->sum8 = 8 * (int32_t)(1900.0f * HQ);
    c->sum60 = 60 * (int32_t)(1900.0f * HQ);
    vis_reset(c);
    g_s = c;
    return true;
}

void Sstv_Stop(void) { g_s = 0; }

void Sstv_SetClock(uint32_t (*now_us)(void)) { if (g_s) { g_s->clock = now_us; } }
void Sstv_SetInputFullScale(float fs) { if (g_s && fs > 0.0f) { g_s->fullscale = fs; } }

void Sstv_IsrRx12k(const float* s, int n)
{
    sstv_t* c = g_s;
    uint32_t h;
    int i;
    if (!c) { return; }
    h = c->head;
    for (i = 0; i < n; i++) { c->ring[(h + (uint32_t)i) & RING_M] = s[i]; }
    c->head = h + (uint32_t)n;
}

void Sstv_Restart(void)
{
    sstv_t* c = g_s;
    if (!c) { return; }
    c->mode = -1;
    c->state = SSTV_ST_IDLE;
    c->rows_done = 0u;
    c->id_left = 0u;
    c->id_call[0] = '\0';
    vis_reset(c);
    if (c->forced >= 0) { run_begin(c, c->forced, 0u, 1u); }
}

bool Sstv_ForceMode(int mode)
{
    sstv_t* c = g_s;
    if (!c) { return false; }
    if (mode < 0) { c->forced = -1; return true; }
    if (mode >= (int)SSTV_MODE_COUNT) { return false; }
    c->forced = (int8_t)mode;
    run_begin(c, mode, 0u, 1u);
    return true;
}

void Sstv_Step(uint32_t budget_us)
{
    sstv_t* c = g_s;
    uint32_t t_start = 0u, spent = 0u, head, rows0;
    uint32_t cnt = 0u;
    if (!c) { return; }
    head = c->head;
    if (head - c->tail > RING_N - 64u) {            /* overrun: drop the oldest */
        c->overruns++;
        c->tail = head - RING_N / 2u;
    }
    if (c->clock) { t_start = c->clock(); }
    rows0 = c->rows_done;
    while (c->tail != head) {
        process_sample(c, c->ring[c->tail & RING_M]);
        c->tail++;
        cnt++;
        if ((cnt & 15u) == 0u) {
            if (c->clock) { spent = c->clock() - t_start; }
            else { spent = cnt * COST_SAMPLE_US + (c->rows_done - rows0) * COST_LINE_US; }
            if (spent >= budget_us) { break; }
        }
    }
}

void Sstv_Status(Sstv_Status_t* st)
{
    sstv_t* c = g_s;
    memset(st, 0, sizeof(*st));
    st->mode = -1;
    st->mode_name = "";
    if (!c) { return; }
    st->state = c->state;
    st->mode = c->mode;
    st->vis = c->vis_last;
    st->forced = (uint8_t)(c->forced >= 0);
    st->image_id = c->image_id;
    st->overruns = c->overruns;
    memcpy(st->id, c->id_call, sizeof st->id);
    {
        float rms = sqrtf(c->fm.pwr) / c->fullscale;    /* baseband magnitude ~ amplitude / 2 */
        float db = rms > 1e-6f ? 20.0f * log10f(rms * 2.0f) : -120.0f;
        float p = (db + 60.0f) * (100.0f / 60.0f);
        st->level_pct = (uint8_t)(p < 0.0f ? 0.0f : (p > 100.0f ? 100.0f : p));
    }
    if (c->mode >= 0) {
        const Sstv_ModeDef_t* m = &Sstv_Modes[c->mode];
        st->mode_name = m->name;
        st->line = c->rows_done;
        st->lines_total = m->lines;
        st->progress_pct = (uint8_t)((uint32_t)c->rows_done * 100u / m->lines);
        st->width = (uint16_t)SSTV_WIDTH;
        st->height = m->lines;
        st->locked = (uint8_t)(c->state == SSTV_ST_RECEIVING && c->missed == 0u);
        st->missed = c->missed;
        st->clock_ppm = (int16_t)((c->scale - 1.0f) * 1.0e6f);
    }
}
