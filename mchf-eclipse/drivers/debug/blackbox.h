/* FENIX (EA2OY fork) - "black box": event ring, fault and hang records, PC sampler.
 * Lives in .noinit RAM, so it survives a reset (not a power cycle); faults are also
 * copied to the I2C EEPROM (0x1C00..0x1FFF) on the next boot. GPLv3. */
#ifndef FENIX_BLACKBOX_H
#define FENIX_BLACKBOX_H
#include <stdint.h>

/* event codes (names in Bb_EventName) */
enum {
    BBE_NONE = 0, BBE_BOOT, BBE_FAULT_SEEN, BBE_HANG, BBE_HANG_END, BBE_MODE, BBE_BAND, BBE_TXRX,
    BBE_DSP, BBE_FILTER, BBE_IQ96, BBE_DBG_CMD, BBE_DBG_SESSION, BBE_TX_SAFETY, BBE_LOG,
    BBE_ASSERT, BBE_MENU, BBE_SCREEN, BBE_FREQ, BBE_USER, BBE_COUNT
};

/* log modules (FNX_LOG) */
enum {
    BBM_SYS = 0, BBM_AUDIO, BBM_IQ96, BBM_DSP, BBM_NR, BBM_AGC, BBM_CAT, BBM_UI, BBM_TOUCH, BBM_SCOPE,
    BBM_WFALL, BBM_BAND, BBM_TX, BBM_PA, BBM_OSC, BBM_EEPROM, BBM_LOG, BBM_FTX, BBM_WSPR, BBM_CW,
    BBM_SSTV, BBM_TIMESYNC, BBM_USB, BBM_DBG, BBM_COUNT
};
enum { BBL_OFF = 0, BBL_ERR, BBL_WARN, BBL_INFO, BBL_DEBUG };

typedef struct {
    uint32_t t_ms;
    uint16_t code;
    uint16_t a16;
    int32_t  a;
} BbEvent;

typedef struct {
    uint32_t valid;          /* BB_REC_MAGIC when filled */
    uint32_t boot;           /* boot number it happened in */
    uint32_t t_ms;           /* uptime */
    uint32_t r[8];           /* r0 r1 r2 r3 r12 lr pc xpsr */
    uint32_t cfsr, hfsr, mmfar, bfar, exc_lr, msp;
    uint32_t crumb;          /* debug-session progress marker when it happened */
    uint32_t stack[11];      /* words above the exception frame */
} BbFault;                   /* 128 bytes: one EEPROM page-friendly record */

typedef struct {
    uint32_t valid;
    uint32_t boot;
    uint32_t t_ms;           /* when detected */
    uint32_t stalled_ms;     /* main loop silence when recorded */
    uint32_t isr_pm, psv_pm; /* last published CPU load */
    uint32_t crumb;
    uint32_t pcs[22];        /* last interrupted PCs (newest first) */
} BbHang;

#define BB_REC_MAGIC   0xFE1D0BB5u
#define BB_EVENTS      64
#define BB_PCRING      32
#define BB_TEXT        512
#define BB_EE_ADDR     0x1C00u   /* 8 x 128 B fault/hang history in the I2C EEPROM */
#define BB_EE_SLOTS    8

/* boot / main loop */
void        Bb_Init(void);                 /* very early in main(): reset cause, boot count */
void        Bb_LatePersist(void);          /* after the EEPROM driver is up: store a pending fault */
void        Bb_MainBeat(void);             /* once per main loop iteration */
uint32_t    Bb_BootCount(void);
uint32_t    Bb_ResetCause(void);           /* RCC->CSR at boot */
const char* Bb_ResetCauseText(void);
uint8_t     Bb_PendingNotice(void);        /* 1 once after a fault/hang reboot (for a toast) */

/* events (main or ISR context) */
void        Bb_Event(uint16_t code, uint16_t a16, int32_t a);
const char* Bb_EventName(uint16_t code);
int         Bb_EventCount(void);
int         Bb_EventGet(int newest_idx, BbEvent* out);   /* 0 = newest */
void        Bb_EventClear(void);

/* text log ring */
void        Bb_Log(uint8_t mod, uint8_t lvl, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
uint8_t     Bb_LogLevel(uint8_t mod);
void        Bb_SetLogLevel(uint8_t mod, uint8_t lvl);
const char* Bb_ModName(uint8_t mod);
int         Bb_ModFind(const char* name);
int         Bb_TextRead(uint32_t* cursor, char* out, int cap); /* new text since cursor */
uint32_t    Bb_TextHead(void);

/* faults / hangs */
uint8_t     Bb_SaveFault(const uint32_t* frame, uint32_t exc_lr);   /* from HardFault; 1 = reset, 0 = halt (fault loop) */
const BbFault* Bb_LastFault(void);         /* NULL if none since last clear */
const BbHang*  Bb_LastHang(void);
void        Bb_ClearRecords(void);
int         Bb_HistoryRead(int slot, uint8_t* rec128);              /* EEPROM history, 0 = newest */
void        Bb_HistoryClear(void);
void        Bb_SetHangReset(uint8_t on);
uint8_t     Bb_HangReset(void);

/* progress marker ("breadcrumb"), survives a reset: shows where the debug path was when it died */
extern volatile uint32_t g_bb_crumb;
#define BB_CRUMB(x) (g_bb_crumb = (uint32_t)(x))
uint32_t    Bb_PrevCrumb(void);
const uint32_t* Bb_PrevPcs(void);                 /* 8 PCs (newest first) before a warm reset, 0 on cold boot */                    /* last crumb of the previous run */
void        Bb_Reboot(void);                       /* restart keeping the power latch (bootloader 0x55) */

/* PC sampler (called from the audio DMA IRQ wrapper) */
void        Bb_IsrSample(const uint32_t* frame);
int         Bb_PcRing(uint32_t* out, int n);       /* newest first */
int         Bb_ProfileStart(uint32_t* buf, uint16_t cap, uint16_t decim);
uint16_t    Bb_ProfileCount(void);
uint8_t     Bb_ProfileRunning(void);
void        Bb_ProfileStop(void);
uint32_t    Bb_MainStallMs(void);                  /* how long the main loop has been silent */

#define FNX_LOG(mod, lvl, ...) do { if (Bb_LogLevel(mod) >= (lvl)) { Bb_Log((mod), (lvl), __VA_ARGS__); } } while (0)
#define FNX_EVENT(code, a16, a) Bb_Event((code), (a16), (a))
#define FNX_ASSERT(c) do { if (!(c)) { Bb_Event(BBE_ASSERT, (uint16_t)__LINE__, 0); Bb_Log(BBM_SYS, BBL_ERR, "assert %s:%d", __FILE__, __LINE__); } } while (0)

#endif
