/* EA2OY fork - ISR-safe text ring for decoders; drained by the UI in the main loop. GPLv3.
 *
 * Single producer (decoder, typically in interrupt context) / single consumer (UI main loop).
 * Lock free, no atomic read-modify-write needed. When the ring is full the OLDEST characters
 * are dropped (counted in DigiText_Dropped()).
 */
#ifndef DIGITEXT_H
#define DIGITEXT_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DIGITEXT_SIZE        512   /* characters, power of two */
#define DIGITEXT_STATUS_SIZE 16    /* status events, power of two */

void DigiText_Put(char c);             /* producer side, safe from ISR */
int  DigiText_Get(char* buf, int max); /* consumer side (main loop); returns number of chars, NOT zero terminated */
void DigiText_Clear(void);             /* consumer side: discard everything pending */
uint32_t DigiText_Dropped(void);       /* total chars lost to overflow (as noticed by the consumer) */

/* Optional second channel for status events (sync lost/acquired, polarity, message complete ...).
 * Same producer/consumer rules and drop-oldest policy. */
void DigiText_PutStatus(uint8_t code, int16_t value);       /* producer */
int  DigiText_GetStatus(uint8_t* code, int16_t* value);     /* consumer: 1 if an event was returned */

#ifdef __cplusplus
}
#endif
#endif
