/* EA2OY fork - Elecraft T1 ATU remote protocol (KEY jack PE1/PE0) & 1 W closed-loop limiter. GPLv3. */
#ifndef ELECRAFT_T1_H
#define ELECRAFT_T1_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Elecraft T1 4-bit Band IDs */
enum {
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

/* Protocol timing constants (microseconds). Tolerance: +/-15%. */
#define T1_TURNAROUND_US   10000u
#define T1_BIT1_HIGH_US    4000u
#define T1_BIT0_HIGH_US    1500u
#define T1_BIT_LOW_US      1500u
#define T1_REQ_MIN_US      200u
#define T1_REQ_MAX_US      200000u
#define T1_TUNE_PULSE_MS   250u

typedef struct T1_Hal {
    void     (*data_set_dir)(bool output); /* true: output, false: input w/ pull-up */
    void     (*data_write)(bool high);     /* PE1 (Tip): true=high/release, false=low */
    bool     (*data_read)(void);           /* PE1 (Tip): read current line level */
    void     (*tune_write)(bool active);   /* PE0 (Ring): true=assert TUNE (low), false=release */
    uint32_t (*now_us)(void);              /* monotonic microsecond counter */
} T1_Hal;

typedef enum {
    T1_PROT_IDLE = 0,
    T1_PROT_REQ_LOW,
    T1_PROT_TURNAROUND,
    T1_PROT_BIT_HIGH,
    T1_PROT_BIT_LOW
} T1_ProtState;

typedef struct T1_Ctrl {
    T1_Hal       hal;
    T1_ProtState state;
    uint8_t      current_band;   /* T1_BAND_* */
    uint8_t      tx_band;
    uint8_t      bit_pos;        /* 3 down to 0 */
    bool         pending_push;
    uint32_t     t_mark_us;
    bool         tune_active;
    uint32_t     tune_start_us;
    uint32_t     tune_dur_us;
    uint32_t     requests_seen;
    uint32_t     frames_sent;
} T1_Ctrl;

/* Map RF frequency in Hz to Elecraft T1 Band ID (1..11, or 12=bypass if out of bands). */
uint8_t     T1_BandFromFreqHz(uint32_t freq_hz);
const char* T1_BandName(uint8_t band_id);

/* Initialize T1 protocol controller and release PE1/PE0 to idle. */
void T1_Init(T1_Ctrl* t1, const T1_Hal* hal);

/* Set current band (for answering T1 requests); if push=true, proactively transmits frame. */
void T1_SetBand(T1_Ctrl* t1, uint8_t band_id, bool push);

/* Assert TUNE pulse on PE0 (Ring) for pulse_ms (0 -> default 250 ms). */
void T1_TriggerTune(T1_Ctrl* t1, uint16_t pulse_ms);

/* Non-blocking protocol step (call frequently in main loop or timer ISR). */
void T1_Poll(T1_Ctrl* t1);

/* Convenience blocking send (polls until frame completes, <= ~35 ms). */
void T1_SendBandBlocking(T1_Ctrl* t1, uint8_t band_id);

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
