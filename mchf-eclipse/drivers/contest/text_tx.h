/* EA2OY fork - sends one line of text in CW, RTTY or PSK. GPLv3. */
#ifndef TEXT_TX_H
#define TEXT_TX_H
#include <stdbool.h>
bool        TextTx_Mode(void);              /* the current mode sends text */
const char* TextTx_Send(const char* s);     /* keys the radio. NULL = sending, otherwise why not */
#endif
