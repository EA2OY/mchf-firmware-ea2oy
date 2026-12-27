/* EA2OY fork - WEFAX receiver core. Original code, GPLv3.
 *
 * demod (shared Sfm) -> median3 -> (a) Goertzel on the demodulated stream for the
 * 300 Hz start / 450 Hz stop signals, (b) 32-sample mean for phasing pulse detection,
 * (c) streaming integration of 960 pixel windows per line on a line grid whose
 * period is refined from the phasing pulses. */
#include "wefax.h"
#include "../sstv/fm_demod.h"
#include <math.h>
#include <string.h>

#define FS_HZ     12000.0f
#define RING_N    2048u
#define RING_M    (RING_N - 1u)
#define GBLK      800u            /* Goertzel block: 300 Hz = 20 cycles, 450 Hz = 30 cycles */
#define BOX_N     32u             /* power of two */
#define HOLD_N    3u
#define LOCK_N    6u
#define COST_SAMPLE_US 3u
#define COST_LINE_US   400u

typedef struct {
    volatile uint32_t head;
    uint32_t tail;
    volatile uint32_t overruns;
    Wefax_LineCb cb;
    void* cbctx;
    uint32_t (*clock)(void);
    float fullscale;
    uint8_t lpm;
    float P0;                       /* nominal samples per line */
    /* demod */
    Sfm_t fm;
    float f1, f2;
    uint32_t n;
    float bx[BOX_N]; float bsum; uint8_t bxi;
    /* Goertzel */
    float c300, c450;
    float a1, a2, b1, b2, en;
    uint16_t gcnt;
    int8_t sc300, sc450;
    uint8_t miss300;
    uint32_t t450;                  /* start of the current 450 Hz run (sample index) */
    /* state */
    uint8_t state, stop_seen;
    uint32_t image_id;
    /* pulse finder */
    struct {                        /* [0] black pulse on white lines, [1] white pulse on black lines */
        uint8_t act, gap;
        uint32_t start;
        float sw, sx;               /* depth weighted centroid accumulators of the run */
    } run[2];
    uint8_t white_pulse;            /* polarity of the last pulse taken */
    uint32_t pc_first_i; float pc_first_f;
    uint32_t pc_last_i; float pc_last_f;
    uint8_t pc_n, pc_new;
    float ls_n, ls_sk, ls_skk, ls_st, ls_skt;   /* least squares sums of pulse index / time */
    /* line grid */
    uint8_t grid;                   /* 1 when ls/lfrac/P are valid */
    uint32_t ls; float lfrac; float P;
    uint16_t j; float acc; uint16_t cnt;
    uint8_t row[WEFAX_WIDTH];
    uint16_t lines_out, ph_lines;
    /* held lines */
    uint8_t hq[HOLD_N][WEFAX_WIDTH];
    uint32_t hq_start[HOLD_N];
    uint8_t hn;
    uint16_t next_y;
    uint16_t rgb[WEFAX_WIDTH];
    uint16_t hist[WEFAX_HIST];
    float ring[RING_N];
} wefax_t;

static wefax_t* volatile g_w;

uint32_t Wefax_WorkBytes(void) { return (uint32_t)sizeof(wefax_t) + 8u; }

static inline uint8_t clamp8(float v)
{
    if (v < 0.0f) { return 0u; }
    if (v > 255.0f) { return 255u; }
    return (uint8_t)(v + 0.5f);
}

static float median3(float a, float b, float c)
{
    float t;
    if (a > b) { t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return a > b ? a : b;
}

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

static void emit_held(wefax_t* w)
{
    uint16_t k;
    for (k = 0; k < WEFAX_WIDTH; k++) {
        uint8_t g = w->hq[0][k];
        w->rgb[k] = (uint16_t)(((uint16_t)(g >> 3) << 11) | ((uint16_t)(g >> 2) << 5) | (uint16_t)(g >> 3));
    }
    if (w->cb) { w->cb(w->cbctx, w->next_y, w->rgb, (uint16_t)WEFAX_WIDTH); }
    w->next_y++;
    w->lines_out++;
    memmove(&w->hq[0][0], &w->hq[1][0], (HOLD_N - 1u) * WEFAX_WIDTH);
    memmove(&w->hq_start[0], &w->hq_start[1], (HOLD_N - 1u) * sizeof(uint32_t));
    w->hn--;
}

static void push_line(wefax_t* w, uint32_t start)
{
    if (w->hn >= HOLD_N) { emit_held(w); }
    memcpy(w->hq[w->hn], w->row, WEFAX_WIDTH);
    w->hq_start[w->hn] = start;
    w->hn++;
}

static void flush_all(wefax_t* w)
{
    while (w->hn) { emit_held(w); }
}

static void stop_found(wefax_t* w)
{
    /* keep held lines that ended before the stop signal started */
    uint32_t t = w->t450;
    while (w->hn && (int32_t)(w->hq_start[0] + (uint32_t)w->P - t) <= 240) { emit_held(w); }
    w->hn = 0u;
    w->stop_seen = 1u;
    w->state = WEFAX_DONE;
    w->grid = 0u;
}

static float chain_period(const wefax_t* w);

/* ---------------------------------------------------------------- lines */
static void line_done(wefax_t* w, uint32_t start)
{
    if (w->state == WEFAX_PHASING) {
        /* phasing line: a pulse at the start (about 5 %), the rest the other colour */
        float Lp = 0.05f * w->P;
        float pc = pos_diff(w->pc_last_i, w->pc_last_f, start, w->lfrac);
        float rest = 0.0f;
        uint16_t k;
        int pulse_ok;
        for (k = WEFAX_WIDTH / 16u; k < WEFAX_WIDTH; k++) { rest += (float)w->row[k]; }
        rest /= (float)(WEFAX_WIDTH - WEFAX_WIDTH / 16u);
        pulse_ok = (pc > 0.0f && pc < 0.2f * w->P + Lp) && (w->white_pulse ? rest < 70.0f : rest > 185.0f);
        if (pulse_ok) {
            float per = chain_period(w);
            w->ph_lines++;
            if (w->pc_n >= LOCK_N && per > 0.99f * w->P0 && per < 1.01f * w->P0) { w->P = per; }
            return;                                              /* grid is re-aligned by caller */
        }
        w->state = WEFAX_IMAGE;
        w->image_id++;
        w->lines_out = 0u; w->next_y = 0u; w->hn = 0u;
    }
    if (w->state == WEFAX_IMAGE) { push_line(w, start); }
}

static void grid_advance(wefax_t* w)
{
    uint32_t start = w->ls;
    float Lp = 0.05f * w->P;
    line_done(w, start);
    if (w->state == WEFAX_PHASING && w->pc_n >= 2u) {
        /* re-align to the newest pulse: next line starts one period after this pulse's start */
        uint32_t i = w->pc_last_i; float f = w->pc_last_f;
        pos_add(&i, &f, -0.5f * Lp + w->P);
        w->ls = i; w->lfrac = f;
    } else {
        pos_add(&w->ls, &w->lfrac, w->P);
    }
    w->j = 0u; w->acc = 0.0f; w->cnt = 0u;
}

static void pixel_sample(wefax_t* w, float f)
{
    float pxl = w->P * (1.0f / (float)WEFAX_WIDTH);
    float rel = (float)(int32_t)(w->n - 1u - w->ls) - w->lfrac;
    if (rel < 0.0f) { return; }
    while (w->j < WEFAX_WIDTH && rel >= (float)(w->j + 1u) * pxl) {
        float m = w->cnt ? w->acc / (float)w->cnt : 1500.0f;
        w->row[w->j] = clamp8((m - 1500.0f) * 0.31875f);
        w->j++; w->acc = 0.0f; w->cnt = 0u;
    }
    if (w->j >= WEFAX_WIDTH) {
        grid_advance(w);
        if (w->state == WEFAX_DONE) { return; }
        rel = (float)(int32_t)(w->n - 1u - w->ls) - w->lfrac;
        if (rel < 0.0f) { return; }
    }
    w->acc += f; w->cnt++;
}

/* ---------------------------------------------------------------- pulses */
static void ls_reset(wefax_t* w)
{
    w->ls_n = 1.0f; w->ls_sk = 0.0f; w->ls_skk = 0.0f; w->ls_st = 0.0f; w->ls_skt = 0.0f;
}

static void ls_add(wefax_t* w, float k, float t)
{
    w->ls_n += 1.0f; w->ls_sk += k; w->ls_skk += k * k; w->ls_st += t; w->ls_skt += k * t;
}

/* line period from the pulse chain: least squares slope (end points for < 3 pulses) */
static float chain_period(const wefax_t* w)
{
    float den = w->ls_n * w->ls_skk - w->ls_sk * w->ls_sk;
    if (w->ls_n >= 3.0f && den > 0.0f) { return (w->ls_n * w->ls_skt - w->ls_sk * w->ls_st) / den; }
    return pos_diff(w->pc_last_i, w->pc_last_f, w->pc_first_i, w->pc_first_f)
           / (float)(w->pc_n > 1u ? w->pc_n - 1u : 1u);
}

static void pulse_found(wefax_t* w, uint32_t cen_i, float cen_f)
{
    if (w->pc_n == 0u) {
        w->pc_first_i = cen_i; w->pc_first_f = cen_f; w->pc_n = 1u; ls_reset(w);
    } else {
        float d = pos_diff(cen_i, cen_f, w->pc_last_i, w->pc_last_f);
        float k = floorf(d / w->P0 + 0.5f);
        if (k >= 1.0f && k <= 3.0f && fabsf(d - k * w->P0) < 0.01f * w->P0 * k) {
            /* missed pulses inside the chain are bridged but counted as one line each */
            if (w->pc_n < 200u) { w->pc_n = (uint8_t)(w->pc_n + (uint8_t)k); }
            ls_add(w, (float)(w->pc_n - 1u), pos_diff(cen_i, cen_f, w->pc_first_i, w->pc_first_f));
        } else {
            w->pc_first_i = cen_i; w->pc_first_f = cen_f; w->pc_n = 1u; ls_reset(w);
        }
    }
    w->pc_last_i = cen_i; w->pc_last_f = cen_f;
    if (w->state == WEFAX_START_TONE || w->state == WEFAX_PHASING) {
        if (!w->grid && w->pc_n >= LOCK_N) {
            float per = chain_period(w);
            w->P = (per > 0.99f * w->P0 && per < 1.01f * w->P0) ? per : w->P0;
            w->ls = cen_i; w->lfrac = cen_f;
            pos_add(&w->ls, &w->lfrac, -0.025f * w->P0 + w->P);
            w->grid = 1u; w->j = 0u; w->acc = 0.0f; w->cnt = 0u;
            w->state = WEFAX_PHASING;
            w->ph_lines = w->pc_n;
        }
    }
}

/* Both kinds of phasing lines are on the air: a white pulse on black lines (Australia's BoM: white 25 ms,
 * black 475 ms; fldigi's normal case) and the inverse. up to 2.8 only the second was known. */
static void pulse_tracker(wefax_t* w, float bm, uint8_t k)
{
    float Lp = 0.05f * w->P0;
    float wt = k ? bm - 1900.0f : 1900.0f - bm;
    if (wt > 0.0f) {
        if (!w->run[k].act) { w->run[k].act = 1u; w->run[k].start = w->n - 1u; w->run[k].sw = 0.0f; w->run[k].sx = 0.0f; }
        w->run[k].sw += wt;
        w->run[k].sx += wt * (float)(w->n - 1u - w->run[k].start);
        w->run[k].gap = 0u;
    } else if (w->run[k].act) {
        if (++w->run[k].gap >= 6u) {
            uint32_t end = w->n - 1u - w->run[k].gap;
            float len = (float)(end - w->run[k].start + 1u);
            w->run[k].act = 0u;
            if (len > 0.5f * Lp && len < 1.6f * Lp && w->run[k].sw > 0.0f &&
                (w->state == WEFAX_START_TONE || w->state == WEFAX_PHASING)) {
                uint32_t ci = w->run[k].start; float cf = 0.0f;
                pos_add(&ci, &cf, w->run[k].sx / w->run[k].sw - 0.5f * (float)(BOX_N - 1u));   /* centroid, minus boxcar delay */
                w->white_pulse = k;
                pulse_found(w, ci, cf);
            }
        }
    }
}

/* ---------------------------------------------------------------- tones */
static void goertzel_block(wefax_t* w)
{
    float N = (float)GBLK;
    float p3 = w->a1 * w->a1 + w->a2 * w->a2 - w->c300 * w->a1 * w->a2;
    float p4 = w->b1 * w->b1 + w->b2 * w->b2 - w->c450 * w->b1 * w->b2;
    uint8_t h3 = 0u, h4 = 0u;
    if (w->en > N * 100.0f * 100.0f) {
        h3 = (uint8_t)(2.0f * p3 > 0.30f * N * w->en);
        h4 = (uint8_t)(2.0f * p4 > 0.30f * N * w->en);
    }
    if (h3) { w->sc300 += 2; if (w->sc300 > 24) { w->sc300 = 24; } w->miss300 = 0u; }
    else { if (w->sc300 > 0) { w->sc300--; } w->miss300++; }
    if (h4) {
        if (w->sc450 == 0) { w->t450 = w->n - GBLK; }
        w->sc450 += 2; if (w->sc450 > 24) { w->sc450 = 24; }
    } else if (w->sc450 > 0) { w->sc450--; }
    w->a1 = w->a2 = w->b1 = w->b2 = w->en = 0.0f;
    w->gcnt = 0u;

    for (uint16_t i = 0; i < WEFAX_HIST; i++) { w->hist[i] = (uint16_t)(w->hist[i] - (w->hist[i] >> 3)); }
    /* a new picture: also after the previous one, whose stop signal may have been lost */
    if (w->sc300 >= 16 && (w->state == WEFAX_IDLE || w->state == WEFAX_DONE || (w->state == WEFAX_IMAGE && w->lines_out > 100u))) {
        flush_all(w);
        w->state = WEFAX_START_TONE; w->pc_n = 0u; w->grid = 0u; w->stop_seen = 0u;
    }
    if ((w->state == WEFAX_IMAGE) && w->sc450 >= 16) { stop_found(w); }
    if (w->state == WEFAX_PHASING && w->sc450 >= 16) { w->state = WEFAX_DONE; w->grid = 0u; w->stop_seen = 1u; }
}

/* ---------------------------------------------------------------- per sample */
static void process_sample(wefax_t* w, float x)
{
    float f = Sfm_Process(&w->fm, x);
    float fm = median3(w->f2, w->f1, f);
    float bm, d, s0;
    w->f2 = w->f1; w->f1 = f;
    if (fm < 1000.0f) { fm = 1000.0f; } else if (fm > 2800.0f) { fm = 2800.0f; }
    w->n++;
    if (fm >= 1100.0f && fm < 2700.0f) { w->hist[(uint32_t)((fm - 1100.0f) * 0.04f)] += 4u; }
    /* mean over 2.7 ms (the pulses last 25 ms or more); 8 samples lost the pulses below 8 dB */
    w->bsum += fm - w->bx[w->bxi];
    w->bx[w->bxi] = fm; w->bxi = (uint8_t)((w->bxi + 1u) & (BOX_N - 1u));
    bm = w->bsum * (1.0f / (float)BOX_N);
    /* Goertzel on the demodulated frequency */
    d = fm - 1900.0f;
    s0 = d + w->c300 * w->a1 - w->a2; w->a2 = w->a1; w->a1 = s0;
    s0 = d + w->c450 * w->b1 - w->b2; w->b2 = w->b1; w->b1 = s0;
    w->en += d * d;
    if (++w->gcnt >= GBLK) { goertzel_block(w); }

    pulse_tracker(w, bm, 0u);
    pulse_tracker(w, bm, 1u);
    if (w->grid && (w->state == WEFAX_PHASING || w->state == WEFAX_IMAGE)) { pixel_sample(w, fm); }
}

/* ---------------------------------------------------------------- API */
bool Wefax_Start(void* mem, uint32_t bytes, Wefax_LineCb line_cb, void* ctx, uint8_t lpm)
{
    uintptr_t a = ((uintptr_t)mem + 7u) & ~(uintptr_t)7u;
    wefax_t* w;
    uint32_t pad = (uint32_t)(a - (uintptr_t)mem);
    if (mem == 0 || bytes < pad + (uint32_t)sizeof(wefax_t)) { return false; }
    if (lpm != 60u && lpm != 90u && lpm != 120u) { return false; }
    g_w = 0;
    w = (wefax_t*)a;
    memset(w, 0, sizeof(*w));
    w->cb = line_cb; w->cbctx = ctx; w->fullscale = 1.0f; w->lpm = lpm;
    w->P0 = FS_HZ * 60.0f / (float)lpm;
    w->P = w->P0;
    Sfm_Init(&w->fm, FS_HZ, 1900.0f, 900.0f);
    w->f1 = w->f2 = 1900.0f;
    {
        uint8_t i;
        for (i = 0; i < BOX_N; i++) { w->bx[i] = 1900.0f; }
        w->bsum = (float)BOX_N * 1900.0f;
    }
    w->c300 = 2.0f * cosf(2.0f * 3.14159265f * 20.0f / (float)GBLK);
    w->c450 = 2.0f * cosf(2.0f * 3.14159265f * 30.0f / (float)GBLK);
    w->state = WEFAX_IDLE;
    g_w = w;
    return true;
}

void Wefax_Stop(void) { g_w = 0; }
void Wefax_SetClock(uint32_t (*now_us)(void)) { if (g_w) { g_w->clock = now_us; } }
void Wefax_SetInputFullScale(float fs) { if (g_w && fs > 0.0f) { g_w->fullscale = fs; } }

void Wefax_IsrRx12k(const float* s, int n)
{
    wefax_t* w = g_w;
    uint32_t h;
    int i;
    if (!w) { return; }
    h = w->head;
    for (i = 0; i < n; i++) { w->ring[(h + (uint32_t)i) & RING_M] = s[i]; }
    w->head = h + (uint32_t)n;
}

void Wefax_ForceStart(void)
{
    wefax_t* w = g_w;
    if (!w) { return; }
    w->state = WEFAX_IMAGE; w->image_id++;
    w->lines_out = 0u; w->next_y = 0u; w->hn = 0u; w->stop_seen = 0u;
    w->P = w->P0;
    w->ls = w->n; w->lfrac = 0.0f; w->j = 0u; w->acc = 0.0f; w->cnt = 0u; w->grid = 1u;
}

void Wefax_ForceStop(void)
{
    wefax_t* w = g_w;
    if (!w) { return; }
    flush_all(w);
    w->state = WEFAX_DONE; w->grid = 0u;
}

void Wefax_Nudge(int32_t samples)
{
    wefax_t* w = g_w;
    if (w) { w->ls += (uint32_t)samples; }
}

void Wefax_NudgeLine(float part)
{
    wefax_t* w = g_w;
    if (w) { Wefax_Nudge((int32_t)(part * w->P)); }
}

void Wefax_Hist(uint8_t out[WEFAX_HIST])
{
    const wefax_t* w = g_w;
    uint32_t top = 400u;                /* so that silence does not fill the graph */
    memset(out, 0, WEFAX_HIST);
    if (!w) { return; }
    for (uint32_t i = 0; i < WEFAX_HIST; i++) { if (w->hist[i] > top) { top = w->hist[i]; } }
    for (uint32_t i = 0; i < WEFAX_HIST; i++) { out[i] = (uint8_t)(w->hist[i] * 255u / top); }
}

void Wefax_Step(uint32_t budget_us)
{
    wefax_t* w = g_w;
    uint32_t t_start = 0u, spent, head, cnt = 0u, l0;
    if (!w) { return; }
    head = w->head;
    if (head - w->tail > RING_N - 64u) { w->overruns++; w->tail = head - RING_N / 2u; }
    if (w->clock) { t_start = w->clock(); }
    l0 = w->lines_out;
    while (w->tail != head) {
        process_sample(w, w->ring[w->tail & RING_M]);
        w->tail++;
        cnt++;
        if ((cnt & 15u) == 0u) {
            if (w->clock) { spent = w->clock() - t_start; }
            else { spent = cnt * COST_SAMPLE_US + (w->lines_out - l0) * COST_LINE_US; }
            if (spent >= budget_us) { break; }
        }
    }
}

void Wefax_Status(Wefax_Status_t* st)
{
    wefax_t* w = g_w;
    memset(st, 0, sizeof(*st));
    if (!w) { return; }
    st->state = w->state;
    st->lpm = w->lpm;
    st->line = w->lines_out;
    st->phasing_lines = w->ph_lines;
    st->stop_seen = w->stop_seen;
    st->image_id = w->image_id;
    st->overruns = w->overruns;
    st->clock_ppm = (int16_t)((w->P / w->P0 - 1.0f) * 1.0e6f);
    {
        float rms = sqrtf(w->fm.pwr) / w->fullscale;
        float db = rms > 1e-6f ? 20.0f * log10f(rms * 2.0f) : -120.0f;
        float p = (db + 60.0f) * (100.0f / 60.0f);
        st->level_pct = (uint8_t)(p < 0.0f ? 0.0f : (p > 100.0f ? 100.0f : p));
    }
}
