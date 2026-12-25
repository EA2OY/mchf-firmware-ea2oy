/* EA2OY fork - USB host: one hub, one keyboard and one memory stick at the same time. GPLv3. */
#ifndef USB_HUB_H
#define USB_HUB_H
#include <stdbool.h>
#include <stdint.h>
#include "usbh_core.h"

extern USBH_ClassTypeDef UsbHub_Class;      /* for USBH_RegisterClass: hub in the socket of the radio */
extern USBH_ClassTypeDef UsbKbd_Class;      /* keyboard straight in the socket of the radio */

void UsbHub_Poll(USBH_HandleTypeDef* h);    /* main loop, right before USBH_Process */
void UsbHub_RootLost(void);                 /* interrupt: whatever was in the socket is gone */

uint8_t UsbHub_HasKeyboard(void);      /* not bool: core files call them (D37) */
uint8_t UsbHub_HasHub(void);
#endif
