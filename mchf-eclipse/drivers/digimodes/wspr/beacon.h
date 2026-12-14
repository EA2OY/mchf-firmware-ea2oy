/* EA2OY fork - CW / QRSS / FSKCW beacon encoder & timing generator. GPLv3. */
#ifndef BEACON_H
#define BEACON_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BEACON_MAX_TEXT   64u
#define BEACON_TX_FS      48000u

typedef enum {
    BEACON_MODE_CW = 0,    /* standard OOK CW (WPM 5..40) */
    BEACON_MODE_QRSS,      /* slow OOK CW (dot_ms 100..60000) */
    BEACON_MODE_FSKCW      /* continuous-carrier FSKCW (shifts up by fsk_shift_hz on key-down) */
} BeaconMode;

typedef struct BeaconCfg {
    BeaconMode mode;
    char       text[BEACON_MAX_TEXT];
    uint8_t    wpm;            /* CW mode: 5..40 WPM (default 12) */
    uint16_t   qrss_dot_ms;    /* QRSS/FSKCW dot duration in ms (e.g. 3000 = QRSS3) */
    float      fsk_shift_hz;   /* FSKCW shift in Hz (e.g. 5.0f) */
    uint16_t   audio_hz;       /* base audio tone Hz (200..2500, default 700) */
    uint16_t   repeat_sec;     /* 0 = continuous (7-dot gap), >0 = repeat period in seconds */
    int16_t    tx_level;       /* peak int16 amplitude (default 16000) */
} BeaconCfg;

/* Populate config with sensible defaults. */
void Beacon_InitDefaults(BeaconCfg* cfg);

/* Encode a single character into Morse pattern string (e.g. ".-" for 'A', NULL if unsupported). */
const char* Beacon_MorsePattern(char ch);

/* Start / stop the beacon state machine. */
bool Beacon_Start(const BeaconCfg* cfg);
void Beacon_Stop(void);
bool Beacon_Active(void);

/* Real-time status queries. */
bool     Beacon_IsKeyDown(void);           /* true during dit/dah mark */
bool     Beacon_IsCarrierOn(void);         /* OOK: == IsKeyDown; FSKCW: true throughout active message */
float    Beacon_CurrentFreqHz(void);       /* current audio frequency (includes FSK shift when mark) */
uint32_t Beacon_UnitMs(void);              /* active dit duration in ms */
uint32_t Beacon_MessageUnits(const BeaconCfg* cfg); /* total Morse units in message (incl. 7-dot gap) */

/* Advance timing by dt_ms (for hardware CW keyer / non-audio integration). */
void Beacon_TickMs(uint32_t dt_ms);

/* 48 kHz audio sample generator (also advances timing sample-accurately). */
int16_t Beacon_IsrTxSample48k(void);

#ifdef __cplusplus
}
#endif

#endif /* BEACON_H */
