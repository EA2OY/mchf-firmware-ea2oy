/* EA2OY fork - FT8/FT4 full-screen UI (320x240, dial/ENC3/F1-F5 + touch). GPLv3. */
#ifndef SCREEN_FTX_H
#define SCREEN_FTX_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"
#include "ftx.h"
#include "ftx_qso.h"

#define FTXSCR_MAX_DECODES   40
#define FTXSCR_VISIBLE_ROWS  10

typedef struct FtxScreenCallbacks {
    void (*on_exit)(void);                     /* F5 SALIR */
    void (*on_next_band)(void);                /* the band or the frequency was touched */
    void (*on_ft_menu)(bool sync_requested);   /* true: clock touched (time wizard). false: F1 or the AUTO corner (quick menu) */
    void (*on_tx_freq_changed)(uint16_t hz);   /* ENC3 changed TX audio Hz */
    void (*on_mode_changed)(ftx_proto_t p);    /* FT8/FT4 pill tapped */
    bool (*on_hw_key)(uint8_t key, bool hold); /* unhandled hardware keys */
    void (*on_hw_enc)(uint8_t enc, int delta); /* unhandled encoders */
    void (*on_stop)(void);                     /* PARAR: cut the message on the air too */
    void (*on_need_call)(void);                /* CQ / reply asked with no callsign set */
} FtxScreenCallbacks;

typedef struct FtxScreenState {
    ftx_proto_t proto;
    uint32_t    freq_hz;          /* VFO dial frequency in Hz */
    const char* mode_label;       /* e.g. "USB" (NULL -> "USB") */
    uint8_t     s_val;            /* 0..100 */
    int16_t     s_dbm;            /* e.g. -85 */
    bool        tx_active;        /* currently transmitting RF */
    bool        tx_queued;        /* transmission queued for next parity slot */
    uint8_t     tx_parity;        /* 0 = even (PAR), 1 = odd (IMP) */
    uint8_t     slot_progress;    /* 0..100 within current slot */
    uint64_t    utc_ms;           /* ms since 2000-01-01 */
    uint8_t     time_src;         /* tsrc_t */
    bool        auto_spot;        /* the TX frequency is looked for at the start of each contact */
    uint16_t    time_unc_ms;      /* clock uncertainty in ms */
} FtxScreenState;

extern const Screen FtxScreen;

void            ScreenFtx_Init(const ftx_qso_cfg_t* qso_cfg, const ftx_qso_hooks_t* hooks);
FtxScreenState* ScreenFtx_State(void);
ftx_qso_t*      ScreenFtx_Qso(void);
void            ScreenFtx_SetCallbacks(const FtxScreenCallbacks* cb);
void            ScreenFtx_FeedDecodes(uint32_t slot_utc_s, const ftx_decode_t* decs, int n_decs);
void            ScreenFtx_ClearDecodes(void);
void            ScreenFtx_RefreshWorked(void);     /* the worked list changed: grey out again */
void            ScreenFtx_Invalidate(void);
bool            ScreenFtx_SelectedCall(char out[16]);  /* station that sent the selected message */

#endif
