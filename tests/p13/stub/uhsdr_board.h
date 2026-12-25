/* host stand-in for the core headers used by screen_contest.c */
#ifndef STUB_BOARD_H
#define STUB_BOARD_H
#include <stdbool.h>
#include <stdint.h>
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { CW_KEYER_MODE_IAM_B = 0, CW_KEYER_MODE_STRAIGHT = 3 };
typedef struct { uint8_t dmod_mode, digital_mode, cw_keyer_mode; } stub_ts_t;
typedef struct { uint32_t tune_new; } stub_df_t;
extern stub_ts_t ts;
extern stub_df_t df;
#endif
