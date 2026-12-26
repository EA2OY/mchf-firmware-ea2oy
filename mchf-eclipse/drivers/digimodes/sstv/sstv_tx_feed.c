/* EA2OY fork - SSTV TX audio feed + USB BMP image source. GPLv3. See sstv_tx_feed.h.
 *
 * The 12 kHz modulator (sstv_tx.c) is pure computation, so it is rendered in the
 * MAIN LOOP (Sstv_TxFeedPump) into a small int16 ring; the TX ISR adapter
 * (Sstv_TxIsrSample48k) drains that ring at 48 kHz with 4x linear interpolation
 * (48000/12000 == 4 exactly). No FatFs / no blocking work runs in the ISR.
 *
 * The image itself is STREAMED: a full 320-wide RGB565 frame (160..310 kB) does
 * not fit the F407, so the modulator pulls rows through feed_row() (2-row
 * cache, ~2.6 kB) while the pump reads the BMP from the pendrive one 960-byte
 * line at a time. Row access is monotonic (period p reads rows p / 2p,2p+1 in
 * order), so a 2-entry cache misses ~once per image row.
 *
 * Real-time note (PC-only env): the pump/ISR rate match, the per-row FatFs read
 * latency and underrun behaviour must be confirmed on the real F407 during an
 * on-air test; the ring is sized to give ~170 ms of margin against main-loop
 * jitter (a 960-byte USB row read is typically < 5 ms). */
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#include "sstv_tx_feed.h"
#include "sstv_tx.h"
#include "sstv.h"
#include "ui_v2_app.h"            /* UiV2_GetCallsign */
#include "uhsdr_board.h"          /* brings uhsdr_board_config.h (USE_USBDRIVE) */
#include <string.h>
#include <stdio.h>

#define SSTV_TX_LEVEL   16000.0f   /* int16 full-scale, matches FT8/WSPR TX level */
#define RING_N          2048u      /* 12 kHz samples (~170 ms) */
#define RING_MASK       (RING_N - 1u)
#define TXMEM_BYTES     160u       /* >= Sstv_TxBytes() (sizeof(sstv_tx_t)+8) */
#define BMP_LINE_BYTES  (SSTV_WIDTH * 3u)          /* 960, 24-bit, no pad needed */

/* ---- ring (single producer: main loop pump; single consumer: TX ISR) ---- */
#if defined(__arm__)
/* in the 40 kB block of the full-screen modes: nothing else uses it while SSTV transmits (the text decoders
 * notice that their area was overwritten and start again). A static ring took 4 kB of the heap. */
#include "overlay.h"
static int16_t*         s_ring;
#define RING_READY()    ((s_ring = (Overlay_Owner() == OVL_FTX) ? NULL : (int16_t*)Overlay_GetFtxSram(NULL)) != NULL)
#else
static int16_t          s_ring[RING_N];
#define RING_READY()    true
#endif
static volatile uint32_t s_wr, s_rd;
static volatile uint32_t s_underruns;
static volatile bool     s_active;

/* ---- ISR resampler state (48 kHz -> 12 kHz, 4x linear interp) ---- */
static float   s_cur, s_nxt;
static uint8_t s_sub;              /* 0..3 quarter position within current 12k sample */
static bool    s_pair;             /* s_cur/s_nxt loaded */

/* ---- modulator ---- */
static uint8_t       s_txmem[TXMEM_BYTES];   /* modulator aligns internally */
static Sstv_TxOpts_t s_opts;

/* ---- streaming BMP source state (main-loop only) ---- */
#if defined(USE_USBDRIVE)
#include "ff.h"
#include "fatfs.h"                 /* USBH_Path */
#include "log_fs.h"                /* LogFs_IsMounted */
#include "log_usb.h"               /* UsbJob_Status */

static FIL      s_fil;
static bool     s_fil_open;
static uint32_t s_offbits;
static uint16_t s_bmp_rows;
static bool     s_top_down;
static uint32_t s_io_errs;

/* 2-row RGB565 cache (rows accessed in monotonic order) */
static uint16_t s_cache_y[2];
static uint16_t s_cache_px[2][SSTV_WIDTH];
static bool     s_cache_ok[2];
static uint8_t  s_cache_next;
static const uint16_t s_black_row[SSTV_WIDTH];   /* all zero = black / porch */

static DIR   s_dir;
#endif

bool Sstv_TxFeedActive(void)      { return s_active; }
uint32_t Sstv_TxFeedUnderruns(void){ return s_underruns; }

uint8_t Sstv_TxFeedProgressPct(void)
{
    uint32_t total = Sstv_TxFrameSamples();
    if (!total) { return 0u; }
    uint32_t pos = Sstv_TxPos();
    if (pos >= total) { return 100u; }
    return (uint8_t)((pos * 100u) / total);
}

static inline int16_t clamp16(float v)
{
    if (v > 32767.0f)  { return 32767; }
    if (v < -32767.0f) { return -32767; }
    return (int16_t)v;
}

static int16_t ring_pop(void)
{
    if (s_wr != s_rd) {
        int16_t v = s_ring[s_rd & RING_MASK];
        s_rd++;
        return v;
    }
    s_underruns++;
    return s_cur;                   /* hold last sample on underrun */
}

/* render until the ring is full or the frame ends */
static void feed_fill(void)
{
    uint32_t total = Sstv_TxFrameSamples();
    for (;;) {
        uint32_t pos   = Sstv_TxPos();
        uint32_t space = RING_N - (s_wr - s_rd);
        if (space < 64u || pos >= total) { return; }
        uint32_t rem = total - pos;
        int n = (int)(rem < 64u ? rem : 64u);
        float tmp[64];
        Sstv_TxGen(tmp, n);
        for (int i = 0; i < n; i++) {
            s_ring[s_wr & RING_MASK] = clamp16(tmp[i] * SSTV_TX_LEVEL);
            s_wr++;                /* published after the sample is stored */
        }
    }
}

/* fill the whole ring before the radio is keyed (it starts with margin), then arm */
static bool feed_arm(void)
{
    if (!RING_READY()) { return false; }
    s_wr = s_rd = 0u;
    s_sub = 0u;
    s_underruns = 0u;
    s_pair = false;
    s_active = false;
    feed_fill();
    s_cur = ring_pop();
    s_nxt = ring_pop();
    s_pair = true;
    s_active = true;
    return true;
}

void Sstv_TxFeedStop(void)
{
    Sstv_TxStop();
    s_active = false;
    s_pair = false;
    s_wr = s_rd = 0u;
#if defined(USE_USBDRIVE)
    if (s_fil_open) { f_close(&s_fil); s_fil_open = false; }
#endif
}

void Sstv_TxFeedPump(void)
{
    if (!s_active) { return; }
    uint32_t total = Sstv_TxFrameSamples();
    uint32_t pos   = Sstv_TxPos();
    if (pos >= total) {
        /* frame fully rendered; once the ring drains the ISR has played it all */
        if (s_wr == s_rd) { s_active = false; }
        return;
    }
    feed_fill();
}

int16_t Sstv_TxIsrSample48k(void)
{
    if (!s_active || !s_pair) { return 0; }
    float t = (float)s_sub * 0.25f;
    float v = s_cur + (s_nxt - s_cur) * t;
    if (++s_sub >= 4u) {
        s_sub = 0u;
        s_cur = s_nxt;
        s_nxt = ring_pop();
    }
    return clamp16(v);
}

/* ================================================================= USB BMP source */
#if defined(USE_USBDRIVE)

uint32_t Sstv_TxFeedIoErrs(void) { return s_io_errs; }

bool SstvTx_FsReady(void)
{
    return LogFs_IsMounted() && (UsbJob_Status() != UJ_RUNNING);
}

/* build "0:/<rel>" into buf; returns false if too long.
 * rel is "" (root), "DIR", or "DIR/SUB/NAME.BMP" - caller omits trailing slash. */
static bool mkpath(char* buf, unsigned cap, const char* rel)
{
    int n = snprintf(buf, cap, "%s%s", USBH_Path, rel);
    return (n > 0 && (unsigned)n < cap);
}

static bool ext_is_bmp(const char* name)
{
    /* 8.3 name; check a 3-char ".BMP"/".bmp" extension */
    unsigned len = (unsigned)strlen(name);
    if (len < 5u) { return false; }
    const char* e = name + len - 4u;
    if (e[0] != '.') { return false; }
    char c1 = e[1], c2 = e[2], c3 = e[3];
    return (c1=='B'||c1=='b') && (c2=='M'||c2=='m') && (c3=='P'||c3=='p');
}

int SstvTx_ListDir(const char* rel, int skip, SstvTx_DirEntry* out, int max)
{
    char path[40];
    if (!SstvTx_FsReady() || !out || max <= 0) { return -1; }
    if (!mkpath(path, sizeof(path), rel)) { return -1; }
    if (f_opendir(&s_dir, path) != FR_OK) { return -1; }
    int cnt = 0;
    FILINFO fi;
    while (cnt < max) {
        FRESULT fr = f_readdir(&s_dir, &fi);
        if (fr != FR_OK) { break; }
        if (fi.fname[0] == '\0') { break; }              /* end of directory */
        if (fi.fname[0] == '.' && (fi.fname[1] == '\0' ||
            (fi.fname[1] == '.' && fi.fname[2] == '\0'))) { continue; }  /* . .. */
        if (fi.fattrib & (AM_HID | AM_SYS)) { continue; }   /* "System Volume Information" and the like */
        if ((fi.fattrib & AM_DIR) == 0 && !ext_is_bmp(fi.fname)) { continue; }
        if (skip > 0) { skip--; continue; }
        strncpy(out[cnt].name, fi.fname, sizeof(out[cnt].name) - 1u);
        out[cnt].name[sizeof(out[cnt].name) - 1u] = '\0';
        out[cnt].is_dir = (uint8_t)((fi.fattrib & AM_DIR) ? 1u : 0u);
        cnt++;
    }
    f_closedir(&s_dir);
    return cnt;
}

/* validate a 54-byte BMP header: 320-wide, 24-bit, uncompressed, non-zero height */
static bool bmp_parse_hdr(const uint8_t* hdr, uint32_t* offbits,
                          uint16_t* rows, bool* top_down)
{
    uint32_t ob = (uint32_t)hdr[10] | ((uint32_t)hdr[11] << 8) |
                  ((uint32_t)hdr[12] << 16) | ((uint32_t)hdr[13] << 24);
    uint32_t dib_sz  = (uint32_t)hdr[14] | ((uint32_t)hdr[15] << 8) |
                       ((uint32_t)hdr[16] << 16) | ((uint32_t)hdr[17] << 24);
    int32_t  width   = (int32_t)((uint32_t)hdr[18] | ((uint32_t)hdr[19] << 8) |
                           ((uint32_t)hdr[20] << 16) | ((uint32_t)hdr[21] << 24));
    int32_t  height  = (int32_t)((uint32_t)hdr[22] | ((uint32_t)hdr[23] << 8) |
                           ((uint32_t)hdr[24] << 16) | ((uint32_t)hdr[25] << 24));
    uint16_t bits    = (uint16_t)((uint32_t)hdr[28] | ((uint32_t)hdr[29] << 8));
    uint32_t compr   = (uint32_t)hdr[30] | ((uint32_t)hdr[31] << 8) |
                       ((uint32_t)hdr[32] << 16) | ((uint32_t)hdr[33] << 24);
    bool ok = (hdr[0] == 'B' && hdr[1] == 'M') && (dib_sz >= 40u) &&
              (width == (int32_t)SSTV_WIDTH) && (bits == 24) &&
              (compr == 0u) && (height != 0);
    if (ok) {
        *offbits = ob;
        *rows    = (uint16_t)(height < 0 ? -height : height);
        *top_down = (height < 0);
    }
    return ok;
}

bool SstvTx_BmpInfo(const char* rel, uint16_t* w, uint16_t* rows)
{
    char path[40];
    if (s_fil_open || !SstvTx_FsReady() || !mkpath(path, sizeof(path), rel)) { return false; }   /* s_fil is being streamed */
    if (f_open(&s_fil, path, FA_READ) != FR_OK) { return false; }
    uint8_t hdr[54];
    UINT br = 0;
    bool ok = (f_read(&s_fil, hdr, sizeof(hdr), &br) == FR_OK && br == sizeof(hdr));
    uint32_t offbits; uint16_t r; bool td;
    if (ok) { ok = bmp_parse_hdr(hdr, &offbits, &r, &td); }
    if (ok && w)    { *w = (uint16_t)SSTV_WIDTH; }
    if (ok && rows) { *rows = r; }
    f_close(&s_fil);
    return ok;
}

/* modulator row provider (called from the pump / main loop only): 2-row cache,
 * monotonic access; returns a black row past the image end or on read error. */
static const uint16_t* feed_row(void* ctx, uint16_t y)
{
    (void)ctx;
    int i;
    for (i = 0; i < 2; i++) {
        if (s_cache_ok[i] && s_cache_y[i] == y) { return s_cache_px[i]; }
    }
    if (y >= s_bmp_rows) { return s_black_row; }
    uint32_t frow = s_top_down ? (uint32_t)y
                               : (uint32_t)(s_bmp_rows - 1u - y);
    uint8_t line[BMP_LINE_BYTES];
    UINT br = 0;
    if (f_lseek(&s_fil, s_offbits + frow * BMP_LINE_BYTES) != FR_OK ||
        f_read(&s_fil, line, sizeof(line), &br) != FR_OK || br != sizeof(line)) {
        /* remember the row as black: retrying for each of its pixels would stall the main loop */
        s_io_errs++;
        i = s_cache_next;
        s_cache_next ^= 1u;
        memset(s_cache_px[i], 0, sizeof(s_cache_px[i]));
        s_cache_y[i] = y;
        s_cache_ok[i] = true;
        return s_cache_px[i];
    }
    i = s_cache_next;
    s_cache_next ^= 1u;
    uint16_t* dst = s_cache_px[i];
    for (uint32_t x = 0; x < SSTV_WIDTH; x++) {
        uint8_t b = line[x*3u + 0u];
        uint8_t g = line[x*3u + 1u];
        uint8_t r = line[x*3u + 2u];
        dst[x] = (uint16_t)((((uint32_t)r >> 3) << 11) |
                            (((uint32_t)g >> 2) << 5) |
                            ((uint32_t)b >> 3));
    }
    s_cache_y[i] = y;
    s_cache_ok[i] = true;
    return dst;
}

bool Sstv_TxFeedStartStream(int mode, const char* rel_bmp, uint16_t rows)
{
    char path[40];
    if (!SstvTx_FsReady() || !rel_bmp || !mkpath(path, sizeof(path), rel_bmp)) {
        return false;
    }
    if (s_fil_open) { f_close(&s_fil); s_fil_open = false; }   /* re-send safety */
    if (f_open(&s_fil, path, FA_READ) != FR_OK) { return false; }
    s_fil_open = true;

    uint8_t hdr[54];
    UINT br = 0;
    if (f_read(&s_fil, hdr, sizeof(hdr), &br) != FR_OK || br != sizeof(hdr) ||
        !bmp_parse_hdr(hdr, &s_offbits, &s_bmp_rows, &s_top_down)) {
        f_close(&s_fil); s_fil_open = false;
        return false;
    }

    s_cache_ok[0] = s_cache_ok[1] = false;
    s_cache_next = 0u;
    s_io_errs = 0u;

    memset(&s_opts, 0, sizeof(s_opts));
    s_opts.vis          = true;     /* emit VIS so a RX auto-detects the mode */
    s_opts.amp          = 1.0f;
    s_opts.first_anchor = -1.0f;    /* auto: RX-aligned anchor after VIS */
    s_opts.vis_bit_off  = 0.0f;     /* out of range -> modulator falls back to 350 */
    s_opts.id           = UiV2_GetCallsign();   /* like MMSSTV: the callsign as tones after the picture */
    if (!Sstv_TxStartProv(s_txmem, (uint32_t)sizeof(s_txmem), mode,
                          feed_row, NULL, rows, &s_opts)) {
        f_close(&s_fil); s_fil_open = false;
        return false;
    }
    if (!feed_arm()) {
        f_close(&s_fil); s_fil_open = false;
        return false;
    }
    return true;
}

#else  /* !USE_USBDRIVE (host / no-USB builds): inert stubs */
uint32_t Sstv_TxFeedIoErrs(void) { return 0u; }
bool SstvTx_FsReady(void) { return false; }
int  SstvTx_ListDir(const char* rel, int skip, SstvTx_DirEntry* out, int max) { (void)rel;(void)skip;(void)out;(void)max; return -1; }
bool SstvTx_BmpInfo(const char* rel, uint16_t* w, uint16_t* rows) { (void)rel;(void)w;(void)rows; return false; }
bool Sstv_TxFeedStartStream(int mode, const char* rel_bmp, uint16_t rows) { (void)mode;(void)rel_bmp;(void)rows; return false; }
#endif
