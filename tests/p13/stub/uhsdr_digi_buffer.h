#ifndef STUB_DB_H
#define STUB_DB_H
#include <stdint.h>
typedef enum { UI = 1 } digi_buff_consumer_t;
int32_t DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t source);
void    DigiModes_TxBufferReset(void);
#endif
