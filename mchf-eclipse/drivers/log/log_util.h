/* EA2OY fork - compact QSO helpers: band, mode, callsign and locator handling. GPLv3. */
#ifndef LOG_UTIL_H
#define LOG_UTIL_H
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    QM_FT8 = 0, QM_FT4, QM_SSB, QM_CW, QM_RTTY, QM_PSK, QM_SSTV, QM_WSPR,
    QM_AM, QM_FM, QM_FREEDV, QM_FT2, QM_JTTY, QM_COUNT
} QsoMode;

typedef enum {
    QB_OTHER = 0, QB_160M, QB_80M, QB_60M, QB_40M, QB_30M, QB_20M, QB_17M,
    QB_15M, QB_12M, QB_10M, QB_6M, QB_COUNT
} QsoBand;

uint8_t     Log_BandFromHz(uint32_t hz);      /* QsoBand, QB_OTHER outside 160..6 m */
const char* Log_BandName(uint8_t band);       /* ADIF band string ("20m"), NULL for QB_OTHER/unknown */
const char* Log_ModeName(uint8_t mode);       /* short display name, "?" if unknown */

/* Callsign: trims blanks, upper-cases, accepts A-Z 0-9 and '/', 3..12 chars, at least one letter and
 * one digit, no leading/trailing/double '/'. out is NUL padded to 12 bytes. */
bool        Log_CallNormalize(const char* in, char out[12]);
/* Locator: AA00 or AA00aa (sub-square checked, then dropped); out = 4 upper-case chars. */
bool        Log_GridNormalize(const char* in, char out[4]);
#endif
