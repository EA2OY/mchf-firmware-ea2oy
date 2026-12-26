/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright (C) 2026 Hany El Imam - 1KO125 firmware for the Xiegu X6100 (src/dsc/dsc_decoder.h of x6100_gui). Changes of EA2OY: see dsc.c.
 */
#ifndef DSC_H
#define DSC_H
#include <stdint.h>
#include <stdbool.h>

#define DSC_MAX_SYMBOLS 64             /* from the format specifiers to the error check */

typedef struct {
    int8_t sym[DSC_MAX_SYMBOLS];       /* both copies merged; -1: not readable */
    int   n;
    int   raw_total, raw_valid;        /* characters received, and how many with a valid check */
    int   repaired;                    /* recovered with the second copy */
    float center_hz;                   /* offset of the demodulator that read it */
    bool  ecc_ok;
    int   unsure;                      /* not received twice the same */
    bool  verified;                    /* error check right, one doubtful character at most and sensible fields */
    float start_t;
} dsc_message_t;

typedef void (*dsc_message_cb_t)(const dsc_message_t *msg, void *user);
typedef struct dsc_decoder dsc_decoder_t;

uint32_t dsc_decoder_bytes(void);
dsc_decoder_t *dsc_decoder_init(void *mem, float centre, dsc_message_cb_t cb, void *user);
void  dsc_decoder_isr(dsc_decoder_t *d, const float *x, int n);         /* 12 kHz, ISR */
int   dsc_decoder_step(dsc_decoder_t *d);                               /* 20 ms of signal at most; returns what is left */
void  dsc_decoder_flush(dsc_decoder_t *d);                              /* delivers a call left halfway */
float dsc_decoder_level(const dsc_decoder_t *d, float *offset_hz);      /* 0..1: how clean the best demodulator hears */

/* dsc_text.c: the call in lines of 38 letters at most; returns how many. channel: the DSC frequency in Hz, or 0 */
#define DSC_LINES 7
enum { DSC_ROUTINE, DSC_SAFETY, DSC_URGENCY, DSC_DISTRESS };
uint32_t Dsc_Text(const dsc_message_t *m, uint32_t channel, char l[DSC_LINES][39], uint32_t *cls);
#endif
