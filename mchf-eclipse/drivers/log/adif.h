/* EA2OY fork - ADIF 3.1.6 export, streaming record by record. GPLv3. */
#ifndef ADIF_H
#define ADIF_H
#include <stdint.h>
#include <stdbool.h>
#include "qso_log.h"

#define ADIF_VERSION_STR   "3.1.6"
#define ADIF_PROGRAMID     "EA2OY-mcHF"
#ifndef ADIF_PROGRAMVERSION
#define ADIF_PROGRAMVERSION "1.0"
#endif
#define ADIF_MAX_HEADER    192
#define ADIF_MAX_RECORD    320   /* upper bound of Adif_FormatRecord output */

typedef int (*AdifWriteFn)(void* ctx, const char* buf, int len);  /* returns len, or <0 on error */

/* Pure formatters: return length (no NUL counted, buffer is NUL terminated) or -1 if cap too small. */
int  Adif_FormatHeader(char* buf, int cap);
int  Adif_FormatRecord(const QsoRec* r, char* buf, int cap);
/* Streaming: format into a small stack buffer and hand it to the writer; return bytes or <0. */
int  Adif_WriteHeader(AdifWriteFn w, void* ctx);
int  Adif_WriteRecord(const QsoRec* r, AdifWriteFn w, void* ctx);

bool        Adif_TimeUncertain(uint8_t time_src);  /* NONE / EEPROM_EST */
const char* Adif_TimeSrcName(uint8_t time_src);
/* utc_s = seconds since 2000-01-01 */
void Adif_UtcToCivil(uint32_t utc_s, uint16_t* y, uint8_t* mo, uint8_t* d, uint8_t* h, uint8_t* mi, uint8_t* s);
#endif
