/* EA2OY fork - pure date/time helpers for the software UTC clock. GPLv3.
 * No hardware access, host-testable. Epoch is 2000-01-01 00:00:00 UTC;
 * calendar helpers are valid for 2000..2099 (no century exceptions needed:
 * 2000 is a leap year and 2100 is out of range). */
#ifndef TIMESYNC_UTIL_H
#define TIMESYNC_UTIL_H
#include <stdint.h>
#include <stdbool.h>

#define TSU_UNIX_AT_EPOCH2000   946684800UL   /* Unix seconds of 2000-01-01 */
#define TSU_MS_PER_DAY          86400000ULL
#define TSU_MAX_MS              (36525ULL * TSU_MS_PER_DAY) /* 2100-01-01, exclusive */

typedef struct {
    uint16_t year;   /* 2000..2099 */
    uint8_t  mon;    /* 1..12 */
    uint8_t  day;    /* 1..31 */
    uint8_t  hour;   /* 0..23 */
    uint8_t  min;    /* 0..59 */
    uint8_t  sec;    /* 0..59 */
    uint16_t ms;     /* 0..999 */
} tsu_civil_t;

typedef enum { TSU_PROTO_FT8 = 0, TSU_PROTO_FT4 = 1, TSU_PROTO_FT2 = 2 } tsu_proto_t;

bool     Tsu_IsLeap(int year);
uint8_t  Tsu_DaysInMonth(int year, int mon);
/* Days since 2000-01-01 (may be negative for earlier dates). */
int32_t  Tsu_DaysFromCivil(int year, int mon, int day);
void     Tsu_CivilFromDays(int32_t days, int *year, int *mon, int *day);
/* ms since epoch <-> broken down time. CivilToMs returns false if a field is out of range. */
bool     Tsu_CivilToMs(const tsu_civil_t *c, uint64_t *ms);
void     Tsu_MsToCivil(uint64_t ms, tsu_civil_t *c);
bool     Tsu_UnixToMs(uint32_t unix_s, uint64_t *ms);
uint32_t Tsu_MsToUnix(uint64_t ms);
/* 0 = Monday .. 6 = Sunday */
uint8_t  Tsu_DayOfWeek(int year, int mon, int day);

/* Formatting. Buffers: time >= 10 bytes, date >= 11, iso >= 21 (NUL included). */
void Tsu_FormatTime(char *buf, const tsu_civil_t *c);   /* "HH:MM:SSZ"            */
void Tsu_FormatDate(char *buf, const tsu_civil_t *c);   /* "DD-MM-YYYY"           */
void Tsu_FormatIso (char *buf, const tsu_civil_t *c);   /* "YYYY-MM-DDTHH:MM:SSZ" */

/* FT8 (15 s) / FT4 (7.5 s) slots, aligned to the UTC day start (and so to :00). */
uint32_t Tsu_SlotLengthMs(tsu_proto_t p);
uint64_t Tsu_SlotIndex(uint64_t utc_ms, tsu_proto_t p);       /* absolute slot number   */
uint32_t Tsu_SlotPhaseMs(uint64_t utc_ms, tsu_proto_t p);     /* ms into the slot       */
uint8_t  Tsu_SlotParity(uint64_t utc_ms, tsu_proto_t p);      /* 0 even (FT8: :00/:30), 1 odd */
uint32_t Tsu_MsToNextSlot(uint64_t utc_ms, tsu_proto_t p);

#endif
