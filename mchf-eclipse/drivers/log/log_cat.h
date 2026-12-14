/* EA2OY fork - transport-agnostic, resumable ADIF dump iterator (CAT, serial, anything). GPLv3. */
#ifndef LOG_CAT_H
#define LOG_CAT_H
#include <stdint.h>
#include <stdbool.h>
#include "adif.h"

typedef struct {
    uint16_t index;                 /* next record to format */
    uint16_t total;                 /* records at start */
    uint8_t  phase;                 /* 0 header, 1 records, 2 done */
    uint16_t pos, len;              /* pending text window */
    char     pend[ADIF_MAX_RECORD];
} LogCatIter;

#define LOGCAT_DONE      0
#define LOGCAT_PAUSED   (-2)        /* transmitting: nothing read, call again later */
#define LOGCAT_ERROR    (-1)

void LogCat_Start(LogCatIter* it);
/* Fills out[0..cap) with the next ADIF text (header first, then one record per EEPROM read).
 * Returns bytes produced (>0), LOGCAT_DONE at the end, LOGCAT_PAUSED while TX, LOGCAT_ERROR on
 * I/O failure. Unreadable (corrupt) records are skipped. Each call reads at most one record. */
int  LogCat_Next(LogCatIter* it, char* out, int cap);
#endif
