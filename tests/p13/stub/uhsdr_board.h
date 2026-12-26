/* host stand-in for the core headers used by the contest, voice and keyboard code */
#ifndef STUB_BOARD_H
#define STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { CW_KEYER_MODE_IAM_B = 0, CW_KEYER_MODE_STRAIGHT = 3 };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
enum { TX_AUDIO_MIC = 0, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ, TX_AUDIO_NUM };
#define MIC_GAIN_MIN 2
#define MIC_GAIN_MAX 99
#define KEYER_BUTTONS 3
#define KEYER_MACRO_LEN 200
#define EEPROM_KEYER_MEMORY_ADDRESS 0x1000
uint16_t ConfigStorage_CopyArray2Serial(uint32_t a, const uint8_t* b, uint16_t n);
typedef struct { uint8_t dmod_mode, digital_mode, cw_keyer_mode, txrx_mode, tx_audio_source, tx_mic_boost, fm_sql_threshold; bool tune, ptt_req; uint8_t tx_gain[TX_AUDIO_NUM]; struct { uint8_t macro[KEYER_BUTTONS][KEYER_MACRO_LEN]; } keyer_mode; } stub_ts_t;
typedef struct { uint32_t tune_new; } stub_df_t;
extern stub_ts_t ts;
extern stub_df_t df;
uint32_t HAL_GetTick(void);
bool     Board_PttDahLinePressed(void);
#define __DSB()
#define __DMB()
#endif
