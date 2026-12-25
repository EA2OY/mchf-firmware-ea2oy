/* EA2OY fork - JTTY screen: contest style QSOs with the numbers of contest.h. GPLv3. */
#ifndef SCREEN_JTTY_H
#define SCREEN_JTTY_H
#include <stdbool.h>
#include <stdint.h>
#include "screen.h"

extern const Screen Jtty_Screen;

void JttyScreen_RegisterTouch(void);
void JttyScreen_SetDial(uint32_t freq_hz);              /* dial to use when the screen opens */
bool JttyScreen_OnUsbKey(uint8_t keycode, char ascii);  /* USB keyboard: free text. true = used */

/* text helpers, also used by the tests */
bool JttyScreen_FindCall(const char* text, const char* my_call, char out[12]);
bool JttyScreen_FindExchange(const char* text, char out[5]);   /* what follows "599 " */
#endif
