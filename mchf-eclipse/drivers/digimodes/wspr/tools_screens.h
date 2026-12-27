/* EA2OY fork - Tools screens: SWR Analyzer, FT8 Prop Scanner, Sun & Battery. GPLv3. */
#ifndef TOOLS_SCREENS_H
#define TOOLS_SCREENS_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"
#include "elecraft_t1.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================ 1. SWR Analyzer */

#define TOOLS_SWR_MAX_POINTS  57u
#define TOOLS_SWR_DEFAULT_PTS 41u

typedef enum {
    TOOLS_SWR_IDLE = 0,
    TOOLS_SWR_SWEEPING,
    TOOLS_SWR_T1_TUNING,
    TOOLS_SWR_DONE,
    TOOLS_SWR_ABORTED
} ToolsSwrMode;

typedef enum {
    TOOLS_SWR_WHY_NONE = 0,
    TOOLS_SWR_WHY_HIGH,         /* SWR too high for too long: no antenna? */
    TOOLS_SWR_WHY_NO_POWER,     /* the coupler sees no power: nothing can be measured */
    TOOLS_SWR_WHY_TIMEOUT
} ToolsSwrWhy;

#define TOOLS_SWR_READS 3u      /* averages per point; the median counts */

typedef struct ToolsSwrCallbacks {
    void (*set_freq_hz)(uint32_t freq_hz);
    void (*set_tx_drive)(bool tx_on, float drive_0_to_1);
    bool (*read_coupler)(float* out_fwd_w, float* out_swr);    /* *out_swr = 0: not enough power to tell */
    void (*on_t1_tune_start)(uint32_t freq_hz, uint8_t t1_band_id);
    void (*on_exit)(void);
    uint32_t (*coupler_seq)(bool restart);  /* number of the last finished average; restart: drop the half-made one */
    void (*on_next_band)(void);             /* the band pill was touched */
} ToolsSwrCallbacks;

typedef struct ToolsSwrState {
    ToolsSwrMode mode;
    uint32_t     band_min_hz;
    uint32_t     band_max_hz;
    uint32_t     span_min_hz;
    uint32_t     span_max_hz;
    uint32_t     center_hz;
    uint8_t      span_mode;         /* 0=band, 1=200k, 2=100k, 3=50k */
    uint8_t      npoints;           /* <= TOOLS_SWR_MAX_POINTS */
    uint8_t      sweep_idx;
    uint8_t      cursor_idx;
    uint8_t      min_idx;
    uint16_t     swr_x100[TOOLS_SWR_MAX_POINTS]; /* 100 = 1.00, 0 = unmeasured */
    uint16_t     min_swr_x100;
    uint32_t     min_freq_hz;
    float        last_fwd_w;
    float        last_swr;
    uint32_t     point_elapsed_ms;
    uint32_t     tune_settled_ms;
    uint32_t     t1_wait_ms;        /* T1 tune: time since the TUNE pulse started */
    bool         t1_keyed;          /* T1 tune: carrier keyed (after the TUNE hold) */
    uint8_t      t1_band_id;
    bool         no_band;           /* the dial is outside the bands: nothing to sweep */
    bool         away;              /* the radio is not on home_hz */
    uint32_t     home_hz;           /* where the operator was: always goes back there */
    bool         pt_ready;          /* this point: the frequency change has settled */
    bool         warm;              /* the sweep has reached its power */
    uint8_t      pt_n;
    uint8_t      gaps;              /* points in a row without a measurement */
    uint8_t      bad;               /* points in a row with the SWR of a missing antenna */
    uint32_t     pt_seq;
    float        pt_swr[TOOLS_SWR_READS];
    uint8_t      why;               /* ToolsSwrWhy, after TOOLS_SWR_ABORTED */
    bool         was_t1;            /* what was aborted: the T1 tune, not the sweep */
    T1_Limiter   limiter;
} ToolsSwrState;

extern const Screen SwrAnalyzerScreen;

void Tools_SwrSetCallbacks(const ToolsSwrCallbacks* cb);
void Tools_SwrSetT1TargetWatts(float watts);
void Tools_SwrConfigureBand(uint32_t band_min_hz, uint32_t band_max_hz, uint32_t center_hz);
void Tools_SwrStartSweep(void);
void Tools_SwrStartT1Tune(void);
void Tools_SwrStop(void);
void Tools_SwrStep(uint32_t dt_ms);
void Tools_SwrSetPoints(const uint16_t* swr_x100, uint8_t count); /* for tests/presets */
const ToolsSwrState* Tools_SwrState(void);
/* Edges of the stretch around the minimum with SWR <= limit. False if the minimum is above it. *open: bit 0 / bit 1 = the
 * low / high edge was not reached (end of the sweep, or a point not measured). */
bool Tools_SwrBandwidth(uint16_t limit_x100, uint32_t* lo_hz, uint32_t* hi_hz, uint8_t* open);
/* What the antenna needs to have its minimum at want_hz: centimetres for each half of a dipole, or for a quarter-wave
 * vertical (71.25 / MHz metres). > 0: longer. */
int32_t Tools_SwrWireCm(uint32_t min_hz, uint32_t want_hz);

/* ================================================================ 2. FT8 Prop Scanner */

#define TOOLS_PROP_BANDS 10u

typedef struct ToolsPropBandRow {
    const char* name;
    uint32_t    ft8_freq_hz;
    uint16_t    decode_count;
    int8_t      best_snr;
    bool        has_snr;
    uint32_t    last_utc_s;     /* seconds since 2000-01-01, 0 = none */
    bool        enabled;
} ToolsPropBandRow;

typedef struct ToolsPropCallbacks {
    void (*set_freq_hz)(uint32_t freq_hz);
    void (*on_tune_band)(uint8_t band_idx, uint32_t freq_hz);
    void (*on_exit)(void);
} ToolsPropCallbacks;

typedef struct ToolsPropState {
    ToolsPropBandRow bands[TOOLS_PROP_BANDS];
    bool             scanning;
    uint8_t          active_band;
    uint8_t          selected_band;
    uint16_t         hop_sec;          /* 15, 30, 60, 120 */
    uint16_t         countdown_sec;
    uint64_t         last_hop_slot;
    uint64_t         last_utc_ms;
} ToolsPropState;

extern const Screen PropScannerScreen;

void Tools_PropSetCallbacks(const ToolsPropCallbacks* cb);
void Tools_PropScanStart(void);
void Tools_PropScanPause(void);
void Tools_PropScanClear(void);
void Tools_PropScanFeedDecodes(uint8_t band_idx, int count, int8_t best_snr, uint64_t utc_ms);
void Tools_PropScanStep(uint64_t utc_ms);
const ToolsPropState* Tools_PropState(void);

/* ================================================================ 3. Sun & Battery */

typedef struct ToolsSolarInfo {
    bool    valid;
    float   lat_deg;
    float   lon_deg;           /* East positive */
    float   sunrise_utc_min;   /* 0..1440 */
    float   sunset_utc_min;    /* 0..1440 */
    float   noon_utc_min;      /* 0..1440 */
    float   day_len_min;       /* 0..1440 */
    float   elevation_deg;     /* -90..+90 */
    float   azimuth_deg;       /* 0..360 (0=N, 90=E, 180=S, 270=W) */
    bool    polar_day;
    bool    polar_night;
    bool    grayline;          /* |elevation_deg| <= 6.0f */
    bool    daylight;          /* elevation_deg > 0.0f */
} ToolsSolarInfo;

typedef struct ToolsSunBatCallbacks {
    void (*on_edit_locator)(void);
    void (*on_exit)(void);
} ToolsSunBatCallbacks;

typedef struct ToolsSunBatState {
    char           locator[8];
    uint64_t       utc_ms;
    ToolsSolarInfo solar;
    uint16_t       vbat_mv;
    uint16_t       vbat_min_mv;
    uint16_t       alarm_mv;         /* configurable low-voltage alarm threshold, mV */
    bool           alarm_active;
} ToolsSunBatState;

extern const Screen SunBatteryScreen;

/* Pure float Maidenhead (4/6-char) -> lat/lon and NOAA solar ephemeris. */
bool Tools_MaidenheadToLatLon(const char* grid, float* out_lat_deg, float* out_lon_deg);
bool Tools_CalcSolar(const char* grid, uint64_t utc_ms, ToolsSolarInfo* out);

void Tools_SunBatSetCallbacks(const ToolsSunBatCallbacks* cb);
void Tools_SetLocator(const char* grid);
void Tools_SetUtcMs(uint64_t utc_ms);
void Tools_BatteryUpdate(uint16_t vbat_mv);
void Tools_BatteryResetMin(void);
void Tools_BatterySetAlarmMv(uint16_t alarm_mv);
bool Tools_BatteryAlarmActive(void);
const ToolsSunBatState* Tools_SunBatState(void);

#ifdef __cplusplus
}
#endif

#endif /* TOOLS_SCREENS_H */
