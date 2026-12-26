/* EA2OY fork - NCDXF/IARU beacons (from LINCE 7300). GPLv3.
 * 18 beacons take turns every 10 s on five bands: each one sends its call at 22 words per minute and four dashes. The
 * detector looks for the call that is due, not for any signal. Timetable and list: ncdxf.org/beacon (December 2026). */
#ifndef IBP_H
#define IBP_H
#include <stdint.h>
#include <stdbool.h>

#define IBP_N     18u
#define IBP_BANDS 5u

typedef struct { const char *call, *name, *grid; } IbpBeacon;
extern const IbpBeacon Ibp_List[IBP_N];
extern const uint32_t  Ibp_Hz[IBP_BANDS];

uint32_t Ibp_Bytes(void);
void     Ibp_Init(void* mem);
uint32_t Ibp_Turn(uint32_t sec, uint32_t band);          /* sec: within the 180 s cycle */
void     Ibp_Isr(void* mem, const float* x, uint32_t n, float hz);      /* 12 kHz; hz: audio frequency of the carrier */
uint32_t Ibp_Now(const void* mem);                       /* count of 20 ms blocks */
/* Call it 7 s after the start of the turn, which was at block t0. 1: it is the beacon; *db, in 2500 Hz; *ms: how late */
int      Ibp_Look(void* mem, uint32_t t0, uint32_t which, int32_t* db, int32_t* ms, float* like);
#endif
