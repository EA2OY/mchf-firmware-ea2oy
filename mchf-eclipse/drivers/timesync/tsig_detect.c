/* EA2OY fork - time-signal minute-marker detector. GPLv3. See tsig_detect.h. */
#include "tsig_detect.h"
#include "timesync.h"
#include <math.h>

#if defined(_MSC_VER)
  #include <intrin.h>
  #define TSIG_BARRIER() _ReadWriteBarrier()
#else
  #define TSIG_BARRIER() __asm volatile("" ::: "memory")
#endif

#define RING_MASK        (TSIG_RING - 1u)
#define PI_F             3.14159265f
#define Q_PER_OCTAVE     16.0f

/* detection parameters */
#define WARMUP_BINS      40u
#define Z_ON             6.0f      /* pulse start: two bins above this x noise (about 7.8 dB) */
#define Z_HOLD           2.5f      /* pulse hold */
#define MISS_MAX         3u        /* bins of dropout tolerated inside a pulse */
#define CONFIRM_BINS     6u
#define NOISE_FAST_BINS  50u
#define NOISE_ALPHA      (1.0f / 150.0f)
#define MAX_PULSE_BINS   200u      /* longer = carrier */
#define PULSE_MAX        12u
#define BINS_PER_STEP    48u

/* ================= ISR side ================= */
static volatile uint8_t  i_arm, i_run, i_started;
static volatile uint32_t i_head;
static uint64_t i_start_f;
static float    i_coef[3];
static float    i_s1[3], i_s2[3];
static uint16_t i_cnt;
static int16_t  i_ring[TSIG_RING][2];

static int16_t quant(float p)
{
    float v = Q_PER_OCTAVE * log2f(p + 1e-30f);
    if (v > 32000.0f) { v = 32000.0f; }
    if (v < -32000.0f) { v = -32000.0f; }
    return (int16_t)v;
}

void Tsig_FeedBlock12k(const float *x, uint32_t n)
{
    if (!i_run) {
        if (!i_arm) { return; }
        i_arm = 0;
        i_cnt = 0; i_head = 0;
        for (int k = 0; k < 3; k++) { i_s1[k] = 0.0f; i_s2[k] = 0.0f; }
        i_start_f = Timesync_FramesIsr() - TSIG_BLOCK_FRAMES;
        TSIG_BARRIER();
        i_started = 1;
        i_run = 1;
    }
    for (uint32_t i = 0; i < n; i++) {
        const float v = x[i];
        for (int k = 0; k < 3; k++) {
            const float s0 = v + i_coef[k] * i_s1[k] - i_s2[k];
            i_s2[k] = i_s1[k];
            i_s1[k] = s0;
        }
        if (++i_cnt >= TSIG_BIN_SAMPLES) {
            float p[3];
            for (int k = 0; k < 3; k++) {
                p[k] = i_s1[k] * i_s1[k] + i_s2[k] * i_s2[k] - i_coef[k] * i_s1[k] * i_s2[k];
                i_s1[k] = 0.0f; i_s2[k] = 0.0f;
            }
            i_cnt = 0;
            const uint32_t h = i_head;
            i_ring[h & RING_MASK][0] = quant(p[0]);
            i_ring[h & RING_MASK][1] = quant(0.5f * (p[1] + p[2]));
            TSIG_BARRIER();
            i_head = h + 1u;
        }
    }
}

/* ================= main side ================= */
typedef struct { int32_t start; uint16_t len_ms; uint8_t snr; uint8_t used; } pulse_t;

static tsig_status_t g_st;
static pulse_t   g_pl[PULSE_MAX];
static uint8_t   g_pl_n;
static uint64_t  m_start_f;
static uint32_t  m_tail;
static uint8_t   m_have_start;
static uint16_t  m_tone;
static float     m_noise;
static float     m_zh[16];
/* run tracker */
static uint8_t   m_in_pulse, m_miss, m_confirmed;
static uint32_t  m_c, m_on_count, m_last_on;
static float     m_onset;          /* refined onset, frames since start */
static float     m_zon;
static float     m_prev_z;         /* previous bin z (for the 2-bin start rule) */

static float frames_per_ms(void) { return (float)TIMESYNC_FRAMES_PER_MS; }

void Tsig_Stop(void)
{
    i_arm = 0; i_run = 0;
    if (g_st.state == TSIG_SEARCHING) { g_st.state = TSIG_IDLE; }
}

void Tsig_Start(tsig_mode_t mode, uint16_t tone_hz, uint16_t timeout_s)
{
    i_run = 0; i_arm = 0; i_started = 0;
    if (tone_hz < 600u) { tone_hz = 600u; }          /* keep the reference bins at >= 200 Hz */
    if (tone_hz > 2500u) { tone_hz = 2500u; }
    m_tone = tone_hz;
    const float f[3] = { (float)tone_hz, (float)tone_hz - 400.0f, (float)tone_hz + 400.0f };
    for (int k = 0; k < 3; k++) { i_coef[k] = 2.0f * cosf(2.0f * PI_F * f[k] / 12000.0f); }

    g_st.state = TSIG_SEARCHING; g_st.mode = mode;
    g_st.confidence = 0; g_st.snr_db = 0; g_st.pulses = 0; g_st.train = 0; g_st.carrier = 0;
    g_st.elapsed_s = 0; g_st.timeout_s = timeout_s; g_st.overruns = 0;
    g_st.minute_frames = 0; g_st.applied_delta_ms = 0;
    g_pl_n = 0; m_tail = 0; m_have_start = 0; m_noise = 0.0f;
    m_in_pulse = 0; m_miss = 0; m_confirmed = 0; m_prev_z = 0.0f;
    for (int k = 0; k < 16; k++) { m_zh[k] = 1.0f; }
    TSIG_BARRIER();
    i_arm = 1;
}

const tsig_status_t *Tsig_Status(void) { return &g_st; }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Sub-bin onset estimate in frames since start. c = first detected bin, idx = newest bin. */
static float refine_onset(uint32_t c, uint32_t idx, float z_on)
{
    int32_t lo = (int32_t)c - 8;
    if (lo < 0) { lo = 0; }
    if ((int32_t)idx - lo > 15) { lo = (int32_t)idx - 15; }
    const float mid = 0.5f * (1.0f + z_on);
    const float cap = 2.0f * z_on;
    float s = 0.0f, best = -1e30f;
    int32_t kb = (int32_t)c;
    for (int32_t j = (int32_t)idx; j >= lo; j--) {
        float z = m_zh[(uint32_t)j & 15u];
        if (z > cap) { z = cap; }
        s += z - mid;
        if (s > best) { best = s; kb = j; }
    }
    float sumf = 0.0f;
    for (int32_t j = kb - 2; j <= kb + 1; j++) {
        float f;
        if (j < lo) { f = 0.0f; }
        else if (j > (int32_t)idx) { f = 1.0f; }
        else { f = clampf(sqrtf(fmaxf(0.0f, m_zh[(uint32_t)j & 15u] - 1.0f) / (z_on - 1.0f)), 0.0f, 1.0f); }
        sumf += f;
    }
    return (float)(kb + 2) * (float)TSIG_BIN_FRAMES - (float)TSIG_BIN_FRAMES * sumf;
}

/* ---- lock handling ---- */
static void finish_lock(tsrc_t src, int32_t boundary_rel, uint8_t conf)
{
    const int32_t delay = (int32_t)(TSIG_PATH_DELAY_MS * TIMESYNC_FRAMES_PER_MS);
    const int64_t mf = (int64_t)m_start_f + boundary_rel - delay;
    const int32_t prop = (src == TSRC_RWM) ? TSIG_PROP_DELAY_RWM_MS : TSIG_PROP_DELAY_WWV_MS;
    g_st.minute_frames = (uint64_t)mf;
    const int64_t t_est = (int64_t)Timesync_FramesToMs((uint64_t)mf);   /* what our clock says at the edge */
    const int64_t minute = ((t_est - prop + 30000) / 60000) * 60000;    /* nearest true minute          */
    const int64_t delta = minute + prop - t_est;
    g_st.applied_delta_ms = (int32_t)delta;
    g_st.confidence = conf;
    g_st.state = TSIG_LOCKED;
    i_run = 0;
    Timesync_NudgeUnc((int32_t)delta, src, (conf >= 80) ? 40u : 80u);
}

static int popcount32(uint32_t v) { int c = 0; while (v) { v &= v - 1u; c++; } return c; }

static void eval_rwm(void)
{
    for (uint8_t i = 0; i < g_pl_n; i++) {
        const pulse_t *L = &g_pl[i];
        if (L->len_ms < 350u || L->len_ms > 650u) { continue; }
        uint32_t mask = 0;
        float sum_res = 0.0f, sum_sq = 0.0f;
        int cnt = 0;
        for (uint8_t j = 0; j < g_pl_n; j++) {
            const pulse_t *P = &g_pl[j];
            if (j == i || P->len_ms < 50u || P->len_ms > 170u) { continue; }
            const int32_t d = P->start - L->start;
            int32_t k = (d >= 0) ? (d + 24000) / 48000 : -((-d + 24000) / 48000);
            const int32_t res = d - k * 48000;
            if (k == 0 || k < -15 || k > 15 || res > 1440 || res < -1440) { continue; }
            const uint32_t bit = 1u << (uint32_t)(k + 16);
            if (mask & bit) { continue; }
            mask |= bit;
            sum_res += (float)res; sum_sq += (float)res * (float)res; cnt++;
        }
        g_st.train = (uint8_t)popcount32(mask);
        if (cnt < 5) { continue; }
        const float n1 = (float)(cnt + 1);
        const float mean = sum_res / n1;
        const float var = fmaxf(0.0f, sum_sq / n1 - mean * mean);
        const float rms_ms = sqrtf(var) / frames_per_ms();
        const float snr = (float)L->snr;
        const float cf = 40.0f * fminf((float)cnt, 8.0f) / 8.0f + 30.0f * fminf(snr, 15.0f) / 15.0f
                       + 30.0f * (1.0f - fminf(rms_ms, 30.0f) / 30.0f);
        const uint8_t conf = (uint8_t)clampf(cf, 0.0f, 100.0f);
        g_st.confidence = conf;
        if (conf >= TSIG_MIN_CONF) {
            finish_lock(TSRC_RWM, L->start + (int32_t)lroundf(mean), conf);
            return;
        }
    }
}

static void eval_wwv(void)
{
    const pulse_t *P = &g_pl[g_pl_n - 1u];
    const float snr = (float)P->snr;
    const int32_t len_err = (int32_t)P->len_ms - 800;
    float cf = 30.0f + 25.0f * fminf(snr, 15.0f) / 15.0f + ((len_err > -40 && len_err < 40) ? 15.0f : 0.0f);
    g_st.confidence = (uint8_t)clampf(cf, 0.0f, 100.0f);
    for (uint8_t i = 0; i + 1u < g_pl_n; i++) {
        const int32_t d = P->start - g_pl[i].start;
        const int32_t k = (d + 1440000) / 2880000;                  /* 60 s = 2 880 000 frames */
        const int32_t res = d - k * 2880000;
        if (k >= 1 && k <= 4 && res >= -1920 && res <= 1920) {
            const int32_t b = P->start - res / 2;                   /* mean of both minute edges */
            cf += 30.0f;
            const uint8_t conf = (uint8_t)clampf(cf, 0.0f, 100.0f);
            if (conf >= TSIG_MIN_CONF) { finish_lock(TSRC_WWV, b, conf); }
            return;
        }
    }
#if !TSIG_WWV_REQUIRE_PAIR
    if (g_st.confidence >= TSIG_MIN_CONF) { finish_lock(TSRC_WWV, P->start, g_st.confidence); }
#endif
}

static void pulse_done(int32_t start, uint16_t len_ms, uint8_t snr)
{
    g_st.snr_db = snr;
    const bool rwm = (g_st.mode == TSIG_MODE_RWM);
    const bool ok = rwm ? ((len_ms >= 50u && len_ms <= 170u) || (len_ms >= 350u && len_ms <= 650u))
                        : (len_ms >= 700u && len_ms <= 900u);
    if (!ok) { return; }
    if (g_pl_n >= PULSE_MAX) {
        for (uint8_t i = 1; i < PULSE_MAX; i++) { g_pl[i - 1u] = g_pl[i]; }
        g_pl_n = PULSE_MAX - 1u;
    }
    g_pl[g_pl_n].start = start; g_pl[g_pl_n].len_ms = len_ms; g_pl[g_pl_n].snr = snr; g_pl[g_pl_n].used = 0;
    g_pl_n++;
    if (g_st.pulses < 255u) { g_st.pulses++; }
    if (rwm) { eval_rwm(); } else { eval_wwv(); }
}

static void end_pulse(void)
{
    if (m_confirmed && m_on_count < MAX_PULSE_BINS) {
        const float end_f = (float)(m_last_on + 1u) * (float)TSIG_BIN_FRAMES;
        const float len_ms = (end_f - m_onset) / frames_per_ms();
        const float zs = fmaxf(m_zon - 1.0f, 1.0f);
        const int snr = (int)(10.0f * log10f(zs) + 0.5f);
        pulse_done((int32_t)lroundf(m_onset), (uint16_t)clampf(len_ms, 0.0f, 65000.0f),
                   (uint8_t)(snr < 0 ? 0 : (snr > 60 ? 60 : snr)));
    }
    m_in_pulse = 0; m_confirmed = 0;
}

static void process_bin(uint32_t idx, int16_t qt, int16_t qr)
{
    const float pt = exp2f((float)qt / Q_PER_OCTAVE);
    const float pr = exp2f((float)qr / Q_PER_OCTAVE);
    if (idx == 0u || m_noise <= 0.0f) { m_noise = pr; }
    else {
        const float a = (idx < NOISE_FAST_BINS) ? 1.0f / (float)(idx + 1u) : NOISE_ALPHA;
        m_noise += a * (pr - m_noise);
    }
    const float z = pt / fmaxf(m_noise, 1e-30f);
    m_zh[idx & 15u] = z;
    if (idx < WARMUP_BINS) { m_prev_z = z; return; }

    if (!m_in_pulse) {
        if (z >= Z_ON && m_prev_z >= Z_ON) {
            m_in_pulse = 1; m_c = idx - 1u; m_on_count = 2; m_miss = 0; m_last_on = idx; m_confirmed = 0;
        }
    } else {
        if (z >= Z_HOLD) { m_on_count++; m_miss = 0; m_last_on = idx; }
        else { m_miss++; }
        if (!m_confirmed && m_on_count >= CONFIRM_BINS) {
            float sum = 0.0f; int cn = 0;
            for (uint32_t j = (idx - m_c > 15u) ? idx - 15u : m_c + 1u; j <= idx; j++) {
                const float zz = m_zh[j & 15u];
                if (zz >= Z_HOLD) { sum += fminf(zz, 1000.0f); cn++; }
            }
            m_zon = (cn > 0) ? sum / (float)cn : Z_ON;
            if (m_zon < Z_HOLD + 0.5f) { m_zon = Z_HOLD + 0.5f; }
            m_onset = refine_onset(m_c, idx, m_zon);
            m_confirmed = 1;
        }
        if (m_on_count > MAX_PULSE_BINS) { g_st.carrier = 1; }
        if (m_miss >= MISS_MAX) { end_pulse(); }
    }
    m_prev_z = z;
}

tsig_state_t Tsig_Step(void)
{
    if (g_st.state != TSIG_SEARCHING) { return g_st.state; }
    if (!i_started) { return g_st.state; }
    if (!m_have_start) { m_start_f = i_start_f; m_have_start = 1; }

    uint32_t head = i_head;
    if (head - m_tail > TSIG_RING - 4u) {            /* main loop too slow: drop, resync */
        m_tail = head; m_in_pulse = 0; m_confirmed = 0;
        if (g_st.overruns < 65535u) { g_st.overruns++; }
        return g_st.state;
    }
    uint32_t budget = BINS_PER_STEP;
    while (m_tail != head && budget-- > 0u) {
        const uint32_t i = m_tail & RING_MASK;
        const int16_t qt = i_ring[i][0], qr = i_ring[i][1];
        if (i_head - m_tail > TSIG_RING - 2u) { break; }        /* overwritten meanwhile; resync next call */
        process_bin(m_tail, qt, qr);
        m_tail++;
        if (g_st.state != TSIG_SEARCHING) { return g_st.state; }
    }
    g_st.elapsed_s = (uint16_t)(m_tail / 100u);
    if (g_st.timeout_s != 0u && g_st.elapsed_s >= g_st.timeout_s) {
        g_st.state = TSIG_TIMEOUT;
        i_run = 0;
    }
    return g_st.state;
}
