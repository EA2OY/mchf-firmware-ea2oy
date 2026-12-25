/* EA2OY fork - records VOZ1.WAV .. VOZ3.WAV with the microphone of the radio, in RX and without PTT. GPLv3. */
#ifndef VOICE_REC_H
#define VOICE_REC_H
#include "voice_tx.h"

voice_err_t VoiceRec_Start(int n);               /* the old file stays until the new one is complete */
void        VoiceRec_Stop(bool keep);            /* keep = false: throws the recording away */
bool        VoiceRec_Active(void);               /* also read by the PTT logic: no transmission meanwhile */
uint32_t    VoiceRec_Ms(void);
uint8_t     VoiceRec_Level(bool* clipped);       /* 0..100 since the last call; 100 = the WAV cannot hold more */
void        VoiceRec_GainChanged(void);          /* microphone gain changed while recording */
void        VoiceRec_Pump(void);                 /* main loop, every pass */
voice_err_t VoiceRec_LastError(void);
void        VoiceRec_Isr(const float* mic, int n);  /* RX interrupt, 48 kHz, 16 bit range */
#endif
