#ifndef STUB_RM_H
#define STUB_RM_H
#include "uhsdr_board.h"
typedef struct { uint32_t dial_value; uint8_t decod_mode, digital_mode; } VfoReg;
typedef struct { VfoReg band[MAX_BAND_NUM]; } BandRegs;
typedef enum { VFO_A = 0, VFO_B, VFO_MAX } vfo_name_t;
extern BandRegs vfo[VFO_MAX];
vfo_name_t get_active_vfo(void);
static inline bool is_demod_rtty(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY; }
static inline bool is_demod_psk(void)  { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK; }
bool     RadioManagement_IsTxDisabled(void);
uint32_t RadioManagement_GetTXDialFrequency(void);
void     RadioManagement_Request_TxOn(void);
void     RadioManagement_Request_TxOff(void);
void     RadioManagement_MuteTemporarilyRxAudio(void);
#endif
