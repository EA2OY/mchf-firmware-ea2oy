/* EA2OY fork - receive-only applications: WSPR receiver, NCDXF/IARU beacons, DSC. GPLv3.
 * The three share a digital mode (DigitalMode_LISTEN, never transmits) and the memory of the FT8 engine. */
#ifndef LISTEN_APPS_H
#define LISTEN_APPS_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"

extern const Screen WsprRx_Screen;
extern const Screen Ibp_Screen;

/* audio ISR, 12 kHz, in DigitalMode_LISTEN */
void Listen_IsrRx12k(const float* x, int n);

/* dial: where to start (one of the WSPR frequencies). BandChanged: BAND+- has moved the dial */
void WsprRxApp_SetDial(uint32_t hz);
void WsprRxApp_BandChanged(uint32_t hz);

/* DSC uses the text screen (DigiTextView, DTV_MODE_DSC). dial: channel - DSC_CENTRE_HZ */
#define DSC_CENTRE_HZ 1700u
bool DscApp_Open(uint32_t dial_hz);
void DscApp_Step(uint32_t dial_hz);
void DscApp_Close(void);            /* also gives the previous mode back. Nothing if it is not open */
bool DscApp_IsOpen(void);

void ListenApps_RegisterTouch(void);
#endif
