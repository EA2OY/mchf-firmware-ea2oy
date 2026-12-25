/* EA2OY fork - transmits a voice recording (VOZ1.WAV .. VOZ3.WAV) from the USB stick, once per key press. GPLv3. */
#ifndef VOICE_TX_H
#define VOICE_TX_H
#include <stdbool.h>
#include <stdint.h>

#define VOICE_MAX_S 60u                          /* longest transmission */

typedef enum { VT_OK = 0, VT_NO_USB, VT_NO_FILE, VT_FORMAT, VT_MODE, VT_BUSY, VT_NO_TX, VT_CUT } voice_err_t;

/* n = 1..3. Fills the buffer first, then keys the radio. Pressing the key again stops it. */
voice_err_t VoiceTx_Play(int n);
void        VoiceTx_Stop(void);                  /* back to RX now */
bool        VoiceTx_Active(void);                /* also read by the PTT logic: holds the transmitter */
void        VoiceTx_Pump(void);                  /* main loop, every pass */
uint8_t     VoiceTx_Percent(void);
voice_err_t VoiceTx_LastError(void);             /* reason of the last early stop; reading it clears it */
const char* VoiceTx_ErrText(voice_err_t e);

/* TX interrupt, 48 kHz: replaces the microphone samples. False if nothing is being played */
bool        VoiceTx_Isr(float* a, int n);
#endif
