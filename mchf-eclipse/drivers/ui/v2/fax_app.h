/* EA2OY fork - weather fax: list of stations and what each one sends now. GPLv3. */
#ifndef FAX_APP_H
#define FAX_APP_H
#include <stdint.h>
#include <stdbool.h>
#include "screen.h"

extern const Screen FaxList_Screen;
void        FaxApp_Init(void (*listen)(void), void (*leave)(void));
void        FaxApp_RegisterTouch(void);
void        FaxApp_Load(uint16_t cfg);              /* station and frequency, as saved */
uint16_t    FaxApp_Cfg(void);
void        FaxApp_SetTime(uint32_t min_of_day);
uint32_t    FaxApp_DialHz(void);                    /* USB dial: 1.9 kHz below the assigned frequency */
void        FaxApp_FreqStep(int dir);               /* another frequency of the same station */
const char* FaxApp_Call(void);
const char* FaxApp_Place(void);
const char* FaxApp_Note(void);
bool        FaxApp_Next(int n, char* out, int cap); /* the n-th map from now: "18:32 Presion +24 h, en 12 min" */
#endif
