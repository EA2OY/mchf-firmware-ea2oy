/* EA2OY fork - new CW decoder (tone tracking, adaptive threshold, adaptive speed). GPLv3. Original code.
 *
 * Input : demodulated RX audio, 12 kHz, float, any block size (8 in the audio driver), ISR context.
 * Output: decoded text via DigiText_Put() (common/digitext.h).
 */
#ifndef CW2_H
#define CW2_H
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void  Cw2_Init(void);
void  Cw2_Reset(void);                              /* forget tone, speed, thresholds */
void  Cw2_IsrRx12k(const float* x, int n);          /* ISR: ~0.4-0.6 us/sample on a 168 MHz M4F */
void  Cw2_Step(uint32_t budget_us);                 /* main loop: classification, text output, tone tracking */

float Cw2_Wpm(void);                                /* current speed estimate, 0 when not locked */
float Cw2_ToneHz(void);                             /* locked tone frequency, 0 when not locked */
float Cw2_Snr(void);                                /* mark/space SNR in dB measured in the ~400 Hz detector bandwidth */
bool  Cw2_IsLocked(void);
void  Cw2_Hold(bool hold);                          /* true: freeze tone tracking (user tuned manually) */
void  Cw2_SetTone(float hz);                        /* force tone (implies hold-less lock at hz) */

/* Last n envelope samples (100 Hz rate), 0..255 (0 = noise floor, ~200 = mark level), oldest first.
 * n is limited to CW2_ENV_DISPLAY_LEN; older/missing samples are 0. Returns number of samples written. */
#define CW2_ENV_DISPLAY_LEN 256
int   Cw2_GetEnvelope(uint8_t* out, int n);

#ifdef __cplusplus
}
#endif
#endif
