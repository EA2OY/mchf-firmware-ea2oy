/* EA2OY fork - Elecraft T1 ATU remote protocol (KEY jack PE1/PE0) & 1 W closed-loop limiter. GPLv3. */
#include "elecraft_t1.h"
#include <string.h>

typedef struct {
    uint32_t min_hz;
    uint32_t max_hz;
    uint8_t  band_id;
    const char* name;
} T1BandRange;

static const T1BandRange t1_bands[] = {
    {  1800000u,  2000000u, T1_BAND_160M, "160m" },
    {  3500000u,  4000000u, T1_BAND_80M,  "80m"  },
    {  5250000u,  5450000u, T1_BAND_60M,  "60m"  },
    {  7000000u,  7300000u, T1_BAND_40M,  "40m"  },
    { 10100000u, 10150000u, T1_BAND_30M,  "30m"  },
    { 14000000u, 14350000u, T1_BAND_20M,  "20m"  },
    { 18068000u, 18168000u, T1_BAND_17M,  "17m"  },
    { 21000000u, 21450000u, T1_BAND_15M,  "15m"  },
    { 24890000u, 24990000u, T1_BAND_12M,  "12m"  },
    { 28000000u, 29700000u, T1_BAND_10M,  "10m"  },
    { 50000000u, 54000000u, T1_BAND_6M,   "6m"   }
};

uint8_t T1_BandFromFreqHz(uint32_t freq_hz)
{
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(t1_bands) / sizeof(t1_bands[0])); i++) {
        if (freq_hz >= t1_bands[i].min_hz && freq_hz <= t1_bands[i].max_hz) {
            return t1_bands[i].band_id;
        }
    }
    return T1_BAND_BYPASS;
}

const char* T1_BandName(uint8_t band_id)
{
    if (band_id == T1_BAND_BYPASS) {
        return "BYP";
    }
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(t1_bands) / sizeof(t1_bands[0])); i++) {
        if (t1_bands[i].band_id == band_id) {
            return t1_bands[i].name;
        }
    }
    return "?";
}

void T1_Init(T1_Ctrl* t1, const T1_Hal* hal)
{
    if (!t1) {
        return;
    }
    memset(t1, 0, sizeof *t1);
    if (hal) {
        t1->hal = *hal;
    }
    t1->current_band = T1_BAND_20M;
    t1->state = T1_PROT_IDLE;
    if (t1->hal.data_set_dir) { t1->hal.data_set_dir(false); }
    if (t1->hal.data_write)   { t1->hal.data_write(true); }
    if (t1->hal.tune_write)   { t1->hal.tune_write(false); }
}

void T1_SetBand(T1_Ctrl* t1, uint8_t band_id, bool push)
{
    if (!t1) {
        return;
    }
    if (band_id < T1_BAND_160M || band_id > T1_BAND_BYPASS) {
        band_id = T1_BAND_BYPASS;
    }
    t1->current_band = band_id;
    if (push) {
        t1->pending_push = true;
    }
}

void T1_TriggerTune(T1_Ctrl* t1, uint16_t pulse_ms)
{
    if (!t1 || !t1->hal.tune_write || !t1->hal.now_us) {
        return;
    }
    if (pulse_ms == 0u) {
        pulse_ms = T1_TUNE_PULSE_MS;
    }
    t1->tune_dur_us   = (uint32_t)pulse_ms * 1000u;
    t1->tune_start_us = t1->hal.now_us();
    t1->tune_active   = true;
    t1->hal.tune_write(true);
}

static void start_turnaround(T1_Ctrl* t1, uint32_t now_us)
{
    t1->tx_band   = t1->current_band;
    t1->t_mark_us = now_us;
    t1->state     = T1_PROT_TURNAROUND;
    if (t1->hal.data_set_dir) { t1->hal.data_set_dir(true); }
    if (t1->hal.data_write)   { t1->hal.data_write(false); }
}

void T1_Poll(T1_Ctrl* t1)
{
    if (!t1 || !t1->hal.now_us) {
        return;
    }
    uint32_t now = t1->hal.now_us();

    /* Manage PE0 TUNE pulse release. */
    if (t1->tune_active && (uint32_t)(now - t1->tune_start_us) >= t1->tune_dur_us) {
        t1->tune_active = false;
        if (t1->hal.tune_write) {
            t1->hal.tune_write(false);
        }
    }

    switch (t1->state) {
    case T1_PROT_IDLE:
        if (t1->hal.data_read && !t1->hal.data_read()) {
            t1->t_mark_us = now;
            t1->state     = T1_PROT_REQ_LOW;
        } else if (t1->pending_push) {
            t1->pending_push = false;
            start_turnaround(t1, now);
        }
        break;

    case T1_PROT_REQ_LOW:
        if (!t1->hal.data_read || t1->hal.data_read()) {
            uint32_t width = (uint32_t)(now - t1->t_mark_us);
            if (width >= T1_REQ_MIN_US && width <= T1_REQ_MAX_US) {
                t1->requests_seen++;
                t1->pending_push = false;
                start_turnaround(t1, now);
            } else {
                t1->state = T1_PROT_IDLE;
            }
        } else if ((uint32_t)(now - t1->t_mark_us) > T1_REQ_MAX_US) {
            /* Line held low (e.g. paddle plugged in); ignore until released. */
            t1->state = T1_PROT_IDLE;
        }
        break;

    case T1_PROT_TURNAROUND:
        if ((uint32_t)(now - t1->t_mark_us) >= T1_TURNAROUND_US) {
            t1->bit_pos   = 3u;
            t1->t_mark_us = now;
            t1->state     = T1_PROT_BIT_HIGH;
            if (t1->hal.data_write) { t1->hal.data_write(true); }
        }
        break;

    case T1_PROT_BIT_HIGH: {
        uint32_t high_us = ((t1->tx_band >> t1->bit_pos) & 1u) ? T1_BIT1_HIGH_US : T1_BIT0_HIGH_US;
        if ((uint32_t)(now - t1->t_mark_us) >= high_us) {
            t1->t_mark_us = now;
            t1->state     = T1_PROT_BIT_LOW;
            if (t1->hal.data_write) { t1->hal.data_write(false); }
        }
        break;
    }

    case T1_PROT_BIT_LOW:
        if ((uint32_t)(now - t1->t_mark_us) >= T1_BIT_LOW_US) {
            if (t1->bit_pos > 0u) {
                t1->bit_pos--;
                t1->t_mark_us = now;
                t1->state     = T1_PROT_BIT_HIGH;
                if (t1->hal.data_write) { t1->hal.data_write(true); }
            } else {
                if (t1->hal.data_write)   { t1->hal.data_write(true); }
                if (t1->hal.data_set_dir) { t1->hal.data_set_dir(false); }
                t1->frames_sent++;
                t1->state = T1_PROT_IDLE;
            }
        }
        break;
    }
}

void T1_SendBandBlocking(T1_Ctrl* t1, uint8_t band_id)
{
    if (!t1 || !t1->hal.now_us) {
        return;
    }
    T1_SetBand(t1, band_id, true);
    uint32_t start = t1->hal.now_us();
    while ((t1->pending_push || t1->state != T1_PROT_IDLE) &&
           (uint32_t)(t1->hal.now_us() - start) < 100000u) {
        T1_Poll(t1);
    }
}

/* ---------------------------------------------------------------- Closed-loop 1 W Auto-Limiter */

void T1_LimiterInitDefaults(T1_LimiterCfg* cfg)
{
    if (!cfg) {
        return;
    }
    cfg->target_watts     = T1_LIM_DEFAULT_TARGET_W;
    cfg->drive_min        = 0.05f;
    cfg->drive_max        = 0.90f;
    cfg->max_swr_abort    = 8.0f;
    cfg->max_refl_watts   = 0.85f;
    cfg->swr_transient_ms = 400u;
    cfg->timeout_ms       = 6000u;
}

static void clamp_cfg(T1_LimiterCfg* c)
{
    if (c->target_watts < T1_LIM_MIN_TARGET_W) { c->target_watts = T1_LIM_MIN_TARGET_W; }
    if (c->target_watts > T1_LIM_MAX_TARGET_W) { c->target_watts = T1_LIM_MAX_TARGET_W; }
    if (c->drive_min < 0.01f) { c->drive_min = 0.01f; }
    if (c->drive_min > 0.40f) { c->drive_min = 0.40f; }
    if (c->drive_max < c->drive_min) { c->drive_max = c->drive_min; }
    if (c->drive_max > 1.00f) { c->drive_max = 1.00f; }
    if (c->max_swr_abort < 2.0f) { c->max_swr_abort = 2.0f; }
    if (c->max_refl_watts < 0.25f) { c->max_refl_watts = 0.25f; }
    if (c->timeout_ms < 200u) { c->timeout_ms = 200u; }
}

void T1_LimiterStart(T1_Limiter* lim, const T1_LimiterCfg* cfg)
{
    if (!lim) {
        return;
    }
    memset(lim, 0, sizeof *lim);
    if (cfg) {
        lim->cfg = *cfg;
    } else {
        T1_LimiterInitDefaults(&lim->cfg);
    }
    clamp_cfg(&lim->cfg);
    lim->drive = lim->cfg.drive_min;
    lim->state = T1_LIM_RAMPING;
}

void T1_LimiterStop(T1_Limiter* lim)
{
    if (!lim) {
        return;
    }
    lim->drive = 0.0f;
    if (lim->state == T1_LIM_RAMPING ||
        lim->state == T1_LIM_REGULATING ||
        lim->state == T1_LIM_THROTTLED) {
        lim->state = T1_LIM_DONE;
    }
}

bool T1_LimiterIsActive(const T1_Limiter* lim)
{
    if (!lim) {
        return false;
    }
    return lim->state == T1_LIM_RAMPING ||
           lim->state == T1_LIM_REGULATING ||
           lim->state == T1_LIM_THROTTLED;
}

float T1_CalcReflectedWatts(float fwd_watts, float swr)
{
    if (fwd_watts <= 0.0f || swr <= 1.0f) {
        return 0.0f;
    }
    float gamma = (swr - 1.0f) / (swr + 1.0f);
    return fwd_watts * gamma * gamma;
}

float T1_LimiterStep(T1_Limiter* lim, float fwd_watts, float swr, uint32_t dt_ms)
{
    if (!lim || !T1_LimiterIsActive(lim)) {
        return 0.0f;
    }
    if (dt_ms == 0u)   { dt_ms = 1u; }
    if (dt_ms > 200u)  { dt_ms = 200u; }
    if (fwd_watts < 0.0f) { fwd_watts = 0.0f; }
    if (swr < 1.0f)       { swr = 1.0f; }

    lim->elapsed_ms += dt_ms;
    lim->last_fwd_w  = fwd_watts;
    lim->last_swr    = swr;
    lim->last_refl_w = T1_CalcReflectedWatts(fwd_watts, swr);

    if (lim->elapsed_ms >= lim->cfg.timeout_ms) {
        lim->drive = 0.0f;
        lim->state = T1_LIM_ABORT_TIMEOUT;
        return 0.0f;
    }

    /* Check excessive reflected power / SWR (tolerating brief relay-switching transients). */
    bool excessive_swr = (fwd_watts >= 0.15f * lim->cfg.target_watts) &&
                         (swr > lim->cfg.max_swr_abort ||
                          lim->last_refl_w > lim->cfg.max_refl_watts);
    if (excessive_swr) {
        lim->high_swr_ms += dt_ms;
        if (lim->high_swr_ms >= lim->cfg.swr_transient_ms) {
            lim->drive = 0.0f;
            lim->state = T1_LIM_ABORT_SWR;
            return 0.0f;
        }
    } else {
        lim->high_swr_ms = 0u;
    }

    const float target   = lim->cfg.target_watts;
    const float ceil_w   = target * T1_LIM_OVERPOWER_RATIO;
    const float floor_d  = lim->cfg.drive_min * 0.25f;
    const float dt_s     = (float)dt_ms * 0.001f;

    if (fwd_watts > ceil_w) {
        /* Hard over-power throttle: cut drive proportionally to bring power below target. */
        float ratio = target / fwd_watts;
        if (ratio < 0.35f) { ratio = 0.35f; }
        if (ratio > 0.88f) { ratio = 0.88f; }
        lim->drive *= ratio;
        if (lim->drive < floor_d) {
            lim->drive = floor_d;
        }
        lim->throttle_count++;
        lim->state = T1_LIM_THROTTLED;
    } else if (excessive_swr) {
        /* During a brief relay-switching SWR transient, hold drive steady (do not ramp up). */
        lim->state = T1_LIM_REGULATING;
    } else if (fwd_watts < target * 0.85f) {
        /* Smooth ramp-up toward target power. */
        float err_norm = (target - fwd_watts) / target;
        float step = 0.35f * err_norm * dt_s;
        if (step > 0.015f) { step = 0.015f; }
        if (step < 0.002f) { step = 0.002f; }
        lim->drive += step;
        lim->state = (fwd_watts < target * 0.50f) ? T1_LIM_RAMPING : T1_LIM_REGULATING;
    } else {
        /* Gentle fine regulation inside [0.85 * target, 1.15 * target]. */
        float err_norm = (target - fwd_watts) / target;
        lim->drive += 0.10f * err_norm * dt_s;
        lim->state = T1_LIM_REGULATING;
    }

    if (lim->drive < floor_d) {
        lim->drive = floor_d;
    } else if (lim->drive > lim->cfg.drive_max) {
        lim->drive = lim->cfg.drive_max;
    }
    return lim->drive;
}
