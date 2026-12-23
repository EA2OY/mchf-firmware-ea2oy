/* EA2OY fork - WSPR-2 encoder, 48 kHz 4-FSK TX generator & band-hopping scheduler. GPLv3. */
#ifndef WSPR_H
#define WSPR_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WSPR_SYMBOL_COUNT     162u
#define WSPR_TX_FS            48000u
#define WSPR_SYMBOL_SAMPLES   32768u                 /* 8192 * 4 samples = 0.682667 s */
#define WSPR_TONE_SPACING_HZ  (12000.0f / 8192.0f)   /* 1.46484375 Hz */
#define WSPR_DEFAULT_AUDIO_HZ 1500u
#define WSPR_TX_DELAY_MS      1000u                  /* start 1.0 s into even UTC minute */
#define WSPR_SLOT_MS          120000ULL              /* 2 minutes */
#define WSPR_MAX_HOPS         12u

typedef enum {
    WSPR_BAND_160M = 0,
    WSPR_BAND_80M,
    WSPR_BAND_60M,
    WSPR_BAND_40M,
    WSPR_BAND_30M,
    WSPR_BAND_20M,
    WSPR_BAND_17M,
    WSPR_BAND_15M,
    WSPR_BAND_12M,
    WSPR_BAND_10M,
    WSPR_BAND_6M,
    WSPR_STD_BAND_COUNT
} WsprStdBand;

typedef struct WsprHopEntry {
    uint32_t dial_freq_hz;
    uint16_t audio_hz;
    int8_t   dbm;
    uint8_t  tx_pct;     /* 0..100% probability/duty per slot visit */
    bool     enabled;
} WsprHopEntry;

typedef enum {
    WSPR_SCHED_NONE = 0,
    WSPR_SCHED_TUNE_BAND,
    WSPR_SCHED_START_TX,
    WSPR_SCHED_STOP_TX
} WsprSchedAction;

typedef struct WsprSched {
    char         callsign[12];
    char         grid4[8];
    WsprHopEntry hops[WSPR_MAX_HOPS];
    uint8_t      nhops;
    uint8_t      cur_hop;
    bool         enabled;
    bool         has_slot;
    uint64_t     last_slot;
    bool         slot_tx_planned;
    bool         slot_tx_started;
    uint32_t     rng_state;
    uint16_t     duty_acc;
} WsprSched;

/* Clamp dBm to 0..60 and snap to nearest standard WSPR power level (ending in 0, 3, or 7). */
int  Wspr_SnapDbm(int dbm);

/* Pack standard Type-1 callsign + 4-char Maidenhead grid + dBm into 50 bits (7 bytes, MSB-first). */
bool Wspr_PackMessage(const char* callsign, const char* grid4, int dbm, uint8_t packed7[7]);

/* Full WSPR-2 encode -> 162 4-FSK channel symbols (0..3). */
bool Wspr_Encode(const char* callsign, const char* grid4, int dbm,
                 uint8_t symbols[WSPR_SYMBOL_COUNT]);

/* 48 kHz continuous-phase 4-FSK TX sample generator. */
void     Wspr_TxInit(void);
bool     Wspr_TxStart(const char* callsign, const char* grid4, int dbm,
                      uint16_t audio_hz, uint32_t delay_ms);
void     Wspr_TxAbort(void);
/* Drops the transmission at once, only when the radio is not keyed: the abort ramp runs in the TX ISR, and in RX
 * it never ends, so Wspr_TxActive would stay true and the PTT line would stay ignored. */
void     Wspr_TxKill(void);
bool     Wspr_TxActive(void);
void     Wspr_TxSetLevel(int16_t peak);
uint16_t Wspr_TxAudioHz(void);
uint8_t  Wspr_TxCurrentSymbol(void);
uint8_t  Wspr_TxProgressPct(void);
int16_t  Wspr_IsrTxSample48k(void);

/* Standard IARU/WSPR dial frequencies (USB dial, Hz). */
uint32_t    Wspr_StandardDialFreq(WsprStdBand band);
const char* Wspr_StandardBandName(WsprStdBand band);

/* Even-minute UTC band-hopping scheduler. */
void            Wspr_SchedInit(WsprSched* sc, const char* callsign, const char* grid4);
bool            Wspr_SchedAddHop(WsprSched* sc, uint32_t dial_freq_hz,
                                 uint16_t audio_hz, int8_t dbm, uint8_t tx_pct);
void            Wspr_SchedClearHops(WsprSched* sc);
void            Wspr_SchedEnable(WsprSched* sc, bool enable);
WsprSchedAction Wspr_SchedTick(WsprSched* sc, uint64_t utc_ms,
                               uint32_t* out_dial_freq_hz,
                               uint16_t* out_audio_hz,
                               int8_t*   out_dbm);

#ifdef __cplusplus
}
#endif

#endif /* WSPR_H */
