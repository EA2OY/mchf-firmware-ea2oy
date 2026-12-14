/* EA2OY fork - PSK31/63/125 AFC (coarse Goertzel + fine Costas PLL) & DBPSK demodulator. GPLv3. Original code.
 *
 * Designed both to provide AFC frequency/tuning/SNR/lock feedback for UHSDR's PSK mode
 * (nominal 500 Hz offset, +/-80 Hz capture range) and optional standalone Varicode decoding
 * into DigiText_Put().
 */
#ifndef PSK_AFC_H
#define PSK_AFC_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PSK_AFC_EVT_LOCK = 10   /* value: 1 = locked, 0 = unlocked */
};

void  PskAfc_Init(void);
void  PskAfc_Reset(void);
void  PskAfc_SetCenterHz(float hz);         /* default 500.0 Hz (clamped 250..2200 Hz) */
void  PskAfc_SetBaud(float baud);           /* 31.25, 62.5, or 125.0 (default 31.25) */
void  PskAfc_Hold(bool hold);               /* true: freeze AFC frequency */
void  PskAfc_EnableDemod(bool enable);      /* true (default): emit decoded Varicode to DigiText_Put */

void  PskAfc_IsrRx12k(const float* x, int n);
void  PskAfc_Step(uint32_t budget_us);

/* Synchronous single-sample helper (for direct call or host tests). */
void  PskAfc_ProcessSample(float sample);

float PskAfc_FreqHz(void);                  /* tracked audio carrier frequency in Hz */
float PskAfc_OffsetHz(void);                /* signed offset from nominal center in Hz */
int   PskAfc_TuningOffsetHz(void);          /* rounded integer offset in Hz */
float PskAfc_Baud(void);
float PskAfc_Snr(void);                     /* estimated SNR in dB */
bool  PskAfc_IsLocked(void);

/* Encode ASCII char to PSK31 Varicode bit pattern (MSB-first, excluding trailing 00). Used in tests. */
uint16_t PskAfc_EncodeVaricode(uint8_t ch);

#ifdef __cplusplus
}
#endif
#endif
