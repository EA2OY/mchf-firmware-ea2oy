/* EA2OY fork - NAVTEX / SITOR-B (CCIR 476 / ITU-R M.476) decoder. GPLv3. Original code.
 *
 * Modulation : 100 baud FSK, 170 Hz shift (+/-85 Hz around center frequency).
 * Coding     : CCIR 476 7-bit constant-ratio (4B/3S) with DX/RX 280 ms time-diversity FEC.
 * Framing    : ZCZC B1B2B3B4 ... NNNN detection + live text output via DigiText_Put().
 * Input      : 12 kHz demodulated RX audio (float), ISR-safe.
 */
#ifndef NAVTEX_H
#define NAVTEX_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Status event codes sent to DigiText_PutStatus() */
enum {
    NAVTEX_EVT_SYNC      = 1, /* value: 1 = locked, 0 = lost */
    NAVTEX_EVT_MSG_START = 2, /* value: message sequence count */
    NAVTEX_EVT_MSG_END   = 3  /* value: FEC error count in message */
};

void     Navtex_Init(void);
void     Navtex_Reset(void);
void     Navtex_IsrRx12k(const float* x, int n);     /* ISR context, 12 kHz audio */
void     Navtex_Step(uint32_t budget_us);            /* main loop slice */

void     Navtex_SetCenterHz(float hz);               /* default 1700.0 Hz (clamped 400..2500 Hz) */
float    Navtex_CenterHz(void);                      /* current AFC-tracked center frequency */
void     Navtex_Hold(bool hold);                     /* true: freeze AFC tracking */
void     Navtex_SetInverted(int inv);                /* -1 = auto (default), 0 = normal, 1 = inverted */
void     Navtex_SetStrictFraming(bool strict);       /* true: only emit text between ZCZC and NNNN */

bool     Navtex_IsLocked(void);
bool     Navtex_InMessage(void);
float    Navtex_Snr(void);                           /* estimated SNR in dB */
int      Navtex_TuningOffsetHz(void);                /* AFC offset from nominal center in Hz */
uint32_t Navtex_MsgCount(void);
uint32_t Navtex_ErrorCount(void);                    /* unrecoverable character slots */
uint32_t Navtex_FecRecoveredCount(void);             /* slots repaired by DX/RX FEC */
void     Navtex_LastHeader(char out[16]);            /* last "B1B2B3B4" header after ZCZC */

/* CCIR 476 encoding helper (used by tests / future TX): returns 7-bit code (0 if unmappable). */
uint8_t  Navtex_EncodeCcir476(char ch, bool* need_figs);

#ifdef __cplusplus
}
#endif
#endif
