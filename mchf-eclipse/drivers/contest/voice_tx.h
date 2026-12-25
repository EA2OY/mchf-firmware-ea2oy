/* EA2OY fork - the voice recordings VOZ1.WAV .. VOZ3.WAV of the USB stick: on air (once or repeated) or in the
 * loudspeaker. GPLv3. Recording them is voice_rec.h. */
#ifndef VOICE_TX_H
#define VOICE_TX_H
#include <stdbool.h>
#include <stdint.h>

#define VOICE_FILES    3
#define VOICE_MAX_S    90u                       /* longest recording and transmission */
#define VOICE_REPEAT_S 600u                      /* a repeated message stops by itself after this time */

typedef enum { VT_OK = 0, VT_NO_USB, VT_NO_FILE, VT_FORMAT, VT_MODE, VT_BUSY, VT_NO_TX, VT_CUT, VT_SHORT, VT_WRITE, VT_SOURCE } voice_err_t;

/* n = 1..3. Fill the buffer first, then key the radio. Pressing any of the keys again stops everything. */
voice_err_t VoiceTx_Play(int n);
voice_err_t VoiceTx_Repeat(int n);               /* again and again, with the pause set in contest.h */
voice_err_t VoiceTx_Listen(int n);               /* loudspeaker only, never keys the radio */
void        VoiceTx_Stop(void);                  /* message and repetition; back to RX if it was on air */
bool        VoiceTx_Active(void);                /* on air; also read by the PTT logic: holds the transmitter */
bool        VoiceTx_Listening(void);
bool        VoiceTx_Repeating(void);             /* true also in the pauses, when the radio is receiving */
uint32_t    VoiceTx_PauseMs(void);               /* time left to the next transmission, 0 = not in a pause */
bool        VoiceTx_Busy(void);                  /* any of the above */
void        VoiceTx_Pump(void);                  /* main loop, every pass */
uint8_t     VoiceTx_Percent(void);
int         VoiceTx_Seconds(int n);              /* length of VOZn.WAV, -1 = none, 0 = not playable. Reads the stick */
voice_err_t VoiceTx_LastError(void);             /* reason of the last early stop; reading it clears it */
const char* VoiceTx_ErrText(voice_err_t e);

/* audio interrupt, 48 kHz. False if there is nothing for that path */
bool        VoiceTx_Isr(float* a, int n);        /* TX: replaces the microphone samples */
bool        VoiceTx_IsrListen(float* a, int n);  /* RX */
#endif
