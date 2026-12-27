/* host stand-in for the core headers: the whole FENIX interface runs on the PC against stub_radio.c */
#ifndef STUB_BOARD_H
#define STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef uint32_t ulong;
typedef uint8_t  uchar;
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { CW_KEYER_MODE_IAM_B = 0, CW_KEYER_MODE_STRAIGHT = 3 };
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
enum { TX_AUDIO_MIC = 0, TX_AUDIO_LINEIN_L, TX_AUDIO_LINEIN_R, TX_AUDIO_DIG, TX_AUDIO_DIGIQ, TX_AUDIO_NUM };
enum { DigitalMode_None = 0, DigitalMode_RTTY, DigitalMode_BPSK, DigitalMode_FT8, DigitalMode_FT4, DigitalMode_SSTV,
       DigitalMode_WEFAX, DigitalMode_NAVTEX, DigitalMode_WSPR, DigitalMode_BEACON, DigitalMode_FT2, DigitalMode_JTTY, DigitalMode_LISTEN };
enum { BAND_MODE_80 = 0, BAND_MODE_60, BAND_MODE_40, BAND_MODE_30, BAND_MODE_20, BAND_MODE_17, BAND_MODE_15, BAND_MODE_12, BAND_MODE_10,
       BAND_MODE_6, BAND_MODE_4, BAND_MODE_2, BAND_MODE_70, BAND_MODE_23, BAND_MODE_2200, BAND_MODE_630, BAND_MODE_160, BAND_MODE_GEN };
#define MAX_BANDS 17
#define MAX_BAND_NUM 18
#define MIC_GAIN_MIN 2
#define MIC_GAIN_MAX 99
#define KEYER_BUTTONS 3
#define KEYER_MACRO_LEN 200
#define EEPROM_KEYER_MEMORY_ADDRESS 0x1000
uint16_t ConfigStorage_CopyArray2Serial(uint32_t a, const uint8_t* b, uint16_t n);
typedef struct BandInfo { uint32_t tune, size; const char* name; uint32_t band_mode; bool rx_only; } BandInfo;
typedef struct {
    uint8_t dmod_mode, digital_mode, cw_keyer_mode, txrx_mode, tx_audio_source, tx_mic_boost, fm_sql_threshold, tx_meter_mode;
    uint8_t cat_band_index, vfo_mem_flag, ser_eeprom_type;
    uint8_t ea2oy_ft8_fine, ea2oy_ft8_cq_to, ea2oy_ft8_spot, ea2oy_ft8_parity, ea2oy_panel; uint16_t ea2oy_navtex_hide, ea2oy_fax, ea2oy_morse[7];
    const BandInfo* band;
    bool tune, ptt_req;
    uint8_t tx_gain[TX_AUDIO_NUM];
    struct { bool active; uint8_t macro[KEYER_BUTTONS][KEYER_MACRO_LEN]; } keyer_mode;
} stub_ts_t;
typedef struct { uint32_t tune_new, tune_old; } stub_df_t;
extern stub_ts_t ts;
extern stub_df_t df;
uint32_t HAL_GetTick(void);
bool     Board_PttDahLinePressed(void);
#define __DSB()
#define __DMB()
#endif
