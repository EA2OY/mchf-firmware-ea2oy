/* EA2OY fork - MENSAJES DE VOZ screen: record, listen, delete and settings. Never transmits. GPLv3. */
#ifndef SCREEN_VOICE_H
#define SCREEN_VOICE_H
#include "screen.h"
extern const Screen Voice_Screen;
void VoiceScreen_Open(const Screen* return_to);
void VoiceScreen_RegisterTouch(void);
#endif
