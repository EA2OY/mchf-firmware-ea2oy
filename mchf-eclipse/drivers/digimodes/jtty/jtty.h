/* EA2OY fork - JTTY receiver and transmitter. GPLv3. No UTC slots: decodes all the audio band all the time. */
#ifndef JTTY_H
#define JTTY_H

#include <stdbool.h>
#include <stdint.h>
#include "jtty_codec.h"

#define JTTY_F_MIN_HZ   200                     /* lowest tone; the signal is 125 Hz wide */
#define JTTY_F_MAX_HZ   2700                    /* upper edge of the received band */
#define JTTY_BINS       160                     /* spectrum bins of 15.625 Hz from JTTY_F_MIN_HZ */
#define JTTY_LINES      24
#define JTTY_FRAME_MS   1888u

typedef struct {
    uint32_t id;                                /* grows by one per line; 0 = empty */
    uint32_t utc_s;                             /* clock when the line appeared */
    uint16_t hz;                                /* lowest tone */
    int8_t   snr;                               /* dB in 2500 Hz, best frame */
    uint8_t  open;                              /* more frames may follow */
    char     text[JTTY_MAX_CHARS + 1];
} jtty_line_t;

typedef struct {
    uint32_t frames;                            /* decoded */
    uint32_t tried;                             /* candidates examined */
    uint32_t dropped;                           /* lost for lack of time */
    uint32_t max_us;                            /* longest single step */
    uint32_t busy_us;                           /* total time spent */
} jtty_stats_t;

/* mem1: 32 kB or more (audio ring), mem2: JTTY_MEM2_BYTES or more. now_us may be NULL. */
bool     Jtty_Start(void* mem1, uint32_t bytes1, void* mem2, uint32_t bytes2, uint32_t (*now_us)(void));
void     Jtty_Stop(void);
bool     Jtty_Running(void);
uint32_t Jtty_Mem2Needed(void);

void     Jtty_IsrRx12k(const float* s, int n);  /* audio interrupt, n even */
bool     Jtty_Step(uint32_t utc_s);             /* main loop, a few ms at most; true = the lines changed */
void     Jtty_RxReset(void);                    /* forget unfinished messages (after a transmission) */

int      Jtty_LineCount(void);
const jtty_line_t* Jtty_Line(int i);            /* 0 = oldest */
void     Jtty_AddLine(const char* text, uint16_t hz, uint32_t utc_s);   /* own transmissions, snr = -128 */
void     Jtty_ClearLines(void);
const uint8_t* Jtty_Spectrum(uint32_t* seq);    /* JTTY_BINS smoothed levels, 0.5 dB units */
void     Jtty_GetStats(jtty_stats_t* st);

/* transmitter */
bool     Jtty_TxPrepare(const char* text, jtty_profile_t prof, uint16_t hz);
uint32_t Jtty_TxMs(void);                       /* length of the prepared message */
bool     Jtty_TxStart(void);                    /* call it before keying the radio */
bool     Jtty_TxActive(void);
void     Jtty_TxAbort(void);                    /* ramps down */
void     Jtty_TxKill(void);                     /* the radio is already in RX */
int16_t  Jtty_IsrTxSample48k(void);

#endif
