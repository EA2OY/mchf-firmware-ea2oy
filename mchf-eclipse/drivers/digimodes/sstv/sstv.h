/* EA2OY fork - SSTV receiver (Robot 36/72, Martin M1/M2, Scottie S1/S2/DX, PD50 to PD290, Wraase SC2-180).
 * Original code, GPLv3.  Float only (no double), no malloc.
 *
 * Usage:
 *   Sstv_Start(mem, bytes, line_cb, ctx);   work memory >= Sstv_WorkBytes()
 *   audio ISR (12 kHz, after AGC):  Sstv_IsrRx12k(buf, 8);
 *   main loop, every few ms:        Sstv_Step(budget_us);
 *   UI:                             Sstv_Status(&st);
 * Every finished image line is delivered through line_cb as 320 RGB565 pixels. */
#ifndef SSTV_H
#define SSTV_H
#include <stdint.h>
#include <stdbool.h>

#define SSTV_WIDTH 320u

typedef enum {
    SSTV_ROBOT36 = 0, SSTV_ROBOT72, SSTV_MARTIN_M1, SSTV_MARTIN_M2,
    SSTV_SCOTTIE_S1, SSTV_SCOTTIE_S2, SSTV_PD90, SSTV_PD120,
    SSTV_PD50, SSTV_PD160, SSTV_PD180, SSTV_PD240, SSTV_PD290, SSTV_SCOTTIE_DX, SSTV_SC2_180,
    SSTV_MODE_COUNT
} Sstv_Mode_t;

typedef enum {
    SSTV_ST_IDLE = 0,   /* waiting for VIS leader */
    SSTV_ST_VIS,        /* leader/break seen, collecting VIS bits */
    SSTV_ST_SYNC,       /* mode known, waiting for / hunting the first line sync */
    SSTV_ST_RECEIVING,  /* lines are being decoded */
    SSTV_ST_DONE        /* last image finished (until the next VIS) */
} Sstv_State_t;

/* y: image row (0 = top; up to 615 for PD290), width is always 320 */
typedef void (*Sstv_LineCb)(void* ctx, uint16_t y, const uint16_t* rgb565, uint16_t width);

typedef struct {
    uint8_t     state;         /* Sstv_State_t */
    int8_t      mode;          /* Sstv_Mode_t or -1 */
    const char* mode_name;     /* "" when unknown */
    uint8_t     vis;           /* last VIS code seen (valid parity), 0 if none */
    uint8_t     forced;        /* 1 if the mode was set by Sstv_ForceMode */
    uint16_t    line;          /* image rows delivered so far */
    uint16_t    lines_total;   /* image height of the current mode */
    uint8_t     progress_pct;  /* 0..100 */
    uint8_t     level_pct;     /* input level 0..100 (log scale, see Sstv_SetInputFullScale) */
    uint8_t     locked;        /* 1 while line syncs are being found */
    uint8_t     missed;        /* consecutive line syncs that were not found */
    int16_t     clock_ppm;     /* estimated sample clock error of the sender (+: line longer) */
    uint16_t    width, height; /* output size */
    uint32_t    image_id;      /* increments at the start of every new image */
    uint32_t    overruns;      /* ISR ring overflows */
    char        id[18];        /* callsign received after the last picture (FSKID); "" if none */
} Sstv_Status_t;

uint32_t    Sstv_WorkBytes(void);                    /* work memory needed (bytes) */
/* The same in two blocks, for the radio: the second one, SSTV_HIST_BYTES, holds the last 1.36 s of signal */
#define SSTV_HIST_BYTES 32768u
bool        Sstv_StartSplit(void* mem, uint32_t bytes, void* hist, uint32_t hist_bytes, Sstv_LineCb line_cb, void* ctx);
bool        Sstv_Start(void* mem, uint32_t bytes, Sstv_LineCb line_cb, void* ctx);
void        Sstv_Stop(void);
void        Sstv_IsrRx12k(const float* s, int n);    /* ISR: only copies samples */
void        Sstv_Step(uint32_t budget_us);           /* main loop slice */
void        Sstv_Status(Sstv_Status_t* st);
/* mode >= 0: use this mode whatever the VIS says; when no VIS is present decoding starts
 * at the first sync pulse (hunt).  -1: automatic (VIS) selection. */
bool        Sstv_ForceMode(int mode);
void        Sstv_Restart(void);                      /* drop the current image, look for a new VIS */
void        Sstv_SetClock(uint32_t (*now_us)(void)); /* optional microsecond clock for Step budget */
void        Sstv_SetInputFullScale(float fs);        /* rms that maps to 100 % level (default 1.0) */
const char* Sstv_ModeName(int mode);
uint16_t    Sstv_ModeHeight(int mode);               /* image rows */

#endif
