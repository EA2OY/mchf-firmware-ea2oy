/* EA2OY fork - voice recordings as TX audio or in the loudspeaker. GPLv3. See voice_tx.h.
 *
 * The main loop reads the file and leaves 12 kHz samples in a ring; the audio interrupt interpolates them to
 * 48 kHz: on air in place of the microphone, before the TX filter and the compressor. The ring lives in the
 * 40 kB block of the full-screen modes and is used only while nobody owns it: if one of them starts, playing
 * ends without touching the block again.
 *
 * The radio goes back to RX at the end of the file, on any read error, if the stick does not deliver in
 * time, if the mode changes, and after VOICE_MAX_S in any case. With the PTT pressed the microphone takes over.
 *
 * A repeated message goes through every check of a first one each time. The repetition ends with any key
 * (UiV2_OnKey), the PTT or the paddle, a change of frequency or mode, any error, and after VOICE_REPEAT_S. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "radio_management.h"
#include "audio_driver.h"
#include "voice_tx.h"
#include "voice_rec.h"
#include "voice_wav.h"
#include "contest.h"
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
#define QUIET_MS   1000u            /* FM with squelch: the channel must be free this long before repeating */

typedef struct {
    int16_t     ring[RING_N];
    vw_resamp_t rs;
    uint8_t     buf[CHUNK];
} vt_mem_t;
_Static_assert(sizeof(vt_mem_t) <= 40960u, "the voice ring does not fit in the shared block");

static vt_mem_t* volatile s_m;
static volatile uint32_t s_wr, s_rd;
static volatile bool     s_active;
static volatile bool     s_local;               /* loudspeaker, not on air */
static float             s_cur, s_nxt, s_gain;
static uint8_t           s_sub;
static bool              s_open, s_eof, s_seen_tx;
static uint32_t          s_left, s_total, s_start_ms, s_empty_ms;
static uint16_t          s_channels;
static uint8_t           s_mode;
static voice_err_t       s_err;

static struct {
    uint8_t  n;                                 /* file being repeated, 0 = none */
    bool     in_rx;                             /* the pause is running */
    uint8_t  mode;
    uint32_t freq, since_ms, wait_ms, pause_from;
} R;

bool VoiceTx_Active(void)    { return s_active && !s_local; }
bool VoiceTx_Listening(void) { return s_active && s_local; }
bool VoiceTx_Repeating(void) { return R.n != 0u; }
bool VoiceTx_Busy(void)      { return s_active || R.n != 0u; }

voice_err_t VoiceTx_LastError(void) { const voice_err_t e = s_err; s_err = VT_OK; return e; }

uint8_t VoiceTx_Percent(void) { return (s_active && s_total) ? (uint8_t)(100u - (uint32_t)((uint64_t)s_left * 100u / s_total)) : 0u; }

uint32_t VoiceTx_PauseMs(void)
{
    if (!R.n || s_active || !R.in_rx) { return 0u; }
    const uint32_t gone = HAL_GetTick() - R.pause_from;
    return gone < R.wait_ms ? R.wait_ms - gone : 1u;
}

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
    case VT_SHORT:   return "DEMASIADO CORTA";
    case VT_WRITE:   return "USB LLENO O LENTO";
    case VT_SOURCE:  return "PON ENTRADA MIC";
    default:         return "";
    }
}

static void file_close(void) { if (s_open) { (void)LogFs_Close(); s_open = false; } }

static void end(bool to_rx, voice_err_t why)
{
    s_active = false;
    __DSB();
    s_m = NULL;
    file_close();
    if (why != VT_OK) { s_err = why; }
    if (why != VT_OK || !to_rx) { R.n = 0u; }      /* an error or the PTT also ends the repetition */
    R.in_rx = false;
    if (s_local) { s_local = false; return; }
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
        const int br = LogFs_Read(m->buf, (uint16_t)want);
        if (br < 0) { return false; }
        const uint32_t got = (uint32_t)br / frame * frame;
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

/* opens VOZn.WAV and leaves the file at its first sample */
static voice_err_t open_wav(int n, uint8_t* buf, vw_info_t* w)
{
    char name[12];
    snprintf(name, sizeof(name), "VOZ%d.WAV", n);
    file_close();
    if (!LogFs_OpenRead(name)) { return VT_NO_FILE; }
    s_open = true;
    uint32_t off = 0u, next = 0u;
    vw_res_t r = VW_MORE;
    for (int i = 0; i < 8 && r == VW_MORE; i++) {
        const int br = LogFs_Seek(off) ? LogFs_Read(buf, CHUNK) : -1;
        if (br < 8) { r = VW_BAD; break; }
        r = VoiceWav_Parse(buf, (uint32_t)br, off, i == 0, w, &next);
        off = next;
    }
    if (r != VW_OK || !LogFs_Seek(w->data_off)) { file_close(); return VT_FORMAT; }
    return VT_OK;
}

/* the shared block and the only open file are free */
static bool is_free(void)
{
    return !s_active && !VoiceRec_Active() && ts.txrx_mode == TRX_MODE_RX && !ts.tune && Overlay_Owner() == OVL_NONE && UsbJob_Status() != UJ_RUNNING;
}

int VoiceTx_Seconds(int n)
{
    if (!LogFs_IsMounted() || !is_free()) { return -1; }
    uint32_t bytes = 0u;
    vw_info_t w;
    const voice_err_t e = open_wav(n, ((vt_mem_t*)Overlay_GetFtxSram(&bytes))->buf, &w);
    file_close();
    if (e != VT_OK) { return e == VT_NO_FILE ? -1 : 0; }
    const uint32_t s = (w.data_len / (2u * w.channels) + w.rate / 2u) / w.rate;
    return s < 1u ? 1 : s > VOICE_MAX_S ? (int)VOICE_MAX_S : (int)s;
}

static voice_err_t start(int n, bool local)
{
    if (n < 1 || n > VOICE_FILES || !is_free() || Board_PttDahLinePressed() || ts.ptt_req) { return VT_BUSY; }
    if (!local) {
        if (!voice_mode() || ts.tx_audio_source == TX_AUDIO_DIGIQ) { return VT_MODE; }
        if (!UiV2Radio_IsTxAllowed(RadioManagement_GetTXDialFrequency())) { return VT_NO_TX; }
    }
    if (!LogFs_IsMounted()) { return VT_NO_USB; }

    uint32_t bytes = 0u;
    vt_mem_t* m = (vt_mem_t*)Overlay_GetFtxSram(&bytes);
    vw_info_t w;
    const voice_err_t e = open_wav(n, m->buf, &w);
    if (e != VT_OK) { return e; }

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
    s_local = local;
    s_gain = local ? 1.0f : (float)Contest_Get()->voice_level * 0.01f;
    s_mode = ts.dmod_mode;
    s_start_ms = s_empty_ms = HAL_GetTick();
    __DSB();
    s_active = true;
    if (!local) { RadioManagement_Request_TxOn(); }
    return VT_OK;
}

void VoiceTx_Stop(void)
{
    R.n = 0u;
    if (s_active) { end(true, VT_OK); }
}

voice_err_t VoiceTx_Play(int n)
{
    if (VoiceTx_Busy()) { VoiceTx_Stop(); return VT_OK; }
    s_err = VT_OK;
    return start(n, false);
}

voice_err_t VoiceTx_Repeat(int n)
{
    const uint32_t f = df.tune_new;
    const uint8_t m = ts.dmod_mode;
    if (VoiceTx_Busy()) { VoiceTx_Stop(); return VT_OK; }
    s_err = VT_OK;
    const voice_err_t e = start(n, false);
    if (e == VT_OK) {
        R.freq = f;
        R.mode = m;
        R.in_rx = false;
        R.since_ms = HAL_GetTick();
        R.n = (uint8_t)n;
    }
    return e;
}

voice_err_t VoiceTx_Listen(int n)
{
    if (VoiceTx_Busy()) { VoiceTx_Stop(); return VT_OK; }
    s_err = VT_OK;
    return start(n, true);
}

/* between two transmissions of a repeated message */
static void pause_step(uint32_t now)
{
    if (Board_PttDahLinePressed() || ts.ptt_req || ts.tune || ts.dmod_mode != R.mode || Overlay_Owner() != OVL_NONE ||
        (uint32_t)(now - R.since_ms) >= VOICE_REPEAT_S * 1000u) { R.n = 0u; return; }
    if (ts.txrx_mode != TRX_MODE_RX) {
        /* still the end of our own message; once in RX, any other transmission is the operator's */
        if (R.in_rx || (uint32_t)(now - R.pause_from) > 1000u) { R.n = 0u; }
        return;
    }
    if (df.tune_new != R.freq) { R.n = 0u; return; }
    if (!R.in_rx) {
        R.in_rx = true;
        R.pause_from = now;
        R.wait_ms = Contest_Get()->voice_pause_s * 1000u;
    }
    if (ts.dmod_mode == DEMOD_FM && ts.fm_sql_threshold && !ads.fm_conf.squelched && VoiceTx_PauseMs() < QUIET_MS) {
        R.pause_from = now;                       /* somebody is talking */
        R.wait_ms = QUIET_MS;
    }
    if ((uint32_t)(now - R.pause_from) >= R.wait_ms) {
        const voice_err_t e = start(R.n, false);
        if (e != VT_OK) { R.n = 0u; s_err = e; }
    }
}

void VoiceTx_Pump(void)
{
    const uint32_t now = HAL_GetTick();
    if (!s_active) { if (R.n) { pause_step(now); } return; }
    const bool tx = ts.txrx_mode == TRX_MODE_TX;
    if (s_local) {
        if (tx || Overlay_Owner() != OVL_NONE) { end(false, VT_OK); return; }
        if (!fill(4)) { end(false, VT_CUT); return; }
        if (s_wr != s_rd) { s_empty_ms = now; }
        else if (s_eof || (uint32_t)(now - s_empty_ms) > STALL_MS) { end(false, s_eof ? VT_OK : VT_CUT); }
        return;
    }
    if (Overlay_Owner() != OVL_NONE || ts.dmod_mode != s_mode) { end(true, VT_CUT); return; }
    if (Board_PttDahLinePressed()) { end(false, VT_OK); return; }        /* the operator speaks: releasing the PTT ends TX */
    if (tx) { s_seen_tx = true; }
    else if (s_seen_tx || (uint32_t)(now - s_start_ms) > 1000u) { end(true, VT_CUT); return; }
    if (!fill(4)) { end(true, VT_CUT); return; }
    if (s_wr != s_rd || !tx) { s_empty_ms = now; }
    else if (s_eof) { end(true, VT_OK); R.pause_from = now; return; }
    else if ((uint32_t)(now - s_empty_ms) > STALL_MS) { end(true, VT_CUT); return; }
    if ((uint32_t)(now - s_start_ms) > (VOICE_MAX_S + 5u) * 1000u) { end(true, VT_CUT); }
}

static bool samples(float* a, int n)
{
    const vt_mem_t* m = s_m;
    if (!m) { return false; }
    for (int i = 0; i < n; i++) {
        a[i] = (s_cur + (s_nxt - s_cur) * (float)s_sub * 0.25f) * s_gain;
        if (++s_sub >= 4u) {
            s_sub = 0u;
            s_cur = s_nxt;
            if (s_wr != s_rd) { s_nxt = (float)m->ring[s_rd & RING_MASK]; s_rd++; }
            else              { s_nxt = 0.0f; }
        }
    }
    return true;
}

bool VoiceTx_Isr(float* a, int n)       { return s_active && !s_local && samples(a, n); }
bool VoiceTx_IsrListen(float* a, int n) { return s_active && s_local && samples(a, n); }
