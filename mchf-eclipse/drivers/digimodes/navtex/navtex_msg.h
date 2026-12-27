/* EA2OY fork - NAVTEX messages (ZCZC B1B2B3B4 ... NNNN): name and colour of each kind, kinds the user does not
 * want, and warnings already received complete, which are not shown again. GPLv3. */
#ifndef NAVTEX_MSG_H
#define NAVTEX_MSG_H
#include <stdint.h>
#include <stdbool.h>

enum { NVM_NORMAL = 0, NVM_DIM, NVM_WARN, NVM_ALERT };      /* colour of the text */
#define NVM_KINDS 14

typedef void (*navtex_msg_out_t)(char c, uint8_t colour);

const char* NavtexMsg_KindName(int k);                      /* 0..NVM_KINDS-1 */
char        NavtexMsg_KindLetter(int k);
bool        NavtexMsg_KindAlways(int k);                    /* search and rescue cannot be hidden */
void        NavtexMsg_SetHidden(uint16_t mask);             /* bit k = kind k is not shown */

void        NavtexMsg_Reset(void);                          /* new session: keeps the list of received ones */
void        NavtexMsg_Forget(void);                         /* also forgets the received ones */
void        NavtexMsg_Put(char c, uint8_t band, uint32_t now_min, navtex_msg_out_t out);
void        NavtexMsg_Counts(uint16_t* shown, uint16_t* repeated, uint16_t* hidden);
#endif
