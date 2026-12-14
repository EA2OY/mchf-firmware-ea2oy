/* EA2OY fork - Icom-style 320x240 main screen for UI v2. GPLv3. */
#ifndef SCREEN_MAIN_H
#define SCREEN_MAIN_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"
#include "widgets.h"

#define MAINSCR_SPEC_W        316
#define MAINSCR_SPEC_X        2
#define MAINSCR_SPEC_H        56
#define MAINSCR_WFALL_H       56
#define MAINSCR_MAX_PILLS     6
#define MAINSCR_SOFTKEY_COUNT 5
#define MAINSCR_ENC_COUNT     3

typedef enum {
    MAINSCR_METER_S = 0,     /* RX S-meter (0..100, 50 = S9) */
    MAINSCR_METER_PO_SWR,    /* TX Po + SWR + ALC */
    MAINSCR_METER_ALC        /* TX ALC emphasis */
} MainScrMeterMode;

typedef struct MainScreenCallbacks {
    void (*on_softkey)(int index, bool hold);
    void (*on_pill_touch)(int index, bool hold);
    void (*on_clock_touch)(bool hold);
    void (*on_vfo_touch)(bool hold);
    void (*on_meter_touch)(bool hold);
    void (*on_spectrum_touch)(int x, int y, uint32_t freq_hz, bool hold);
    void (*on_enc_touch)(int index, bool hold);
    bool (*on_hw_key)(uint8_t key, bool hold);
    void (*on_hw_enc)(uint8_t enc, int delta);
} MainScreenCallbacks;

typedef struct MainScreenState {
    /* VFO & TX state */
    uint32_t freq_hz;              /* active VFO dial frequency in Hz */
    uint32_t vfo_b_freq_hz;        /* secondary/inactive VFO frequency in Hz (0 = hidden) */
    uint32_t tx_freq_hz;           /* TX frequency in Hz (0 = same as freq_hz) */
    uint8_t  active_vfo;           /* 0 = VFO-A, 1 = VFO-B */
    bool     split;
    bool     tx_active;
    bool     tune_active;
    int32_t  rit_hz;

    /* Status bar */
    WPill    pills[MAINSCR_MAX_PILLS];
    uint8_t  npills;
    char     clock_str[16];        /* e.g. "14:32:07Z" */
    char     volts_str[10];        /* e.g. "13.8V" */
    uint8_t  volts_state;          /* WPILL_OFF / WPILL_WARN / WPILL_ALERT */

    /* Multifunction meter (integer scaled, no float/double) */
    uint8_t  meter_mode;           /* MainScrMeterMode */
    uint8_t  s_val;                /* 0..100 (50 = S9, 90 = S9+40) */
    uint8_t  s_peak;               /* 0..100 */
    char     s_text[16];           /* e.g. "S9+12" */
    uint16_t po_mw;                /* forward TX power in mW */
    uint16_t po_max_mw;            /* full-scale TX power in mW (0 -> 10000) */
    uint16_t swr_x100;             /* SWR * 100 (e.g. 125 = 1.25) */
    uint8_t  alc_pct;              /* 0..100 */

    /* Spectrum, IARU R1 bandplan & waterfall */
    uint32_t       spec_center_hz; /* 0 = use freq_hz */
    uint32_t       spec_span_hz;   /* total span in Hz (0 -> 48000) */
    int16_t        rx_filter_lo_hz;/* passband lower offset from RX freq, e.g. +300 */
    int16_t        rx_filter_hi_hz;/* passband upper offset from RX freq, e.g. +2700 */
    const uint8_t* spectrum_bins;  /* spec_len bytes (0..255), NULL = flat */
    uint16_t       spec_len;       /* 0 -> MAINSCR_SPEC_W */
    uint32_t       spectrum_seq;   /* increment when spectrum_bins changes */
    const uint8_t* waterfall_ring; /* wfall_rows * wfall_stride bytes (0..63), NULL = empty */
    uint16_t       wfall_w;        /* 0 -> MAINSCR_SPEC_W */
    uint16_t       wfall_stride;   /* 0 -> wfall_w */
    uint16_t       wfall_rows;     /* number of rows in ring */
    uint16_t       wfall_head;     /* newest row index in ring */
    uint32_t       waterfall_seq;  /* increment when waterfall changes */
    bool           force_oob_warning;

    /* Encoder bar (y = 200..220) */
    char     enc_labels[MAINSCR_ENC_COUNT][8];
    char     enc_values[MAINSCR_ENC_COUNT][12];
    int8_t   enc_active;           /* 0..2 or -1 */

    /* Softkeys F1..F5 (y = 220..240) */
    char     softkeys[MAINSCR_SOFTKEY_COUNT][10];
    uint8_t  softkey_active_mask;
    uint8_t  softkey_disabled_mask;
} MainScreenState;

extern const Screen MainScreen;

/* Populate state with sensible defaults (clear struct, set defaults). */
void             MainScreen_InitDefaults(MainScreenState* st);
MainScreenState* MainScreen_State(void);
void             MainScreen_SetCallbacks(const MainScreenCallbacks* cb);
void             MainScreen_Invalidate(void);

#endif
