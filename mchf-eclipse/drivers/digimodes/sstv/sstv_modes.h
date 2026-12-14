/* EA2OY fork - SSTV mode timing tables (internal). GPLv3. */
#ifndef SSTV_MODES_H
#define SSTV_MODES_H
#include <stdint.h>

#define SSTV_MAXSCAN 4

typedef struct {
    float   off_ms;   /* start of the scan relative to the line anchor (sync pulse start) */
    float   len_ms;   /* duration of the scan */
    uint16_t px;      /* samples taken from the scan (320, chroma of Robot: 160) */
    uint8_t chan;     /* index of the channel buffer it fills */
} Sstv_Scan_t;

typedef enum { SK_ROBOT36 = 0, SK_ROBOT72, SK_RGB, SK_PD } Sstv_Kind_t;

typedef struct {
    const char* name;
    uint8_t  vis;          /* VIS code */
    uint8_t  kind;         /* Sstv_Kind_t */
    uint16_t src_w;        /* native pixels per line (info) */
    uint16_t lines;        /* output rows */
    uint16_t periods;      /* sync periods in the image (PD: line pairs) */
    uint8_t  rows_per;     /* rows delivered per period (PD: 2, Robot36 handled as pairs) */
    float    sync_ms;      /* 1200 Hz sync pulse */
    float    period_ms;    /* distance between consecutive sync pulses */
    float    data_end_ms;  /* last scan end relative to the anchor */
    float    first_ms;     /* first anchor relative to end of VIS */
    uint8_t  nscan;
    Sstv_Scan_t scan[SSTV_MAXSCAN];
} Sstv_ModeDef_t;

extern const Sstv_ModeDef_t Sstv_Modes[];
int Sstv_ModeFromVis(uint8_t vis);   /* -1 if unknown */

#endif
