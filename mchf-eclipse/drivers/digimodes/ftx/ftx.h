/* EA2OY fork - FT8/FT4 modem (wraps kgoba/ft8_lib, MIT). GPLv3.
 *
 * RX : Ftx_IsrRx12k() (ISR, only stores samples)  ->  Ftx_Step() (main loop slices)  ->  Ftx_Decodes()
 * TX : Ftx_QueueTx() (main loop)  ->  Ftx_TxStart() at the slot boundary  ->  Ftx_IsrTxSample48k() (ISR)
 * Timing: the integration calls Ftx_SlotStart(utc) at every slot boundary (see INTEGRATION.md).
 */
#ifndef FTX_H
#define FTX_H
#include <stdint.h>
#include <stdbool.h>

typedef enum { FTX_FT8 = 0, FTX_FT4, FTX_FT2 } ftx_proto_t;

#define FTX_DEC_FLAG_HASHED_CALL  0x01   /* message contains a <hashed> callsign */

typedef struct {
    uint32_t slot_utc_s;   /* UTC second at slot start */
    int8_t   snr;          /* dB */
    int16_t  dt_10ms;      /* time offset in 10 ms units */
    uint16_t freq_hz;      /* audio frequency */
    char     text[36];     /* decoded message, NUL terminated */
    uint8_t  flags;
} ftx_decode_t;

/* work_mem: caller-provided buffer (spectrum overlay + static block), no malloc. */
void    Ftx_Start(ftx_proto_t p, void* work_mem, uint32_t work_bytes);
void    Ftx_Stop(void);
void    Ftx_IsrRx12k(const float* s, int n);    /* ISR, 12 kHz audio, typically n = 8 */
bool    Ftx_Step(uint32_t budget_us);            /* main loop slice; true when a slot decode finished */
int     Ftx_Decodes(ftx_decode_t* out, int max);
bool    Ftx_QueueTx(const char* msg, uint16_t audio_hz, uint8_t parity);
int16_t Ftx_IsrTxSample48k(void);               /* ISR, TX audio at 48 kHz */

/* ------------------------------------------------------------------------------------------ */
/* Additions (P5)                                                                              */
/* ------------------------------------------------------------------------------------------ */

#define FTX_MSG_LEN       36    /* message text buffer size incl. NUL (ftx_decode_t.text) */
#define FTX_SLOT_MS_FT8   15000u
#define FTX_SLOT_MS_FT4   7500u
#define FTX_SLOT_MS_FT2   3750u   /* FT2: 3.75 s T/R cycle (signal ~2.47 s) */
/* Parity (0 even, 1 odd) of the slot that starts at utc_s, the slot start truncated to whole seconds.
 * FT4 (7.5 s) and FT2 (3.75 s) slots do not start on whole seconds: rounding up to the next slot
 * boundary gives back the exact slot number. Single definition for the TX scheduler and the sequencer. */
static inline uint8_t Ftx_SlotParity(ftx_proto_t p, uint32_t utc_s)
{
    const uint32_t slot_ms = (p == FTX_FT2) ? FTX_SLOT_MS_FT2 : (p == FTX_FT4) ? FTX_SLOT_MS_FT4 : FTX_SLOT_MS_FT8;
    return (uint8_t)((((uint64_t)utc_s * 1000u + 999u) / slot_ms) & 1u);
}
#define FTX_TX_DELAY_MS   500u  /* signal starts this long after the slot boundary */

typedef enum {
    FTX_ST_STOPPED = 0,   /* Ftx_Start not called / Ftx_Stop */
    FTX_ST_IDLE,          /* started, waiting for Ftx_SlotStart */
    FTX_ST_CAPTURE,       /* building the waterfall as audio arrives */
    FTX_ST_SEARCH,        /* sync (Costas) candidate search */
    FTX_ST_DECODE         /* LDPC decode, one candidate at a time */
} ftx_state_t;

typedef struct {
    uint8_t  state;               /* ftx_state_t */
    uint8_t  proto;               /* ftx_proto_t */
    uint8_t  time_osr, freq_osr;
    uint16_t blocks_done;         /* waterfall blocks (symbols) captured in the current slot */
    uint16_t blocks_total;
    uint16_t first_block;         /* >0: capture of this slot started late (previous decode still running) */
    uint16_t candidates;          /* sync candidates found in the last search */
    uint16_t cand_done;           /* candidates already tried */
    uint16_t decoded;             /* unique messages decoded in the current (or last) slot */
    uint32_t slot_utc_s;
    uint32_t us_capture;          /* time used by the phases for the current/last slot, microseconds */
    uint32_t us_search;
    uint32_t us_decode;
    uint32_t us_unit_max[3];      /* longest single work unit: FFT frame, search slice, LDPC iteration/finish */
    uint32_t step_max_us;         /* longest Ftx_Step() call since Ftx_Start */
    uint32_t steps;               /* Ftx_Step() calls */
    uint32_t overruns;            /* RX ring overruns (a slot is dropped) */
    uint32_t slots_done;
    uint32_t waterfall_bytes;     /* size of the waterfall */
    uint32_t mem_used;            /* total work memory used */
    uint16_t decode_ms;           /* from the end of the capture to the results, last slot (real time) */
    uint8_t  cut;                 /* the last slot was cut short: the next one had started (see Ftx_RxPending) */
    uint8_t  fine;                /* Ftx_SetFine in use */
} ftx_stats_t;

/* Memory needs: returns total bytes of work memory needed for the protocol with the current OSR
 * setting; *waterfall_bytes (optional) receives the waterfall part, the largest single block. */
uint32_t Ftx_MemNeeded(ftx_proto_t p, uint32_t* waterfall_bytes);

/* Same as Ftx_Start but with up to two memory regions (mem2 may be NULL) and a result code.
 * The waterfall needs ONE contiguous block, everything else is spread over both regions. */
bool    Ftx_StartEx(ftx_proto_t p, void* mem1, uint32_t bytes1, void* mem2, uint32_t bytes2);

/* Time/OSR/gain configuration (call before Ftx_Start*, except SetRxScale/SetTimeSource) */
void    Ftx_SetOsr(int time_osr, int freq_osr);          /* default: FTX_TIME_OSR_*, FTX_FREQ_OSR_* compile time */
/* Fine reading: FT8 with twice the time steps (4 bits per cell, same memory) and, in all the modes, a second pass that
 * takes known text as read ("CQ", our callsign, the station of the contact). Needs more processor time. */
void    Ftx_SetFine(bool on);
/* What the second pass may expect (NULL or "": nothing). Cheap when nothing has changed. */
void    Ftx_SetKnown(const char* mycall, const char* dxcall);
void    Ftx_SetRxScale(float counts_per_unit);           /* audio unit -> int16 counts. 32767 (default): input is +-1.0 full scale */
void    Ftx_SetTimeSource(uint32_t (*now_us)(void));     /* host/tests; default on target: DWT cycle counter */

/* Call at every slot boundary (every 15 s / 7.5 s on UTC multiples) with the UTC second of the slot start.
 * ISR or main loop safe. The sample marker is taken from the number of 12 kHz samples received so far. */
void    Ftx_SlotStart(uint32_t slot_utc_s);

void    Ftx_GetStats(ftx_stats_t* st);
uint8_t Ftx_Progress(void);                              /* 0..100 within the current slot (capture, search, decode) */

/* The previous slot is still being decoded. It ends by itself at most FTX_LATE_MS_* after the slot boundary, so the
 * integration waits for it before Ftx_TxStart: the message to send may depend on it. */
bool    Ftx_RxPending(void);
/* Mean level of each 50 Hz of the audio in the slot just decoded, in half dB (0: not known), to look for a free place */
void    Ftx_Levels(uint8_t out[54]);
uint8_t Ftx_State(void);                                 /* ftx_state_t */
#define FTX_LATE_MS_FT8   1000u
#define FTX_LATE_MS_FT4   600u
#define FTX_LATE_MS_FT2   500u

/* ---- TX ---- */
/* Ftx_QueueTx packs the message and arms a transmission of the given parity (0: even slots, 1: odd slots,
 * parity = Ftx_SlotParity()). Ftx_TxDue() becomes true when Ftx_SlotStart() reported a slot of that
 * parity, or at once if such a slot has just begun: the integration then keys the transmitter and calls Ftx_TxStart(ms elapsed since slot start); from
 * then on Ftx_IsrTxSample48k() delivers silence until slot+0.5 s, then the GFSK signal, then zeros. */
bool    Ftx_TxDue(void);
bool    Ftx_TxStart(uint32_t ms_since_slot_start);
bool    Ftx_TxActive(void);                              /* true from Ftx_TxStart until the last sample */
void    Ftx_TxAbort(void);                               /* ISR safe, ramps down in 5 ms */
void    Ftx_TxKill(void);                                /* drop at once: only if the radio is not keyed (no TX ISR) */
void    Ftx_TxCancel(void);                              /* disarm a queued transmission */
void    Ftx_SetTxLevel(int16_t peak);                    /* peak amplitude of the int16 output, default 16000 */
uint16_t Ftx_TxFreq(void);                               /* audio frequency actually used (clamped 200..2500) */

/* ---- message helpers (UI / sequencer) ---- */
bool    Ftx_PackMessage(const char* text, uint8_t payload[10]);
bool    Ftx_UnpackMessage(const uint8_t payload[10], char out[FTX_MSG_LEN]);
/* mycall/mygrid/dxcall: upper case text; out[0] "CQ MYCALL GRID", out[1] "DX MY GRID", out[2] "DX MY -05",
 * out[3] "DX MY R-05", out[4] "DX MY RR73", out[5] "DX MY 73". dxcall may be NULL/"" (then out[1..5] are empty).
 * Returns the number of non-empty messages. */
int     Ftx_FormatStandardMsgs(const char* mycall, const char* mygrid, const char* dxcall, int snr, char out[6][FTX_MSG_LEN]);
/* "DX MY RRR" instead of RR73 (and the report formatting used above) */
void    Ftx_FormatRrr(const char* mycall, const char* dxcall, char out[FTX_MSG_LEN]);
void    Ftx_FormatReport(int snr, char out[4]);          /* "-05", "+12" (clamped -30..+32) */
/* Callsign hash table (22/12/10 bit hashes used by <...> callsigns), bounded, lives in the work memory */
void    Ftx_HashAdd(const char* callsign);
bool    Ftx_HashLookup(uint32_t hash22, char callsign[12]);

#endif
