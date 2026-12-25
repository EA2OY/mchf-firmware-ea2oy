/* EA2OY fork - records the voice messages with the microphone of the radio. GPLv3. See voice_rec.h.
 *
 * The radio stays in RX: only the input of the codec moves from the receiver to the microphone, and the
 * receiver gets silence meanwhile. The interrupt applies the microphone gain (as TxProcessor_AudioBufferFill
 * does on air: a recording skips that step when it is transmitted), brings 48 kHz down to 12 kHz and leaves
 * the samples in a ring in the shared 40 kB block; the main loop writes them to VOZTMP.WAV, which takes the
 * place of VOZn.WAV once it is complete.
 *
 * The transmitter is locked while recording (RadioManagement_HandlePttOnOff): out of habit, the PTT gets
 * pressed. If the radio goes to TX by any other way, the codec is left as the TX code has set it. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "radio_management.h"
#include "audio_driver.h"
#include "codec.h"
#include "voice_rec.h"
#include "voice_wav.h"
#include "overlay.h"
#include "log_fs.h"
#include "log_usb.h"
#include <stdio.h>
#include <string.h>

#define RING_N     16384u           /* 1.37 s for the stick to come back from a slow write */
#define RING_MASK  (RING_N - 1u)
#define CHUNK      256u             /* samples per write: one sector */
#define SKIP_IN    14400u           /* 0.3 s at 48 kHz: the microphone supply settles, and the click of the key */
#define DROP_END   1800u            /* the last 0.15 s are the key that ends the recording */
#define MIN_N      (VW_RATE / 2u)
#define TMP_NAME   "VOZTMP.WAV"

typedef struct {
    int16_t     ring[RING_N];
    vw_resamp_t rs;
    int16_t     out[CHUNK];
} vr_mem_t;
_Static_assert(sizeof(vr_mem_t) <= 40960u, "the recording ring does not fit in the shared block");

static vr_mem_t* volatile s_m;
static volatile bool     s_active, s_over;
static volatile uint32_t s_wr, s_rd;
static volatile float    s_gain, s_peak;
static uint32_t          s_skip;
static uint32_t          s_written;             /* samples in the file */
static uint8_t           s_n, s_mode;
static voice_err_t       s_err;

bool        VoiceRec_Active(void)    { return s_active; }
uint32_t    VoiceRec_Ms(void)        { return s_active ? (uint32_t)((uint64_t)s_wr * 1000u / VW_RATE) : 0u; }
voice_err_t VoiceRec_LastError(void) { const voice_err_t e = s_err; s_err = VT_OK; return e; }

uint8_t VoiceRec_Level(bool* clipped)
{
    const float p = s_peak;
    s_peak = 0.0f;
    *clipped = p >= 32767.0f;
    return p >= 32767.0f ? 100u : (uint8_t)(p * (100.0f / 32767.0f));
}

/* the gain that TxProcessor_AudioBufferFill would use on air with this setting (see Codec_SwitchMicTxRxMode) */
static float mic_gain(void)
{
    const int g = ts.tx_gain[TX_AUDIO_MIC];
    return (float)(g > 50 ? (g - 35) / 3 : g) / (float)MIC_GAIN_RESCALE + (ts.tx_mic_boost > 0 ? 25.1f : 0.0f);
}

void VoiceRec_GainChanged(void)
{
    if (s_active) { Codec_MicInRx(true); s_gain = mic_gain(); }
}

static void end(voice_err_t why)
{
    s_active = false;
    __DSB();
    s_m = NULL;
    if (ts.txrx_mode == TRX_MODE_RX) {
        RadioManagement_MuteTemporarilyRxAudio();
        Codec_MicInRx(false);
    }
    (void)LogFs_Close();
    if (why != VT_OK) { LogFs_Remove(TMP_NAME); s_err = why; }
}

voice_err_t VoiceRec_Start(int n)
{
    if (s_active || VoiceTx_Busy() || n < 1 || n > VOICE_FILES || ts.txrx_mode != TRX_MODE_RX || ts.tune ||
        Board_PttDahLinePressed() || ts.ptt_req || Overlay_Owner() != OVL_NONE || UsbJob_Status() == UJ_RUNNING) { return VT_BUSY; }
    if (ts.tx_audio_source != TX_AUDIO_MIC) { return VT_SOURCE; }
    if (!LogFs_IsMounted()) { return VT_NO_USB; }

    uint32_t bytes = 0u;
    vr_mem_t* m = (vr_mem_t*)Overlay_GetFtxSram(&bytes);
    uint8_t h[VW_HEADER];
    VoiceWav_Header(h, 0u);
    if (!LogFs_OpenWrite(TMP_NAME)) { return VT_WRITE; }
    if (LogFs_Write(h, VW_HEADER) != (int)VW_HEADER) { (void)LogFs_Close(); LogFs_Remove(TMP_NAME); return VT_WRITE; }

    VoiceWav_ResampInit(&m->rs, IQ_SAMPLE_RATE);
    s_wr = s_rd = s_written = 0u;
    s_skip = SKIP_IN;
    s_over = false;
    s_peak = 0.0f;
    s_err = VT_OK;
    s_n = (uint8_t)n;
    s_mode = ts.dmod_mode;
    s_gain = mic_gain();
    RadioManagement_MuteTemporarilyRxAudio();
    Codec_MicInRx(true);
    s_m = m;
    __DSB();
    s_active = true;
    return VT_OK;
}

/* writes whole blocks, or everything up to "end_wr" if last. False if the stick refuses */
static bool drain(uint32_t end_wr, bool last)
{
    vr_mem_t* m = s_m;
    for (int k = 0; (last || k < 4) && s_rd != end_wr; k++) {
        const uint32_t have = end_wr - s_rd, c = have < CHUNK ? have : CHUNK;
        if (c < CHUNK && !last) { break; }
        for (uint32_t i = 0; i < c; i++) { m->out[i] = m->ring[(s_rd + i) & RING_MASK]; }
        if (LogFs_Write(m->out, (uint16_t)(c * 2u)) != (int)(c * 2u)) { return false; }
        s_rd += c;
        s_written += c;
    }
    return true;
}

void VoiceRec_Stop(bool keep)
{
    if (!s_active) { return; }
    if (!keep) { end(VT_CUT); s_err = VT_OK; return; }
    const uint32_t wr = s_wr, end_wr = wr > DROP_END ? wr - DROP_END : 0u;
    if (end_wr < MIN_N) { end(VT_SHORT); return; }
    uint8_t h[VW_HEADER];
    bool ok = !s_over && drain(end_wr, true);
    VoiceWav_Header(h, s_written * 2u);
    ok = ok && !s_over && LogFs_Seek(0u) && LogFs_Write(h, VW_HEADER) == (int)VW_HEADER && LogFs_Close();
    if (!ok) { end(VT_WRITE); return; }
    char name[12];
    snprintf(name, sizeof(name), "VOZ%u.WAV", (unsigned)s_n);
    ok = LogFs_Replace(TMP_NAME, name);
    end(VT_OK);
    if (!ok) { s_err = VT_WRITE; }               /* VOZTMP.WAV stays in the stick with the recording */
}

void VoiceRec_Pump(void)
{
    if (!s_active) { return; }
    if (ts.txrx_mode != TRX_MODE_RX || ts.tune || Overlay_Owner() != OVL_NONE || ts.dmod_mode != s_mode || !LogFs_IsMounted()) { end(VT_CUT); return; }
    if (s_over) { end(VT_WRITE); return; }
    if (s_wr >= VOICE_MAX_S * VW_RATE) { VoiceRec_Stop(true); return; }
    /* keeps back what the end of the recording drops */
    if (s_wr - s_rd > DROP_END && !drain(s_wr - DROP_END, false)) { end(VT_WRITE); }
}

void VoiceRec_Isr(const float* mic, int n)
{
    vr_mem_t* m = s_m;
    if (!s_active || !m || s_over) { return; }
    if (s_skip) { s_skip = s_skip > (uint32_t)n ? s_skip - (uint32_t)n : 0u; return; }
    const float g = s_gain;
    float pk = s_peak;
    for (int i = 0; i < n; i++) {
        const float v = mic[i] * g, av = v < 0.0f ? -v : v;
        if (av > pk) { pk = av; }
        int16_t o[2];
        const int k = VoiceWav_Push(&m->rs, v, o);
        for (int j = 0; j < k; j++) {
            if (s_wr - s_rd >= RING_N) { s_over = true; s_peak = pk; return; }
            m->ring[s_wr & RING_MASK] = o[j];
            s_wr++;
        }
    }
    s_peak = pk;
}
