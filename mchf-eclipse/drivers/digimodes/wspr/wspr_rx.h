/* EA2OY fork - WSPR-2 receiver for the F407: the 2-minute slot fits in 57 kB (see wspr_rx.c). GPLv3. */
#ifndef WSPR_RX_H
#define WSPR_RX_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    char    call[14];
    char    grid[8];
    int8_t  dbm;
    int8_t  snr;       /* dB in 2500 Hz */
    int8_t  drift;     /* Hz in the whole message */
    int16_t dt10;      /* tenths of a second from the nominal start */
    int16_t hz10;      /* tenths of Hz from 1500 Hz */
} WsprSpot;

typedef enum { WSPR_RX_IDLE = 0, WSPR_RX_LISTENING, WSPR_RX_FULL, WSPR_RX_DECODING, WSPR_RX_DONE } WsprRxState;

/* a: 40 kB block, b: 32 kB block. Both 8-byte aligned. */
bool        WsprRx_Init(void* a, uint32_t a_bytes, void* b, uint32_t b_bytes);
uint32_t    WsprRx_Bytes(void);               /* what it uses of block b */
void        WsprRx_Close(void);
void        WsprRx_Stop(void);                /* drops the slot being stored or decoded */
/* Starts to store a slot. late_ms: time already gone since its start (that part stays empty). Drops any decode. */
void        WsprRx_Begin(uint32_t late_ms);
void        WsprRx_IsrRx12k(const float* x, int n);
/* Decode of the stored slot, in pieces. true: there is a new spot in *out. */
void        WsprRx_Decode(void);
bool        WsprRx_Step(uint32_t budget_us, uint32_t (*now_us)(void), WsprSpot* out);
WsprRxState WsprRx_State(void);
uint8_t     WsprRx_ProgressPct(void);         /* of the slot, or of the decode */
bool        WsprRx_Unpack(const uint8_t m[11], WsprSpot* s);

#endif
