/* EA2OY fork - FSKID: the callsign that MMSSTV and others send after the picture. GPLv3.
 * 22 ms per bit, 1900 Hz = 1 and 2100 Hz = 0, six-bit letters (ASCII - 32), low bit first: 2A, callsign, 01 and the XOR
 * of the letters. Checked with the sources of MMSSTV and slowrx. */
#ifndef FSKID_H
#define FSKID_H
#include <stdint.h>

#define FSKID_MAX 17u
#define FSKID_WIN 144u          /* 12 ms, half a bit: stands a radio 60 Hz off */

typedef struct {
    float    zc[2][FSKID_WIN], zs[2][FSKID_WIN], sc[2], ss[2];
    uint32_t zp, np, turn, ang[2];
    struct { uint32_t reg, bits, n, x; char t[FSKID_MAX + 1u]; uint8_t in; } f[8];     /* eight looks per bit */
} Fskid_t;

void  Fskid_Begin(Fskid_t* f);                                          /* at the end of a picture */
int   Fskid_Hear(Fskid_t* f, float x, char out[FSKID_MAX + 1u]);        /* one 12 kHz sample; 1: the callsign is in out */
/* sending: the tone at t ms, during Fskid_Ms (0 if there is no callsign) */
float Fskid_Ms(const char* call);
float Fskid_Tone(const char* call, float t);
#endif
