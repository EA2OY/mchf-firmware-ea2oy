/* FENIX (EA2OY fork) - optional 96 kHz IQ sampling for a 96 kHz wide scope. GPLv3.
 *
 * The codec and I2S run at 96 kHz; this module halves the rate right at the DMA boundary
 * (input: 96k -> 48k decimation) and doubles it at the output (48k -> 96k interpolation), so the
 * whole UHSDR DSP chain keeps running unchanged at 48 kHz. Only the scope (zoom x1) sees the
 * 96 kHz data.
 *
 * Filter: one linear-phase Kaiser halfband, used for both directions (polyphase, zero taps skipped).
 */
#ifndef IQ96_H
#define IQ96_H
#include <stdint.h>

#define IQ96_BLOCK_IN   64u   /* 96 kHz frames per DMA half-block (1500 Hz interrupt) */
#define IQ96_BLOCK_OUT  32u   /* 48 kHz frames handed to the normal DSP chain */

typedef struct {
    float hist[58u + IQ96_BLOCK_IN];   /* N-1 history + one block */
} Iq96Decim;

typedef struct {
    float hist[29u + IQ96_BLOCK_OUT];  /* 29 history + one block */
} Iq96Interp;

void Iq96_DecimInit(Iq96Decim* st);
void Iq96_InterpInit(Iq96Interp* st);
/* 64 samples in at 96 kHz -> 32 samples out at 48 kHz (DC gain 1) */
void Iq96_Decimate(Iq96Decim* st, const float* in64, float* out32);
/* 32 samples in at 48 kHz -> 64 samples out at 96 kHz (DC gain 1) */
void Iq96_Interpolate(Iq96Interp* st, const float* in32, float* out64);

/* Safe-start marker in the serial EEPROM (see uhsdr_main.c): 0xA5 = 96k start not yet confirmed,
 * 0x5A = 96k failed and was disabled automatically, anything else = OK. The menu clears it. */
#define IQ96_BOOT_MARK_ADDR      0x18F0u
#define IQ96_BOOT_MARK_PENDING   0xA5u
#define IQ96_BOOT_MARK_FAILED    0x5Au

/* Firmware side (uhsdr_hw_i2s / boot): the hardware rate actually in use. */
uint8_t  Iq96_Active(void);
void     Iq96_SetActive(uint8_t on);

#endif
