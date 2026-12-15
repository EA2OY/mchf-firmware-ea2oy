/* FENIX (EA2OY fork) - USB debug mode, internal interfaces between dbg.c and dbg_cmds.c. GPLv3. */
#ifndef FENIX_DBG_INTERNAL_H
#define FENIX_DBG_INTERNAL_H
#include <stdint.h>

enum { DBG_PERM_READ = 0, DBG_PERM_CONTROL = 1, DBG_PERM_DANGER = 2 };
enum { DBG_DONE = 0, DBG_MORE = 1 };           /* negative = error code */
#define DBG_MAXARG     12
#define DBG_MIN_SPACE  420u                    /* free output bytes before a command step runs */
#define DBG_WATCH_MAX  12

typedef struct {
    int      argc;
    char*    argv[DBG_MAXARG];
    int      sub;          /* index of the first argument after the command words */
    uint32_t step;         /* 0 on the first call, +1 on every DBG_MORE */
    union {
        struct { uint32_t a, b, c, d; } n;
        struct { int idx; int count; } it;
        uint8_t raw[48];
    } u;
} DbgCall;

typedef struct {
    const char* name;      /* "cfg get" etc.: words separated by one space */
    uint8_t     perm;
    int       (*fn)(DbgCall* c);
    const char* args;
    const char* help;
} DbgCmd;

typedef struct {
    uint8_t  active, perm, echo, trace_stream, log_stream;
    uint8_t  watch_n;
    uint16_t watch_idx[DBG_WATCH_MAX];
    uint32_t watch_ms, watch_next;
    uint32_t last_rx_ms, timeout_s;
    uint32_t rx_bytes, tx_bytes, drops, cmds_run;
    uint32_t log_cursor, trace_seen;
    char     line[200];
    int      line_len;
    char     call_line[200];
    char     cur_id[12];
    char     err[64];
    DbgCall  call;
    const DbgCmd* cmd;
    uint32_t* prof_buf;
} DbgState;

extern DbgState g_dbg;

/* dbg.c */
uint32_t Dbg_Space(void);
void     Dbg_Write(const char* p, uint32_t n);
void     Dbg_Puts(const char* s);
void     Dbg_Printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int      Dbg_Fail(int code, const char* msg);
int      Dbg_B64(const uint8_t* in, int n, char* out);
uint16_t Dbg_Crc16(uint16_t crc, const uint8_t* p, uint32_t n);
void     Dbg_BinLine(uint32_t offset, const uint8_t* p, int n);
uint32_t Dbg_BinCrc32(void);          /* CRC-32 of the stream sent since offset 0 */
int      Dbg_FmtF(char* out, int cap, float f, int dec);
void     Dbg_Exit(void);
void     Dbg_RequestSafeBoot(void);
void     Dbg_RebootDfu(void);

/* dbg_cmds.c */
const DbgCmd* Dbg_FindCmd(int argc, char** argv, int* sub);
void     Dbg_WatchLine(void);
void     Dbg_TraceStreamStep(void);
void     Dbg_TxSafetyPoll(void);
void     Dbg_TxSafetyStop(const char* why);
void     Dbg_CapPoll(void);
void     Dbg_CapAbort(void);
void     Dbg_ShotPoll(void);
void     Dbg_ShotAbort(void);

/* cat_driver.c */
int      CatDriver_DbgReadByte(uint8_t* c);
/* instr.c */
void     Instr_GetLoad(uint32_t* isr_pm, uint32_t* psv_pm, uint32_t* loops_s, uint32_t* loop_max_us, uint32_t* loop_peak_us);
#endif
