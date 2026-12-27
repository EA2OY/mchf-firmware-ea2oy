/* EA2OY fork - Tools screens: SWR Analyzer, FT8 Prop Scanner, Sun & Battery. GPLv3. */
#ifndef GFX_SIM
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "tools_screens.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "timesync_util.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef GFX_SIM
#include "uhsdr_board.h"
#include "uhsdr_keypad.h"
#include "ui_rotary.h"
#else
enum {
    BUTTON_F3_PRESSED = 9,
    BUTTON_F1_PRESSED = 10,
    BUTTON_F2_PRESSED = 11,
    BUTTON_F4_PRESSED = 12,
    BUTTON_F5_PRESSED = 14
};
enum { ENC1 = 0, ENC2 = 1, ENC3 = 2, ENCFREQ = 3 };
#endif

#define TOOLS_PI 3.14159265f

static int softkey_hit(int x, int y)
{
    if (y < WIDGET_SOFTKEY_Y || y >= GFX_SCR_H) {
        return -1;
    }
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) {
        int x0 = 1 + i * (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (x >= x0 && x < x0 + WIDGET_SOFTKEY_W) {
            return i;
        }
    }
    return -1;
}

static char upper_ch(char c)
{
    if (c >= 'a' && c <= 'z') {
        return (char)(c - ('a' - 'A'));
    }
    return c;
}

static float clampf_val(float v, float lo, float hi)
{
    if (v < lo) { return lo; }
    if (v > hi) { return hi; }
    return v;
}

static void fmt_mhz_khz(char* buf, size_t sz, uint32_t hz)
{
    unsigned mhz = (unsigned)(hz / 1000000u);
    unsigned khz = (unsigned)((hz % 1000000u) / 1000u);
    snprintf(buf, sz, "%u.%03u", mhz, khz);
}

static void fmt_swr(char* buf, size_t sz, uint16_t swr_x100)
{
    if (swr_x100 < 100u) {
        snprintf(buf, sz, "---");
        return;
    }
    unsigned whole = (unsigned)(swr_x100 / 100u);
    unsigned frac  = (unsigned)(swr_x100 % 100u);
    snprintf(buf, sz, "%u.%02u", whole, frac);
}

/* ================================================================ 1. SWR Analyzer */

#define SWR_HDR_Y      0
#define SWR_HDR_H      19
#define SWR_INFO_Y     20
#define SWR_INFO_H     22
#define SWR_GX         30
#define SWR_GY         46
#define SWR_GW         284
#define SWR_GH         132
#define SWR_XAXIS_Y    180
#define SWR_STATUS_Y   198
#define SWR_STATUS_H   19

static ToolsSwrCallbacks swr_cb;
static ToolsSwrState     swr_st = {
    .mode        = TOOLS_SWR_IDLE,
    .band_min_hz = 14000000u,
    .band_max_hz = 14350000u,
    .span_min_hz = 14000000u,
    .span_max_hz = 14350000u,
    .center_hz   = 14175000u,
    .span_mode   = 0u,
    .npoints     = TOOLS_SWR_DEFAULT_PTS,
    .t1_band_id  = T1_BAND_20M
};
static bool swr_screen_active;
static bool swr_dirty_all = true;
static bool swr_dirty_graph = true;
static bool swr_dirty_info = true;
static bool swr_dirty_keys = true;
static float swr_t1_target_w = T1_LIM_DEFAULT_TARGET_W;

void Tools_SwrSetT1TargetWatts(float watts)
{
    if (watts < T1_LIM_MIN_TARGET_W) { watts = T1_LIM_MIN_TARGET_W; }
    if (watts > T1_LIM_MAX_TARGET_W) { watts = T1_LIM_MAX_TARGET_W; }
    swr_t1_target_w = watts;
}

static uint32_t swr_point_freq(uint8_t idx)
{
    if (swr_st.npoints <= 1u) {
        return swr_st.span_min_hz;
    }
    uint64_t span = (uint64_t)(swr_st.span_max_hz - swr_st.span_min_hz);
    return (uint32_t)(swr_st.span_min_hz + (span * (uint64_t)idx) / (uint64_t)(swr_st.npoints - 1u));
}

static void swr_recompute_span(void)
{
    uint32_t span = 0u;
    switch (swr_st.span_mode) {
    case 1: span = 200000u; break;
    case 2: span = 100000u; break;
    case 3: span = 50000u;  break;
    default:
        swr_st.span_min_hz = swr_st.band_min_hz;
        swr_st.span_max_hz = swr_st.band_max_hz;
        return;
    }
    uint32_t half = span / 2u;
    swr_st.span_min_hz = (swr_st.center_hz > half) ? (swr_st.center_hz - half) : swr_st.band_min_hz;
    swr_st.span_max_hz = swr_st.center_hz + half;
    if (swr_st.span_min_hz < swr_st.band_min_hz) { swr_st.span_min_hz = swr_st.band_min_hz; }
    if (swr_st.span_max_hz > swr_st.band_max_hz) { swr_st.span_max_hz = swr_st.band_max_hz; }
    if (swr_st.span_max_hz <= swr_st.span_min_hz) {
        swr_st.span_min_hz = swr_st.band_min_hz;
        swr_st.span_max_hz = swr_st.band_max_hz;
    }
}

static void swr_recalc_min(void)
{
    uint16_t best = 0xFFFFu;
    uint8_t  best_i = 0u;
    for (uint8_t i = 0u; i < swr_st.npoints; i++) {
        uint16_t v = swr_st.swr_x100[i];
        if (v >= 100u && v < best) {
            best = v;
            best_i = i;
        }
    }
    if (best < 0xFFFFu) {
        swr_st.min_idx      = best_i;
        swr_st.min_swr_x100 = best;
        swr_st.min_freq_hz  = swr_point_freq(best_i);
    } else {
        swr_st.min_idx      = 0u;
        swr_st.min_swr_x100 = 0u;
        swr_st.min_freq_hz  = swr_st.center_hz;
    }
}

void Tools_SwrSetCallbacks(const ToolsSwrCallbacks* cb)
{
    if (cb) { swr_cb = *cb; }
    else    { memset(&swr_cb, 0, sizeof swr_cb); }
}

static void swr_clear_curve(void)
{
    memset(swr_st.swr_x100, 0, sizeof swr_st.swr_x100);
    swr_st.min_swr_x100 = 0u;
    swr_st.min_freq_hz  = 0u;
    swr_st.min_idx      = 0u;
    swr_st.mode         = TOOLS_SWR_IDLE;
    swr_dirty_graph = true;
    swr_dirty_info  = true;
}

void Tools_SwrConfigureBand(uint32_t band_min_hz, uint32_t band_max_hz, uint32_t center_hz)
{
    if (band_max_hz <= band_min_hz) {
        swr_st.no_band    = true;
        swr_st.center_hz  = center_hz;
        swr_st.t1_band_id = T1_BandFromFreqHz(center_hz);
        swr_clear_curve();
        swr_dirty_all = true;
        return;
    }
    if (swr_st.no_band || band_min_hz != swr_st.band_min_hz || band_max_hz != swr_st.band_max_hz) {
        swr_clear_curve();                  /* it belongs to another band */
        swr_st.cursor_idx = 0u;
    }
    swr_st.no_band     = false;
    swr_st.band_min_hz = band_min_hz;
    swr_st.band_max_hz = band_max_hz;
    swr_st.center_hz   = (center_hz >= band_min_hz && center_hz <= band_max_hz)
                         ? center_hz : (band_min_hz + (band_max_hz - band_min_hz) / 2u);
    swr_st.t1_band_id  = T1_BandFromFreqHz(swr_st.center_hz);
    if (swr_st.npoints == 0u || swr_st.npoints > TOOLS_SWR_MAX_POINTS) {
        swr_st.npoints = TOOLS_SWR_DEFAULT_PTS;
    }
    swr_recompute_span();
    swr_dirty_all = true;
}

void Tools_SwrSetPoints(const uint16_t* swr_x100, uint8_t count)
{
    if (!swr_x100 || count < 2u) {
        return;
    }
    if (count > TOOLS_SWR_MAX_POINTS) {
        count = TOOLS_SWR_MAX_POINTS;
    }
    memset(swr_st.swr_x100, 0, sizeof swr_st.swr_x100);
    memcpy(swr_st.swr_x100, swr_x100, (size_t)count * sizeof(uint16_t));
    swr_st.npoints    = count;
    swr_st.cursor_idx = (uint8_t)(count / 2u);
    swr_recalc_min();
    swr_st.mode = TOOLS_SWR_DONE;
    swr_dirty_graph = true;
    swr_dirty_info  = true;
    swr_dirty_keys  = true;
}

const ToolsSwrState* Tools_SwrState(void) { return &swr_st; }

static void start_point_limiter(bool for_t1)
{
    T1_LimiterCfg cfg;
    T1_LimiterInitTuneCfg(&cfg, swr_t1_target_w);
    if (!for_t1) {
        /* Analyzer sweep: allow high-SWR points to be measured safely at <= 1.0 W. One limiter for the whole sweep: it
         * keeps the power from point to point. The antenna that is not there is seen by the points themselves. */
        cfg.target_watts     = T1_LIM_DEFAULT_TARGET_W;
        cfg.max_swr_abort    = 1000.0f;
        cfg.max_refl_watts   = 1000.0f;
        cfg.drive_max        = 0.70f;
        cfg.timeout_ms       = 45000u;
    }
    T1_LimiterStart(&swr_st.limiter, &cfg);
}

/* The only way out of a sweep or a tune: carrier off first, then back to the operator's frequency. */
static void swr_finish(ToolsSwrMode mode, ToolsSwrWhy why)
{
    if (swr_cb.set_tx_drive) { swr_cb.set_tx_drive(false, 0.0f); }
    T1_LimiterStop(&swr_st.limiter);
    if (swr_st.away) {
        swr_st.away = false;
        if (swr_cb.set_freq_hz) { swr_cb.set_freq_hz(swr_st.home_hz); }
    }
    swr_st.was_t1 = swr_st.mode == TOOLS_SWR_T1_TUNING;
    swr_st.why    = (uint8_t)why;
    swr_st.mode   = mode;
    swr_dirty_graph = true;
    swr_dirty_info  = true;
    swr_dirty_keys  = true;
}

static void swr_go(uint32_t hz)
{
    if (!swr_st.away) { swr_st.home_hz = swr_st.center_hz; }
    swr_st.away = true;
    if (swr_cb.set_freq_hz) { swr_cb.set_freq_hz(hz); }
}

static void swr_begin_point(void)
{
    swr_st.point_elapsed_ms = 0u;
    swr_st.pt_ready = false;
    swr_st.pt_n     = 0u;
    swr_go(swr_point_freq(swr_st.sweep_idx));
    if (swr_cb.set_tx_drive) { swr_cb.set_tx_drive(true, swr_st.limiter.drive); }
}

void Tools_SwrStartSweep(void)
{
    if (swr_st.no_band) { return; }
    Tools_SwrStop();
    if (swr_st.npoints < 2u || swr_st.npoints > TOOLS_SWR_MAX_POINTS) {
        swr_st.npoints = TOOLS_SWR_DEFAULT_PTS;
    }
    swr_recompute_span();
    memset(swr_st.swr_x100, 0, sizeof swr_st.swr_x100);
    swr_st.sweep_idx        = 0u;
    swr_st.min_swr_x100     = 0u;
    swr_st.gaps             = 0u;
    swr_st.bad              = 0u;
    swr_st.warm             = false;
    swr_st.mode             = TOOLS_SWR_SWEEPING;
    start_point_limiter(false);
    swr_begin_point();
    swr_dirty_graph = true;
    swr_dirty_info  = true;
    swr_dirty_keys  = true;
}

void Tools_SwrStartT1Tune(void)
{
    if (swr_st.no_band) { return; }
    Tools_SwrStop();
    uint32_t f = swr_point_freq(swr_st.cursor_idx);
    swr_st.t1_band_id      = T1_BandFromFreqHz(f);
    swr_st.tune_settled_ms = 0u;
    swr_st.mode            = TOOLS_SWR_T1_TUNING;
    swr_st.t1_wait_ms      = 0u;
    swr_st.t1_keyed        = false;
    start_point_limiter(true);
    swr_go(f);
    if (swr_cb.on_t1_tune_start) { swr_cb.on_t1_tune_start(f, swr_st.t1_band_id); }
    /* the carrier is keyed in Tools_SwrStep once the TUNE hold is over */
    swr_dirty_info = true;
    swr_dirty_keys = true;
}

void Tools_SwrStop(void)
{
    const bool busy = swr_st.mode == TOOLS_SWR_SWEEPING || swr_st.mode == TOOLS_SWR_T1_TUNING;
    swr_finish(busy ? TOOLS_SWR_IDLE : swr_st.mode, (ToolsSwrWhy)swr_st.why);
}

/* Frequency change over: how long until the radio and the coupler can be believed, and the most a point may take. */
#define SWR_SETTLE_MS   40u
#define SWR_POINT_MS   500u
#define SWR_WARM_MS   2000u     /* the first one, that also has to find the power */
#define SWR_MAX_GAPS     3u
#define SWR_NO_ANT      25.0f
#define SWR_MAX_BAD     20u     /* points in a row like that: there is no antenna (a magnetic loop does come back) */

/* One new average of the coupler. Returns true when the point is over. */
static bool swr_sweep_point(uint32_t dt_ms, float fwd_w, float swr)
{
    static uint32_t calls;
    const float target = swr_st.limiter.cfg.target_watts;
    swr_st.point_elapsed_ms += dt_ms;
    if (swr_st.point_elapsed_ms < SWR_SETTLE_MS) { return false; }
    calls++;
    if (!swr_st.pt_ready) {                 /* what was being averaged has a bit of the previous point */
        swr_st.pt_ready = true;
        swr_st.pt_seq   = swr_cb.coupler_seq ? swr_cb.coupler_seq(true) : calls;
        return false;
    }
    const uint32_t seq = swr_cb.coupler_seq ? swr_cb.coupler_seq(false) : calls;
    if (seq != swr_st.pt_seq) {
        swr_st.pt_seq = seq;
        if (fwd_w >= 0.6f * target) { swr_st.warm = true; }
        if (swr_st.warm && swr >= 1.0f) { swr_st.pt_swr[swr_st.pt_n++] = swr; }
        if (swr_st.pt_n >= TOOLS_SWR_READS) {
            float a = swr_st.pt_swr[0], b = swr_st.pt_swr[1], c = swr_st.pt_swr[2];
            if (a > b) { const float x = a; a = b; b = x; }
            if (b > c) { b = c; }
            if (a > b) { b = a; }
            swr_st.swr_x100[swr_st.sweep_idx] = (uint16_t)(clampf_val(b, 1.0f, 99.0f) * 100.0f + 0.5f);
            swr_st.gaps = 0u;
            swr_st.bad  = b >= SWR_NO_ANT ? (uint8_t)(swr_st.bad + 1u) : 0u;
            return true;
        }
    }
    if (swr_st.point_elapsed_ms >= (swr_st.warm ? SWR_POINT_MS : SWR_WARM_MS)) {
        swr_st.swr_x100[swr_st.sweep_idx] = 0u;     /* a gap in the curve, never a made-up value */
        swr_st.gaps++;
        return true;
    }
    return false;
}

void Tools_SwrStep(uint32_t dt_ms)
{
    if (swr_st.mode != TOOLS_SWR_SWEEPING && swr_st.mode != TOOLS_SWR_T1_TUNING) {
        return;
    }
    if (dt_ms == 0u) { dt_ms = 10u; }

    if (swr_st.mode == TOOLS_SWR_T1_TUNING && !swr_st.t1_keyed) {
        swr_st.t1_wait_ms += dt_ms;
        if (swr_st.t1_wait_ms >= T1_CARRIER_DELAY_MS) {
            start_point_limiter(true);
            swr_st.t1_keyed = true;
            if (swr_cb.set_tx_drive) { swr_cb.set_tx_drive(true, swr_st.limiter.drive); }
        }
        return;
    }

    float fwd_w = 0.0f, swr = 1.0f;
    if (swr_cb.read_coupler) {
        if (!swr_cb.read_coupler(&fwd_w, &swr)) {
            return;
        }
    }
    swr_st.last_fwd_w = fwd_w;
    swr_st.last_swr   = swr;

    float drive = T1_LimiterStep(&swr_st.limiter, fwd_w, swr, dt_ms);
    if (!T1_LimiterIsActive(&swr_st.limiter)) {
        swr_finish(TOOLS_SWR_ABORTED, swr_st.limiter.state == T1_LIM_ABORT_SWR ? TOOLS_SWR_WHY_HIGH
                                      : fwd_w < 0.1f ? TOOLS_SWR_WHY_NO_POWER : TOOLS_SWR_WHY_TIMEOUT);
        return;
    }
    if (swr_cb.set_tx_drive) {
        swr_cb.set_tx_drive(true, drive);
    }

    if (swr_st.mode == TOOLS_SWR_SWEEPING) {
        if (swr_sweep_point(dt_ms, fwd_w, swr)) {
            swr_recalc_min();
            swr_dirty_graph = true;
            swr_dirty_info  = true;
            if (!swr_st.warm || swr_st.gaps >= SWR_MAX_GAPS) {
                swr_finish(TOOLS_SWR_ABORTED, TOOLS_SWR_WHY_NO_POWER);
            } else if (swr_st.bad >= SWR_MAX_BAD) {
                swr_finish(TOOLS_SWR_ABORTED, TOOLS_SWR_WHY_HIGH);
            } else if (++swr_st.sweep_idx >= swr_st.npoints) {
                swr_st.cursor_idx = swr_st.min_idx;
                swr_finish(TOOLS_SWR_DONE, TOOLS_SWR_WHY_NONE);
            } else {
                swr_begin_point();
            }
        }
    } else {
        /* T1 tuning: detect settled low SWR (<= 1.50 for T1_SETTLED_MS). */
        if (fwd_w >= 0.35f && swr >= 1.0f && swr <= 1.50f) {      /* 0 = not measured */
            swr_st.tune_settled_ms += dt_ms;
            if (swr_st.tune_settled_ms >= T1_SETTLED_MS) { swr_finish(TOOLS_SWR_DONE, TOOLS_SWR_WHY_NONE); }
        } else {
            swr_st.tune_settled_ms = 0u;
        }
        swr_dirty_info = true;
    }
}

static int swr_y_from_x100(uint16_t s)
{
    if (s < 100u) { s = 100u; }
    if (s > 500u) { s = 500u; }
    int py = (SWR_GH - 1) - (int)(((uint32_t)(s - 100u) * (uint32_t)(SWR_GH - 6)) / 400u);
    if (py < 1) { py = 1; }
    if (py >= SWR_GH) { py = SWR_GH - 1; }
    return py;
}

static void swr_draw_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, SWR_HDR_Y, GFX_SCR_W, SWR_HDR_H, t->panel);
    Gfx_Text(6, 2, "ANALIZ. ROE", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    int px = Gfx_TextWidth("ANALIZ. ROE", &Gfx_Font12) + 14;
    px += Widget_PillState(px, 2, 15, T1_BandName(swr_st.t1_band_id), &Gfx_Font10,
                           WPILL_ON, t->panel) + 6;

    const char* st_txt = "LISTO";
    uint8_t st_pill = WPILL_OFF;
    if (swr_st.mode == TOOLS_SWR_SWEEPING)      { st_txt = "BARR. 1W"; st_pill = WPILL_WARN; }
    else if (swr_st.mode == TOOLS_SWR_T1_TUNING){ st_txt = "TUNE T1";  st_pill = WPILL_ACCENT; }
    else if (swr_st.mode == TOOLS_SWR_DONE)     { st_txt = "OK";       st_pill = WPILL_OK; }
    else if (swr_st.mode == TOOLS_SWR_ABORTED)  { st_txt = "PARADO";   st_pill = WPILL_ALERT; }

    int pw = Widget_PillWidth(st_txt, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 4, 2, 15, st_txt, &Gfx_Font10, st_pill, t->panel);

    uint32_t lo = 0u, hi = 0u;
    uint8_t open = 0u;
    if (swr_st.mode == TOOLS_SWR_DONE && Tools_SwrBandwidth(200u, &lo, &hi, &open)) {
        char b[24];
        snprintf(b, sizeof b, "ROE<2: %s%lu kHz", open ? ">" : "", (unsigned long)((hi - lo + 500u) / 1000u));
        Gfx_TextFixedField(px, 3, GFX_SCR_W - pw - 8 - px, b, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
    }
}

bool Tools_SwrBandwidth(uint16_t limit_x100, uint32_t* lo_hz, uint32_t* hi_hz, uint8_t* open)
{
    if (swr_st.min_swr_x100 < 100u || swr_st.min_swr_x100 > limit_x100) { return false; }
    uint32_t edge[2];
    uint8_t op = 0u;
    for (int side = 0; side < 2; side++) {
        const int step = side ? 1 : -1;
        int i = swr_st.min_idx;
        for (;;) {
            const int k = i + step;
            if (k < 0 || k >= (int)swr_st.npoints || swr_st.swr_x100[k] < 100u) {
                op |= (uint8_t)(1u << side);
                edge[side] = swr_point_freq((uint8_t)i);
                break;
            }
            if (swr_st.swr_x100[k] > limit_x100) {
                const float a = swr_st.swr_x100[i], b = swr_st.swr_x100[k];
                const float fa = (float)swr_point_freq((uint8_t)i), fb = (float)swr_point_freq((uint8_t)k);
                edge[side] = (uint32_t)(fa + (fb - fa) * ((float)limit_x100 - a) / (b - a));
                break;
            }
            i = k;
        }
    }
    *lo_hz = edge[0];
    *hi_hz = edge[1];
    *open  = op;
    return true;
}

int32_t Tools_SwrWireCm(uint32_t min_hz, uint32_t want_hz)
{
    if (min_hz < 100000u || want_hz < 100000u) { return 0; }
    const float d = 7.125e9f / (float)want_hz - 7.125e9f / (float)min_hz;
    return (int32_t)(d < 0.0f ? d - 0.5f : d + 0.5f);
}

/* what the SWR depends on in a straight way near resonance: the square of the reflection coefficient */
static float swr_rho2(float s_x100)
{
    const float r = (s_x100 - 100.0f) / (s_x100 + 100.0f);
    return r * r;
}

/* the minimum between the measured points: parabola through the lowest one and its neighbours */
static uint32_t swr_true_min(void)
{
    const uint8_t i = swr_st.min_idx;
    if (i == 0u || i + 1u >= swr_st.npoints) { return swr_st.min_freq_hz; }
    if (swr_st.swr_x100[i - 1u] < 100u || swr_st.swr_x100[i + 1u] < 100u) { return swr_st.min_freq_hz; }
    const float a = swr_rho2(swr_st.swr_x100[i - 1u]), b = swr_rho2(swr_st.swr_x100[i]), c = swr_rho2(swr_st.swr_x100[i + 1u]);
    const float den = a - 2.0f * b + c;
    if (den <= 0.0f) { return swr_st.min_freq_hz; }
    const float step = (float)(swr_st.span_max_hz - swr_st.span_min_hz) / (float)(swr_st.npoints - 1u);
    return (uint32_t)((float)swr_st.min_freq_hz + 0.5f * (a - c) / den * step);
}

/* The wire advice for the frequency of the cursor. False if the curve does not say anything */
static bool swr_wire_text(char* out, size_t cap)
{
    uint16_t worst = 0u;
    char f[12];
    if (swr_st.mode != TOOLS_SWR_DONE || swr_st.min_swr_x100 < 100u) { return false; }
    for (uint8_t i = 0u; i < swr_st.npoints; i++) { if (swr_st.swr_x100[i] > worst) { worst = swr_st.swr_x100[i]; } }
    if (worst < swr_st.min_swr_x100 + 20u) {
        snprintf(out, cap, "Curva plana: no dice si sobra o falta hilo");
        return true;
    }
    const uint32_t want = swr_point_freq(swr_st.cursor_idx);
    const bool edge = swr_st.min_idx == 0u || swr_st.min_idx + 1u >= swr_st.npoints;
    const int32_t cm = Tools_SwrWireCm(swr_true_min(), want);
    fmt_mhz_khz(f, sizeof f, want);
    if (swr_st.cursor_idx == swr_st.min_idx) {
        snprintf(out, cap, edge ? "Minimo fuera del barrido. Cursor adonde lo quieres" : "Minimo aqui. Lleva el cursor adonde lo quieres");
    } else if (edge) {
        snprintf(out, cap, "Para %s: %s mas de %ld cm cada brazo", f, cm < 0 ? "ACORTA" : "ALARGA", (long)(cm < 0 ? -cm : cm));
    } else if (cm == 0) {
        snprintf(out, cap, "Para %s: esta en su sitio", f);
    } else {
        snprintf(out, cap, "Para %s: %s %ld cm cada brazo (o vertical)", f, cm < 0 ? "ACORTA" : "ALARGA", (long)(cm < 0 ? -cm : cm));
    }
    return true;
}

static void swr_draw_info(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, SWR_INFO_Y, GFX_SCR_W, SWR_INFO_H, t->bg);

    char fbuf[16], sbuf[12], line[64];
    fmt_swr(sbuf, sizeof sbuf, swr_st.min_swr_x100);
    fmt_mhz_khz(fbuf, sizeof fbuf, swr_st.min_freq_hz);
    uint16_t min_col = (swr_st.min_swr_x100 == 0u) ? t->text_dim
                     : (swr_st.min_swr_x100 <= 200u ? t->ok
                     : (swr_st.min_swr_x100 <= 300u ? t->warn : t->alert));
    if (swr_st.min_swr_x100 < 100u) { snprintf(line, sizeof line, "MIN ---"); }
    else { snprintf(line, sizeof line, "MIN %s @ %s", sbuf, fbuf); }
    Gfx_TextFixedField(6, SWR_INFO_Y + 3, 152, line, &Gfx_Font12, min_col, t->bg, GFX_ALIGN_LEFT);

    uint16_t cur_s = (swr_st.cursor_idx < swr_st.npoints) ? swr_st.swr_x100[swr_st.cursor_idx] : 0u;
    uint32_t cur_f = swr_point_freq(swr_st.cursor_idx);
    fmt_swr(sbuf, sizeof sbuf, cur_s);
    fmt_mhz_khz(fbuf, sizeof fbuf, cur_f);
    snprintf(line, sizeof line, "CUR %s @ %s", sbuf, fbuf);
    Gfx_TextFixedField(160, SWR_INFO_Y + 3, 154, line, &Gfx_Font12, t->text, t->bg, GFX_ALIGN_RIGHT);

    /* Bottom status strip above softkeys. */
    Gfx_Fill(0, SWR_STATUS_Y, GFX_SCR_W, SWR_STATUS_H, t->panel_alt);
    unsigned fwd_mw = swr_st.last_fwd_w > 0.0f ? (unsigned)(swr_st.last_fwd_w * 1000.0f + 0.5f) : 0u;
    unsigned drv_pct = swr_st.limiter.drive > 0.0f ? (unsigned)(swr_st.limiter.drive * 100.0f + 0.5f) : 0u;
    if (swr_st.mode == TOOLS_SWR_T1_TUNING) {
        snprintf(line, sizeof line, "T1 en %s  Po %u.%02u W  mando %u%%",
                 T1_BandName(swr_st.t1_band_id),
                 fwd_mw / 1000u, (fwd_mw % 1000u) / 10u, drv_pct);
    } else if (swr_st.mode == TOOLS_SWR_SWEEPING) {
        snprintf(line, sizeof line, "TRANSMITE  punto %u de %u  Po %u.%02u W",
                 (unsigned)(swr_st.sweep_idx + 1u), (unsigned)swr_st.npoints,
                 fwd_mw / 1000u, (fwd_mw % 1000u) / 10u);
    } else if (swr_st.mode == TOOLS_SWR_ABORTED) {
        snprintf(line, sizeof line, "%s: %s", swr_st.was_t1 ? "Acoplador" : "Barrido",
                 swr_st.why == TOOLS_SWR_WHY_HIGH ? "ROE muy alta. Mira la antena"
                 : swr_st.why == TOOLS_SWR_WHY_NO_POWER ? "no sale potencia, no se puede medir" : "se acabo el tiempo");
    } else if (swr_st.no_band) {
        snprintf(line, sizeof line, "Fuera de banda: elige una con BAND- / BAND+");
    } else if (swr_wire_text(line, sizeof line)) {
        /* written */
    } else {
        char lo[12], hi[12];
        fmt_mhz_khz(lo, sizeof lo, swr_st.span_min_hz);
        fmt_mhz_khz(hi, sizeof hi, swr_st.span_max_hz);
        snprintf(line, sizeof line, "De %s a %s MHz, %u puntos",
                 lo, hi, (unsigned)swr_st.npoints);
    }
    Gfx_TextFixedField(6, SWR_STATUS_Y + 3, 308, line, &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
}

static void swr_draw_graph(void)
{
    const GfxTheme* t = Gfx_Theme();

    /* Y-axis labels (1.0 .. 5.0). */
    Gfx_Fill(0, SWR_GY - 4, SWR_GX, SWR_GH + 8, t->bg);
    static const struct { uint16_t val; const char* lbl; } ymarks[] = {
        { 500u, "5.0" }, { 400u, "4.0" }, { 300u, "3.0" }, { 200u, "2.0" }, { 100u, "1.0" }
    };
    for (int i = 0; i < 5; i++) {
        int yy = SWR_GY + swr_y_from_x100(ymarks[i].val) - (Gfx_Font10.height / 2);
        if (yy < SWR_GY - 2) { yy = SWR_GY - 2; }
        if (yy > SWR_GY + SWR_GH - Gfx_Font10.height) { yy = SWR_GY + SWR_GH - Gfx_Font10.height; }
        uint16_t col = (ymarks[i].val >= 300u) ? t->alert : ((ymarks[i].val == 200u) ? t->warn : t->text_dim);
        Gfx_Text(SWR_GX - 3, yy, ymarks[i].lbl, &Gfx_Font10, col, t->bg, GFX_ALIGN_RIGHT);
    }

    int y_10 = swr_y_from_x100(100u);
    int y_20 = swr_y_from_x100(200u);
    int y_30 = swr_y_from_x100(300u);
    int y_40 = swr_y_from_x100(400u);
    int y_50 = swr_y_from_x100(500u);

    int cur_col = (swr_st.npoints > 1u)
                  ? ((int)swr_st.cursor_idx * (SWR_GW - 1)) / (int)(swr_st.npoints - 1u) : -1;
    int min_col = (swr_st.min_swr_x100 >= 100u && swr_st.npoints > 1u)
                  ? ((int)swr_st.min_idx * (SWR_GW - 1)) / (int)(swr_st.npoints - 1u) : -1;
    int sweep_col = (swr_st.mode == TOOLS_SWR_SWEEPING && swr_st.npoints > 1u)
                  ? ((int)swr_st.sweep_idx * (SWR_GW - 1)) / (int)(swr_st.npoints - 1u) : -1;

    uint16_t grid_c  = t->panel;
    uint16_t warn_c  = Gfx_Blend16(t->warn,  t->panel_alt, 5);
    uint16_t alert_c = Gfx_Blend16(t->alert, t->panel_alt, 5);

    for (int col = 0; col < SWR_GW; col++) {
        uint16_t cbuf[SWR_GH];
        bool vgrid = (col == 0 || col == SWR_GW - 1 || (col % (SWR_GW / 4)) == 0);
        for (int r = 0; r < SWR_GH; r++) {
            uint16_t px = t->panel_alt;
            if (vgrid || r == y_10 || r == y_40 || r == y_50) { px = grid_c; }
            if (r == y_20 && (col & 3) < 2) { px = warn_c; }
            if (r == y_30 && (col & 3) < 2) { px = alert_c; }
            cbuf[r] = px;
        }

        /* Interpolate curve y at col and col+1 for solid connected segments. */
        if (swr_st.npoints >= 2u) {
            int seg_n = (int)swr_st.npoints - 1;
            int pos   = col * seg_n;
            int i0    = pos / (SWR_GW - 1);
            int rem   = pos % (SWR_GW - 1);
            if (i0 >= seg_n) { i0 = seg_n - 1; rem = SWR_GW - 1; }
            uint16_t s0 = swr_st.swr_x100[i0];
            uint16_t s1 = swr_st.swr_x100[i0 + 1];
            if (s0 >= 100u && s1 >= 100u) {
                int y0 = swr_y_from_x100(s0);
                int y1 = swr_y_from_x100(s1);
                int yc = y0 + ((y1 - y0) * rem) / (SWR_GW - 1);
                uint16_t sv = (uint16_t)(s0 + ((int)(s1 - s0) * rem) / (SWR_GW - 1));

                int pos_n = (col + 1 < SWR_GW ? col + 1 : col) * seg_n;
                int j0    = pos_n / (SWR_GW - 1);
                int jrem  = pos_n % (SWR_GW - 1);
                if (j0 >= seg_n) { j0 = seg_n - 1; jrem = SWR_GW - 1; }
                int yn = yc;
                if (swr_st.swr_x100[j0] >= 100u && swr_st.swr_x100[j0 + 1] >= 100u) {
                    int ya = swr_y_from_x100(swr_st.swr_x100[j0]);
                    int yb = swr_y_from_x100(swr_st.swr_x100[j0 + 1]);
                    yn = ya + ((yb - ya) * jrem) / (SWR_GW - 1);
                }

                uint16_t line_c = (sv <= 200u) ? t->ok : ((sv <= 300u) ? t->warn : t->alert);
                uint16_t fill_c = Gfx_Blend16(line_c, t->panel_alt, 3);
                for (int r = yc + 1; r < SWR_GH - 1; r++) {
                    cbuf[r] = fill_c;
                }
                int r_lo = yc < yn ? yc : yn;
                int r_hi = yc > yn ? yc : yn;
                if (r_lo > 0) { r_lo--; }
                if (r_hi + 1 < SWR_GH) { r_hi++; }
                for (int r = r_lo; r <= r_hi; r++) {
                    cbuf[r] = line_c;
                }
            }
        }

        if (col == min_col) {
            int ym = swr_y_from_x100(swr_st.min_swr_x100);
            for (int r = 0; r < SWR_GH; r += 3) {
                cbuf[r] = t->ok;
            }
            for (int dr = -2; dr <= 2; dr++) {
                if (ym + dr >= 0 && ym + dr < SWR_GH) {
                    cbuf[ym + dr] = t->text;
                }
            }
        }
        if (col == cur_col) {
            for (int r = 0; r < SWR_GH; r++) {
                if ((r & 1) == 0) { cbuf[r] = t->accent; }
            }
        }
        if (col == sweep_col) {
            for (int r = 0; r < SWR_GH; r++) { cbuf[r] = t->warn; }
        }

        Gfx_Blit(SWR_GX + col, SWR_GY, 1, SWR_GH, cbuf);
    }

    /* X-axis frequency labels. */
    Gfx_Fill(0, SWR_XAXIS_Y, GFX_SCR_W, 15, t->bg);
    char fb[16];
    uint32_t mid = swr_st.span_min_hz + (swr_st.span_max_hz - swr_st.span_min_hz) / 2u;
    fmt_mhz_khz(fb, sizeof fb, swr_st.span_min_hz);
    Gfx_Text(SWR_GX, SWR_XAXIS_Y + 1, fb, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
    fmt_mhz_khz(fb, sizeof fb, mid);
    Gfx_Text(SWR_GX + SWR_GW / 2, SWR_XAXIS_Y + 1, fb, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_CENTER);
    fmt_mhz_khz(fb, sizeof fb, swr_st.span_max_hz);
    Gfx_Text(SWR_GX + SWR_GW, SWR_XAXIS_Y + 1, fb, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_RIGHT);
}

static void swr_draw_keys(void)
{
    static const char* const labels[WIDGET_SOFTKEY_COUNT] = {
        "BARRER", "SPAN", "TUNE T1", "PARAR", "SALIR"
    };
    uint8_t mask = 0u;
    if (swr_st.mode == TOOLS_SWR_SWEEPING)  { mask |= (1u << 0); }
    if (swr_st.mode == TOOLS_SWR_T1_TUNING) { mask |= (1u << 2); }
    Widget_SoftKeys(labels, mask, &Gfx_Font10);
}

static void swr_handle_softkey(int idx)
{
    switch (idx) {
    case 0:
        Tools_SwrStartSweep();
        break;
    case 1:
        if (swr_st.mode == TOOLS_SWR_SWEEPING || swr_st.mode == TOOLS_SWR_T1_TUNING) { break; }
        swr_st.span_mode = (uint8_t)((swr_st.span_mode + 1u) % 4u);
        swr_recompute_span();
        /* the measured curve belongs to the old span: nothing to say until the next sweep */
        swr_clear_curve();
        break;
    case 2:
        Tools_SwrStartT1Tune();
        break;
    case 3:
        Tools_SwrStop();
        break;
    case 4:
        Tools_SwrStop();
        if (swr_cb.on_exit) { swr_cb.on_exit(); }
        break;
    default:
        break;
    }
}

static bool swr_on_touch(int x, int y, bool hold)
{
    (void)hold;
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        swr_handle_softkey(sk);
        return true;
    }
    const bool busy = swr_st.mode == TOOLS_SWR_SWEEPING || swr_st.mode == TOOLS_SWR_T1_TUNING;
    if (y < SWR_HDR_H) {
        if (x >= 230) { if (busy) { Tools_SwrStop(); return true; } return false; }                 /* the state: stop */
        if (x < 90 || busy || !swr_cb.on_next_band) { return false; }
        swr_cb.on_next_band();
        return true;
    }
    if (y >= SWR_INFO_Y && y < SWR_INFO_Y + SWR_INFO_H && x < 158 && swr_st.min_swr_x100 >= 100u) {  /* MIN: there */
        swr_st.cursor_idx = swr_st.min_idx;
        swr_dirty_graph = swr_dirty_info = true;
        return true;
    }
    if (y >= SWR_XAXIS_Y && y < SWR_STATUS_Y && !busy) { swr_handle_softkey(1); return true; }       /* the scale: SPAN */
    if (x >= SWR_GX && x < SWR_GX + SWR_GW && y >= SWR_GY && y < SWR_GY + SWR_GH) {
        if (swr_st.npoints >= 2u) {
            int idx = ((x - SWR_GX) * (int)(swr_st.npoints - 1u) + SWR_GW / 2) / (SWR_GW - 1);
            if (idx < 0) { idx = 0; }
            if (idx >= (int)swr_st.npoints) { idx = (int)swr_st.npoints - 1; }
            swr_st.cursor_idx = (uint8_t)idx;
            swr_dirty_graph = true;
            swr_dirty_info  = true;
        }
        return true;
    }
    return false;
}

static void swr_enter(void)
{
    swr_screen_active = true;
    Screen_SetTouchHandler(&SwrAnalyzerScreen, swr_on_touch);
    swr_dirty_all = true;
}

static void swr_exit(void)
{
    Tools_SwrStop();
    swr_screen_active = false;
}

static void swr_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    swr_draw_header();
    swr_draw_info();
    swr_draw_graph();
    swr_draw_keys();
    swr_dirty_all = swr_dirty_graph = swr_dirty_info = swr_dirty_keys = false;
}

static void swr_update(void)
{
    if (!swr_screen_active) {
        return;
    }
    if (swr_dirty_all) {
        swr_draw_full();
        return;
    }
    if (swr_dirty_info) {
        swr_draw_header();
        swr_draw_info();
        swr_dirty_info = false;
    }
    if (swr_dirty_graph) {
        swr_draw_graph();
        swr_dirty_graph = false;
    }
    if (swr_dirty_keys) {
        swr_draw_keys();
        swr_dirty_keys = false;
    }
}

static bool swr_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: swr_handle_softkey(0); return true;
    case BUTTON_F2_PRESSED: swr_handle_softkey(1); return true;
    case BUTTON_F3_PRESSED: swr_handle_softkey(2); return true;
    case BUTTON_F4_PRESSED: swr_handle_softkey(3); return true;
    case BUTTON_F5_PRESSED: swr_handle_softkey(4); return true;
    default: return false;
    }
}

static void swr_on_enc(uint8_t enc, int delta)
{
    if ((enc == ENCFREQ || enc == ENC3) && swr_st.npoints >= 2u && delta != 0) {
        int idx = (int)swr_st.cursor_idx + delta;
        if (idx < 0) { idx = 0; }
        if (idx >= (int)swr_st.npoints) { idx = (int)swr_st.npoints - 1; }
        swr_st.cursor_idx = (uint8_t)idx;
        swr_dirty_graph = true;
        swr_dirty_info  = true;
    }
}

const Screen SwrAnalyzerScreen = {
    .name      = "SWR Analyzer",
    .enter     = swr_enter,
    .exit      = swr_exit,
    .draw_full = swr_draw_full,
    .update    = swr_update,
    .on_key    = swr_on_key,
    .on_enc    = swr_on_enc
};

/* ================================================================ 2. FT8 Prop Scanner */

#define PROP_HDR_Y    0
#define PROP_HDR_H    19
#define PROP_COL_Y    20
#define PROP_COL_H    16
#define PROP_LIST_Y   38
#define PROP_ROW_H    16
#define PROP_SUM_Y    199
#define PROP_SUM_H    19

static const struct {
    const char* name;
    uint32_t    freq_hz;
} prop_band_defs[TOOLS_PROP_BANDS] = {
    { "160m",  1840000u },
    { "80m",   3573000u },
    { "60m",   5357000u },
    { "40m",   7074000u },
    { "30m",  10136000u },
    { "20m",  14074000u },
    { "17m",  18100000u },
    { "15m",  21074000u },
    { "12m",  24915000u },
    { "10m",  28074000u }
};

static ToolsPropCallbacks prop_cb;
static ToolsPropState     prop_st;
static bool prop_inited;
static bool prop_active;
static bool prop_dirty_all = true;
static bool prop_dirty_table = true;
static bool prop_dirty_hdr = true;

static void prop_ensure_init(void)
{
    if (prop_inited) {
        return;
    }
    memset(&prop_st, 0, sizeof prop_st);
    for (uint8_t i = 0u; i < TOOLS_PROP_BANDS; i++) {
        prop_st.bands[i].name        = prop_band_defs[i].name;
        prop_st.bands[i].ft8_freq_hz = prop_band_defs[i].freq_hz;
        prop_st.bands[i].enabled     = true;
    }
    prop_st.active_band   = 5u; /* 20m */
    prop_st.selected_band = 5u;
    prop_st.hop_sec       = 15u;
    prop_st.countdown_sec = 15u;
    prop_inited = true;
}

void Tools_PropSetCallbacks(const ToolsPropCallbacks* cb)
{
    prop_ensure_init();
    if (cb) { prop_cb = *cb; }
    else    { memset(&prop_cb, 0, sizeof prop_cb); }
}

void Tools_PropScanStart(void)
{
    prop_ensure_init();
    prop_st.scanning = true;
    if (prop_cb.set_freq_hz) {
        prop_cb.set_freq_hz(prop_st.bands[prop_st.active_band].ft8_freq_hz);
    }
    prop_dirty_hdr = true;
}

void Tools_PropScanPause(void)
{
    prop_ensure_init();
    prop_st.scanning = false;
    prop_dirty_hdr = true;
}

void Tools_PropScanClear(void)
{
    prop_ensure_init();
    for (uint8_t i = 0u; i < TOOLS_PROP_BANDS; i++) {
        prop_st.bands[i].decode_count = 0u;
        prop_st.bands[i].best_snr     = 0;
        prop_st.bands[i].has_snr      = false;
        prop_st.bands[i].last_utc_s   = 0u;
    }
    prop_dirty_table = true;
}

void Tools_PropScanFeedDecodes(uint8_t band_idx, int count, int8_t best_snr, uint64_t utc_ms)
{
    prop_ensure_init();
    if (band_idx >= TOOLS_PROP_BANDS || count <= 0) {
        return;
    }
    ToolsPropBandRow* r = &prop_st.bands[band_idx];
    uint32_t total = (uint32_t)r->decode_count + (uint32_t)count;
    r->decode_count = total > 65535u ? 65535u : (uint16_t)total;
    if (!r->has_snr || best_snr > r->best_snr) {
        r->best_snr = best_snr;
        r->has_snr  = true;
    }
    r->last_utc_s = (uint32_t)(utc_ms / 1000ULL);
    prop_dirty_table = true;
}

void Tools_PropScanStep(uint64_t utc_ms)
{
    prop_ensure_init();
    prop_st.last_utc_ms = utc_ms;
    if (!prop_st.scanning) {
        return;
    }
    uint64_t hop_ms = (uint64_t)prop_st.hop_sec * 1000ULL;
    if (hop_ms == 0ULL) { hop_ms = 15000ULL; }
    uint64_t slot = utc_ms / hop_ms;
    uint16_t rem_s = (uint16_t)((hop_ms - (utc_ms % hop_ms) + 999ULL) / 1000ULL);
    if (rem_s != prop_st.countdown_sec) {
        prop_st.countdown_sec = rem_s;
        prop_dirty_hdr = true;
    }
    if (slot != prop_st.last_hop_slot) {
        prop_st.last_hop_slot = slot;
        for (uint8_t k = 1u; k <= TOOLS_PROP_BANDS; k++) {
            uint8_t nxt = (uint8_t)((prop_st.active_band + k) % TOOLS_PROP_BANDS);
            if (prop_st.bands[nxt].enabled) {
                prop_st.active_band = nxt;
                break;
            }
        }
        if (prop_cb.set_freq_hz) {
            prop_cb.set_freq_hz(prop_st.bands[prop_st.active_band].ft8_freq_hz);
        }
        prop_dirty_table = true;
        prop_dirty_hdr   = true;
    }
}

const ToolsPropState* Tools_PropState(void)
{
    prop_ensure_init();
    return &prop_st;
}

static int prop_pill_x;        /* left edge of the SALTO pill */

static void prop_draw_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, PROP_HDR_Y, GFX_SCR_W, PROP_HDR_H, t->panel);
    Gfx_Text(6, 2, "PROPAG. FT8", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    char cbuf[16];
    snprintf(cbuf, sizeof cbuf, "SALTO %us", (unsigned)(prop_st.scanning ? prop_st.countdown_sec : prop_st.hop_sec));
    int cw = Widget_PillWidth(cbuf, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - cw - 4, 2, 15, cbuf, &Gfx_Font10, WPILL_ON, t->panel);
    prop_pill_x = GFX_SCR_W - cw - 6;

    const char* st_s = prop_st.scanning ? "ESCAN" : "PAUSA";
    uint8_t st_p     = prop_st.scanning ? WPILL_OK : WPILL_WARN;
    int sw = Widget_PillWidth(st_s, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - cw - sw - 8, 2, 15, st_s, &Gfx_Font10, st_p, t->panel);
}

static void prop_draw_table(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, PROP_COL_Y, GFX_SCR_W, PROP_COL_H, t->panel_alt);
    Gfx_Text(8,   PROP_COL_Y + 2, "BANDA",    &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
    Gfx_Text(56,  PROP_COL_Y + 2, "FREC. FT8", &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
    Gfx_Text(146, PROP_COL_Y + 2, "OIDAS",    &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_RIGHT);
    Gfx_Text(214, PROP_COL_Y + 2, "MEJOR", &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_RIGHT);
    Gfx_Text(278, PROP_COL_Y + 2, "UTC",      &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_RIGHT);

    int best_band = -1;
    for (uint8_t i = 0u; i < TOOLS_PROP_BANDS; i++) {
        const ToolsPropBandRow* r = &prop_st.bands[i];
        int y = PROP_LIST_Y + (int)i * PROP_ROW_H;
        bool is_sel = (i == prop_st.selected_band);
        bool is_act = (i == prop_st.active_band);
        uint16_t rbg = is_sel ? Gfx_Blend16(t->accent, t->bg, 4)
                              : ((i & 1u) ? t->panel_alt : t->bg);
        Gfx_Fill(0, y, GFX_SCR_W, PROP_ROW_H, rbg);

        if (is_act) {
            Gfx_Fill(2, y + 2, 3, PROP_ROW_H - 4, prop_st.scanning ? t->ok : t->warn);
        }

        Gfx_Text(8, y + 1, r->name, &Gfx_Font10, is_act ? t->accent : t->text, rbg, GFX_ALIGN_LEFT);

        char fbuf[16];
        fmt_mhz_khz(fbuf, sizeof fbuf, r->ft8_freq_hz);
        Gfx_Text(56, y + 1, fbuf, &Gfx_Font10, t->text, rbg, GFX_ALIGN_LEFT);

        char dbuf[12];
        if (r->decode_count > 0u) {
            snprintf(dbuf, sizeof dbuf, "%u", (unsigned)r->decode_count);
        } else {
            snprintf(dbuf, sizeof dbuf, "--");
        }
        Gfx_Text(146, y + 1, dbuf, &Gfx_Font10,
                 r->decode_count > 0u ? t->text : t->text_dim, rbg, GFX_ALIGN_RIGHT);

        char sbuf[16];
        uint16_t scol = t->text_dim;
        if (r->has_snr) {
            snprintf(sbuf, sizeof sbuf, "%+d dB", (int)r->best_snr);
            scol = (r->best_snr >= 0) ? t->ok : ((r->best_snr >= -15) ? t->text : t->warn);
        } else {
            snprintf(sbuf, sizeof sbuf, "---");
        }
        Gfx_Text(214, y + 1, sbuf, &Gfx_Font10, scol, rbg, GFX_ALIGN_RIGHT);

        char tbuf[12];
        if (r->last_utc_s > 0u) {
            tsu_civil_t civ;
            Tsu_MsToCivil((uint64_t)r->last_utc_s * 1000ULL, &civ);
            snprintf(tbuf, sizeof tbuf, "%02u:%02uZ", (unsigned)civ.hour, (unsigned)civ.min);
        } else {
            snprintf(tbuf, sizeof tbuf, "--:--");
        }
        Gfx_Text(278, y + 1, tbuf, &Gfx_Font10,
                 r->last_utc_s > 0u ? t->text : t->text_dim, rbg, GFX_ALIGN_RIGHT);

        /* Mini SNR activity bar on right edge (x=284..314). */
        int bw = 0;
        if (r->has_snr) {
            bw = ((int)r->best_snr + 24) * 30 / 34;
            if (bw < 2)  { bw = 2; }
            if (bw > 30) { bw = 30; }
        }
        Gfx_Fill(284, y + 4, 30, 8, t->panel);
        if (bw > 0) {
            Gfx_Fill(284, y + 4, bw, 8, scol);
        }

        if (r->has_snr && (best_band < 0 || r->best_snr > prop_st.bands[best_band].best_snr)) {
            best_band = (int)i;
        }
    }

    /* Summary bar. */
    Gfx_Fill(0, PROP_SUM_Y, GFX_SCR_W, PROP_SUM_H, t->panel_alt);
    char sum[48];
    if (best_band >= 0) {
        const ToolsPropBandRow* b = &prop_st.bands[best_band];
        snprintf(sum, sizeof sum, "Mejor: %s (%+d dB, %u oidas)  Salto: %u s",
                 b->name, (int)b->best_snr, (unsigned)b->decode_count, (unsigned)prop_st.hop_sec);
    } else {
        snprintf(sum, sizeof sum, "Escuchando: %s  Salto: %u s",
                 prop_st.bands[prop_st.active_band].name, (unsigned)prop_st.hop_sec);
    }
    Gfx_TextFixedField(6, PROP_SUM_Y + 3, 308, sum, &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
}

static void prop_draw_keys(void)
{
    const char* labels[WIDGET_SOFTKEY_COUNT] = {
        prop_st.scanning ? "PAUSA" : "ESCAN.", "SALTO+", "TUNE", "BORRAR", "SALIR"
    };
    uint8_t mask = prop_st.scanning ? (1u << 0) : 0u;
    Widget_SoftKeys(labels, mask, &Gfx_Font10);
}

static void prop_handle_softkey(int idx)
{
    switch (idx) {
    case 0:
        if (prop_st.scanning) { Tools_PropScanPause(); }
        else                  { Tools_PropScanStart(); }
        prop_draw_keys();
        break;
    case 1:
        if (prop_st.hop_sec == 15u)      { prop_st.hop_sec = 30u; }
        else if (prop_st.hop_sec == 30u) { prop_st.hop_sec = 60u; }
        else if (prop_st.hop_sec == 60u) { prop_st.hop_sec = 120u; }
        else                             { prop_st.hop_sec = 15u; }
        prop_st.countdown_sec = prop_st.hop_sec;
        prop_dirty_hdr   = true;
        prop_dirty_table = true;
        break;
    case 2:
        prop_st.active_band = prop_st.selected_band;
        if (prop_cb.on_tune_band) {
            prop_cb.on_tune_band(prop_st.active_band,
                                 prop_st.bands[prop_st.active_band].ft8_freq_hz);
        } else if (prop_cb.set_freq_hz) {
            prop_cb.set_freq_hz(prop_st.bands[prop_st.active_band].ft8_freq_hz);
        }
        prop_dirty_table = true;
        break;
    case 3:
        Tools_PropScanClear();
        break;
    case 4:
        Tools_PropScanPause();
        if (prop_cb.on_exit) { prop_cb.on_exit(); }
        break;
    default:
        break;
    }
}

static bool prop_on_touch(int x, int y, bool hold)
{
    (void)hold;
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        prop_handle_softkey(sk);
        return true;
    }
    if (y < PROP_HDR_H) {
        if (x >= prop_pill_x)           { prop_handle_softkey(1); return true; }
        if (x >= prop_pill_x - 62)      { prop_handle_softkey(0); prop_dirty_hdr = true; return true; }
        return false;
    }
    if (y >= PROP_LIST_Y && y < PROP_LIST_Y + (int)TOOLS_PROP_BANDS * PROP_ROW_H) {
        int row = (y - PROP_LIST_Y) / PROP_ROW_H;
        if (row >= 0 && row < (int)TOOLS_PROP_BANDS) {
            if (row == prop_st.selected_band) { prop_handle_softkey(2); }     /* second touch: tune it */
            prop_st.selected_band = (uint8_t)row;
            prop_dirty_table = true;
            return true;
        }
    }
    return false;
}

static void prop_enter(void)
{
    prop_ensure_init();
    prop_active = true;
    Screen_SetTouchHandler(&PropScannerScreen, prop_on_touch);
    prop_dirty_all = true;
}

static void prop_exit(void)
{
    prop_active = false;
}

static void prop_draw_full(void)
{
    prop_ensure_init();
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    prop_draw_header();
    prop_draw_table();
    prop_draw_keys();
    prop_dirty_all = prop_dirty_table = prop_dirty_hdr = false;
}

static void prop_update(void)
{
    if (!prop_active) {
        return;
    }
    if (prop_dirty_all) {
        prop_draw_full();
        return;
    }
    if (prop_dirty_hdr) {
        prop_draw_header();
        prop_dirty_hdr = false;
    }
    if (prop_dirty_table) {
        prop_draw_table();
        prop_dirty_table = false;
    }
}

static bool prop_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: prop_handle_softkey(0); return true;
    case BUTTON_F2_PRESSED: prop_handle_softkey(1); return true;
    case BUTTON_F3_PRESSED: prop_handle_softkey(2); return true;
    case BUTTON_F4_PRESSED: prop_handle_softkey(3); return true;
    case BUTTON_F5_PRESSED: prop_handle_softkey(4); return true;
    default: return false;
    }
}

static void prop_on_enc(uint8_t enc, int delta)
{
    if ((enc == ENCFREQ || enc == ENC2) && delta != 0) {
        int s = (int)prop_st.selected_band + delta;
        if (s < 0) { s = 0; }
        if (s >= (int)TOOLS_PROP_BANDS) { s = (int)TOOLS_PROP_BANDS - 1; }
        prop_st.selected_band = (uint8_t)s;
        prop_dirty_table = true;
    }
}

const Screen PropScannerScreen = {
    .name      = "Prop Scanner",
    .enter     = prop_enter,
    .exit      = prop_exit,
    .draw_full = prop_draw_full,
    .update    = prop_update,
    .on_key    = prop_on_key,
    .on_enc    = prop_on_enc
};

/* ================================================================ 3. Sun & Battery */

#define SB_HDR_Y    0
#define SB_HDR_H    19
#define SB_SUN_Y    22
#define SB_SUN_H    104
#define SB_BAT_Y    130
#define SB_BAT_H    86

static ToolsSunBatCallbacks sb_cb;
static ToolsSunBatState     sb_st = {
    .locator     = "",      /* set by Tools_SetLocator() */
    .utc_ms      = 0ULL,
    .vbat_mv     = 12600u,
    .vbat_min_mv = 12600u,
    .alarm_mv    = 11000u,
    .alarm_active = false
};
static bool sb_inited;
static bool sb_active;
static bool sb_dirty_all = true;
static bool sb_dirty_sun = true;
static bool sb_dirty_bat = true;

static void sb_recalc_alarm(void)
{
    if (sb_st.vbat_mv == 0u) {
        sb_st.alarm_active = false;
        return;
    }
    if (sb_st.vbat_mv <= sb_st.alarm_mv) {
        sb_st.alarm_active = true;
    } else if (sb_st.vbat_mv > sb_st.alarm_mv + 200u) {
        sb_st.alarm_active = false;
    }
}

static void sb_ensure_init(void)
{
    if (sb_inited) {
        return;
    }
    Tools_CalcSolar(sb_st.locator, sb_st.utc_ms, &sb_st.solar);
    sb_recalc_alarm();
    sb_inited = true;
}

bool Tools_MaidenheadToLatLon(const char* grid, float* out_lat_deg, float* out_lon_deg)
{
    if (!grid || !out_lat_deg || !out_lon_deg) {
        return false;
    }
    char g0 = upper_ch(grid[0]);
    char g1 = upper_ch(grid[1]);
    char g2 = grid[2];
    char g3 = grid[3];
    if (g0 < 'A' || g0 > 'R' || g1 < 'A' || g1 > 'R' ||
        g2 < '0' || g2 > '9' || g3 < '0' || g3 > '9') {
        return false;
    }

    float lon = -180.0f + (float)(g0 - 'A') * 20.0f + (float)(g2 - '0') * 2.0f;
    float lat = -90.0f  + (float)(g1 - 'A') * 10.0f + (float)(g3 - '0') * 1.0f;

    char g4 = upper_ch(grid[4]);
    char g5 = upper_ch(grid[5]);
    if (g4 >= 'A' && g4 <= 'X' && g5 >= 'A' && g5 <= 'X') {
        lon += (float)(g4 - 'A') * (2.0f / 24.0f) + (1.0f / 24.0f);
        lat += (float)(g5 - 'A') * (1.0f / 24.0f) + (0.5f / 24.0f);
    } else {
        lon += 1.0f;
        lat += 0.5f;
    }
    *out_lat_deg = lat;
    *out_lon_deg = lon;
    return true;
}

static void solar_decl_eot(float doy_frac, float* out_decl, float* out_eot_min)
{
    float gamma = (2.0f * TOOLS_PI / 365.0f) * (doy_frac - 1.0f);
    float cg1 = cosf(gamma),        sg1 = sinf(gamma);
    float cg2 = cosf(2.0f * gamma), sg2 = sinf(2.0f * gamma);
    float cg3 = cosf(3.0f * gamma), sg3 = sinf(3.0f * gamma);

    *out_eot_min = 229.18f * (0.000075f
                 + 0.001868f * cg1 - 0.032077f * sg1
                 - 0.014615f * cg2 - 0.040849f * sg2);

    *out_decl = 0.006918f
              - 0.399912f * cg1 + 0.070257f * sg1
              - 0.006758f * cg2 + 0.000907f * sg2
              - 0.002697f * cg3 + 0.001480f * sg3;
}

static float wrap_1440(float m)
{
    while (m < 0.0f)     { m += 1440.0f; }
    while (m >= 1440.0f) { m -= 1440.0f; }
    return m;
}

bool Tools_CalcSolar(const char* grid, uint64_t utc_ms, ToolsSolarInfo* out)
{
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof *out);
    float lat_deg = 0.0f, lon_deg = 0.0f;
    if (!Tools_MaidenheadToLatLon(grid, &lat_deg, &lon_deg)) {
        return false;
    }

    tsu_civil_t civ;
    Tsu_MsToCivil(utc_ms, &civ);
    int32_t doy = Tsu_DaysFromCivil((int)civ.year, (int)civ.mon, (int)civ.day)
                - Tsu_DaysFromCivil((int)civ.year, 1, 1) + 1;
    float utc_min = (float)civ.hour * 60.0f + (float)civ.min + (float)civ.sec * (1.0f / 60.0f);

    const float deg2rad = TOOLS_PI / 180.0f;
    const float rad2deg = 180.0f / TOOLS_PI;
    float lat_r   = lat_deg * deg2rad;
    float sin_lat = sinf(lat_r);
    float cos_lat = cosf(lat_r);
    float cos_zen = cosf(90.833f * deg2rad);

    float decl = 0.0f, eot = 0.0f;
    solar_decl_eot((float)doy, &decl, &eot);
    out->noon_utc_min = wrap_1440(720.0f - 4.0f * lon_deg - eot);

    float cos_w0 = (cos_zen - sin_lat * sinf(decl)) / (cos_lat * cosf(decl));
    if (cos_w0 > 1.0f) {
        out->polar_night = true;
        out->day_len_min = 0.0f;
    } else if (cos_w0 < -1.0f) {
        out->polar_day   = true;
        out->day_len_min = 1440.0f;
    } else {
        float sr = out->noon_utc_min;
        float ss = out->noon_utc_min;
        /* Two-pass refinement at approximate sunrise/sunset UTC times. */
        for (int pass = 0; pass < 2; pass++) {
            float d_sr, e_sr, d_ss, e_ss;
            solar_decl_eot((float)doy + (sr / 1440.0f - 0.5f), &d_sr, &e_sr);
            float cw_sr = clampf_val((cos_zen - sin_lat * sinf(d_sr)) / (cos_lat * cosf(d_sr)), -1.0f, 1.0f);
            float w_sr  = acosf(cw_sr) * rad2deg;
            sr = 720.0f - 4.0f * lon_deg - e_sr - 4.0f * w_sr;

            solar_decl_eot((float)doy + (ss / 1440.0f - 0.5f), &d_ss, &e_ss);
            float cw_ss = clampf_val((cos_zen - sin_lat * sinf(d_ss)) / (cos_lat * cosf(d_ss)), -1.0f, 1.0f);
            float w_ss  = acosf(cw_ss) * rad2deg;
            ss = 720.0f - 4.0f * lon_deg - e_ss + 4.0f * w_ss;
        }
        out->sunrise_utc_min = wrap_1440(sr);
        out->sunset_utc_min  = wrap_1440(ss);
        float dlen = out->sunset_utc_min - out->sunrise_utc_min;
        if (dlen < 0.0f) { dlen += 1440.0f; }
        out->day_len_min = dlen;
    }

    /* Instantaneous elevation & azimuth. */
    float decl_now = 0.0f, eot_now = 0.0f;
    solar_decl_eot((float)doy + (utc_min / 1440.0f - 0.5f), &decl_now, &eot_now);
    float tst = wrap_1440(utc_min + eot_now + 4.0f * lon_deg);
    float ha_deg = tst * 0.25f - 180.0f;
    float ha_r   = ha_deg * deg2rad;

    float sin_el = sin_lat * sinf(decl_now) + cos_lat * cosf(decl_now) * cosf(ha_r);
    sin_el = clampf_val(sin_el, -1.0f, 1.0f);
    float el_r = asinf(sin_el);
    out->elevation_deg = el_r * rad2deg;

    float cos_el = cosf(el_r);
    if (cos_el > 1e-4f) {
        float cos_az = (sinf(decl_now) - sin_lat * sin_el) / (cos_lat * cos_el);
        cos_az = clampf_val(cos_az, -1.0f, 1.0f);
        float az = acosf(cos_az) * rad2deg;
        out->azimuth_deg = (ha_deg > 0.0f) ? (360.0f - az) : az;
    } else {
        out->azimuth_deg = 180.0f;
    }

    out->lat_deg  = lat_deg;
    out->lon_deg  = lon_deg;
    out->grayline = (fabsf(out->elevation_deg) <= 6.0f);
    out->daylight = (out->elevation_deg > 0.0f);
    out->valid    = true;
    return true;
}

void Tools_SunBatSetCallbacks(const ToolsSunBatCallbacks* cb)
{
    sb_ensure_init();
    if (cb) { sb_cb = *cb; }
    else    { memset(&sb_cb, 0, sizeof sb_cb); }
}

void Tools_SetLocator(const char* grid)
{
    sb_ensure_init();
    if (!grid) { return; }
    float lat, lon;
    if (grid[0] != '\0' && !Tools_MaidenheadToLatLon(grid, &lat, &lon)) {
        return;
    }
    memset(sb_st.locator, 0, sizeof sb_st.locator);
    strncpy(sb_st.locator, grid, 6u);
    for (int i = 0; i < 6 && sb_st.locator[i]; i++) {
        sb_st.locator[i] = upper_ch(sb_st.locator[i]);
    }
    Tools_CalcSolar(sb_st.locator, sb_st.utc_ms, &sb_st.solar);
    sb_dirty_sun = true;
}

void Tools_SetUtcMs(uint64_t utc_ms)
{
    sb_ensure_init();
    const bool same = sb_st.utc_ms / 60000u == utc_ms / 60000u;        /* the screen shows minutes: no flicker every second */
    sb_st.utc_ms = utc_ms;
    if (same) { return; }
    Tools_CalcSolar(sb_st.locator, sb_st.utc_ms, &sb_st.solar);
    sb_dirty_sun = true;
}

void Tools_BatteryUpdate(uint16_t vbat_mv)
{
    sb_ensure_init();
    const uint16_t was_mv = sb_st.vbat_mv, was_min = sb_st.vbat_min_mv;
    const bool was_alarm = sb_st.alarm_active;
    sb_st.vbat_mv = vbat_mv;
    if (vbat_mv > 0u && (sb_st.vbat_min_mv == 0u || vbat_mv < sb_st.vbat_min_mv)) {
        sb_st.vbat_min_mv = vbat_mv;
    }
    sb_recalc_alarm();
    if (vbat_mv / 10u != was_mv / 10u || sb_st.vbat_min_mv != was_min || sb_st.alarm_active != was_alarm) { sb_dirty_bat = true; }
}

void Tools_BatteryResetMin(void)
{
    sb_ensure_init();
    sb_st.vbat_min_mv = sb_st.vbat_mv;
    sb_dirty_bat = true;
}

void Tools_BatterySetAlarmMv(uint16_t alarm_mv)
{
    sb_ensure_init();
    if (alarm_mv < 9500u)  { alarm_mv = 9500u; }
    if (alarm_mv > 13000u) { alarm_mv = 13000u; }
    sb_st.alarm_mv = alarm_mv;
    sb_recalc_alarm();
    sb_dirty_bat = true;
}

bool Tools_BatteryAlarmActive(void)
{
    sb_ensure_init();
    return sb_st.alarm_active;
}

const ToolsSunBatState* Tools_SunBatState(void)
{
    sb_ensure_init();
    return &sb_st;
}

static void fmt_hhmm_min(char* buf, size_t sz, float mins)
{
    int total = (int)(mins + 0.5f);
    while (total < 0)     { total += 1440; }
    while (total >= 1440) { total -= 1440; }
    snprintf(buf, sz, "%02d:%02dZ", total / 60, total % 60);
}

static void sb_draw_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, SB_HDR_Y, GFX_SCR_W, SB_HDR_H, t->panel);
    Gfx_Text(6, 2, "SOL Y BAT.", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    tsu_civil_t civ;
    Tsu_MsToCivil(sb_st.utc_ms, &civ);
    char dbuf[24];
    snprintf(dbuf, sizeof dbuf, "%02u-%02u-%04u %02u:%02uZ",
             (unsigned)civ.day, (unsigned)civ.mon, (unsigned)civ.year,
             (unsigned)civ.hour, (unsigned)civ.min);
    Gfx_Text(GFX_SCR_W - 6, 3, dbuf, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_RIGHT);
}

static void sb_draw_solar(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_RRectAA(4, SB_SUN_Y, GFX_SCR_W - 8, SB_SUN_H, 5, t->panel_alt, t->bg);

    if (sb_st.locator[0] == '\0') {
        Gfx_Text(GFX_SCR_W / 2, SB_SUN_Y + 34, "SIN LOCATOR", &Gfx_Font16, t->warn, t->panel_alt, GFX_ALIGN_CENTER);
        Gfx_Text(GFX_SCR_W / 2, SB_SUN_Y + 60, "Pulsa LOCATOR (F1) para poner el tuyo", &Gfx_Font12,
                 t->text_dim, t->panel_alt, GFX_ALIGN_CENTER);
        return;
    }

    char coord[48];
    unsigned lat10 = (unsigned)(fabsf(sb_st.solar.lat_deg) * 10.0f + 0.5f);
    unsigned lon10 = (unsigned)(fabsf(sb_st.solar.lon_deg) * 10.0f + 0.5f);
    snprintf(coord, sizeof coord, "QTH %s  %u.%u%c %u.%u%c",
             sb_st.locator,
             lat10 / 10u, lat10 % 10u, sb_st.solar.lat_deg >= 0.0f ? 'N' : 'S',
             lon10 / 10u, lon10 % 10u, sb_st.solar.lon_deg >= 0.0f ? 'E' : 'W');
    Gfx_Text(12, SB_SUN_Y + 6, coord, &Gfx_Font12, t->text, t->panel_alt, GFX_ALIGN_LEFT);

    const char* p_txt = sb_st.solar.grayline ? "CREPUSCULO"
                      : (sb_st.solar.daylight ? "DIA" : "NOCHE");
    uint8_t p_st = sb_st.solar.grayline ? WPILL_WARN
                 : (sb_st.solar.daylight ? WPILL_OK : WPILL_OFF);
    int pw = Widget_PillWidth(p_txt, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 12, SB_SUN_Y + 5, 16, p_txt, &Gfx_Font10, p_st, t->panel_alt);

    char sr_s[12], ss_s[12], line1[40], line2[40];
    if (sb_st.solar.polar_day) {
        snprintf(sr_s, sizeof sr_s, "24 h DIA");
        snprintf(ss_s, sizeof ss_s, "--:--");
    } else if (sb_st.solar.polar_night) {
        snprintf(sr_s, sizeof sr_s, "--:--");
        snprintf(ss_s, sizeof ss_s, "24 h NOCHE");
    } else {
        fmt_hhmm_min(sr_s, sizeof sr_s, sb_st.solar.sunrise_utc_min);
        fmt_hhmm_min(ss_s, sizeof ss_s, sb_st.solar.sunset_utc_min);
    }

    snprintf(line1, sizeof line1, "Sale %s", sr_s);
    snprintf(line2, sizeof line2, "Pone %s", ss_s);
    Gfx_Text(12,  SB_SUN_Y + 28, line1, &Gfx_Font16, t->warn,   t->panel_alt, GFX_ALIGN_LEFT);
    Gfx_Text(166, SB_SUN_Y + 28, line2, &Gfx_Font16, t->accent, t->panel_alt, GFX_ALIGN_LEFT);

    int el10 = (int)(fabsf(sb_st.solar.elevation_deg) * 10.0f + 0.5f);
    int dl_m = (int)(sb_st.solar.day_len_min + 0.5f);
    snprintf(line1, sizeof line1, "Altura %c%d.%d   Rumbo %d gr",
             sb_st.solar.elevation_deg >= 0.0f ? '+' : '-',
             el10 / 10, el10 % 10, (int)(sb_st.solar.azimuth_deg + 0.5f));
    snprintf(line2, sizeof line2, "Dia %d h %02d", dl_m / 60, dl_m % 60);
    Gfx_Text(12,  SB_SUN_Y + 52, line1, &Gfx_Font12, t->text,     t->panel_alt, GFX_ALIGN_LEFT);
    Gfx_Text(308, SB_SUN_Y + 52, line2, &Gfx_Font12, t->text_dim, t->panel_alt, GFX_ALIGN_RIGHT);

    /* 24h daylight / gray-line bar (x=12..308, w=296, y=SB_SUN_Y+74..90). */
    const int bx = 12, bw = 296, by = SB_SUN_Y + 74, bh = 14;
    int sr_px = (int)((sb_st.solar.sunrise_utc_min * (float)bw) / 1440.0f);
    int ss_px = (int)((sb_st.solar.sunset_utc_min  * (float)bw) / 1440.0f);
    uint16_t night_c = t->panel;
    uint16_t day_c   = Gfx_Blend16(t->accent, t->panel_alt, 9);
    uint16_t gray_c  = t->warn;

    tsu_civil_t civ;
    Tsu_MsToCivil(sb_st.utc_ms, &civ);
    int now_px = ((int)(civ.hour * 60u + civ.min) * bw) / 1440;

    for (int col = 0; col < bw; col++) {
        bool in_day = false;
        if (sb_st.solar.polar_day) {
            in_day = true;
        } else if (!sb_st.solar.polar_night) {
            in_day = (sr_px <= ss_px) ? (col >= sr_px && col <= ss_px)
                                      : (col >= sr_px || col <= ss_px);
        }
        uint16_t c = in_day ? day_c : night_c;
        if (!sb_st.solar.polar_day && !sb_st.solar.polar_night) {
            int d_sr = col - sr_px; if (d_sr < 0) { d_sr = -d_sr; }
            int d_ss = col - ss_px; if (d_ss < 0) { d_ss = -d_ss; }
            if (d_sr <= 5 || d_ss <= 5) { c = gray_c; }
        }
        if (col == now_px || col == now_px + 1) {
            c = t->text;
        }
        Gfx_VLine(bx + col, by, bh, c);
    }
    Gfx_Text(bx,          by + bh + 1, "00Z", &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
    Gfx_Text(bx + bw / 2, by + bh + 1, "12Z", &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_CENTER);
    Gfx_Text(bx + bw,     by + bh + 1, "24Z", &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_RIGHT);
}

static void sb_draw_battery(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_RRectAA(4, SB_BAT_Y, GFX_SCR_W - 8, SB_BAT_H, 5, t->panel_alt, t->bg);

    char vbuf[24];
    snprintf(vbuf, sizeof vbuf, "BAT  %u.%02u V",
             (unsigned)(sb_st.vbat_mv / 1000u), (unsigned)((sb_st.vbat_mv % 1000u) / 10u));
    uint16_t vcol = sb_st.alarm_active ? t->alert
                  : ((sb_st.vbat_mv <= sb_st.alarm_mv + 500u) ? t->warn : t->ok);
    Gfx_Text(12, SB_BAT_Y + 7, vbuf, &Gfx_Font16, vcol, t->panel_alt, GFX_ALIGN_LEFT);

    const char* b_txt = sb_st.alarm_active ? "BATERIA BAJA"
                      : ((sb_st.vbat_mv <= sb_st.alarm_mv + 500u) ? "BAJA" : "OK");
    uint8_t b_st = sb_st.alarm_active ? WPILL_ALERT
                 : ((sb_st.vbat_mv <= sb_st.alarm_mv + 500u) ? WPILL_WARN : WPILL_OK);
    int pw = Widget_PillWidth(b_txt, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 12, SB_BAT_Y + 8, 16, b_txt, &Gfx_Font10, b_st, t->panel_alt);

    /* Segmented battery bar: 9.5 V .. 14.5 V (30 segments). Low=red, near-alarm=amber, healthy=green. */
    const int bx = 12, by = SB_BAT_Y + 34, bw = 296, bh = 13, nseg = 30;
    int val_mv = (int)sb_st.vbat_mv - 9500;
    if (val_mv < 0)    { val_mv = 0; }
    if (val_mv > 5000) { val_mv = 5000; }
    int lit = (val_mv * nseg + 2500) / 5000;
    int alm_x = bx + (((int)sb_st.alarm_mv - 9500) * bw) / 5000;

    for (int i = 0; i < nseg; i++) {
        int x0 = bx + (i * bw) / nseg;
        int x1 = bx + ((i + 1) * bw) / nseg - 1;
        uint16_t sc = t->panel;
        if (i < lit) {
            int seg_mv = 9500 + ((i + 1) * 5000) / nseg;
            if (seg_mv <= (int)sb_st.alarm_mv) {
                sc = t->alert;
            } else if (seg_mv <= (int)sb_st.alarm_mv + 500) {
                sc = t->warn;
            } else {
                sc = t->ok;
            }
        }
        Gfx_Fill(x0, by, x1 - x0, bh, sc);
    }
    /* Threshold marker line at alarm_mv */
    if (alm_x >= bx && alm_x < bx + bw) {
        Gfx_VLine(alm_x, by - 2, bh + 4, t->alert);
    }
    static const struct { int mv; const char* lbl; uint8_t align; } bmarks[] = {
        { 9500, "9.5", GFX_ALIGN_LEFT },
        { 11000, "11.0", GFX_ALIGN_CENTER },
        { 12500, "12.5", GFX_ALIGN_CENTER },
        { 14000, "14.0", GFX_ALIGN_CENTER }
    };
    for (int k = 0; k < 4; k++) {
        int mx = bx + ((bmarks[k].mv - 9500) * bw) / 5000;
        Gfx_Text(mx, by + bh + 2, bmarks[k].lbl, &Gfx_Font10, t->text_dim, t->panel_alt, bmarks[k].align);
    }

    char abuf[48];
    snprintf(abuf, sizeof abuf, "Aviso: %u.%01u V   Minima: %u.%02u V",
             (unsigned)(sb_st.alarm_mv / 1000u), (unsigned)((sb_st.alarm_mv % 1000u) / 100u),
             (unsigned)(sb_st.vbat_min_mv / 1000u), (unsigned)((sb_st.vbat_min_mv % 1000u) / 10u));
    Gfx_TextFixedField(12, SB_BAT_Y + 65, 296, abuf, &Gfx_Font12,
                       sb_st.alarm_active ? t->alert : t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
}

static void sb_draw_keys(void)
{
    static const char* const labels[WIDGET_SOFTKEY_COUNT] = {
        "LOCATOR", "AVISO -", "AVISO +", "MIN = 0", "SALIR"
    };
    Widget_SoftKeys(labels, 0u, &Gfx_Font10);
}

static void sb_handle_softkey(int idx)
{
    switch (idx) {
    case 0:
        if (sb_cb.on_edit_locator) {
            sb_cb.on_edit_locator();
        } else {
            /* Cycle between Bilbao IN83lh and Madrid IN80dj if no external editor hooked. */
            if (strncmp(sb_st.locator, "IN83", 4) == 0) {
                Tools_SetLocator("IN80dj");
            } else {
                Tools_SetLocator("IN83lh");
            }
        }
        break;
    case 1:
        Tools_BatterySetAlarmMv(sb_st.alarm_mv > 100u ? (uint16_t)(sb_st.alarm_mv - 100u) : 9500u);
        break;
    case 2:
        Tools_BatterySetAlarmMv((uint16_t)(sb_st.alarm_mv + 100u));
        break;
    case 3:
        sb_st.vbat_min_mv = sb_st.vbat_mv;
        sb_dirty_bat = true;
        break;
    case 4:
        if (sb_cb.on_exit) { sb_cb.on_exit(); }
        break;
    default:
        break;
    }
}

static bool sb_on_touch(int x, int y, bool hold)
{
    (void)hold;
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        sb_handle_softkey(sk);
        return true;
    }
    if (y >= SB_SUN_Y && y < SB_SUN_Y + (sb_st.locator[0] ? 26 : SB_SUN_H)) { sb_handle_softkey(0); return true; }    /* the locator */
    if (y >= SB_BAT_Y + 28 && y < SB_BAT_Y + 62) {                /* the bar: the warning goes where touched */
        int c = x - 12;
        c = c < 0 ? 0 : c > 296 ? 296 : c;
        Tools_BatterySetAlarmMv((uint16_t)((9500 + c * 5000 / 296 + 50) / 100 * 100));
        return true;
    }
    if (y >= SB_BAT_Y + 62 && y < WIDGET_SOFTKEY_Y && x >= 130) { sb_handle_softkey(3); return true; }                /* the minimum */
    return false;
}

static void sb_enter(void)
{
    sb_ensure_init();
    sb_active = true;
    Screen_SetTouchHandler(&SunBatteryScreen, sb_on_touch);
    sb_dirty_all = true;
}

static void sb_exit(void)
{
    sb_active = false;
}

static void sb_draw_full(void)
{
    sb_ensure_init();
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    sb_draw_header();
    sb_draw_solar();
    sb_draw_battery();
    sb_draw_keys();
    sb_dirty_all = sb_dirty_sun = sb_dirty_bat = false;
}

static void sb_update(void)
{
    if (!sb_active) {
        return;
    }
    if (sb_dirty_all) {
        sb_draw_full();
        return;
    }
    if (sb_dirty_sun) {
        sb_draw_header();
        sb_draw_solar();
        sb_dirty_sun = false;
    }
    if (sb_dirty_bat) {
        sb_draw_battery();
        sb_dirty_bat = false;
    }
}

static bool sb_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: sb_handle_softkey(0); return true;
    case BUTTON_F2_PRESSED: sb_handle_softkey(1); return true;
    case BUTTON_F3_PRESSED: sb_handle_softkey(2); return true;
    case BUTTON_F4_PRESSED: sb_handle_softkey(3); return true;
    case BUTTON_F5_PRESSED: sb_handle_softkey(4); return true;
    default: return false;
    }
}

static void sb_on_enc(uint8_t enc, int delta)
{
    if (delta != 0) {
        int next = (int)sb_st.alarm_mv + delta * 100;
        if (next < 9500)  { next = 9500; }
        if (next > 13000) { next = 13000; }
        Tools_BatterySetAlarmMv((uint16_t)next);
    }
}

const Screen SunBatteryScreen = {
    .name      = "Sun & Battery",
    .enter     = sb_enter,
    .exit      = sb_exit,
    .draw_full = sb_draw_full,
    .update    = sb_update,
    .on_key    = sb_on_key,
    .on_enc    = sb_on_enc
};
