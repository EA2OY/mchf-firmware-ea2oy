/* EA2OY fork - contest exchange: serial number or fixed text, shared by JTTY and the CW/RTTY/PSK macros. GPLv3. */
#ifndef CONTEST_H
#define CONTEST_H
#include <stdbool.h>
#include <stdint.h>

#define CONTEST_EE_ADDR    0x18C0u     /* 32 bytes, "EOC1"; 0x1880..0x1899 is the callsign */
#define CONTEST_TEXT_LEN   8
#define CONTEST_SERIAL_MAX 9999u

typedef struct {
    uint16_t serial;                    /* number for the QSO in progress, 1..9999 */
    bool     use_text;                  /* send the fixed text (zone, province...) instead of the number */
    bool     cut;                       /* CW: 0 and 9 as T and N */
    char     text[CONTEST_TEXT_LEN + 1];
    uint8_t  voice_pause_s;             /* repeated voice message: pause between transmissions, 1..15 s */
    uint8_t  voice_level;               /* level of the recordings on air, 10..200 % */
} contest_t;

void        Contest_Load(void);                 /* defaults if the EEPROM holds nothing valid */
void        Contest_Tick(uint32_t now_ms);      /* main loop: writes the changes 2 s after the last one, only in RX */
const contest_t* Contest_Get(void);
void        Contest_SetSerial(int n);           /* wraps inside 1..9999 */
void        Contest_Advance(void);              /* QSO finished: next number */
void        Contest_SetUseText(bool on);
void        Contest_SetCut(bool on);
void        Contest_SetVoicePause(int s);       /* both clamp to their range */
void        Contest_SetVoiceLevel(int pct);
bool        Contest_SetText(const char* s);     /* A-Z 0-9 and '/', upper-cased */

/* what is sent now: "007" or the text. cw = cut numbers if enabled */
void        Contest_Exchange(char out[CONTEST_TEXT_LEN + 1], bool cw);

/* Macro text: "#" is replaced by the exchange, "#+" by nothing. Always terminated.
 * Returns 1 if there was a "#+": go to the next number. */
uint8_t       Contest_Expand(const char* in, char* out, int cap, bool cw);
#endif
