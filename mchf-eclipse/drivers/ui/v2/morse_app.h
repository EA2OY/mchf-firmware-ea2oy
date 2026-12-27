/* EA2OY fork - Morse trainer: it sounds in the loudspeaker and never transmits. GPLv3. */
#ifndef MORSE_APP_H
#define MORSE_APP_H
#include <stdint.h>
#include <stdbool.h>
#include "screen.h"

#define MORSE_CFG_N 7u              /* saved words: letters known | speed << 8, tone / 25 | long gaps << 8, best points of the five games */
extern const Screen Morse_Screen;
void MorseApp_Init(uint16_t* cfg, uint32_t (*now_ms)(void), void (*leave)(void), void (*block_tx)(uint8_t on));
bool MorseApp_OnTouch(int x, int y, bool hold);
bool MorseApp_OnUsbKey(uint8_t usage, char ch);
bool Morse_Isr(float* a, int n);    /* audio ISR, 48 kHz, receiving: true = play this instead of the receiver */
const char* Morse_Code(char c);     /* ".-", NULL if it has none */
#endif
