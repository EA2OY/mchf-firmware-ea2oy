/* EA2OY fork - what each key of the USB keyboard does. GPLv3. */
#ifndef UI_V2_KBD_H
#define UI_V2_KBD_H
#include <stdbool.h>
#include "usb_kbd.h"
void        UiV2Kbd_OnKey(const usbkbd_key_t* k);
const char* UiV2Kbd_Line(void);             /* text being typed on the main screen, NULL if none */
#endif
