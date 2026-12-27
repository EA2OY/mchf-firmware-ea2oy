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

/* Same numbering as the native ts.tx_meter_mode (METER_SWR, METER_AUDIO, METER_ALC). */
typedef enum {
    MAINSCR_METER_PO_SWR = 0, /* TX: Po bar + selected lower meter = SWR */
    MAINSCR_METER_AUDIO,      /* TX: lower meter = audio level */
    MAINSCR_METER_ALC         /* TX: lower meter = ALC */
} MainScrMeterMode;

/* Status-bar pill identities (touch dispatch is by id, not by slot). */
typedef enum {
    MAINSCR_PILL_MODE = 0, MAINSCR_PILL_FILTER, MAINSCR_PILL_AGC, MAINSCR_PILL_NR,
    MAINSCR_PILL_NB, MAINSCR_PILL_ATT, MAINSCR_PILL_APPS
} MainScrPillId;

/* Frequency-digit touch zones */
/* Labels of the VFO header with an action of their own */
typedef enum { MAINSCR_HDR_TRX = 0, MAINSCR_HDR_BAND, MAINSCR_HDR_LOCK, MAINSCR_HDR_SPLIT, MAINSCR_HDR_MEM } MainScrHdrId;

enum { MAINSCR_FZ_MHZ_KHZ = 0, MAINSCR_FZ_LAST3 = 1, MAINSCR_FZ_STEP = 2 };   /* STEP = the small step label */

typedef struct MainScreenCallbacks {
    void (*on_softkey)(int index, bool hold);
    void (*on_pill_touch)(int pill_id, bool hold);   /* MainScrPillId */
    void (*on_freq_touch)(int zone, bool hold);      /* MAINSCR_FZ_* */
    void (*on_power_touch)(bool hold);
    void (*on_band_select)(int band_id);             /* from the v2 band selector */
    void (*on_clock_touch)(bool hold);
    void (*on_volts_touch)(bool hold);
    void (*on_hdr_touch)(int id, bool hold);         /* MainScrHdrId */
    void (*on_decoder_touch)(bool hold);             /* the line of decoded text */
    void (*on_vfo_touch)(bool hold);
    void (*on_meter_touch)(bool hold);
    void (*on_cb_region_touch)(bool hold);         /* EA2OY CB: tap the CB pill -> cycle region plan */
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

    /* Status bar (texts are owned copies: the snapshot they come from is a stack temporary) */
    char     pill_txt[MAINSCR_MAX_PILLS][10];
    uint8_t  pill_state[MAINSCR_MAX_PILLS];
    uint8_t  pill_id[MAINSCR_MAX_PILLS];
    uint8_t  npills;

    /* VFO header / frequency extras */
    char     band_name[8];         /* native band name, "" = none */
    char     mem_label[8];         /* "" / "CAT" / "Mnn" */
    char     tx_src[5];            /* TX audio source shown while transmitting ("MIC", "L>L", ...) */
    char     power_str[6];         /* native power text ("5W", "FULL", ...) */
    uint8_t  power_state;          /* 0 normal, 1 TX disabled, 2 factor 0, 3 reduced */
    uint8_t  freq_lock;
    uint8_t  step_temp;            /* temporary (press-and-hold) step */
    uint8_t  dyn_tune;
    uint32_t tuning_step_hz;
    char     temp_str[8];          /* LO temperature, "" = none */
    uint8_t  tcxo_on;
    uint8_t  audio_pct;            /* TX audio peak 0..100 (AUDIO meter) */

    /* Decoder text strip (RTTY / PSK / CW) over the bottom of the waterfall */
    uint8_t  decoder_active;
    char     decoder_text[52];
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
    uint16_t       spec_crop_lo;   /* FENIX: shown part of the scope/waterfall data, in 1/1024 of its width */
    uint16_t       spec_crop_n;    /*        (0 = whole width) - used to centre the tuned frequency */
    /* FENIX: waterfall follows the tuning. Centre frequency of the full data width now and per
     * waterfall row (NULL / 0 = unknown, no shift), and Hz per data pixel. */
    uint32_t       spec_data_center_hz;
    uint32_t       spec_fft_center_hz;   /* data centre when the shown spectrum trace was taken */
    const uint32_t* wfall_row_center_hz;
    float          spec_data_hzpp;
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
    char     enc_sec[MAINSCR_ENC_COUNT][9]; /* dimmed secondary value of the encoder pair, "" = none */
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
/* How the screen is arranged. The three have the same labels, keys and touch zones. */
enum { MAINSCR_PANEL_CLASSIC = 0, MAINSCR_PANEL_NEEDLE, MAINSCR_PANEL_RELIEF, MAINSCR_PANEL_COUNT };
void             MainScreen_SetPanel(uint8_t panel);
const char*      MainScreen_PanelName(uint8_t panel);
/* Set / replace a status-bar pill (copies text). */
void             MainScreen_SetPill(int slot, uint8_t id, const char* text, uint8_t state);
/* Opens the v2 band selector over the scope (items from the native band table). */
struct BandSelItem;
void             MainScreen_OpenBandSel(const struct BandSelItem* items, int n, int current_id);

#endif
