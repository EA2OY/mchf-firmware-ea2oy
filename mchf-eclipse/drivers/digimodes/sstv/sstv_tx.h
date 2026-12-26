/* EA2OY fork - SSTV transmitter modulator (TX counterpart of the RX in sstv.c).
 * Original code, GPLv3.  Float only (no double), no malloc, no globals except
 * the work-buffer pointer (same style as sstv.c).
 *
 * Generates 12 kHz SSTV audio from a 320-px-wide RGB565 image:
 *   VIS leader/code (optional) -> per period: 1200 Hz sync + per-scan pixel
 *   frequency keying (1500..2300 Hz = level 0..255, the exact mapping the RX
 *   decoder inverts) at the mode's scan rate.  Continuous phase, constant amp.
 *
 * Usage:
 *   Sstv_TxStart(mem, bytes, mode, img565, rows, &opts);  mem >= Sstv_TxBytes()
 *   audio ISR / test feed:  Sstv_TxGen(buf, n)   (12 kHz floats, continuous)
 *   Sstv_TxDone() / Sstv_TxPos() for progress.
 *
 * Supported: every mode but Robot 36/72 (RX table kinds SK_RGB /
 * SK_PD).  Robot 36/72 need the separator/parity line layout -> not implemented
 * yet (Sstv_TxStart returns false); see tests/p5/sstv_tx_loopback.c for the
 * PC proof (modulator audio -> unmodified RX -> image compared). */
#ifndef SSTV_TX_H
#define SSTV_TX_H
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool   vis;            /* emit VIS leader/code before the first line (default true) */
    float  amp;            /* carrier amplitude (default 1.0) */
    float  preroll_ms;     /* 1900 Hz pre-roll before the first event; default 50,
                              forced to 0 when vis=true (the leader is the pre-roll) */
    float  first_anchor;   /* first sync anchor, samples from frame start.
                              <0 = auto: for VIS frames the RX-aligned anchor
                              vt0+3600+first_ms (vt0 = leader2 end - 39); without
                              VIS, right after the pre-roll, leaving room for
                              pre-anchor scans. */
    float  vis_bit_off;    /* VIS bit-cell start, samples after leader-2 end.
                              must be ~[250,460] (RX window tolerance); any other
                              value (e.g. 0 from a memset) falls back to 350. */
    const char* id;        /* callsign sent after the picture (FSKID). NULL or "": none. Must stay valid */
} Sstv_TxOpts_t;

uint32_t Sstv_TxBytes(void);                       /* work memory needed (bytes) */
bool     Sstv_TxStart(void* mem, uint32_t bytes, int mode,
                        const uint16_t* img565,   /* rows x 320 RGB565 */
                        uint16_t rows, const Sstv_TxOpts_t* opts);  /* NULL = defaults */

/* Streaming image source (RAM-constrained targets): the modulator fetches row y
 * (320 px RGB565) through cb instead of indexing a flat buffer.  The pointer
 * returned by cb must stay valid until the next cb call (single-row contract).
 * Identical timeline/audio to Sstv_TxStart; use this with img565 = NULL only. */
typedef const uint16_t* (*Sstv_TxRowFn)(void* ctx, uint16_t y);
bool     Sstv_TxStartProv(void* mem, uint32_t bytes, int mode,
                          Sstv_TxRowFn cb, void* ctx, uint16_t rows,
                          const Sstv_TxOpts_t* opts);
void     Sstv_TxStop(void);
bool     Sstv_TxDone(void);                        /* full frame rendered */
int      Sstv_TxGen(float* out, int n);            /* render n samples @12 kHz */
uint32_t Sstv_TxFrameSamples(void);                /* total frame length (VIS+tail) */
uint32_t Sstv_TxPos(void);                         /* samples rendered so far */

#endif