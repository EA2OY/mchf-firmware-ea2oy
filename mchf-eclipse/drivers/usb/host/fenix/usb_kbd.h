/* EA2OY fork - USB keyboard: boot reports to key presses. Pure code, the bus side is usb_hub.c. GPLv3. */
#ifndef USB_KBD_H
#define USB_KBD_H
#include <stdbool.h>
#include <stdint.h>

/* HID usages with a meaning here */
enum {
    UK_ENTER = 0x28, UK_ESC = 0x29, UK_BACKSPACE = 0x2A, UK_TAB = 0x2B, UK_F1 = 0x3A, UK_F5 = 0x3E, UK_F12 = 0x45,
    UK_HOME = 0x4A, UK_PGUP = 0x4B, UK_DEL = 0x4C, UK_END = 0x4D, UK_PGDN = 0x4E,
    UK_RIGHT = 0x4F, UK_LEFT = 0x50, UK_DOWN = 0x51, UK_UP = 0x52, UK_KP_ENTER = 0x58
};
enum { UK_LAYOUT_ES = 0, UK_LAYOUT_US };

typedef struct {
    uint8_t usage;
    char    ch;                 /* ASCII, 0 = none. Letters follow Shift and Caps Lock */
    uint8_t shift, ctrl, alt;   /* alt: left Alt only, AltGr is part of the character. Not bool: core files see it too (D37) */
    uint8_t repeat;             /* the key is being held */
} usbkbd_key_t;

void UsbKbd_Reset(void);                                /* keyboard gone */
void UsbKbd_SetLayout(uint8_t layout);
void UsbKbd_Report(const uint8_t r[8], uint32_t now_ms);
void UsbKbd_Tick(uint32_t now_ms);                      /* key repeat */
uint8_t UsbKbd_Get(usbkbd_key_t* k);                     /* next key press, oldest first */
#endif
