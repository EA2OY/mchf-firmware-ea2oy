/* EA2OY fork - Elecraft T1 ATU remote protocol (KEY jack PE1/PE0) & 1 W closed-loop limiter. GPLv3. */
#ifndef ELECRAFT_T1_H
#define ELECRAFT_T1_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Elecraft T1 4-bit Band IDs (owner's manual rev B, p. 8): 1..11 = 160..6 m, 0 = ignored (T1 falls
 * back to plain operation, no per-band memory), 12 = L and C set to 0 (bypass). */
enum {
    T1_BAND_NONE   = 0,
    T1_BAND_160M   = 1,
    T1_BAND_80M    = 2,
    T1_BAND_60M    = 3,
    T1_BAND_40M    = 4,
    T1_BAND_30M    = 5,
    T1_BAND_20M    = 6,
    T1_BAND_17M    = 7,
    T1_BAND_15M    = 8,
    T1_BAND_12M    = 9,
    T1_BAND_10M    = 10,
    T1_BAND_6M     = 11,
    T1_BAND_BYPASS = 12
};

/* Remote jack J3 (manual p. 8): tip = DATA, ring = TUNE, sleeve = ground.
 * TUNE: pulling it to ground for about 1/2 s starts an auto-tune (like holding the T1 switch);
 *       a shorter pull is a tap (power display mode). Either one wakes the T1 up.
 * DATA: idle low. Once awake the T1 sends a 50 ms HIGH request pulse. 10 ms after its end the
 *       controller sends the band ID, MSB first: per bit a high period (4 ms = 1, 1.5 ms = 0) and a
 *       1.5 ms low period; the last low period may last forever. Timing tolerance +/-15 %. */
#define T1_REQ_MIN_US        35000u   /* accepted request pulse width (nominal 50 ms) */
#define T1_REQ_MAX_US        75000u
#define T1_TURNAROUND_US     10000u
#define T1_BIT1_HIGH_US      4000u
#define T1_BIT0_HIGH_US      1500u
#define T1_BIT_LOW_US        1500u
#define T1_TUNE_PULSE_MS     600u     /* hold: auto-tune */
#define T1_WAKE_PULSE_MS     300u     /* tap: wake up only (power display mode, no tune) */
#define T1_CARRIER_DELAY_MS  (T1_TUNE_PULSE_MS + 300u)  /* key the carrier after the TUNE hold */
#define T1_SETTLED_MS        2000u    /* stop after SWR <= 1.5 stayed stable this long (manual p. 8) */

typedef struct T1_Hal {
    void     (*data_drive)(bool drive);    /* true: drive DATA (output), false: listen (input) */
    void     (*data_write)(bool high);     /* DATA level while driving */
    bool     (*data_read)(void);           /* DATA level */
    void     (*tune_write)(bool active);   /* true: pull TUNE to ground, false: release */
    uint32_t (*cycles)(void);              /* free-running CPU cycle counter (DWT) */
    uint32_t cyc_per_us;
    uint32_t (*irq_save)(void);            /* mask interrupts for the bit train, returns old state */
    void     (*irq_restore)(uint32_t);
} T1_Hal;

typedef struct T1_Ctrl {
    T1_Hal            hal;
    volatile uint8_t  current_band;   /* answered to every request */
    volatile uint8_t  override_band;  /* one-shot answer (e.g. bypass), 0xFF = none */
    volatile bool     req_high;
    volatile uint32_t rise_cyc;
    bool              tune_active;
    uint32_t          tune_start_cyc;
    uint32_t          tune_dur_cyc;
    volatile uint32_t requests_seen;
    volatile uint32_t frames_sent;
    volatile uint32_t bad_pulses;
    volatile uint8_t  last_sent;
    volatile uint32_t last_answer_ms; /* caller time stamp of the last answer (0 = never) */
    /* line diagnostics (whatever the T1 does on DATA, valid request or not) */
    volatile uint32_t edges;
    volatile uint32_t fall_cyc;
    volatile bool     have_fall;
    volatile uint32_t last_high_us;   /* width of the last high period seen */
    volatile uint32_t last_low_us;    /* width of the last low period seen (between two highs) */
} T1_Ctrl;

/* Map RF frequency in Hz to the T1 band ID (1..11, or T1_BAND_NONE outside the bands). */
uint8_t     T1_BandFromFreqHz(uint32_t freq_hz);
const char* T1_BandName(uint8_t band_id);

/* Initialize the controller: DATA listening, TUNE released. */
void T1_Init(T1_Ctrl* t1, const T1_Hal* hal);

/* Band answered to the next requests. */
void T1_SetBand(T1_Ctrl* t1, uint8_t band_id);

/* Answer only the next request with this band ID (e.g. T1_BAND_BYPASS). */
void T1_SetOneShotBand(T1_Ctrl* t1, uint8_t band_id);

/* Pull TUNE to ground for pulse_ms (T1_TUNE_PULSE_MS = auto-tune, T1_WAKE_PULSE_MS = wake only). */
void T1_TriggerTune(T1_Ctrl* t1, uint16_t pulse_ms);
bool T1_TuneActive(const T1_Ctrl* t1);

/* Main loop: releases TUNE at the end of the pulse. */
void T1_Poll(T1_Ctrl* t1);

/* Call on every DATA edge (EXTI, both edges). Answers a valid request at once (about 30 ms,
 * the bit train itself with interrupts masked so its timing stays within tolerance).
 * Returns true when a band ID was sent. */
bool T1_DataEdgeIsr(T1_Ctrl* t1);

/* ---------------------------------------------------------------- Closed-loop 1 W Auto-Limiter */

#define T1_LIM_DEFAULT_TARGET_W  1.0f
#define T1_LIM_MIN_TARGET_W      0.5f
#define T1_LIM_MAX_TARGET_W      2.0f
#define T1_LIM_OVERPOWER_RATIO   1.15f

typedef enum {
    T1_LIM_IDLE = 0,
    T1_LIM_RAMPING,
    T1_LIM_REGULATING,
    T1_LIM_THROTTLED,
    T1_LIM_DONE,
    T1_LIM_ABORT_SWR,
    T1_LIM_ABORT_TIMEOUT
} T1_LimState;

typedef struct T1_LimiterCfg {
    float    target_watts;      /* 0.5..2.0 W (default 1.0 W) */
    float    drive_min;         /* safe starting drive 0.01..0.30 (default 0.05) */
    float    drive_max;         /* ceiling drive 0.10..1.00 (default 0.90) */
    float    max_swr_abort;     /* sustained SWR abort threshold (default 8.0) */
    float    max_refl_watts;    /* sustained reflected power abort threshold (default 0.85 W) */
    uint32_t swr_transient_ms;  /* high-SWR transient tolerance during relay switching (default 400 ms) */
    uint32_t timeout_ms;        /* overall tune timeout (default 6000 ms) */
} T1_LimiterCfg;

typedef struct T1_Limiter {
    T1_LimiterCfg cfg;
    T1_LimState   state;
    float         drive;          /* 0.0..1.0 normalized TX drive */
    float         last_fwd_w;
    float         last_swr;
    float         last_refl_w;
    uint32_t      elapsed_ms;
    uint32_t      high_swr_ms;
    uint32_t      throttle_count;
} T1_Limiter;

typedef T1_Limiter T1_TuneLimiter;

void  T1_LimiterInitDefaults(T1_LimiterCfg* cfg);
/* Settings for a T1 auto-tune carrier: 10 s timeout (first tune ~5 s), 1.5 s SWR transients. */
void  T1_LimiterInitTuneCfg(T1_LimiterCfg* cfg, float target_watts);
void  T1_LimiterStart(T1_Limiter* lim, const T1_LimiterCfg* cfg);
void  T1_LimiterStop(T1_Limiter* lim);
bool  T1_LimiterIsActive(const T1_Limiter* lim);
float T1_CalcReflectedWatts(float fwd_watts, float swr);

/* Periodic update (every 10..20 ms) from mcHF directional coupler. Returns new TX drive [0..1]. */
float T1_LimiterStep(T1_Limiter* lim, float fwd_watts, float swr, uint32_t dt_ms);

#ifdef __cplusplus
}
#endif

#endif /* ELECRAFT_T1_H */
