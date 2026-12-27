/* EA2OY fork - WEFAX (HF weather fax) receiver, IOC 576, 60/90/120 LPM. GPLv3.
 * Original code.  Float only, no malloc, all state in the caller's work buffer.
 *
 * Signal: FM subcarrier, 1500 Hz = black, 2300 Hz = white (1900 Hz centre, +-400 Hz).
 * Start signal: subcarrier alternating black/white at 300 Hz (about 5 s); then the
 * phasing lines (5 % pulse at the start of every line: black on white or white on black); then the
 * image, 1809 logical pixels per line (IOC 576 * pi), then the stop signal (450 Hz
 * black/white alternation).  Each line is delivered as 960 RGB565 (grey) pixels: enough to read the
 * figures of a map on a computer; the screen shows a third.  After the stop signal the next start
 * signal begins another picture. */
#ifndef WEFAX_H
#define WEFAX_H
#include <stdint.h>
#include <stdbool.h>

#define WEFAX_WIDTH 960u
#define WEFAX_IOC_PX 1810u     /* a line is as wide as this many lines are high */
#define WEFAX_HIST  64u        /* 1100..2700 Hz, 25 Hz each */

typedef enum {
    WEFAX_IDLE = 0,     /* waiting for the 300 Hz start signal */
    WEFAX_START_TONE,   /* start signal being received */
    WEFAX_PHASING,      /* looking for / tracking phasing lines */
    WEFAX_IMAGE,        /* image lines are delivered */
    WEFAX_DONE          /* stop signal seen (or Wefax_ForceStop) */
} Wefax_State_t;

typedef void (*Wefax_LineCb)(void* ctx, uint16_t y, const uint16_t* rgb565, uint16_t width);

typedef struct {
    uint8_t  state;        /* Wefax_State_t */
    uint8_t  lpm;
    uint16_t line;         /* image lines delivered */
    uint16_t phasing_lines;/* phasing lines seen */
    uint8_t  level_pct;
    uint8_t  stop_seen;
    int16_t  clock_ppm;    /* line period error estimated from the phasing lines */
    uint32_t image_id;
    uint32_t overruns;
} Wefax_Status_t;

uint32_t Wefax_WorkBytes(void);
/* lpm: 60, 90 or 120 */
bool     Wefax_Start(void* mem, uint32_t bytes, Wefax_LineCb line_cb, void* ctx, uint8_t lpm);
void     Wefax_Stop(void);
void     Wefax_IsrRx12k(const float* s, int n);   /* ISR: only copies samples */
void     Wefax_Step(uint32_t budget_us);
void     Wefax_Status(Wefax_Status_t* st);
/* Begin the image now without start tone / phasing (line grid starts at this instant;
 * use Wefax_Nudge to shift it). */
void     Wefax_ForceStart(void);
void     Wefax_ForceStop(void);                   /* flush held lines, state DONE */
void     Wefax_Nudge(int32_t samples);            /* shift the line grid (12 kHz samples) */
void     Wefax_NudgeLine(float part);             /* the same, in parts of a line */
void     Wefax_Hist(uint8_t out[WEFAX_HIST]);     /* how often each frequency was heard lately, 0..255: tuning help */
void     Wefax_SetClock(uint32_t (*now_us)(void));
void     Wefax_SetInputFullScale(float fs);

#endif
