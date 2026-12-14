/* EA2OY fork - time-signal minute-marker detector (RWM / WWV / WWVH). GPLv3.
 *
 * ISR side  : Tsig_FeedBlock12k() gets the demodulated 12 kHz audio (blocks of 8 samples), runs three
 *             Goertzel filters (tone, tone-400 Hz, tone+400 Hz) per 10 ms bin (120 samples) and stores
 *             two log-quantised powers per bin in a small ring.
 * Main side : Tsig_Step() drains the ring (bounded work per call), extracts keyed pulses with
 *             sub-bin edge refinement, recognises the minute marker and applies the correction.
 * The input must come through a wide (SSB-like, >= 2.4 kHz) filter: the reference bins at +-400 Hz
 * must see the same noise density as the tone bin. */
#ifndef TSIG_DETECT_H
#define TSIG_DETECT_H
#include <stdint.h>
#include <stdbool.h>

typedef enum { TSIG_MODE_RWM = 0, TSIG_MODE_WWV = 1, TSIG_MODE_WWVH = 2 } tsig_mode_t;
typedef enum { TSIG_IDLE = 0, TSIG_SEARCHING, TSIG_LOCKED, TSIG_TIMEOUT } tsig_state_t;

/* ---- calibration constants (override with -D) ---- */
#ifndef TSIG_PATH_DELAY_MS
#define TSIG_PATH_DELAY_MS   0     /* audio chain delay: DMA block + demod/filter group delay, to be measured */
#endif
#ifndef TSIG_PROP_DELAY_RWM_MS
#define TSIG_PROP_DELAY_RWM_MS  10 /* Moscow -> Iberia ~3000 km */
#endif
#ifndef TSIG_PROP_DELAY_WWV_MS
#define TSIG_PROP_DELAY_WWV_MS  30 /* Colorado / Hawaii -> Iberia, typical */
#endif
#ifndef TSIG_WWV_REQUIRE_PAIR
#define TSIG_WWV_REQUIRE_PAIR   1  /* WWV: two minute tones 60 s apart needed for lock */
#endif
#ifndef TSIG_MIN_CONF
#define TSIG_MIN_CONF           55
#endif
#define TSIG_RING               128u
#define TSIG_BIN_SAMPLES        120u    /* 10 ms at 12 kHz */
#define TSIG_BIN_FRAMES         480u    /* 10 ms at 48 kHz */
#define TSIG_BLOCK_FRAMES       32u     /* frames per ISR block */

typedef struct {
    tsig_state_t state;
    tsig_mode_t  mode;
    uint8_t  confidence;      /* 0..100 of the last evaluation / of the lock */
    uint8_t  snr_db;          /* SNR of the last pulse in the 100 Hz detection bin */
    uint8_t  pulses;          /* pulses accepted so far (saturating) */
    uint8_t  train;           /* second pulses aligned with the minute pulse */
    uint8_t  carrier;         /* carrier / very long tone seen */
    uint16_t elapsed_s;
    uint16_t timeout_s;
    uint16_t overruns;
    uint64_t minute_frames;   /* LOCKED: codec frame stamp of the minute boundary */
    int32_t  applied_delta_ms;
} tsig_status_t;

/* main loop: start a search (tone_hz 300..2500, e.g. 1000; WWV 1000, WWVH 1200, RWM = your BFO offset). */
void  Tsig_Start(tsig_mode_t mode, uint16_t tone_hz, uint16_t timeout_s);
void  Tsig_Stop(void);
/* ISR: call after Timesync_IsrFrames() of the same block. */
void  Tsig_FeedBlock12k(const float *x, uint32_t n);
/* main loop: cheap, call every pass. */
tsig_state_t Tsig_Step(void);
const tsig_status_t *Tsig_Status(void);

#endif
