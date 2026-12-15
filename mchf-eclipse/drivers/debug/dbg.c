/* FENIX (EA2OY fork) - USB debug mode: session, I/O, command dispatch, background tasks,
 * ISR hooks, emergency responder. Commands live in dbg_cmds.c. GPLv3. */
#include "uhsdr_board.h"
#include "dbg.h"
#include "dbg_internal.h"
#include "blackbox.h"
#include "cat_driver.h"
#include "audio_driver.h"
#include "radio_management.h"
#include "iq96.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

/* usbd_cdc_if.c */
uint8_t  CDC_Transmit_FS(uint8_t* Buf, uint16_t Len);
uint32_t CDC_TxFree_FS(void);

#define DBG_NOINIT __attribute__((section(".noinit")))
#define SAFE_MAGIC 0x5AFEB007u

static uint32_t s_safe_req DBG_NOINIT;   /* set by "reboot safe", consumed at the next boot */
static uint8_t  s_safe_boot;

DbgState g_dbg;
volatile uint8_t g_dbg_isr_armed;
volatile uint8_t g_dbg_lcd_spy;

/* ---------------------------------------------------------------- boot */
void Dbg_EarlyBoot(void)
{
    s_safe_boot = (s_safe_req == SAFE_MAGIC) ? 1u : 0u;
    s_safe_req = 0u;
}
uint8_t Dbg_SafeBoot(void) { return s_safe_boot; }
void Dbg_RequestSafeBoot(void) { s_safe_req = SAFE_MAGIC; }

uint8_t Dbg_Active(void)      { return g_dbg.active; }
uint8_t Dbg_CatOwnsPort(void) { return g_dbg.active; }

/* ---------------------------------------------------------------- output ring */
#define TXR 1536u
static char     s_txr[TXR];
static uint32_t s_txh, s_txt;   /* head (write), tail (read) totals */

uint32_t Dbg_Space(void) { return TXR - (s_txh - s_txt); }

void Dbg_Write(const char* p, uint32_t n)
{
    if (!g_dbg.active) { return; }
    if (n > Dbg_Space()) { g_dbg.drops += n; return; }
    for (uint32_t i = 0; i < n; i++) { s_txr[(s_txh + i) % TXR] = p[i]; }
    s_txh += n;
}

void Dbg_Puts(const char* s) { Dbg_Write(s, (uint32_t)strlen(s)); }

void Dbg_Printf(const char* fmt, ...)
{
    char b[200];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (n < 0) { return; }
    if (n >= (int)sizeof b) { n = (int)sizeof b - 1; }
    Dbg_Write(b, (uint32_t)n);
}

static void flush_to_usb(void)
{
    if (s_txh == s_txt) { return; }
    if (CatDriver_GetInterfaceState() != CAT_CONNECTED) { s_txt = s_txh; return; }
    uint32_t room = CDC_TxFree_FS();
    while (room > 0u && s_txt != s_txh) {
        uint32_t off = s_txt % TXR;
        uint32_t n = s_txh - s_txt;
        if (n > TXR - off) { n = TXR - off; }
        if (n > room) { n = room; }
        if (n > 512u) { n = 512u; }
        BB_CRUMB(0x301);
        NVIC_DisableIRQ(OTG_FS_IRQn);
        CDC_Transmit_FS((uint8_t*)&s_txr[off], (uint16_t)n);
        NVIC_EnableIRQ(OTG_FS_IRQn);
        BB_CRUMB(0x302);
        s_txt += n;
        g_dbg.tx_bytes += n;
        room -= n;
    }
}

/* ---------------------------------------------------------------- base64 */
static const char k_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int Dbg_B64(const uint8_t* in, int n, char* out)
{
    int o = 0;
    for (int i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < n) { v |= (uint32_t)in[i + 1] << 8; }
        if (i + 2 < n) { v |= in[i + 2]; }
        out[o++] = k_b64[(v >> 18) & 63];
        out[o++] = k_b64[(v >> 12) & 63];
        out[o++] = (i + 1 < n) ? k_b64[(v >> 6) & 63] : '=';
        out[o++] = (i + 2 < n) ? k_b64[v & 63] : '=';
    }
    out[o] = '\0';
    return o;
}

uint16_t Dbg_Crc16(uint16_t crc, const uint8_t* p, uint32_t n)
{
    while (n--) {
        crc ^= (uint16_t)(*p++) << 8;
        for (int k = 0; k < 8; k++) { crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1); }
    }
    return crc;
}

/* CRC-32 (IEEE, as zlib) of a whole binary stream: restarts at offset 0, reported on the "=end" line */
static uint32_t s_bin_crc = 0xFFFFFFFFu;
uint32_t Dbg_BinCrc32(void) { return ~s_bin_crc; }

/* "<integer>.<dec digits>" without the float printf (newlib-nano prints nothing for %f) */
int Dbg_FmtF(char* out, int cap, float f, int dec)
{
    if (f != f) { return snprintf(out, (size_t)cap, "nan"); }
    uint32_t scale = 1u;
    for (int i = 0; i < dec; i++) { scale *= 10u; }
    const int neg = f < 0.0f;
    float a = neg ? -f : f;
    if (a > 2.0e9f) { return snprintf(out, (size_t)cap, "%s%s", neg ? "-" : "", "inf"); }
    uint32_t ip = (uint32_t)a;
    uint32_t fp = (uint32_t)((a - (float)ip) * (float)scale + 0.5f);
    if (fp >= scale) { ip++; fp -= scale; }
    if (dec <= 0) { return snprintf(out, (size_t)cap, "%s%lu", neg ? "-" : "", (unsigned long)ip); }
    return snprintf(out, (size_t)cap, "%s%lu.%0*lu", neg ? "-" : "", (unsigned long)ip, dec, (unsigned long)fp);
}

/* one binary chunk line: "=<offset> <crc16hex> <base64>\n" (max 192 raw bytes) */
void Dbg_BinLine(uint32_t offset, const uint8_t* p, int n)
{
    if (offset == 0u) { s_bin_crc = 0xFFFFFFFFu; }
    for (int i = 0; i < n; i++) {
        s_bin_crc ^= p[i];
        for (int k = 0; k < 8; k++) { s_bin_crc = (s_bin_crc >> 1) ^ (0xEDB88320u & (0u - (s_bin_crc & 1u))); }
    }
    char b[280];
    int k = snprintf(b, sizeof b, "=%lu %04X ", (unsigned long)offset, Dbg_Crc16(0xFFFFu, p, (uint32_t)n));
    k += Dbg_B64(p, n, b + k);
    b[k++] = '\n';
    Dbg_Write(b, (uint32_t)k);
}

/* ---------------------------------------------------------------- session */
static void reply_end(int rc)
{
    if (rc == DBG_DONE) {
        if (g_dbg.cur_id[0]) { Dbg_Printf("OK #%s\n", g_dbg.cur_id); } else { Dbg_Puts("OK\n"); }
    } else {
        const char* m = g_dbg.err[0] ? g_dbg.err : "error";
        if (g_dbg.cur_id[0]) { Dbg_Printf("ERR #%s %d %s\n", g_dbg.cur_id, -rc, m); }
        else                 { Dbg_Printf("ERR %d %s\n", -rc, m); }
    }
}

int Dbg_Fail(int code, const char* msg)
{
    snprintf(g_dbg.err, sizeof g_dbg.err, "%s", msg);
    return -code;
}

/* independent watchdog, armed by the first debug session only: a CPU stuck with interrupts dead
 * (lockup, endless ISR) is reset after ~16 s. BOOT_REBOOT is kept in place so that reset does not
 * switch the radio off and RAM (black box, crumbs, last PCs) survives for "!!crash". */
static uint8_t s_wdg_on;
static void wdg_keep(void)
{
    if (!s_wdg_on) { return; }
    *(__IO uint32_t*)(SRAM2_BASE) = 0x55u;
    IWDG->KR = 0xAAAAu;
}
static void wdg_arm(void)
{
    if (s_wdg_on) { return; }
    *(__IO uint32_t*)(SRAM2_BASE) = 0x55u;
    IWDG->KR = 0xCCCCu;          /* start (LSI ~32 kHz) */
    IWDG->KR = 0x5555u;          /* unlock PR/RLR */
    IWDG->PR = 6u;               /* /256 -> 125 Hz */
    IWDG->RLR = 2000u;           /* 16 s */
    IWDG->KR = 0xAAAAu;
    s_wdg_on = 1u;
}

void Dbg_Enter(void)
{
    if (g_dbg.active) { return; }
    BB_CRUMB(0x100);
    wdg_arm();
    BB_CRUMB(0x101);
    memset(&g_dbg, 0, sizeof g_dbg);
    s_txh = s_txt = 0u;
    g_dbg.active = 1u;
    g_dbg.perm = DBG_PERM_READ;
    g_dbg.last_rx_ms = HAL_GetTick();
    g_dbg.log_cursor = Bb_TextHead();
    BB_CRUMB(0x102);
    Bb_Event(BBE_DBG_SESSION, 1, 0);
    BB_CRUMB(0x103);
    Dbg_Printf("\nFENIX debug %s proto %d - 'help' para la lista de comandos\n", FENIX_FW_VERSION, FENIX_DBG_PROTO);
}

static void session_end(const char* why)
{
    Dbg_TxSafetyStop("session end");
    Dbg_CapAbort();
    Dbg_ShotAbort();
    Bb_ProfileStop();
    if (g_dbg.prof_buf) { free(g_dbg.prof_buf); g_dbg.prof_buf = NULL; }
    Bb_Event(BBE_DBG_SESSION, 0, 0);
    Bb_Log(BBM_DBG, BBL_INFO, "session end: %s", why);
    g_dbg.active = 0u;
    g_dbg.watch_n = 0u;
    s_txh = s_txt = 0u;
}

void Dbg_Exit(void) { Dbg_Puts("bye\n"); flush_to_usb(); session_end("exit"); }

/* tokenizer: spaces separate, "quoted strings" kept together */
static int tokenize(char* s, char** argv, int max)
{
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ' || *s == '\t') { s++; }
        if (!*s) { break; }
        if (*s == '"') {
            s++;
            argv[n++] = s;
            while (*s && *s != '"') { s++; }
        } else {
            argv[n++] = s;
            while (*s && *s != ' ' && *s != '\t') { s++; }
        }
        if (*s) { *s++ = '\0'; }
    }
    return n;
}

static void start_line(char* line)
{
    g_dbg.cur_id[0] = '\0';
    g_dbg.err[0] = '\0';
    char* p = line;
    while (*p == ' ') { p++; }
    if (*p == '#') {
        p++;
        int k = 0;
        while (*p && *p != ' ' && k < (int)sizeof g_dbg.cur_id - 1) { g_dbg.cur_id[k++] = *p++; }
        g_dbg.cur_id[k] = '\0';
    }
    snprintf(g_dbg.call_line, sizeof g_dbg.call_line, "%s", p);
    g_dbg.call.argc = tokenize(g_dbg.call_line, g_dbg.call.argv, DBG_MAXARG);
    if (g_dbg.call.argc == 0) { return; }
    g_dbg.call.step = 0u;
    memset(&g_dbg.call.u, 0, sizeof g_dbg.call.u);
    const DbgCmd* c = Dbg_FindCmd(g_dbg.call.argc, g_dbg.call.argv, &g_dbg.call.sub);
    if (c == NULL) {
        reply_end(Dbg_Fail(2, "comando desconocido ('help')"));
        return;
    }
    if (c->perm > g_dbg.perm) {
        reply_end(Dbg_Fail(3, c->perm == DBG_PERM_DANGER ? "requiere 'unlock danger'" : "requiere 'unlock control'"));
        return;
    }
    if (c->perm > DBG_PERM_READ) {
        Bb_Event(BBE_DBG_CMD, c->perm, 0);
        Bb_Log(BBM_DBG, BBL_INFO, "cmd: %.60s", p);
    }
    g_dbg.cmd = c;
    g_dbg.cmds_run++;
}

static void run_cmd(void)
{
    if (g_dbg.cmd == NULL) { return; }
    if (Dbg_Space() < DBG_MIN_SPACE) { return; }   /* wait for USB */
    int rc = g_dbg.cmd->fn(&g_dbg.call);
    if (rc == DBG_MORE) { g_dbg.call.step++; return; }
    g_dbg.cmd = NULL;
    reply_end(rc);
}

static void read_input(void)
{
    uint8_t c;
    while (g_dbg.cmd == NULL && CatDriver_DbgReadByte(&c)) {
        g_dbg.last_rx_ms = HAL_GetTick();
        g_dbg.rx_bytes++;
        if (c == '\r' || c == '\n') {
            if (g_dbg.echo) { Dbg_Puts("\n"); }
            if (g_dbg.line_len > 0) {
                g_dbg.line[g_dbg.line_len] = '\0';
                g_dbg.line_len = 0;
                start_line(g_dbg.line);
                if (!g_dbg.active) { return; }
            }
        } else if (c == 8 || c == 127) {
            if (g_dbg.line_len > 0) { g_dbg.line_len--; if (g_dbg.echo) { Dbg_Puts("\b \b"); } }
        } else if (c >= 32 && c < 127) {
            if (g_dbg.line_len < (int)sizeof g_dbg.line - 1) {
                g_dbg.line[g_dbg.line_len++] = (char)c;
                if (g_dbg.echo) { Dbg_Write((const char*)&c, 1); }
            }
        }
    }
}

/* ---------------------------------------------------------------- background */
static void event_watch(void)
{
    /* turn state changes into black-box events (always on, cheap) */
    static uint8_t inited, mode, txrx, dsp, filt, iq96;
    static const void* band;
    if (!inited) {
        inited = 1u; mode = ts.dmod_mode; txrx = ts.txrx_mode; dsp = ts.dsp.active; filt = ts.filter_path;
        iq96 = Iq96_Active(); band = ts.band; return;
    }
    if (ts.dmod_mode != mode)   { mode = ts.dmod_mode;  Bb_Event(BBE_MODE, mode, (int32_t)df.tune_new); }
    if (ts.txrx_mode != txrx)   { txrx = ts.txrx_mode;  Bb_Event(BBE_TXRX, txrx, (int32_t)ts.tune); }
    if (ts.dsp.active != dsp)   { dsp = ts.dsp.active;  Bb_Event(BBE_DSP, dsp, ts.dsp.nr_strength); }
    if (ts.filter_path != filt)   { filt = ts.filter_path;  Bb_Event(BBE_FILTER, filt, 0); }
    if (Iq96_Active() != iq96)  { iq96 = Iq96_Active(); Bb_Event(BBE_IQ96, iq96, 0); }
    if ((const void*)ts.band != band) { band = ts.band; Bb_Event(BBE_BAND, 0, (int32_t)df.tune_new); }
}

static void background(void)
{
    const uint32_t now = HAL_GetTick();
    if (g_dbg.watch_n && (int32_t)(now - g_dbg.watch_next) >= 0 && Dbg_Space() > 400u) {
        g_dbg.watch_next = now + g_dbg.watch_ms;
        Dbg_WatchLine();
    }
    if (g_dbg.trace_stream && Dbg_Space() > 300u) {
        uint32_t total = (uint32_t)Bb_EventCount();
        (void)total;
        Dbg_TraceStreamStep();
    }
    if (g_dbg.log_stream && Dbg_Space() > 300u) {
        char b[160];
        int n = Bb_TextRead(&g_dbg.log_cursor, b, (int)sizeof b);
        if (n > 0) { Dbg_Puts("!log "); Dbg_Write(b, (uint32_t)n); if (b[n - 1] != '\n') { Dbg_Puts("\n"); } }
    }
}

void Dbg_Poll(void)
{
    wdg_keep();
    Bb_MainBeat();
    event_watch();
    Dbg_TxSafetyPoll();
    Dbg_CapPoll();
    if (!g_dbg.active) { BB_CRUMB(1); return; }
    BB_CRUMB(0x201);
    if (CatDriver_GetInterfaceState() != CAT_CONNECTED) { session_end("usb closed"); return; }
    if (HAL_GetTick() - g_dbg.last_rx_ms > (g_dbg.timeout_s ? g_dbg.timeout_s : 600u) * 1000u) {
        Dbg_Puts("!timeout\n"); flush_to_usb(); session_end("timeout"); return;
    }
    BB_CRUMB(0x202);
    read_input();
    if (!g_dbg.active) { return; }
    BB_CRUMB(0x203);
    run_cmd();
    BB_CRUMB(0x204);
    if (g_dbg.cmd == NULL) { background(); Dbg_ShotPoll(); }
    BB_CRUMB(0x205);
    flush_to_usb();
    BB_CRUMB(0x206);
}

/* ---------------------------------------------------------------- emergency responder (USB IRQ) */
static char s_em[400];

static void em_send(int n)
{
    /* same guard as flush_to_usb: never overrun the transmit ring (drop the answer instead) */
    if (n > 0 && (uint32_t)n <= CDC_TxFree_FS()) { CDC_Transmit_FS((uint8_t*)s_em, (uint16_t)n); }
}

uint8_t Dbg_UsbRxIsr(const uint8_t* buf, uint32_t len)
{
    if (len < 4u || buf[0] != '!' || buf[1] != '!') { return 0u; }
    for (uint32_t i = 0; i < len; i++) {
        if (buf[i] != '\r' && buf[i] != '\n' && (buf[i] < 32u || buf[i] > 126u)) { return 0u; }
    }
    char cmd[12];
    uint32_t k = 0;
    for (uint32_t i = 2; i < len && k < sizeof cmd - 1u && buf[i] > 32u; i++) { cmd[k++] = (char)buf[i]; }
    cmd[k] = '\0';
    int n = 0;
    if (strcmp(cmd, "ping") == 0) {
        n = snprintf(s_em, sizeof s_em, "!!pong t=%lu stall_ms=%lu crumb=%lX prev_crumb=%lX fw=%s\n", (unsigned long)HAL_GetTick(),
                     (unsigned long)Bb_MainStallMs(), (unsigned long)g_bb_crumb, (unsigned long)Bb_PrevCrumb(), FENIX_FW_VERSION);
    } else if (strcmp(cmd, "crash") == 0) {
        /* black box without a session: last fault and last hang (pc/lr in hex, resolve with addr2line) */
        const BbFault* f = Bb_LastFault();
        const BbHang* h = Bb_LastHang();
        n = snprintf(s_em, sizeof s_em, "!!crash boots=%lu reset=%s prev_crumb=%lX", (unsigned long)Bb_BootCount(),
                     Bb_ResetCauseText(), (unsigned long)Bb_PrevCrumb());
        if (f) {
            n += snprintf(s_em + n, sizeof s_em - (size_t)n, " | fault boot=%lu t=%lu pc=%08lX lr=%08lX cfsr=%08lX hfsr=%08lX bfar=%08lX mmfar=%08lX exc_lr=%08lX crumb=%lX st=%08lX,%08lX,%08lX,%08lX",
                          (unsigned long)f->boot, (unsigned long)f->t_ms, (unsigned long)f->r[6], (unsigned long)f->r[5],
                          (unsigned long)f->cfsr, (unsigned long)f->hfsr, (unsigned long)f->bfar, (unsigned long)f->mmfar,
                          (unsigned long)f->exc_lr, (unsigned long)f->crumb, (unsigned long)f->stack[0], (unsigned long)f->stack[1],
                          (unsigned long)f->stack[2], (unsigned long)f->stack[3]);
        }
        if (h && n < (int)sizeof s_em - 120) {
            n += snprintf(s_em + n, sizeof s_em - (size_t)n, " | hang boot=%lu t=%lu crumb=%lX pcs=%08lX,%08lX,%08lX,%08lX,%08lX,%08lX",
                          (unsigned long)h->boot, (unsigned long)h->t_ms, (unsigned long)h->crumb, (unsigned long)h->pcs[0],
                          (unsigned long)h->pcs[1], (unsigned long)h->pcs[2], (unsigned long)h->pcs[3], (unsigned long)h->pcs[4],
                          (unsigned long)h->pcs[5]);
        }
        const uint32_t* pp = Bb_PrevPcs();
        if (n < (int)sizeof s_em - 80) {
            n += snprintf(s_em + n, sizeof s_em - (size_t)n, " | prev_pcs=%08lX,%08lX,%08lX,%08lX,%08lX,%08lX", (unsigned long)pp[0],
                          (unsigned long)pp[1], (unsigned long)pp[2], (unsigned long)pp[3], (unsigned long)pp[4], (unsigned long)pp[5]);
        }
        if (n > (int)sizeof s_em - 2) { n = (int)sizeof s_em - 2; }
        s_em[n++] = '\n'; s_em[n] = '\0';
    } else if (strcmp(cmd, "pc") == 0) {
        uint32_t pcs[12];
        int m = Bb_PcRing(pcs, 12);
        n = snprintf(s_em, sizeof s_em, "!!pc");
        for (int i = 0; i < m && n < (int)sizeof s_em - 12; i++) { n += snprintf(s_em + n, sizeof s_em - (size_t)n, " %08lX", (unsigned long)pcs[i]); }
        n += snprintf(s_em + n, sizeof s_em - (size_t)n, "\n");
    } else if (strcmp(cmd, "perf") == 0) {
        uint32_t isr, psv, loops, lmax, lpeak;
        Instr_GetLoad(&isr, &psv, &loops, &lmax, &lpeak);
        n = snprintf(s_em, sizeof s_em, "!!perf isr_pm=%lu psv_pm=%lu loops_s=%lu loop_max_us=%lu stall_ms=%lu\n",
                     (unsigned long)isr, (unsigned long)psv, (unsigned long)loops, (unsigned long)lmax, (unsigned long)Bb_MainStallMs());
    } else if (strcmp(cmd, "state") == 0) {
        n = snprintf(s_em, sizeof s_em, "!!state freq=%lu mode=%u txrx=%u tune=%u dsp=0x%02X nr=%u iq96=%u band=%u\n",
                     (unsigned long)df.tune_new, ts.dmod_mode, ts.txrx_mode, ts.tune, ts.dsp.active, ts.dsp.nr_strength,
                     Iq96_Active(), (unsigned)(ts.band ? ts.band->band_mode : 0));
    } else if (strcmp(cmd, "trace") == 0) {
        n = snprintf(s_em, sizeof s_em, "!!trace");
        BbEvent e;
        for (int i = 0; i < 6 && Bb_EventGet(i, &e) && n < (int)sizeof s_em - 40; i++) {
            n += snprintf(s_em + n, sizeof s_em - (size_t)n, " %lu:%s:%u:%ld", (unsigned long)e.t_ms, Bb_EventName(e.code), e.a16, (long)e.a);
        }
        n += snprintf(s_em + n, sizeof s_em - (size_t)n, "\n");
    } else if (strcmp(cmd, "safe") == 0) {
        Dbg_RequestSafeBoot();
        Bb_Reboot();
    } else if (strcmp(cmd, "reset") == 0) {
        Bb_Reboot();
    } else if (strcmp(cmd, "dfu") == 0) {
        Dbg_RebootDfu();
    } else {
        n = snprintf(s_em, sizeof s_em, "!!cmds: ping crash pc perf state trace safe reset dfu\n");
    }
    if (n >= (int)sizeof s_em) { n = (int)sizeof s_em - 1; }
    em_send(n);
    return 1u;
}

void Dbg_RebootDfu(void)
{
    *(__IO uint32_t*)(SRAM2_BASE) = 0x99u;   /* bootloader BOOT_DFU */
    __DSB();
    NVIC_SystemReset();
}
