#ifndef STUB_RM_H
#define STUB_RM_H
#include "uhsdr_board.h"
bool     is_demod_rtty(void);
bool     is_demod_psk(void);
bool     RadioManagement_IsTxDisabled(void);
uint32_t RadioManagement_GetTXDialFrequency(void);
void     RadioManagement_Request_TxOn(void);
void     RadioManagement_Request_TxOff(void);
void     RadioManagement_MuteTemporarilyRxAudio(void);
#endif
