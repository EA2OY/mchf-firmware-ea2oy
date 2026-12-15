/* FENIX (EA2OY fork) - black box. See blackbox.h. GPLv3. */
#include "uhsdr_board.h"
#include "blackbox.h"
#include "log_storage.h"
#include "instr.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#define BB_NOINIT __attribute__((section(".noinit")))
#define BB_MAGIC  0xFE1A0001u

typedef struct {
    uint32_t magic;
    uint32_t boot_count;
    uint32_t reset_csr;
    uint32_t fault_persisted;      /* fault.boot already copied to EEPROM */
    uint32_t hang_persisted;
    uint8_t  hang_reset;           /* reset the radio when a hang is detected */
    uint8_t  pending_notice;
    uint8_t  fault_streak;         /* consecutive boots ended by an early fault */
    uint8_t  pad[1];
    BbFault  fault;
    BbHang   hang;
    uint32_t ev_head;              /* total events written */
    BbEvent  ev[BB_EVENTS];
    uint32_t txt_head;             /* total bytes written */
    char     txt[BB_TEXT];
    uint8_t  lvl[BBM_COUNT];
} BbStore;

static BbStore bb BB_NOINIT;
volatile uint32_t g_bb_crumb BB_NOINIT;
static uint32_t s_prev_crumb;

/* volatile live state (normal .bss) */
static volatile uint32_t s_pc_ring[BB_PCRING] BB_NOINIT;   /* kept over a warm reset: last PCs before it */
static volatile uint32_t s_pc_idx BB_NOINIT;
static uint32_t s_prev_pcs[8];
static volatile uint32_t s_beat, s_beat_seen, s_silent_ticks;
static volatile uint8_t  s_hang_active;
static volatile uint32_t* s_prof_buf;
static volatile uint16_t s_prof_cap, s_prof_n, s_prof_decim, s_prof_cnt;

static const char* const k_ev_names[BBE_COUNT] = {
    "none", "boot", "fault", "hang", "hang_end", "mode", "band", "txrx", "dsp", "filter", "iq96",
    "dbg_cmd", "dbg_session", "tx_safety", "log", "assert", "menu", "screen", "freq", "user"
};
static const char* const k_mod_names[BBM_COUNT] = {
    "sys", "audio", "iq96", "dsp", "nr", "agc", "cat", "ui", "touch", "scope", "wfall", "band", "tx",
    "pa", "osc", "eeprom", "log", "ftx", "wspr", "cw", "sstv", "timesync", "usb", "dbg"
};

static uint32_t now_ms(void) { return HAL_GetTick(); }

void Bb_Init(void)
{
    const uint32_t csr = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    if (bb.magic == BB_MAGIC) {
        /* warm reset (RAM kept): remember where the audio interrupt last found the CPU */
        for (uint32_t k = 0; k < 8u; k++) { s_prev_pcs[k] = s_pc_ring[(s_pc_idx - 1u - k) % BB_PCRING]; }
    }
    s_pc_idx = 0u;
    if (bb.magic != BB_MAGIC) {
        memset(&bb, 0, sizeof bb);
        bb.magic = BB_MAGIC;
        for (int i = 0; i < BBM_COUNT; i++) { bb.lvl[i] = BBL_WARN; }
    }
    bb.boot_count++;
    s_prev_crumb = (bb.boot_count > 1u) ? g_bb_crumb : 0u;   /* garbage after a cold boot */
    g_bb_crumb = 0u;
    bb.reset_csr = csr;
    if ((bb.fault.valid == BB_REC_MAGIC && bb.fault.boot + 1u == bb.boot_count) ||
        (bb.hang.valid == BB_REC_MAGIC && bb.hang.boot + 1u == bb.boot_count && bb.hang_reset)) {
        bb.pending_notice = 1u;
    }
    /* a fault within 15 s of the previous boot counts towards a fault loop */
    if (bb.fault.valid == BB_REC_MAGIC && bb.fault.boot + 1u == bb.boot_count && bb.fault.t_ms < 15000u) {
        if (bb.fault_streak < 255u) { bb.fault_streak++; }
    } else {
        bb.fault_streak = 0u;
    }
    /* A watchdog reset means the previous run froze where the audio-interrupt hang detector could not
     * see it (e.g. an interrupt storm above the audio priority). Keep a hang record of it, built from
     * what survived the reset, so it is persisted to the EEPROM history like a detected hang. */
    if ((csr & RCC_CSR_WDGRSTF) && bb.boot_count > 1u &&
        !(bb.hang.valid == BB_REC_MAGIC && bb.hang.boot + 1u == bb.boot_count)) {
        BbHang* h = &bb.hang;
        memset(h, 0, sizeof *h);
        h->boot = bb.boot_count - 1u;
        h->stalled_ms = 0xFFFFFFFFu;          /* marker: found by the watchdog, length unknown */
        h->crumb = s_prev_crumb;
        for (uint32_t k = 0; k < 8u; k++) { h->pcs[k] = s_prev_pcs[k]; }
        h->valid = BB_REC_MAGIC;
        bb.pending_notice = 1u;
        Bb_Event(BBE_HANG, 1, (int32_t)s_prev_pcs[0]);
    }
    s_beat = s_beat_seen = 0u;
    Bb_Event(BBE_BOOT, (uint16_t)(csr >> 24), (int32_t)bb.boot_count);
}

uint32_t Bb_BootCount(void)  { return bb.boot_count; }
uint32_t Bb_PrevCrumb(void)  { return s_prev_crumb; }
const uint32_t* Bb_PrevPcs(void) { return s_prev_pcs; }

void Bb_Reboot(void)
{
    /* without BOOT_REBOOT the bootloader waits ~seconds with the power latch released: the radio switches off */
    *(__IO uint32_t*)(SRAM2_BASE) = 0x55u;
    __DSB();
    NVIC_SystemReset();
}
uint32_t Bb_ResetCause(void) { return bb.reset_csr; }

const char* Bb_ResetCauseText(void)
{
    const uint32_t c = bb.reset_csr;
    if (c & RCC_CSR_LPWRRSTF) { return "low-power"; }
    if (c & RCC_CSR_WWDGRSTF) { return "window-watchdog"; }
    if (c & RCC_CSR_WDGRSTF) { return "watchdog"; }
    if (c & RCC_CSR_SFTRSTF)  { return "software"; }
    if (c & RCC_CSR_PORRSTF)  { return "power-on"; }
    if (c & RCC_CSR_BORRSTF)  { return "brown-out"; }
    if (c & RCC_CSR_PADRSTF)  { return "reset-pin"; }
    return "unknown";
}

uint8_t Bb_PendingNotice(void)
{
    uint8_t r = bb.pending_notice;
    bb.pending_notice = 0u;
    return r;
}

/* ---------------------------------------------------------------- events */
void Bb_Event(uint16_t code, uint16_t a16, int32_t a)
{
    const uint32_t prim = __get_PRIMASK();
    __disable_irq();
    BbEvent* e = &bb.ev[bb.ev_head % BB_EVENTS];
    bb.ev_head++;
    if (!prim) { __enable_irq(); }
    e->t_ms = now_ms();
    e->code = code;
    e->a16  = a16;
    e->a    = a;
}

const char* Bb_EventName(uint16_t code) { return code < BBE_COUNT ? k_ev_names[code] : "?"; }
int  Bb_EventCount(void) { return (int)(bb.ev_head < BB_EVENTS ? bb.ev_head : BB_EVENTS); }
void Bb_EventClear(void) { bb.ev_head = 0u; }

int Bb_EventGet(int newest_idx, BbEvent* out)
{
    if (newest_idx < 0 || newest_idx >= Bb_EventCount() || out == NULL) { return 0; }
    *out = bb.ev[(bb.ev_head - 1u - (uint32_t)newest_idx) % BB_EVENTS];
    return 1;
}

/* ---------------------------------------------------------------- text log */
uint8_t Bb_LogLevel(uint8_t mod) { return mod < BBM_COUNT ? bb.lvl[mod] : 0u; }
void    Bb_SetLogLevel(uint8_t mod, uint8_t lvl) { if (mod < BBM_COUNT) { bb.lvl[mod] = lvl; } }
const char* Bb_ModName(uint8_t mod) { return mod < BBM_COUNT ? k_mod_names[mod] : "?"; }
int Bb_ModFind(const char* name)
{
    for (int i = 0; i < BBM_COUNT; i++) { if (strcmp(name, k_mod_names[i]) == 0) { return i; } }
    return -1;
}

void Bb_Log(uint8_t mod, uint8_t lvl, const char* fmt, ...)
{
    static const char lv[] = "-EWID";
    char line[96];
    int n = snprintf(line, sizeof line, "%lu %c %s: ", (unsigned long)now_ms(), lv[lvl < 5 ? lvl : 0], Bb_ModName(mod));
    va_list ap;
    va_start(ap, fmt);
    int m = vsnprintf(line + n, sizeof line - (size_t)n - 1u, fmt, ap);
    va_end(ap);
    if (m < 0) { m = 0; }
    n += m;
    if (n > (int)sizeof line - 2) { n = (int)sizeof line - 2; }
    line[n++] = '\n';
    const uint32_t prim = __get_PRIMASK();
    __disable_irq();
    for (int i = 0; i < n; i++) { bb.txt[(bb.txt_head + (uint32_t)i) % BB_TEXT] = line[i]; }
    bb.txt_head += (uint32_t)n;
    if (!prim) { __enable_irq(); }
}

uint32_t Bb_TextHead(void) { return bb.txt_head; }

int Bb_TextRead(uint32_t* cursor, char* out, int cap)
{
    uint32_t c = *cursor;
    if (bb.txt_head - c > BB_TEXT) { c = bb.txt_head - BB_TEXT; }   /* overwritten: skip ahead */
    int n = 0;
    while (c != bb.txt_head && n < cap) { out[n++] = bb.txt[c % BB_TEXT]; c++; }
    *cursor = c;
    return n;
}

/* ---------------------------------------------------------------- faults */
void Dbg_RequestSafeBoot(void);

uint8_t Bb_SaveFault(const uint32_t* frame, uint32_t exc_lr)
{
    BbFault* f = &bb.fault;
    f->boot = bb.boot_count;
    f->t_ms = now_ms();
    const uintptr_t fp = (uintptr_t)frame;
    const int ok = (fp >= 0x20000000u && fp + 80u <= 0x20020000u) || (fp >= 0x10000000u && fp + 80u <= 0x10010000u);
    for (int i = 0; i < 8; i++) { f->r[i] = ok ? frame[i] : 0u; }
    f->cfsr = SCB->CFSR; f->hfsr = SCB->HFSR; f->mmfar = SCB->MMFAR; f->bfar = SCB->BFAR;
    f->exc_lr = exc_lr; f->msp = __get_MSP();
    f->crumb = g_bb_crumb;
    for (int i = 0; i < 11; i++) { f->stack[i] = ok ? frame[8 + i] : 0u; }
    f->valid = BB_REC_MAGIC;
    Bb_Event(BBE_FAULT_SEEN, 0, (int32_t)f->r[6]);
    /* fault loop protection: 3rd early fault in a row -> safe boot; still failing -> halt as before */
    if (f->t_ms < 15000u && bb.fault_streak >= 4u) { return 0u; }
    if (f->t_ms < 15000u && bb.fault_streak >= 2u) { Dbg_RequestSafeBoot(); }
    return 1u;
}

const BbFault* Bb_LastFault(void) { return bb.fault.valid == BB_REC_MAGIC ? &bb.fault : NULL; }
const BbHang*  Bb_LastHang(void)  { return bb.hang.valid == BB_REC_MAGIC ? &bb.hang : NULL; }
void Bb_ClearRecords(void) { bb.fault.valid = 0u; bb.hang.valid = 0u; }
void Bb_SetHangReset(uint8_t on) { bb.hang_reset = on ? 1u : 0u; }
uint8_t Bb_HangReset(void) { return bb.hang_reset; }

/* EEPROM history: 8 slots x 128 B, slot header word = magic, word1 = kind (1 fault, 2 hang), rec follows */
static int hist_write(uint32_t kind, const void* rec, uint32_t len)
{
    uint8_t buf[128];
    uint32_t seq_max = 0u; int slot_old = 0; uint32_t seq_old = 0xFFFFFFFFu;
    for (int s = 0; s < BB_EE_SLOTS; s++) {
        uint32_t hdr[3];
        if (!LogStor_Read(BB_EE_ADDR + (uint32_t)s * 128u, hdr, sizeof hdr)) { return 0; }
        uint32_t seq = (hdr[0] == BB_REC_MAGIC) ? hdr[2] : 0u;
        if (seq > seq_max) { seq_max = seq; }
        if (seq < seq_old) { seq_old = seq; slot_old = s; }
    }
    memset(buf, 0xFF, sizeof buf);
    uint32_t hdr[3] = { BB_REC_MAGIC, kind, seq_max + 1u };
    memcpy(buf, hdr, sizeof hdr);
    if (len > sizeof buf - sizeof hdr) { len = sizeof buf - sizeof hdr; }
    memcpy(buf + sizeof hdr, rec, len);
    return LogStor_Write(BB_EE_ADDR + (uint32_t)slot_old * 128u, buf, sizeof buf) ? 1 : 0;
}

void Bb_LatePersist(void)
{
    if (LogStor_Size() < 0x2000u) { return; }   /* history lives at 0x1C00: needs the 24LC64 or larger */
    if (bb.fault.valid == BB_REC_MAGIC && bb.fault_persisted != bb.fault.boot + 1u) {
        if (hist_write(1u, &bb.fault, sizeof bb.fault)) { bb.fault_persisted = bb.fault.boot + 1u; }
    }
    if (bb.hang.valid == BB_REC_MAGIC && bb.hang_persisted != bb.hang.boot + 1u) {
        if (hist_write(2u, &bb.hang, sizeof bb.hang)) { bb.hang_persisted = bb.hang.boot + 1u; }
    }
}

int Bb_HistoryRead(int newest, uint8_t* rec128)
{
    if (LogStor_Size() < 0x2000u) { return 0; }
    uint32_t seqs[BB_EE_SLOTS];
    for (int s = 0; s < BB_EE_SLOTS; s++) {
        uint32_t hdr[3];
        if (!LogStor_Read(BB_EE_ADDR + (uint32_t)s * 128u, hdr, sizeof hdr)) { return 0; }
        seqs[s] = (hdr[0] == BB_REC_MAGIC && hdr[2] != 0xFFFFFFFFu) ? hdr[2] : 0u;
    }
    for (int k = 0; k <= newest; k++) {
        int best = -1;
        for (int s = 0; s < BB_EE_SLOTS; s++) {
            if (seqs[s] && (best < 0 || seqs[s] > seqs[best])) { best = s; }
        }
        if (best < 0) { return 0; }
        if (k == newest) {
            return LogStor_Read(BB_EE_ADDR + (uint32_t)best * 128u, rec128, 128) ? 1 : 0;
        }
        seqs[best] = 0u;
    }
    return 0;
}

void Bb_HistoryClear(void)
{
    if (LogStor_Size() < 0x2000u) { return; }
    uint8_t ff[128];
    memset(ff, 0xFF, sizeof ff);
    for (int s = 0; s < BB_EE_SLOTS; s++) { LogStor_Write(BB_EE_ADDR + (uint32_t)s * 128u, ff, sizeof ff); }
}

/* ---------------------------------------------------------------- main beat / ISR sampler */
void Bb_MainBeat(void) { s_beat++; }

uint32_t Bb_MainStallMs(void) { return (s_silent_ticks * 2u) / 3u; }   /* 1500 ticks/s */

#define HANG_TICKS 4500u   /* 3 s at 1500 audio interrupts per second */

__attribute__((used)) void Bb_IsrSample(const uint32_t* frame)
{
    const uint32_t pc = frame[6];
    uint32_t i = s_pc_idx;
    s_pc_ring[i % BB_PCRING] = pc;
    s_pc_idx = i + 1u;

    if (s_prof_buf) {
        if (++s_prof_cnt >= s_prof_decim) {
            s_prof_cnt = 0u;
            if (s_prof_n < s_prof_cap) { s_prof_buf[s_prof_n++] = pc; }
        }
    }

    if (s_beat == 0u) { return; }        /* not armed until the main loop has run once */
    if (s_beat != s_beat_seen) {
        s_beat_seen = s_beat;
        if (s_hang_active) {
            s_hang_active = 0u;
            Bb_Event(BBE_HANG_END, 0, (int32_t)Bb_MainStallMs());
        }
        s_silent_ticks = 0u;
        return;
    }
    if (++s_silent_ticks == HANG_TICKS && !s_hang_active) {
        s_hang_active = 1u;
        BbHang* h = &bb.hang;
        h->boot = bb.boot_count;
        h->t_ms = now_ms();
        h->stalled_ms = Bb_MainStallMs();
        Instr_GetLoad(&h->isr_pm, &h->psv_pm, NULL, NULL, NULL);
        h->crumb = g_bb_crumb;
        for (uint32_t k = 0; k < 22u; k++) { h->pcs[k] = s_pc_ring[(s_pc_idx - 1u - k) % BB_PCRING]; }
        h->valid = BB_REC_MAGIC;
        Bb_Event(BBE_HANG, 0, (int32_t)pc);
        if (bb.hang_reset) {
            Bb_Reboot();
        }
    }
}

int Bb_PcRing(uint32_t* out, int n)
{
    if (n > BB_PCRING) { n = BB_PCRING; }
    const uint32_t i = s_pc_idx;
    for (int k = 0; k < n; k++) { out[k] = s_pc_ring[(i - 1u - (uint32_t)k) % BB_PCRING]; }
    return n;
}

int Bb_ProfileStart(uint32_t* buf, uint16_t cap, uint16_t decim)
{
    if (!buf || cap == 0u) { return 0; }
    s_prof_buf = NULL;
    s_prof_n = 0u; s_prof_cnt = 0u; s_prof_cap = cap; s_prof_decim = decim ? decim : 1u;
    __DSB();
    s_prof_buf = buf;
    return 1;
}
uint16_t Bb_ProfileCount(void)  { return s_prof_n; }
uint8_t  Bb_ProfileRunning(void) { return (s_prof_buf != NULL && s_prof_n < s_prof_cap) ? 1u : 0u; }
void     Bb_ProfileStop(void)   { s_prof_buf = NULL; __DSB(); }
