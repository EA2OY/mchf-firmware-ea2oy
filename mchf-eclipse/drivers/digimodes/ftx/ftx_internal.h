/* EA2OY fork - FT8/FT4 modem internals (shared by ftx.c, ftx_tx.c, ftx_msg.c). GPLv3. */
#ifndef FTX_INTERNAL_H
#define FTX_INTERNAL_H

#include "ftx.h"
#include "ft8lib/monitor.h"
#include "ft8lib/decode.h"
#include "ft8lib/message.h"

/* ---- compile time configuration ---- */
#ifndef FTX_TIME_OSR_FT8
#define FTX_TIME_OSR_FT8   1      /* 2 needs ~75 kB of waterfall, see INTEGRATION.md */
#endif
#ifndef FTX_FREQ_OSR_FT8
#define FTX_FREQ_OSR_FT8   1
#endif
#ifndef FTX_TIME_OSR_FT4
#define FTX_TIME_OSR_FT4   2
#endif
#ifndef FTX_FREQ_OSR_FT4
#define FTX_FREQ_OSR_FT4   1
#endif
#ifndef FTX_TIME_OSR_FT2
#define FTX_TIME_OSR_FT2   2      /* as FT4: at 1 every signal in one quarter of the symbol phases is lost */
#endif
#ifndef FTX_FREQ_OSR_FT2
#define FTX_FREQ_OSR_FT2   1
#endif
#ifndef FTX_F_MIN_HZ
#define FTX_F_MIN_HZ       200.0f /* analysed audio range; the 2.7 kHz RX filter ends near 2.7 kHz */
#endif
#ifndef FTX_F_MAX_HZ
#define FTX_F_MAX_HZ       2700.0f
#endif
#ifndef FTX_MAX_CANDIDATES
#define FTX_MAX_CANDIDATES 140
#endif
#ifndef FTX_MIN_SCORE
#define FTX_MIN_SCORE      10
#endif
#ifndef FTX_LDPC_ITERATIONS
#define FTX_LDPC_ITERATIONS 25
#endif
#ifndef FTX_MAX_DECODES
#define FTX_MAX_DECODES    40     /* per slot (upstream demo: 50) */
#endif
#ifndef FTX_HASH_ENTRIES
#define FTX_HASH_ENTRIES   256    /* callsign hash table, 16 bytes each */
#endif
#ifndef FTX_CPU_MHZ
#define FTX_CPU_MHZ        168u
#endif
#define FTX_TX_PULSE_Q     128    /* gaussian pulse table points per symbol */
#define FTX_TX_LEVEL_DEFAULT 16000
#define FTX_TX_MAX_LATE_MS(p) ((p) == FTX_FT8 ? 2000u : (p) == FTX_FT4 ? 1000u : 700u)
/* The signals end 13.1 / 5.5 / 3.0 s after the slot boundary: listening until the end of the slot left no time to decode
 * and answer in the next one. Later signals (clock errors) lose only their last symbols. */
#ifndef FTX_CAPTURE_S_FT8
#define FTX_CAPTURE_S_FT8  13.65f
#endif
#ifndef FTX_CAPTURE_S_FT4
#define FTX_CAPTURE_S_FT4  6.25f
#endif
#ifndef FTX_CAPTURE_S_FT2
#define FTX_CAPTURE_S_FT2  3.27f
#endif
#define FTX_AP_MAX 3

#define FTX_RX_FS          12000
#define FTX_TX_FS          48000

typedef struct
{
    char callsign[12];
    uint32_t hash;         /* 8 MSBs: age, 22 LSBs: n22 hash */
} ftx_hash_entry_t;

typedef struct
{
    uint8_t payload[FTX_PAYLOAD_LENGTH_BYTES];
    uint16_t hash;
} ftx_dedup_t;

typedef struct
{
    /* -- configuration -- */
    uint8_t  proto;              /* ftx_proto_t */
    ftx_protocol_t lib_proto;
    uint8_t  state;              /* ftx_state_t */
    uint8_t  time_osr, freq_osr;
    int      block_size, sub_size, nfft;
    int      tpu;                /* time source ticks per microsecond */
    float    rx_scale;

    /* -- RX ring (written by the ISR) -- */
    int16_t* ring;
    uint32_t ring_mask;
    volatile uint32_t isr_total; /* total 12 kHz samples received since Ftx_Start */

    /* -- slot bookkeeping -- */
    volatile uint8_t  pend_flag;
    volatile uint32_t pend_utc;
    volatile uint32_t pend_pos;
    uint32_t slot_utc;
    uint32_t slot_mark;          /* isr_total value of sample 0 of the slot */
    uint32_t valid_from;         /* samples before are treated as zero (late start) */
    uint32_t slot_ms;

    /* -- waterfall / search / decode -- */
    monitor_t mon;
    ftx_search_t search;
    ftx_candidate_t* cands;
    int      n_cands;
    int      cand_idx;
    uint8_t  dec_phase;
    uint8_t  fine;
    int8_t   ap_now;             /* -1: plain pass; else index of the known text being tried */
    uint8_t  n_ap;
    struct { uint8_t bits[10], mask[10]; } ap[FTX_AP_MAX];
    uint8_t  cand_ok[(FTX_MAX_CANDIDATES + 7) / 8];  /* decoded, or on top of a decoded one */
    uint32_t cap_end;            /* isr_total when the capture ended */
    ftx_decode_work_t* dw;       /* overlays the FFT scratch (only one of them is active at a time) */
    int      wf_bytes;

    /* -- results -- */
    ftx_decode_t* res_work; int n_work;
    uint8_t level[54];
    ftx_decode_t* res_pub;  int n_pub;
    ftx_dedup_t*  dedup;
    ftx_hash_entry_t* hash;
    int      hash_count;

    /* -- statistics -- */
    ftx_stats_t st;
    uint32_t unit_est[3];        /* max measured unit duration in us (capture, search, decode) */
    uint32_t t_slot_ref;

    /* -- TX -- */
    uint8_t  tx_state;           /* 0 none, 1 armed, 2 due, 3 running, 4 ramp down */
    uint8_t  tx_parity;
    uint8_t  tx_nsym;
    uint8_t  tx_pulse_ok;        /* pulse table computed for tx_pulse_proto */
    uint8_t  tx_pulse_proto;
    uint8_t  tx_abort;
    uint8_t  slot_parity;        /* of the present slot */
    uint8_t  slot_used;          /* nothing (more) can be sent in the present slot */
    uint8_t  tx_tones[105 + 2];  /* tones padded with the first and last tone */
    uint16_t tx_freq;
    int16_t  tx_level;
    uint32_t tx_sps;             /* samples per symbol at 48 kHz */
    uint32_t tx_total;           /* signal length in samples */
    uint32_t tx_k;               /* sample index inside the signal */
    uint32_t tx_sym, tx_u;       /* symbol index and sample index inside the symbol */
    uint32_t tx_pfp;             /* fixed point pulse table position */
    uint32_t tx_pstep;
    uint32_t tx_delay;           /* silence samples still to play (or samples to skip when negative lead) */
    uint32_t tx_phase;           /* 32 bit phase accumulator */
    uint32_t tx_ramp;            /* ramp length in samples */
    uint32_t tx_abort_left, tx_abort_n;
    float    tx_spacing_hz;      /* tone spacing */
    float    tx_pulse[3 * FTX_TX_PULSE_Q + 2];
} ftx_ctx_t;

extern ftx_ctx_t* g_ftx;
extern const float ftx_sin_tab[1025];   /* sin(2 pi i / 1024) */

/* ftx_msg.c */
extern const ftx_callsign_hash_interface_t ftx_hash_if;
void ftx_hash_cleanup(ftx_ctx_t* c, uint8_t max_age);
void ftx_hash_reset(ftx_ctx_t* c);

/* ftx_tx.c */
void ftx_tx_init(ftx_ctx_t* c);

#endif
