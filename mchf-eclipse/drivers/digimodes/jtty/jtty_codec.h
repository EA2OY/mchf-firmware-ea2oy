/* EA2OY fork - JTTY frame and message codec (the RTTY-style contest mode of WSJT-X 3.2). GPLv3.
 * Written from the protocol of WSJT-X lib/jtty (GPLv3) and its Rust port mfsk-core (GPLv3).
 *
 * A message is 1..16 frames sent back to back. A frame is 13 sync + 46 data 4-FSK symbols and carries one
 * 32-bit "atom": a call with an action, a contest exchange field, a control phrase, or five characters. */
#ifndef JTTY_CODEC_H
#define JTTY_CODEC_H

#include <stdbool.h>
#include <stdint.h>

#define JTTY_SYNC_N      13
#define JTTY_DATA_N      46                          /* = information bits: payload + CRC */
#define JTTY_FRAME_N     (JTTY_SYNC_N + JTTY_DATA_N)
#define JTTY_PAYLOAD_N   34
#define JTTY_MAX_FRAMES  16
#define JTTY_MAX_CHARS   80
#define JTTY_MAX_TONES   (JTTY_MAX_FRAMES * JTTY_FRAME_N)

extern const uint8_t jtty_sync[JTTY_SYNC_N];

/* convolutional code: K = 10, rate 1/2, tail-biting, one tone per bit */
#define JTTY_STATES      512
uint8_t  Jtty_RegTone(uint32_t reg);

/* 46 information bits, first bit sent = bit 45 */
uint64_t Jtty_InfoFromWord(uint32_t word, bool eom);
bool     Jtty_InfoToWord(uint64_t info, uint32_t* word, bool* eom);   /* CRC, reserved bit and grammar checked */
void     Jtty_InfoToTones(uint64_t info, uint8_t tones[JTTY_DATA_N]);

/* Text of an atom. Returns its length, 0 if the word is not a valid atom. *text5 = free text (no implicit
 * space after it). out needs 24 bytes. */
int      Jtty_RenderWord(uint32_t word, char* out, bool* text5);

typedef enum { JTTY_PROF_NONE = 0, JTTY_PROF_FIELD_DAY, JTTY_PROF_RTTY_RU } jtty_profile_t;

/* Message to the fewest frames. Returns their number, 0 = empty, -1 = cannot be sent. norm (JTTY_MAX_CHARS + 1,
 * may be NULL) receives the text as it will be read. */
int      Jtty_Pack(const char* text, jtty_profile_t prof, uint32_t words[JTTY_MAX_FRAMES], char* norm);
int      Jtty_WordsToTones(const uint32_t* words, int n, bool final, uint8_t* tones);   /* returns symbols */

bool     Jtty_IsStdCall(const char* call);

#endif
