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
/* Small correction (e.g. median FT8 DT), positive = clock is late. */
void     Timesync_Nudge(int32_t delta_ms, tsrc_t src);
bool     Timesync_IsSynced(void);          /* true once a source better than EEPROM_EST was applied */
tsrc_t   Timesync_Source(void);
uint16_t Timesync_UncertaintyMs(void);
void     Timesync_SaveEstimate(void);      /* called at power-down, stores last UTC in EEPROM */

#endif
