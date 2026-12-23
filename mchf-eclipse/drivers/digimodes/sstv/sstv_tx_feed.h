/* EA2OY fork - SSTV TX audio feed + USB BMP image source. GPLv3.
 *
 * Feeds the PC-verified sstv_tx modulator (12 kHz float) into the radio's 48 kHz
 * TX digital path (TxProcessor_Digi48k) via a small sample ring + 4x linear
 * resampler, and streams a 320-wide 24-bit BMP from the USB pendrive row by row
 * (FatFs, 8.3 names) into the modulator's row-provider callback.
 *
 * WHY STREAMING: a full image (320 x 256/496 RGB565 = 160..310 kB) does not fit
 * the F407 (192 kB total RAM), and Sstv_TxStart requires rows >= mode lines.
 * So the BMP is read one row at a time during transmission (2-row cache,
 * ~2.6 kB) instead of loading it into RAM. Non-320-wide / non-24-bit /
 * compressed BMPs are rejected (SstvTx_BmpInfo / StartStream). Taller images
 * are cropped to the mode height, shorter ones padded black.
 *
 * TX SAFETY: nothing here keys the radio. The caller (sstv_tx_screen) must do an
 * explicit Send and gate it on UiV2Radio_IsTxAllowed()/BandPlan_IsTxAllowed().
 * Sstv_TxIsrSample48k() returns 0 (silence) whenever the feed is not armed, so
 * wiring it into the DigitalMode_SSTV TX case is inert during SSTV RX.
 *
 * Real-time note (PC-only env): the pump/ISR rate match and the per-row FatFs
 * read latency must be confirmed on the real F407 during an on-air test; the
 * ring is sized to give ~170 ms of margin against main-loop jitter (a 960-byte
 * USB row read is typically < 5 ms). Row reads run in the MAIN LOOP (pump),
 * never in the ISR; no FatFs call happens in interrupt context. */
#ifndef SSTV_TX_FEED_H
#define SSTV_TX_FEED_H
#include <stdint.h>
#include <stdbool.h>

/* ---- TX audio feed (12 kHz modulator -> ring -> 48 kHz ISR) ---- */
bool     Sstv_TxFeedActive(void);                 /* true while a frame is rendering */
uint8_t  Sstv_TxFeedProgressPct(void);            /* 0..100 */
uint32_t Sstv_TxFeedUnderruns(void);              /* ISR ring underrun count (diag) */
uint32_t Sstv_TxFeedIoErrs(void);                 /* BMP row read errors (diag) */
/* Stream rel_bmp (FatFs 8.3 path, "" = pendrive root) as `mode` (Sstv_Mode_t,
 * TX-capable: Martin/Scottie/PD), `rows` = Sstv_ModeHeight(mode). Opens the
 * file, validates the header (320-wide 24-bit uncompressed BMP) and arms the
 * feed. Does NOT key the radio. Returns false on any error (file/header/mem). */
bool     Sstv_TxFeedStartStream(int mode, const char* rel_bmp, uint16_t rows);
void     Sstv_TxFeedStop(void);                   /* stop modulator + drain ring + close file */
void     Sstv_TxFeedPump(void);                   /* MAIN LOOP: generate 12k -> ring */
int16_t  Sstv_TxIsrSample48k(void);               /* ISR: one 48 kHz sample */

/* ---- USB BMP image source (FatFs, 8.3 names) ---- */
typedef struct {
    char    name[13];                             /* 8.3 name (NUL-terminated) */
    uint8_t is_dir;
} SstvTx_DirEntry;

bool SstvTx_FsReady(void);                        /* pendrive mounted + no USB job */
int  SstvTx_ListDir(const char* rel, int skip, SstvTx_DirEntry* out, int max);
                                                 /* "" = root; skips the first `skip` entries; count, -1 err */
bool SstvTx_BmpInfo(const char* rel, uint16_t* w, uint16_t* rows);
                                                 /* parse+validate header only */

#endif
