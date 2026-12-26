/* EA2OY fork - FT8/FT4 QSO sequencer (MANUAL/SEMI/AUTO, priority, dup check, safe log). GPLv3. */
#ifndef FTX_QSO_H
#define FTX_QSO_H

#include <stdbool.h>
#include <stdint.h>
#include "ftx.h"
#include "qso_log.h"
#include "timesync.h"

#define FTX_QSO_DUP_MAX       768   /* worked stations remembered (4 bytes each): filled from the QSO log */
#define FTX_QSO_MAX_CALLERS   8
#define FTX_QSO_DEFAULT_RETRY 5u
#define FTX_QSO_DEFAULT_TX_LIMIT 20u  /* transmissions in a row with nobody touching the radio */
#define FTX_QSO_NO_TX_LIMIT   255u
#define FTX_QSO_RR73_REPEATS  2u      /* RR73 sent again when the other station did not get it */
#define FTX_QSO_TRIED         8u      /* stations auto_answer does not insist on */
#define FTX_QSO_HOUND_MIN_HZ  1000u   /* hounds call from here up, the fox is below */
#define FTX_QSO_RR73_SLOTS    6u      /* ... heard within this many receive slots */

typedef enum {
    FTX_AUTO_MANUAL = 0,
    FTX_AUTO_SEMI,
    FTX_AUTO_FULL
} ftx_qso_auto_t;

typedef enum {
    FTX_QSO_IDLE = 0,
    FTX_QSO_CQ,
    FTX_QSO_REPLY,
    FTX_QSO_REPORT,
    FTX_QSO_R_REPORT,
    FTX_QSO_RRR,
    FTX_QSO_RR73,
    FTX_QSO_73
} ftx_qso_state_t;

typedef enum {
    FTX_MSG_OTHER = 0,
    FTX_MSG_CQ,
    FTX_MSG_DIRECTED
} ftx_msg_kind_t;

typedef enum {
    FTX_EX_NONE = 0,
    FTX_EX_GRID,
    FTX_EX_REPORT,
    FTX_EX_R_REPORT,
    FTX_EX_RRR,
    FTX_EX_RR73,
    FTX_EX_73,
    FTX_EX_OTHER
} ftx_extra_kind_t;

typedef struct {
    ftx_msg_kind_t   kind;
    ftx_extra_kind_t extra_kind;
    char             to_call[16];
    char             from_call[16];
    char             grid[8];
    int8_t           snr;
    bool             is_for_me;
    bool             is_hashed;
    bool             unknown_hash;
    bool             directed;     /* CQ DX, CQ POTA... */
    bool             fox;          /* DXpedition message: from_call comes from 10 bits only */
} ftx_parsed_msg_t;

typedef struct {
    char           my_call[16];
    char           my_grid[8];
    ftx_proto_t    proto;
    uint32_t       dial_freq_hz;
    uint16_t       tx_audio_hz;
    uint8_t        cq_parity;      /* 0 = even, 1 = odd */
    ftx_qso_auto_t auto_mode;
    bool           cq_only;        /* SOLO CQ */
    bool           use_rrr;        /* false = RR73 (default), true = RRR -> 73 */
    bool           dup_check;      /* true = skip already-worked callsigns */
    uint8_t        max_retries;    /* 0 -> FTX_QSO_DEFAULT_RETRY */
    char           cq_to[5];       /* directed CQ: "DX", "POTA"... "" = everybody */
    bool           auto_answer;    /* AUTO and idle: answers the best CQ by itself. Off after any Abort */
    bool           hound;          /* calling a DXpedition in Fox/Hound mode */
    uint8_t        tx_limit;       /* 0 -> FTX_QSO_DEFAULT_TX_LIMIT, FTX_QSO_NO_TX_LIMIT = none */
} ftx_qso_cfg_t;

typedef struct {
    bool     (*queue_tx)(const char* msg, uint16_t audio_hz, uint8_t parity, void* ctx);
    void     (*cancel_tx)(void* ctx);
    bool     (*log_qso)(const QsoRec* rec, void* ctx);
    uint64_t (*now_ms)(void* ctx);
    uint8_t  (*time_src)(void* ctx);
    void*    ctx;
    /* optional: how much this station matters (more first). Negative: never called by auto_answer */
    int      (*rank)(const char* call, void* ctx);
    /* optional: audio frequency for a new exchange, not below min_hz (0: any). Returns 0 to leave it alone */
    uint16_t (*pick_hz)(uint8_t parity, uint16_t min_hz, void* ctx);
} ftx_qso_hooks_t;

typedef struct {
    char   call[16];
    char   grid[8];
    int8_t snr;
    uint8_t rx_parity;
    ftx_extra_kind_t extra_kind;
    int8_t rcvd_snr;
} ftx_caller_cand_t;

typedef struct {
    ftx_qso_cfg_t   cfg;
    ftx_qso_hooks_t hooks;

    ftx_qso_state_t state;
    char            dx_call[16];
    char            dx_grid[8];
    int8_t          rst_sent;
    int8_t          rst_rcvd;
    uint8_t         tx_parity;
    uint8_t         retries;
    bool            tx_armed;
    bool            manual_ready;
    bool            qso_logged;
    char            tx_msg[FTX_MSG_LEN];

    uint8_t         tx_run;        /* transmissions since the operator last touched the radio */
    char            queued_msg[FTX_MSG_LEN];   /* last message the modem took */
    bool            tx_changed;    /* the state moved on while the previous message was on the air */
    bool            from_cq;       /* AUTO goes back to CQ after this contact */
    uint32_t        tried[FTX_QSO_TRIED];      /* called by auto_answer without success */
    uint8_t         tried_head;
    bool            limit_hit;     /* stopped by tx_limit: shown until the next touch */

    /* Last contact finished with our RR73: he repeats his R-report if he did not get it */
    char            last_call[16];
    int8_t          last_sent, last_rcvd;
    uint8_t         last_band, last_mode, last_parity;
    uint8_t         last_repeats, last_slots;

    /* Worked stations: ring of call + band + mode hashes */
    uint32_t        dups[FTX_QSO_DUP_MAX];
    uint16_t        dup_count;
    uint16_t        dup_head;

    /* Queued callers from last slot (for AUTO follow-on QSOs) */
    ftx_caller_cand_t callers[FTX_QSO_MAX_CALLERS];
    uint8_t           caller_count;

    /* Pending log record (if EEPROM busy during TX or blocked by TSRC_EEPROM_EST) */
    QsoRec          pending_log;
    bool            has_pending_log;
    bool            last_log_blocked_time;
    uint32_t        qso_completed_count;
    uint32_t        qso_logged_count;
    uint32_t        qso_log_blocked_count;
} ftx_qso_t;

void FtxQso_Init(ftx_qso_t* q, const ftx_qso_cfg_t* cfg, const ftx_qso_hooks_t* hooks);
void FtxQso_SetConfig(ftx_qso_t* q, const ftx_qso_cfg_t* cfg);
void FtxQso_SetTxAudioHz(ftx_qso_t* q, uint16_t hz);

/* The operator used a key, a dial or the screen: the count of unattended transmissions starts again */
void FtxQso_Touched(ftx_qso_t* q);

void FtxQso_StartCq(ftx_qso_t* q);
bool FtxQso_ReplyTo(ftx_qso_t* q, const ftx_decode_t* dec);
bool FtxQso_SendNext(ftx_qso_t* q);
void FtxQso_Abort(ftx_qso_t* q);
void FtxQso_CycleAutoMode(ftx_qso_t* q);
void FtxQso_ToggleCqOnly(ftx_qso_t* q);
/* Both switch the other one off. auto_answer selects AUTO; nothing is sent until a CQ is heard */
void FtxQso_SetAutoAnswer(ftx_qso_t* q, bool on);
void FtxQso_SetHound(ftx_qso_t* q, bool on);

void FtxQso_OnSlotDecodes(ftx_qso_t* q, uint32_t slot_utc_s, const ftx_decode_t* decs, int n_decs);
void FtxQso_OnTxSent(ftx_qso_t* q, uint32_t slot_utc_s);
void FtxQso_Tick(ftx_qso_t* q);

bool FtxQso_ParseMsg(const char* text, const char* my_call, ftx_parsed_msg_t* out);
bool FtxQso_IsDuplicate(const ftx_qso_t* q, const char* call, uint8_t band, uint8_t proto);
void FtxQso_MarkWorked(ftx_qso_t* q, const char* call, uint8_t band, uint8_t proto);
void FtxQso_ClearDuplicates(ftx_qso_t* q);

const char* FtxQso_StateName(ftx_qso_state_t st);
const char* FtxQso_AutoName(ftx_qso_auto_t mode);

#endif
