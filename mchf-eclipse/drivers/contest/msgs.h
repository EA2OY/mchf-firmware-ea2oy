/* EA2OY fork - prepared texts for CW, RTTY and PSK, and the signs they may carry. GPLv3.
 *   @ own callsign    ! the other station's    & own locator    # contest exchange    #+ next number afterwards
 * They work in the three macros of the keyer too. */
#ifndef MSGS_H
#define MSGS_H
#include <stdbool.h>
#include <stdint.h>

#define MSG_HIS_LEN 12
#define MSG_FIXED   6           /* ready-made texts; the next three are the macros of the keyer */
#define MSG_COUNT   9
#define MSG_OUT     126         /* what the transmit buffer takes, with the end mark */

const char* Msg_His(void);
void        Msg_SetHis(const char* call);
const char* Msg_Name(int n);
const char* Msg_Text(int n);                    /* with the signs; "" if that macro is empty */

/* Always terminated. NULL, or why it cannot be sent: the callsign, the locator or his call is missing (a gap "___" is left), or too long.
 * next (may be NULL): the text had "#+" */
const char* Msg_Expand(const char* in, char* out, int cap, bool cw, uint8_t* next);
#endif
