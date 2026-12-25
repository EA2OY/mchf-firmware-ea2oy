/* EA2OY fork - voice recording as TX audio. GPLv3. See voice_tx.h.
 *
 * The main loop reads the file and leaves 12 kHz samples in a ring; the TX interrupt interpolates them to
 * 48 kHz in place of the microphone, before the TX filter and the compressor. The ring lives in the 40 kB
 * block of the full-screen modes and is used only while nobody owns it: if one of them starts, playing ends
 * without touching the block again.
 *
 * The radio goes back to RX at the end of the file, on any read error, if the stick does not deliver in
 * time, if the mode changes, and after VOICE_MAX_S in any case. With the PTT pressed the microphone takes over. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "radio_management.h"
#include "audio_driver.h"
#include "voice_tx.h"
#include "voice_wav.h"
#include "overlay.h"
#include "log_fs.h"
#include "log_usb.h"
#include "ui_v2_radio.h"
#include <stdio.h>
#include <string.h>

#define RING_N     8192u            /* 0.68 s */
#define RING_MASK  (RING_N - 1u)
#define CHUNK      512u
#define STALL_MS   300u

typedef struct {
    int16_t     ring[RING_N];
    vw_resamp_t rs;
    uint8_t     buf[CHUNK];
} vt_mem_t;
_Static_assert(sizeof(vt_mem_t) <= 40960u, "the voice ring does not fit in the shared block");

static vt_mem_t* volatile s_m;
static volatile uint32_t s_wr, s_rd;
static volatile bool     s_active;
static float             s_cur, s_nxt;
static uint8_t           s_sub;
static bool              s_eof;
static bool              s_seen_tx;
static uint32_t          s_left, s_total, s_start_ms, s_empty_ms;
static uint16_t          s_channels;
static uint8_t           s_mode;
static voice_err_t       s_err;

bool VoiceTx_Active(void) { return s_active; }

voice_err_t VoiceTx_LastError(void) { const voice_err_t e = s_err; s_err = VT_OK; return e; }

uint8_t VoiceTx_Percent(void) { return (s_active && s_total) ? (uint8_t)(100u - (uint32_t)((uint64_t)s_left * 100u / s_total)) : 0u; }

const char* VoiceTx_ErrText(voice_err_t e)
{
    switch (e) {
    case VT_NO_USB:  return "SIN USB";
    case VT_NO_FILE: return "FALTA VOZ1-3.WAV";
    case VT_FORMAT:  return "WAV: PCM 16 BITS";
    case VT_MODE:    return "SOLO EN FONIA";
    case VT_BUSY:    return "OCUPADO";
    case VT_NO_TX:   return "TX NO PERMITIDA";
    case VT_CUT:     return "VOZ CORTADA";
    default:         return "";
    }
}

#if defined(USE_USBDRIVE)
#include "ff.h"
#include "fatfs.h"
static FIL  s_fil;
static bool s_open;

static void file_close(void) { if (s_open) { (void)f_close(&s_fil); s_open = false; } }

static void end(bool to_rx, voice_err_t why)
{
    s_active = false;
    __DSB();
    s_m = NULL;
    file_close();
    if (why != VT_OK) { s_err = why; }
    if (to_rx) { RadioManagement_Request_TxOff(); }
}

static bool voice_mode(void) { return ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB || ts.dmod_mode == DEMOD_AM || ts.dmod_mode == DEMOD_FM; }

/* reads at most max_chunks blocks. False on a read error */
static bool fill(int max_chunks)
{
    vt_mem_t* m = s_m;
    const uint32_t frame = 2u * s_channels;
    while (max_chunks-- > 0 && !s_eof) {
        const uint32_t space = RING_N - (s_wr - s_rd);
        if (space < CHUNK) { break; }                 /* at 8 kHz mono a block gives 384 samples */
        if (s_left < frame) {                         /* the tail that is still inside the filter */
            for (int i = 0; i < 64; i++) {
                int16_t o[2];
                const int k = VoiceWav_Push(&m->rs, 0.0f, o);
                for (int j = 0; j < k; j++) { m->ring[s_wr & RING_MASK] = o[j]; s_wr++; }
            }
            s_eof = true;
            break;
        }
        const uint32_t want = (s_left < CHUNK ? s_left : CHUNK) / frame * frame;
        UINT br = 0;
        if (f_read(&s_fil, m->buf, want, &br) != FR_OK) { return false; }
        const uint32_t got = br / frame * frame;
        for (uint32_t i = 0; i < got; i += frame) {
            int32_t v = (int16_t)(m->buf[i] | (m->buf[i + 1u] << 8));
            if (s_channels == 2u) { v = (v + (int16_t)(m->buf[i + 2u] | (m->buf[i + 3u] << 8))) / 2; }
            int16_t o[2];
            const int k = VoiceWav_Push(&m->rs, (float)v, o);
            for (int j = 0; j < k; j++) { m->ring[s_wr & RING_MASK] = o[j]; __DMB(); s_wr++; }
        }
        s_left -= got;
        if (got < want) { s_left = 0u; }              /* file shorter than its header says */
    }
    return true;
}

voice_err_t VoiceTx_Play(int n)
{
    if (s_active) { end(true, VT_OK); return VT_OK; }
    s_err = VT_OK;
    if (n < 1 || n > 3 || ts.txrx_mode != TRX_MODE_RX || ts.tune || Board_PttDahLinePressed() || Overlay_Owner() != OVL_NONE) { return VT_BUSY; }
    if (!voice_mode() || ts.tx_audio_source == TX_AUDIO_DIGIQ) { return VT_MODE; }
    if (!UiV2Radio_IsTxAllowed(RadioManagement_GetTXDialFrequency())) { return VT_NO_TX; }
    if (!LogFs_IsMounted()) { return VT_NO_USB; }
    if (UsbJob_Status() == UJ_RUNNING) { return VT_BUSY; }

    char path[24];
    snprintf(path, sizeof(path), "%sVOZ%d.WAV", USBH_Path, n);
    file_close();
    if (f_open(&s_fil, path, FA_READ) != FR_OK) { return VT_NO_FILE; }
    s_open = true;

    uint32_t bytes = 0u;
    vt_mem_t* m = (vt_mem_t*)Overlay_GetFtxSram(&bytes);
    vw_info_t w;
    uint32_t off = 0u, next = 0u;
    vw_res_t r = VW_MORE;
    for (int i = 0; i < 8 && r == VW_MORE; i++) {
        UINT br = 0;
        if (f_lseek(&s_fil, off) != FR_OK || f_read(&s_fil, m->buf, CHUNK, &br) != FR_OK || br < 8u) { r = VW_BAD; break; }
        r = VoiceWav_Parse(m->buf, br, off, i == 0, &w, &next);
        off = next;
    }
    if (r != VW_OK || f_lseek(&s_fil, w.data_off) != FR_OK) { file_close(); return VT_FORMAT; }

    VoiceWav_ResampInit(&m->rs, w.rate);
    s_channels = w.channels;
    s_left = w.data_len;
    const uint32_t cap = w.rate * w.channels * 2u * VOICE_MAX_S;
    if (s_left > cap) { s_left = cap; }
    s_total = s_left;
    s_wr = s_rd = 0u;
    s_sub = 0u;
    s_cur = s_nxt = 0.0f;
    s_eof = false;
    s_m = m;
    if (!fill(1000)) { s_m = NULL; file_close(); return VT_FORMAT; }     /* fills the ring: it ends by itself */
    s_seen_tx = false;
    s_mode = ts.dmod_mode;
    s_start_ms = s_empty_ms = HAL_GetTick();
    __DSB();
    s_active = true;
    RadioManagement_Request_TxOn();
    return VT_OK;
}

void VoiceTx_Stop(void) { if (s_active) { end(true, VT_OK); } }

void VoiceTx_Pump(void)
{
    if (!s_active) { return; }
    const uint32_t now = HAL_GetTick();
    const bool tx = ts.txrx_mode == TRX_MODE_TX;
    if (Overlay_Owner() != OVL_NONE || ts.dmod_mode != s_mode) { end(true, VT_CUT); return; }
    if (Board_PttDahLinePressed()) { end(false, VT_OK); return; }        /* the operator speaks: releasing the PTT ends TX */
    if (tx) { s_seen_tx = true; }
    else if (s_seen_tx || (uint32_t)(now - s_start_ms) > 1000u) { end(true, VT_CUT); return; }
    if (!fill(4)) { end(true, VT_CUT); return; }
    if (s_wr != s_rd || !tx) { s_empty_ms = now; }
    else if (s_eof) { end(true, VT_OK); return; }
    else if ((uint32_t)(now - s_empty_ms) > STALL_MS) { end(true, VT_CUT); return; }
    if ((uint32_t)(now - s_start_ms) > (VOICE_MAX_S + 5u) * 1000u) { end(true, VT_CUT); }
}

bool VoiceTx_Isr(float* a, int n)
{
    const vt_mem_t* m = s_m;
    if (!s_active || !m) { return false; }
    for (int i = 0; i < n; i++) {
        a[i] = s_cur + (s_nxt - s_cur) * (float)s_sub * 0.25f;
        if (++s_sub >= 4u) {
            s_sub = 0u;
            s_cur = s_nxt;
            if (s_wr != s_rd) { s_nxt = (float)m->ring[s_rd & RING_MASK]; s_rd++; }
            else              { s_nxt = 0.0f; }
        }
    }
    return true;
}
#else
voice_err_t VoiceTx_Play(int n) { (void)n; return VT_NO_USB; }
void VoiceTx_Stop(void) {}
void VoiceTx_Pump(void) {}
bool VoiceTx_Isr(float* a, int n) { (void)a; (void)n; return false; }
#endif
