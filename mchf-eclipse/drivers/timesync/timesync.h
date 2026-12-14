/* EA2OY fork - software UTC clock (no RTC needed). GPLv3. */
#ifndef TIMESYNC_H
#define TIMESYNC_H
#include <stdint.h>
#include <stdbool.h>

typedef enum { TSRC_NONE = 0, TSRC_EEPROM_EST, TSRC_MANUAL, TSRC_FT8, TSRC_RWM, TSRC_WWV, TSRC_CAT } tsrc_t;

void     Timesync_Init(void);
/* ISR context: called once per I2S block with the number of 48 kHz frames (32). */
void     Timesync_IsrFrames(uint32_t n);
/* UTC in milliseconds since 2000-01-01 00:00:00.
 * MUST read the 64-bit ISR-updated counter atomically (seqlock or short IRQ disable). */
uint64_t Timesync_NowMs(void);
void     Timesync_Set(uint64_t utc_ms, tsrc_t src);
/* "SYNC" key: the user pressed exactly at :00/:15/:30/:45 -> snap to nearest quarter minute. */
void     Timesync_AlignToQuarterMinute(void);
/* Small correction: utc += delta_ms. Positive = the clock was late (behind true UTC).
 * (FT8 DT convention: DT > 0 means our clock is early, so the DT corrector nudges by -DT.) */
void     Timesync_Nudge(int32_t delta_ms, tsrc_t src);
bool     Timesync_IsSynced(void);          /* true once a source better than EEPROM_EST was applied */
tsrc_t   Timesync_Source(void);
uint16_t Timesync_UncertaintyMs(void);
void     Timesync_SaveEstimate(void);      /* called at power-down, stores last UTC in EEPROM */

/* ---- additions (EA2OY P4) ---- */
#define TIMESYNC_FRAMES_PER_MS   48u          /* codec runs at 48 kHz */
#define TIMESYNC_UNC_UNKNOWN     0xFFFFu

/* Same as Timesync_Nudge but with an explicit uncertainty (ms). Main-loop context only. */
void     Timesync_NudgeUnc(int32_t delta_ms, tsrc_t src, uint16_t unc_ms);
/* Set + explicit uncertainty. Main-loop context only. */
void     Timesync_SetUnc(uint64_t utc_ms, tsrc_t src, uint16_t unc_ms);
uint16_t Timesync_DefaultUncertainty(tsrc_t src);
/* Codec-clock frame counter (48 kHz frames since Timesync_Init), atomic read (main loop). */
uint64_t Timesync_FramesNow(void);
/* Non-atomic read, ONLY for use inside the I2S ISR (or a higher priority). */
uint64_t Timesync_FramesIsr(void);
/* UTC ms for a codec frame stamp (e.g. detector result). Main loop. */
uint64_t Timesync_FramesToMs(uint64_t frames);
/* Current clock error budget helper: true while the clock is only an EEPROM estimate or unset;
 * the QSO log must refuse/flag entries then. */
bool     Timesync_NeedsConfirmation(void);
/* CAT (FT-817 emulation) clock set: unix seconds. Returns false if out of 2000..2099. The
 * sub-second part is unknown, so the clock is set to unix*1000+500 with 500 ms uncertainty. */
bool     Timesync_CatSetUnix(uint32_t unix_seconds);
/* Persistent estimate (EEPROM 0x1800..0x180F). Load: returns true if a valid record was found;
 * the clock is then set with source TSRC_EEPROM_EST (not synced). Save returns true if written. */
bool     Timesync_LoadEstimate(void);
#define TIMESYNC_EEPROM_ADDR     0x1800u

/* FT8/FT4 DT corrector (timesync_dt.c). dt_10ms: DT of each decode of ONE slot, in 10 ms units,
 * WSJT-X sign (positive = our clock early). proto: 0 = FT8, 1 = FT4. Returns the correction
 * applied in ms (0 if none). Call once per slot after decoding. */
#define FTX_DT_REF_10MS          0            /* nominal DT of correctly synced stations; calibrate in field test */
int32_t  Timesync_FeedFtxDt(const int16_t *dt_10ms, int n, uint8_t proto);
void     Timesync_DtReset(void);              /* forget the correction state (called by Timesync_Init) */

#endif
