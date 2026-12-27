/* EA2OY fork - UHSDR radio/DSP/spectrum bridge for UI v2. GPLv3. */
#include "uhsdr_board.h"
#include "rtty.h"
#include "psk.h"
#include "soft_tcxo.h"
#include "ui_driver.h"
#include "ui_spectrum.h"
#include "radio_management.h"
#include "audio_management.h"
#include "audio_driver.h"
#include "audio_filter.h"
#include "audio_agc.h"
#include "audio_nr.h"
#include "cw_gen.h"
#include "ui_configuration.h"
#include "ui_menu.h"
#include "ui_menu_internal.h"
#include "ui_v2_radio.h"   /* <stdbool.h> users go last: bool layout, see uhsdr_types.h */
#include "cb_band.h"   /* EA2OY CB band */
#include "elecraft_t1.h"
#include <stdio.h>
#include <string.h>

extern BandRegs vfo[VFO_MAX];
extern PowerMeter pwmt;
extern uint32_t SystemCoreClock;

static uint8_t  s_spec_bins[256];
static uint16_t s_crop_lo = 0u, s_crop_n = 1024u;   /* shown window of the scope data, 1/1024 units */
#define WF_MAX_ROWS 256u
static uint32_t s_wf_row_center[WF_MAX_ROWS];         /* data centre (Hz) of each waterfall row */
static uint32_t s_data_center_hz;                     /* data centre of the latest spectrum */
static uint32_t s_last_fft_center_hz;                 /* data centre when the last FFT frame was taken */

/* centre frequency of the full scope data (LO, or LO + translate in zoom modes), from the dial */
static uint32_t scope_data_center_hz(void)
{
    const float hzpp = sd.hz_per_pixel;
    const int   sw   = (sd.Slayout != NULL && sd.Slayout->scope.w > 0) ? (int)sd.Slayout->scope.w : 256;
    if (!(hzpp > 0.0f)) {
        return 0u;
    }
    float off_px = sd.rx_carrier_pos + 0.5f - (float)sw * 0.5f;
    int32_t c = (int32_t)RadioManagement_GetRXDialFrequency() - (int32_t)(off_px * hzpp);
    return c > 0 ? (uint32_t)c : 0u;
}
static uint16_t s_spec_len = 256u;
static uint32_t s_spec_seq = 1u;
static uint32_t s_wfall_seq = 1u;

static struct {
    uint8_t  valid;
    uint32_t freq_hz;
    uint8_t  dmod_mode;
    uint8_t  digital_mode;
    uint8_t  digi_lsb;
    uint16_t filter_path;
    uint8_t  dsp_mode;
    uint8_t  dsp_active;
} s_saved;

static uint8_t s_swr_tx_active = 0u;

/* Microseconds, free running modulo 2^32, so (now - before) is right at any moment. CYCCNT / mhz is not
 * enough: it restarts at 0 every 25.5 s and a difference across that point comes out as ~4270 s (it left
 * the FT8 work-unit cost estimate at that value until the decoder was restarted). Main loop only; must be
 * called at least every 25 s while a measurement is running. */
uint32_t UiV2Radio_NowUs(void)
{
    static uint32_t s_last_cyc, s_us, s_rem;
    uint32_t mhz = SystemCoreClock / 1000000u;
    if (mhz == 0u) {
        mhz = 168u;
    }
    const uint32_t cyc = DWT->CYCCNT;
    const uint64_t acc = (uint64_t)(cyc - s_last_cyc) + s_rem;
    s_last_cyc = cyc;
    s_us  += (uint32_t)(acc / mhz);
    s_rem  = (uint32_t)(acc % mhz);
    return s_us;
}

void UiV2Radio_SpectrumNotify(uint8_t what)
{
    if (what & 1u) {
        uint16_t len = sd.spec_len;
        if (len == 0u || len > 256u) {
            len = 256u;
        }
        s_spec_len = len;
        for (uint16_t i = 0u; i < len; i++) {
            float v = sd.FFT_Samples[i] * 4.0f;
            if (v < 0.0f) { v = 0.0f; }
            if (v > 255.0f) { v = 255.0f; }
            s_spec_bins[i] = (uint8_t)v;
        }
        s_spec_seq++;
        s_last_fft_center_hz = scope_data_center_hz();
    }
    if (what & 2u) {
        /* the row just written (same index rule as UiV2Radio_GetWaterfall) */
        uint16_t rows = (uint16_t)sd.wfall_size;
        if (rows == 0u || rows > WF_MAX_ROWS) { rows = (rows == 0u) ? 56u : WF_MAX_ROWS; }
        uint16_t head = (uint16_t)((sd.wfall_line > 0u) ? (sd.wfall_line - 1u) : (rows - 1u));
        if (head < WF_MAX_ROWS) {
            s_wf_row_center[head] = s_last_fft_center_hz;
        }
        s_wfall_seq++;
    }
}

void UiV2Radio_GetSpectrum(const uint8_t** bins_out, uint16_t* len_out, uint32_t* seq_out)
{
    if (bins_out) { *bins_out = s_spec_bins; }
    if (len_out)  { *len_out  = s_spec_len; }
    if (seq_out)  { *seq_out  = s_spec_seq; }
}

void UiV2Radio_GetWaterfall(const uint8_t** ring_out, uint16_t* w_out, uint16_t* stride_out,
                            uint16_t* rows_out, uint16_t* head_out, uint32_t* seq_out)
{
    uint16_t rows = (uint16_t)sd.wfall_size;
    if (rows == 0u) {
        rows = 56u;
    }
    uint16_t head = (uint16_t)((sd.wfall_line > 0u) ? (sd.wfall_line - 1u) : (rows - 1u));
    if (head >= rows) {
        head = 0u;
    }
    if (ring_out)   { *ring_out   = sd.waterfall; }
    /* EA2OY audit: report the real waterfall row width (slayout.wfall.w — ui_spectrum.c indexes the
     * buffer rows by it), not a hard-coded 256, so the v2 renderer stays consistent with the buffer
     * on any display layout. 256 (the 320x240 mcHF value) is the pre-layout-init fallback. */
    if (w_out)      { *w_out      = (sd.Slayout != NULL && sd.Slayout->wfall.w > 0) ? sd.Slayout->wfall.w : 256u; }
    if (stride_out) { *stride_out = (sd.Slayout != NULL && sd.Slayout->wfall.w > 0) ? sd.Slayout->wfall.w : 256u; }
    if (rows_out)   { *rows_out   = rows; }
    if (head_out)   { *head_out   = head; }
    if (seq_out)    { *seq_out    = s_wfall_seq; }
}

void UiV2Radio_StepChange(int dir)
{
    UiDriver_ChangeTuningStep(dir > 0 ? 1u : 0u);
}

const uint32_t* UiV2Radio_GetWaterfallRowCenters(void)
{
    return s_wf_row_center;
}

void UiV2Radio_ClearWaterfallRowCenters(void)
{
    memset(s_wf_row_center, 0, sizeof s_wf_row_center);
}


/* ---------------------------------------------------------------- EA2OY Beta 2: native encoder boxes etc.
 * The encoder mode enums are private to ui_driver.c; mirrored numerically here (keep in sync with
 * EncoderOneModes / EncoderTwoModes / EncoderThreeModes there). */
enum { E1_AUDIO_GAIN = 0, E1_RTTY_SPEED, E1_ST_GAIN, E1_CMP_LEVEL };
enum { E2_RF_GAIN = 0, E2_RTTY_SHIFT, E2_SIG_PROC, E2_NR, E2_NOTCH_F, E2_PEAK_F, E2_BASS_GAIN, E2_TREBLE_GAIN };
enum { E3_RIT = 0, E3_CW_SPEED, E3_INPUT_CTRL, E3_PSK_SPEED };

static void set_text(char* dst, size_t cap, const char* src)
{
    size_t n = 0;
    while (n + 1 < cap && src[n] != '\0') { dst[n] = src[n]; n++; }
    dst[n] = '\0';
}

static void set_int(char* dst, size_t cap, long v, int plus)
{
    char tmp[16];
    snprintf(tmp, sizeof tmp, plus ? "%+ld" : "%ld", v);
    set_text(dst, cap, tmp);
}

static void set_enc(UiV2Radio_Snapshot* o, int i, const char* lab, long num, long mn, long mx)
{
    set_text(o->enc_label[i], sizeof o->enc_label[i], lab);
    o->enc_num[i] = (int16_t)num;
    o->enc_min[i] = (int16_t)mn;
    o->enc_max[i] = (int16_t)mx;
}

static void fill_encoders(UiV2Radio_Snapshot* o)
{
    char* v;
    const size_t vc = sizeof o->enc_value[0];

    /* ---- ENC1: AF gain / RTTY speed / sidetone gain / compression (UiDriver_DisplayEncoderOneMode) */
    v = o->enc_value[0];
    switch (ts.enc_one_mode) {
    case E1_RTTY_SPEED:
        set_enc(o, 0, "BD", rtty_ctrl_config.speed_idx, 0, RTTY_SPEED_NUM - 1);
        set_text(v, vc, rtty_speeds[rtty_ctrl_config.speed_idx].label);
        break;
    case E1_ST_GAIN:
        set_enc(o, 0, "STG", ts.cw_sidetone_gain, 0, SIDETONE_MAX_GAIN);
        set_int(v, vc, ts.cw_sidetone_gain, 0);
        break;
    case E1_CMP_LEVEL:
        set_enc(o, 0, "CMP", ts.tx_comp_level, TX_AUDIO_COMPRESSION_MIN, TX_AUDIO_COMPRESSION_MAX);
        if (ts.tx_comp_level == TX_AUDIO_COMPRESSION_MIN) { set_text(v, vc, "OFF"); }
        else if (ts.tx_comp_level < TX_AUDIO_COMPRESSION_MAX) { set_int(v, vc, ts.tx_comp_level, 0); }
        else { set_text(v, vc, "CUS"); }
        break;
    case E1_AUDIO_GAIN:
    default:
        set_enc(o, 0, "AF", ts.rx_gain[RX_AUDIO_SPKR].value, 0, ts.rx_gain[RX_AUDIO_SPKR].max);
        set_int(v, vc, ts.rx_gain[RX_AUDIO_SPKR].value, 0);
        break;
    }

    /* ---- ENC2: RF gain (AGC threshold) / SQL / NB or AGC mode / NR / notch / peak / bass / treble / RTTY shift */
    v = o->enc_value[1];
    switch (ts.enc_two_mode) {
    case E2_RTTY_SHIFT:
        set_enc(o, 1, "SFT", rtty_ctrl_config.shift_idx, 0, RTTY_SHIFT_NUM - 1);
        set_text(v, vc, rtty_shifts[rtty_ctrl_config.shift_idx].label);
        break;
    case E2_SIG_PROC:
        if (is_dsp_nb()) {
            set_enc(o, 1, "NB", ts.dsp.nb_setting, 0, MAX_NB_SETTING);
            set_int(v, vc, ts.dsp.nb_setting, 0);
        } else {
            static const char* const agcn[6] = { "vLO", "LON", "SLO", "MED", "FAS", "OFF" };
            uint8_t m = agc_wdsp_conf.mode;
            set_enc(o, 1, m < 6u ? agcn[m] : "???", m, 0, 5);
            set_int(v, vc, (long)(agc_wdsp_conf.tau_decay[m < 6u ? m : 0u] / 10.0), 0);
        }
        break;
    case E2_NR:
        set_enc(o, 1, "NR", ts.dsp.nr_strength, DSP_NR_STRENGTH_MIN, DSP_NR_STRENGTH_MAX);
        if (is_dsp_nr()) { set_int(v, vc, ts.dsp.nr_strength, 0); } else { set_text(v, vc, "--"); }
        break;
    case E2_NOTCH_F:
        set_enc(o, 1, "NTC", (long)ts.dsp.notch_frequency, MIN_PEAK_NOTCH_FREQ, 5000);
        if (is_dsp_mnotch()) { set_int(v, vc, (long)ts.dsp.notch_frequency, 0); } else { set_text(v, vc, "--"); }
        break;
    case E2_PEAK_F:
        set_enc(o, 1, "PK", (long)ts.dsp.peak_frequency, MIN_PEAK_NOTCH_FREQ, 5000);
        if (is_dsp_mpeak()) { set_int(v, vc, (long)ts.dsp.peak_frequency, 0); } else { set_text(v, vc, "--"); }
        break;
    case E2_BASS_GAIN:
        if (ts.txrx_mode == TRX_MODE_TX) {
            set_enc(o, 1, "BAS", ts.dsp.tx_bass_gain, MIN_TX_BASS, MAX_TX_BASS);
            set_int(v, vc, ts.dsp.tx_bass_gain, 0);
        } else {
            set_enc(o, 1, "BAS", ts.dsp.bass_gain, MIN_BASS, MAX_BASS);
            set_int(v, vc, ts.dsp.bass_gain, 0);
        }
        break;
    case E2_TREBLE_GAIN:
        if (ts.txrx_mode == TRX_MODE_TX) {
            set_enc(o, 1, "TRE", ts.dsp.tx_treble_gain, MIN_TX_TREBLE, MAX_TX_TREBLE);
            set_int(v, vc, ts.dsp.tx_treble_gain, 0);
        } else {
            set_enc(o, 1, "TRE", ts.dsp.treble_gain, MIN_TREBLE, MAX_TREBLE);
            set_int(v, vc, ts.dsp.treble_gain, 0);
        }
        break;
    case E2_RF_GAIN:
    default:
        if (ts.dmod_mode != DEMOD_FM) {
            set_enc(o, 1, "RF", agc_wdsp_conf.thresh, -20, 120);
            set_int(v, vc, agc_wdsp_conf.thresh, 0);
        } else {
            set_enc(o, 1, "SQL", ts.fm_sql_threshold, 0, FM_SQUELCH_MAX);
            set_int(v, vc, ts.fm_sql_threshold, 0);
        }
        break;
    }

    /* ---- ENC3: RIT / CW speed / PSK speed / TX input (MIC, LINE) gain */
    v = o->enc_value[2];
    switch (ts.enc_thr_mode) {
    case E3_CW_SPEED:
        set_enc(o, 2, "WPM", ts.cw_keyer_speed, CW_KEYER_SPEED_MIN, CW_KEYER_SPEED_MAX);
        set_int(v, vc, ts.cw_keyer_speed, 0);
        break;
    case E3_PSK_SPEED:
        set_enc(o, 2, "PSK", psk_ctrl_config.speed_idx, 0, PSK_SPEED_NUM - 1);
        set_text(v, vc, psk_speeds[psk_ctrl_config.speed_idx].label);
        break;
    case E3_INPUT_CTRL: {
        const char* lab = "???";
        int ext = 0;
        switch (ts.tx_audio_source) {
        case TX_AUDIO_MIC:     lab = "MIC"; break;
        case TX_AUDIO_LINEIN_L: lab = "L>L"; break;
        case TX_AUDIO_LINEIN_R: lab = "L>R"; break;
        case TX_AUDIO_DIG:     lab = "DIG"; ext = 1; break;
        case TX_AUDIO_DIGIQ:   lab = "DIQ"; ext = 1; break;
        default: break;
        }
        int mic = (ts.tx_audio_source == TX_AUDIO_MIC);
        long g = (ts.tx_audio_source < TX_AUDIO_NUM) ? ts.tx_gain[ts.tx_audio_source] : 0;
        set_enc(o, 2, lab, g, ext ? 0 : (mic ? MIC_GAIN_MIN : LINE_GAIN_MIN),
                ext ? 0 : (mic ? MIC_GAIN_MAX : LINE_GAIN_MAX));
        if (ext) { set_text(v, vc, "EXT"); } else { set_int(v, vc, g, 0); }
        break;
    }
    case E3_RIT:
    default:
        set_enc(o, 2, "RIT", ts.rit_value * 20, MIN_RIT_VALUE * 20, MAX_RIT_VALUE * 20);
        set_int(v, vc, ts.rit_value * 20, ts.rit_value != 0);
        break;
    }
}

/* The native UI always shows two boxes per encoder (AF + lower box, RIT + lower box); v2 shows the one under the
 * knob large and the other of the pair as a short dimmed text. */
static void fill_secondary(UiV2Radio_Snapshot* o)
{
    char b[16];
    /* ENC1 */
    if (ts.enc_one_mode == E1_AUDIO_GAIN) {
        if (RadioManagement_UsesTxSidetone()) {
            snprintf(b, sizeof b, "STG%d", (int)ts.cw_sidetone_gain);
        } else if (ts.tx_comp_level == TX_AUDIO_COMPRESSION_MIN) {
            snprintf(b, sizeof b, "CMPOFF");
        } else {
            snprintf(b, sizeof b, "CMP%d", (int)ts.tx_comp_level);
        }
    } else {
        snprintf(b, sizeof b, "AF%d", (int)ts.rx_gain[RX_AUDIO_SPKR].value);
    }
    set_text(o->enc_sec[0], sizeof o->enc_sec[0], b);
    /* ENC3 */
    if (ts.enc_thr_mode == E3_RIT) {
        if (ts.dmod_mode == DEMOD_CW) {
            snprintf(b, sizeof b, "WPM%d", (int)ts.cw_keyer_speed);
        } else if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK) {
            snprintf(b, sizeof b, "PSK%s", psk_speeds[psk_ctrl_config.speed_idx].label);
        } else if (ts.tx_audio_source == TX_AUDIO_DIG || ts.tx_audio_source == TX_AUDIO_DIGIQ) {
            snprintf(b, sizeof b, "EXT");
        } else {
            snprintf(b, sizeof b, "%s%d", ts.tx_audio_source == TX_AUDIO_MIC ? "MIC" : "LIN",
                     (int)((ts.tx_audio_source < TX_AUDIO_NUM) ? ts.tx_gain[ts.tx_audio_source] : 0));
        }
    } else {
        snprintf(b, sizeof b, "RIT%+d", (int)(ts.rit_value * 20));
    }
    set_text(o->enc_sec[2], sizeof o->enc_sec[2], b);
}

static void fill_beta2(UiV2Radio_Snapshot* o)
{
    fill_encoders(o);
    fill_secondary(o);

    /* TX power, native rules of UiDriver_DisplayPowerLevel */
    UiDriver_Power2String(o->power_str, sizeof o->power_str, (uint32_t)ts.power);
    if (RadioManagement_IsTxDisabled()) { o->power_state = 1u; }
    else if (ts.tx_power_factor == 0) { o->power_state = 2u; }
    else if (ts.power_modified) { o->power_state = 3u; }
    o->power_count = (uint8_t)mchf_power_levelsInfo.count;

    /* tuning step, lock, dynamic tuning */
    o->tuning_step_hz = (uint32_t)df.tuning_step;
    o->step_temp   = ts.tune_step ? 1u : 0u;
    o->step_marker = (ts.freq_step_config & FREQ_STEP_SHOW_MARKER) ? 1u : 0u;
    o->dyn_tune    = (ts.flags1 & FLAGS1_DYN_TUNE_ENABLE) ? 1u : 0u;
    o->freq_lock   = ts.frequency_lock ? 1u : 0u;

    /* band / memory label (native UiDriver_DisplayMemoryLabel) */
    if (ts.band != NULL) {
        set_text(o->band_name, sizeof o->band_name, ts.band->name ? ts.band->name : "?");
        o->band_mode = ts.band->band_mode;
    }
    if (ts.cat_band_index != 255) {
        set_text(o->mem_label, sizeof o->mem_label, "CAT");
    } else if (ts.vfo_mem_flag) {
        set_text(o->mem_label, sizeof o->mem_label, "MEM");   /* EA2OY G1: memory mode engaged */
    } else {
#ifdef USE_MEMORY_MODE
        if (ts.band != NULL && ts.band->band_mode < MAX_BAND_NUM) {
            char t[12];
            snprintf(t, sizeof t, "M%02d", (int)(ts.band->band_mode % 100));
            set_text(o->mem_label, sizeof o->mem_label, t);
        }
#endif
    }

    /* EA2OY G2: keyer F-key set state -> v2 softkey labels (native macro captions) */
    o->keyer_active      = ts.keyer_mode.active ? 1u : 0u;
    o->keyer_buffered_tx = ts.buffered_tx ? 1u : 0u;
    if (o->keyer_active) {
        const char* cap;
        uint32_t clr;
        for (int i = 0; i < KEYER_BUTTONS; i++) {
            (void)UiDriver_DisplayMacroKeyerLabel((int8_t)i, &cap, &clr);
            if (ts.dmod_mode != DEMOD_CW && ts.dmod_mode != DEMOD_DIGI) {   /* phone: the keys play recordings */
                static const char* const voz[KEYER_BUTTONS] = { "VOZ 1", "VOZ 2", "VOZ 3" };
                cap = voz[i];
            }
            set_text(o->keyer_cap[i], sizeof o->keyer_cap[i], cap);
        }
    }

    /* TX meter */
    o->tx_meter_mode = ts.tx_meter_mode;
    {
        float p = ads.peak_audio * (100.0f / 30000.0f);
        if (p < 0.0f) { p = 0.0f; }
        if (p > 100.0f) { p = 100.0f; }
        o->audio_pct = (uint8_t)p;
    }

    /* DSP box text (native UiDriver_DisplayDSPMode) */
    switch (UiDriver_GetActiveDSPFunctions()) {
    case 0: set_text(o->dsp_text, sizeof o->dsp_text, "OFF"); break;
    case DSP_NR_ENABLE: set_text(o->dsp_text, sizeof o->dsp_text, "NR"); break;
    case DSP_NOTCH_ENABLE: set_text(o->dsp_text, sizeof o->dsp_text, "A-NTC"); break;
    case (DSP_NOTCH_ENABLE | DSP_NR_ENABLE): set_text(o->dsp_text, sizeof o->dsp_text, "NR+NTC"); break;
    case DSP_MNOTCH_ENABLE: set_text(o->dsp_text, sizeof o->dsp_text, "M-NTC"); break;
    case DSP_MPEAK_ENABLE: set_text(o->dsp_text, sizeof o->dsp_text, "PEAK"); break;
    default: set_text(o->dsp_text, sizeof o->dsp_text, "ERR"); break;
    }
    o->tx_disabled = RadioManagement_IsTxDisabled() ? 1u : 0u;
    switch (ts.tx_audio_source) {
    case TX_AUDIO_MIC:      set_text(o->tx_src, sizeof o->tx_src, "MIC"); break;
    case TX_AUDIO_LINEIN_L: set_text(o->tx_src, sizeof o->tx_src, "L>L"); break;
    case TX_AUDIO_LINEIN_R: set_text(o->tx_src, sizeof o->tx_src, "L>R"); break;
    case TX_AUDIO_DIG:      set_text(o->tx_src, sizeof o->tx_src, "DIG"); break;
    case TX_AUDIO_DIGIQ:    set_text(o->tx_src, sizeof o->tx_src, "DIQ"); break;
    default: break;
    }

    /* native decoders that feed UiDriver_TextMsgPutChar */
    if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY) { o->decoder = 1u; }
    else if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK) { o->decoder = 2u; }
    else if (ts.dmod_mode == DEMOD_CW && ts.cw_decoder_enable) { o->decoder = 3u; }

    /* LO temperature / TCXO state (native UiDriver_DisplayTemperature) */
    if (lo.sensor_present && RadioManagement_TcxoIsEnabled()) {
        int t = (int)(lo.temp / 1000);          /* tenths of a degree C */
        if (t < 0 || t > 1000) {
            set_text(o->temp_str, sizeof o->temp_str, "RANGE");
        } else {
            int tt = RadioManagement_TcxoIsFahrenheit() ? ((t * 9) / 5 + 320) : t;
            char b[16];
            snprintf(b, sizeof b, "%d.%d%c", tt / 10, tt % 10, RadioManagement_TcxoIsFahrenheit() ? 'F' : 'C');
            set_text(o->temp_str, sizeof o->temp_str, b);
        }
        o->tcxo_on = (RadioManagement_TcxoGetMode() == TCXO_ON) ? 1u : 0u;
    }
}

uint32_t UiV2Radio_NowMs(void)
{
    return HAL_GetTick();
}

uint32_t UiV2Radio_DecoderText(char* out, int cap)
{
    return UiDriver_TextMsgGet(out, (size_t)(cap > 0 ? cap : 0));
}

void UiV2Radio_PowerLevelUp(void)
{
    UiAction_ChangePowerLevel();
}

void UiV2Radio_EncoderKey(uint8_t enc, uint8_t hold)
{
    UiAction_EncoderKey(enc, hold != 0u);
}

void UiV2Radio_SaveConfig(void)
{
    UiAction_SaveConfigurationToMemory();
}

void UiV2Radio_ToggleTxDisable(void)
{
    UiAction_ToggleTxDisable();
}

void UiV2Radio_MeterNext(void)
{
    UiAction_ChangeLowerMeterUp();
}

int UiV2Radio_BandCount(void)
{
    return BAND_MODE_GEN;   /* ids 0..16 (GEN excluded) */
}

const char* UiV2Radio_BandName(int band_mode)
{
    const BandInfo* b = RadioManagement_GetBandInfo((uint8_t)band_mode);
    return (b && b->name) ? b->name : "?";
}

uint8_t UiV2Radio_BandEnabled(int band_mode)
{
    return (band_mode >= 0 && band_mode < MAX_BAND_NUM && band_enabled[band_mode]) ? 1u : 0u;
}

/* Stores frequency and mode of the band being left, same rules as UiDriver_ChangeBand (not in CAT mode). */
static void save_leaving_band(void)
{
    vfo_name_t vfo_sel = get_active_vfo();
    uint8_t curr = ts.band ? (uint8_t)ts.band->band_mode : 0xFFu;
    if (Cb_InBand(df.tune_new)) {
        vfo[vfo_sel].band[BAND_MODE_GEN].dial_value = df.tune_new;
        ts.cat_band_index = 255;
    } else if (curr < MAX_BANDS && ts.cat_band_index == 255) {
        vfo[vfo_sel].band[curr].dial_value = df.tune_old;
        vfo[vfo_sel].band[curr].decod_mode = ts.dmod_mode;
        vfo[vfo_sel].band[curr].digital_mode = ts.digital_mode;
    } else {
        ts.cat_band_index = 255;
    }
}

void UiV2Radio_SelectBand(int band_mode)
{
    if (UiV2Radio_BandEnabled(band_mode) && ts.txrx_mode == TRX_MODE_RX) {
        save_leaving_band();   /* the grid must remember each band like BAND+- does */
        UiDriver_SelectBandMemory(get_active_vfo(), (uint8_t)band_mode);
    }
}

/* EA2OY CB: select the CB band. CB has no native band slot; it rides the generic-coverage
 * band (27 MHz falls outside every ham band, so RadioManagement_GetBand() returns GEN) and
 * the CB frequency is kept in the GEN band memory. The demod mode is NOT changed (the
 * operator picks AM/FM/SSB as usual). Same RX-only guard and band-memory save rules as
 * UiDriver_ChangeBand. */
void UiV2Radio_SelectCbBand(void)
{
    if (ts.txrx_mode != TRX_MODE_RX) {
        return;
    }
    vfo_name_t vfo_sel = get_active_vfo();
    save_leaving_band();
    uint32_t f = vfo[vfo_sel].band[BAND_MODE_GEN].dial_value;
    if (!Cb_InBand(f)) {
        f = CB_DEFAULT_FREQ_HZ;   /* first visit / stale memory: channel 19 */
    }
    RadioManagement_MuteTemporarilyRxAudio();
    UiV2Radio_SetFreqHz(f);       /* sets ts.band = GEN via the GetBand() fallback */
}

void UiV2Radio_FreqToKhz(void)
{
    if (!ts.frequency_lock) {
        UiAction_ChangeFrequencyToNextKhz();
    }
}

void UiV2Radio_PowerLevelDown(void)
{
    /* native UiAction_ChangePowerLevel cycles up with wrap: count-1 steps == one step down */
    for (uint32_t i = 1; i < mchf_power_levelsInfo.count; i++) {
        UiAction_ChangePowerLevel();
    }
}

void UiV2Radio_GetSnapshot(UiV2Radio_Snapshot* out)
{
    if (!out) { return; }
    memset(out, 0, sizeof(*out));

    out->freq_hz = df.tune_new;
    if (ts.band && ts.band->band_mode < MAX_BAND_NUM) {
        out->vfo_b_freq_hz = vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode].dial_value;
    }
    out->tx_freq_hz  = RadioManagement_GetTXDialFrequency();
    out->active_vfo  = is_vfo_b() ? 1u : 0u;
    out->split       = is_splitmode() ? 1u : 0u;
    out->tx_active   = (ts.txrx_mode == TRX_MODE_TX) ? 1u : 0u;
    out->tune_active = ts.tune ? 1u : 0u;

    out->dmod_mode    = ts.dmod_mode;
    out->digital_mode = ts.digital_mode;
    out->digi_lsb     = ts.digi_lsb ? 1u : 0u;
    out->cw_lsb       = ts.cw_lsb ? 1u : 0u;
    out->sam_sideband = (uint8_t)ads.sam_sideband;

    out->nr_on        = is_dsp_nr() ? 1u : 0u;
    out->nr_strength  = ts.dsp.nr_strength;
    out->nb_on        = is_dsp_nb_active() ? 1u : 0u;   /* native: NB box enabled AND level > 0 */
    out->nb_setting   = ts.dsp.nb_setting;
    out->notch_on     = (is_dsp_notch() || is_dsp_mnotch()) ? 1u : 0u;
    out->agc_mode     = agc_wdsp_conf.mode;
    out->rf_codec_gain = ts.rf_codec_gain;
    out->att_on       = (ts.rf_codec_gain < RF_CODEC_GAIN_AUTO) ? 1u : 0u;
    out->rx_gain_spkr = ts.rx_gain[RX_AUDIO_SPKR].value;
    out->agc_thresh   = (int16_t)agc_wdsp_conf.thresh;
    out->rit_hz       = (int16_t)(ts.rit_value * 20);

    out->enc_one_mode     = ts.enc_one_mode;
    out->enc_two_mode     = ts.enc_two_mode;
    out->enc_thr_mode     = ts.enc_thr_mode;
    out->tx_power_level   = ts.power_level;
    out->tx_audio_source  = ts.tx_audio_source;
    out->tx_gain          = (ts.tx_audio_source < TX_AUDIO_NUM) ? ts.tx_gain[ts.tx_audio_source] : 0u;
    out->cw_keyer_speed   = ts.cw_keyer_speed;
    out->cw_sidetone_freq = (uint16_t)ts.cw_sidetone_freq;
    out->cw_sidetone_gain = ts.cw_sidetone_gain;
    out->tx_comp_level    = ts.tx_comp_level;
    out->cw_decoder_enable = ts.cw_decoder_enable;

    float fwd = swrm.fwd_pwr_avg >= 0.0f ? swrm.fwd_pwr_avg : swrm.fwd_pwr;
    if (fwd < 0.0f) { fwd = 0.0f; }
    out->po_mw     = (uint16_t)(fwd * 1000.0f + 0.5f);
    out->po_max_mw = (uint16_t)((mchf_pa.max_power > 0) ? mchf_pa.max_power : 10000);
    float vswr = swrm.vswr_dampened >= 1.0f ? swrm.vswr_dampened : swrm.vswr;
    if (!(vswr >= 1.0f)) { vswr = 0.0f; }      /* not measured (yet) */
    if (vswr > 9.99f) { vswr = 9.99f; }
    out->swr_x100 = (uint16_t)(vswr * 100.0f + 0.5f);

    float alc = (1.0f - ads.alc_val) * 100.0f;
    if (alc < 0.0f) { alc = 0.0f; }
    if (alc > 100.0f) { alc = 100.0f; }
    out->alc_pct = (uint8_t)(alc + 0.5f);

    int32_t dbm = (int32_t)sm.dbm;
    if (dbm < -145) { dbm = -145; }
    if (dbm > 20) { dbm = 20; }
    out->s_dbm = (int16_t)dbm;
    out->s_count = (uint8_t)sm.s_count;

    int32_t sval;
    if (dbm <= -127) {
        sval = 0;
    } else if (dbm <= -73) {
        sval = ((dbm + 127) * 50) / 54;
    } else {
        sval = 50 + ((dbm + 73) * 40) / 40;
    }
    if (sval < 0) { sval = 0; }
    if (sval > 100) { sval = 100; }
    out->s_val = (uint8_t)sval;

    out->vbat_mv      = (uint16_t)(pwmt.voltage * 10u);

    /* Scope geometry: FFT data is centred on the LO, i.e. the RX carrier sits at
     * sd.rx_carrier_pos (offset by the IF translation when magnify == 0). */
    UiSpectrum_RefreshPixelParameters();
    {
        const float hzpp = sd.hz_per_pixel;
        const int   sw   = (sd.Slayout != NULL && sd.Slayout->scope.w > 0) ? (int)sd.Slayout->scope.w : 256;
        s_crop_lo = 0u;
        s_crop_n  = 1024u;
        if (hzpp > 0.0f) {
            float cpos   = sd.rx_carrier_pos + 0.5f;                       /* carrier, data pixels */
            float off_px = cpos - (float)sw * 0.5f;                        /* carrier offset from centre */
            int32_t center = (int32_t)RadioManagement_GetRXDialFrequency() - (int32_t)(off_px * hzpp);
            out->spec_center_hz = (center > 0) ? (uint32_t)center : 0u;
            out->spec_span_hz   = (uint32_t)(hzpp * (float)sw + 0.5f);
            /* FENIX: with IF translation (zoom x1) the carrier is off-centre: show the symmetric
             * window around it, so the tuned frequency is always in the middle (48 -> 36 kHz). */
            float half = (cpos < (float)sw - cpos) ? cpos : (float)sw - cpos;
            if (ts.ea2oy_scope_center && (off_px > 1.0f || off_px < -1.0f)) {
                if (half >= (float)sw * 0.25f) {
                    s_crop_lo = (uint16_t)((cpos - half) * 1024.0f / (float)sw + 0.5f);
                    s_crop_n  = (uint16_t)(2.0f * half * 1024.0f / (float)sw + 0.5f);
                    out->spec_center_hz = RadioManagement_GetRXDialFrequency();
                    out->spec_span_hz   = (uint32_t)(hzpp * 2.0f * half + 0.5f);
                }
            }
        }
        out->spec_crop_lo = s_crop_lo;
        out->spec_crop_n  = s_crop_n;
        s_data_center_hz  = scope_data_center_hz();
        out->spec_data_center_hz = s_data_center_hz;
        out->spec_fft_center_hz  = s_last_fft_center_hz;
        out->spec_data_hzpp      = hzpp * (float)sw / 256.0f;
        out->spec_magnify = sd.magnify;
    }
    out->undervoltage = pwmt.undervoltage_detected ? 1u : 0u;
    out->inv_scroll   = (ts.flags2 & FLAGS2_UI_INVERSE_SCROLLING) ? 1u : 0u;
    out->band_swap    = (ts.flags1 & FLAGS1_SWAP_BAND_BTN) ? 1u : 0u;

    const FilterPathDescriptor* path_p = &FilterPathInfo[ts.filter_path];
    const FilterDescriptor* filt_p = &FilterInfo[path_p->id];
    out->filter_bw_hz = filt_p->width;
    snprintf(out->filter_name, sizeof(out->filter_name), "%s", filt_p->name ? filt_p->name : "?");

    uint16_t width  = filt_p->width;
    uint16_t offset = (path_p->offset != 0u) ? path_p->offset : (uint16_t)(width / 2u);
    if (RadioManagement_UsesBothSidebands(ts.dmod_mode)) {
        out->rx_filter_lo_hz = -(int16_t)width;
        out->rx_filter_hi_hz = (int16_t)width;
    } else if (RadioManagement_LSBActive(ts.dmod_mode)) {
        out->rx_filter_lo_hz = -(int16_t)(offset + width / 2u);
        out->rx_filter_hi_hz = -(int16_t)((int32_t)offset - (int32_t)(width / 2u));
    } else {
        out->rx_filter_lo_hz = (int16_t)((int32_t)offset - (int32_t)(width / 2u));
        out->rx_filter_hi_hz = (int16_t)(offset + width / 2u);
    }

    fill_beta2(out);
}

void UiV2Radio_ToggleSplit(void)
{
    if (!ts.vfo_mem_flag && ts.txrx_mode == TRX_MODE_RX) {
        UiDriver_SetSplitMode(!is_splitmode());
    }
}

void UiV2Radio_ToggleVfoAB(void)
{
    UiAction_ToggleVfoAB();
}

void UiV2Radio_ToggleVfoMem(void)
{
    RadioManagement_ToggleVfoMem();   /* EA2OY G1: native F3-hold action (ts.vfo_mem_flag) */
}

void UiV2Radio_ToggleFreqLock(void)
{
    ts.frequency_lock = !ts.frequency_lock;           /* same as native STEP- + STEP+ held */
    UiDriver_FrequencyUpdateLOandDisplay(true);
}

void UiV2Radio_KeyerKey(uint8_t key, uint8_t hold)
{
    UiDriver_KeyerKey(key, hold);
}

void UiV2Radio_BlockTx(uint8_t on) { if (on) { ts.tx_disable |= TX_DISABLE_APP; } else { ts.tx_disable &= (uint8_t)~TX_DISABLE_APP; } }
uint8_t UiV2Radio_TxDisabled(void) { return RadioManagement_IsTxDisabled() ? 1u : 0u; }

void UiV2Radio_SetDigiMode(uint8_t digital_mode)
{
    ts.digital_mode = digital_mode;
    RadioManagement_FixDigiSideband();
    RadioManagement_SetDemodMode(DEMOD_DIGI);
}

void UiV2Radio_DigiSpeedNext(void)
{
    if (ts.txrx_mode != TRX_MODE_RX) { return; }
    if (ts.digital_mode == DigitalMode_RTTY) {
        rtty_ctrl_config.speed_idx = (rtty_speed_t)((rtty_ctrl_config.speed_idx + 1) % RTTY_SPEED_NUM);
        Rtty_Modem_Init(ts.samp_rate);
    } else if (ts.digital_mode == DigitalMode_BPSK) {
        psk_ctrl_config.speed_idx = (psk_speed_t)((psk_ctrl_config.speed_idx + 1) % PSK_SPEED_NUM);
        Psk_Modem_Init(ts.samp_rate);
    }
}

void UiV2Radio_RttyShiftNext(void)
{
    if (ts.txrx_mode != TRX_MODE_RX) { return; }
    rtty_ctrl_config.shift_idx = (rtty_shift_t)((rtty_ctrl_config.shift_idx + 1) % RTTY_SHIFT_NUM);
    Rtty_Modem_Init(ts.samp_rate);
}

void UiV2Radio_DigiParams(float* baud, uint32_t* shift_hz)
{
    const bool psk = ts.digital_mode == DigitalMode_BPSK;
    *baud     = psk ? psk_speeds[psk_ctrl_config.speed_idx].value : rtty_speeds[rtty_ctrl_config.speed_idx].value;
    *shift_hz = psk ? 0u : rtty_shifts[rtty_ctrl_config.shift_idx].value;
}

uint16_t UiV2Radio_CwToneHz(void) { return (uint16_t)ts.cw_sidetone_freq; }

void UiV2Radio_CenterSignal(int offset_hz)
{
    if (ts.txrx_mode != TRX_MODE_RX || ts.frequency_lock) { return; }
    const bool lsb = (ts.dmod_mode == DEMOD_CW) ? ts.cw_lsb : ((ts.dmod_mode == DEMOD_DIGI) ? ts.digi_lsb : (ts.dmod_mode == DEMOD_LSB));
    df.tune_new = (uint32_t)((int32_t)df.tune_new + (lsb ? -offset_hz : offset_hz));
    UiDriver_FrequencyUpdateLOandDisplay(true);
}

void UiV2Radio_SnapCarrier(void)
{
    sc.snap = true;                   /* EA2OY G3: native F2 - tune to the carrier after 6 samples */
}

uint8_t UiV2Radio_LoStatus(void)
{
    return (uint8_t)ts.last_lo_result;   /* EA2OY G4: native LO status for the v2 digit colours */
}

void UiV2Radio_CopyVfoAB(void)
{
    UiAction_CopyVfoAB();   /* native action (also posts the "VFO A -> VFO B" message) */
}

void UiV2Radio_ToggleTune(void)
{
    ts.tune = RadioManagement_Tune(!ts.tune);
}

uint8_t UiV2Radio_IsDigiLsb(void) { return ts.digi_lsb ? 1u : 0u; }

uint8_t UiV2Radio_Recall(uint32_t freq_hz, uint8_t dmod, uint8_t digital_mode, uint8_t digi_lsb)
{
    if (ts.tune || ts.txrx_mode != TRX_MODE_RX || freq_hz < 100000u || freq_hz > 450000000u ||
        dmod > DEMOD_DIGI || digital_mode >= DigitalMode_Num_Modes) { return 0u; }
    if (dmod == DEMOD_DIGI) {
        if (ts.dmod_mode != DEMOD_DIGI || ts.digital_mode != digital_mode || (ts.digi_lsb ? 1u : 0u) != digi_lsb) {
            ts.digital_mode = digital_mode;
            ts.digi_lsb = digi_lsb ? true : false;
            UiDriver_SetDemodMode(DEMOD_DIGI);
        }
    } else if (ts.dmod_mode != dmod) {
        UiDriver_SetDemodMode(dmod);
    }
    UiV2Radio_SetFreqHz(freq_hz);    /* after the mode: changing to or from CW can move the dial */
    return 1u;
}

void UiV2Radio_NextDemodMode(uint8_t alt)
{
    if (!ts.tune && ts.txrx_mode == TRX_MODE_RX) {
        uint8_t nm = alt ? (uint8_t)RadioManagement_NextAlternativeDemodMode(ts.dmod_mode)
                         : (uint8_t)RadioManagement_NextNormalDemodMode(ts.dmod_mode);
        UiDriver_SetDemodMode(nm);
    }
}

void UiV2Radio_SetFreqHz(uint32_t freq_hz)
{
    if (freq_hz == 0u) { return; }
    df.tune_new = freq_hz;
    const BandInfo* b = RadioManagement_GetBand(freq_hz);
    if (b) {
        ts.band = b;
        /* EA2OY audit: do NOT pre-set ts.band_effective here. UiDriver_DisplayBandForFreq()
         * (reached via FrequencyUpdateLOandDisplay) compares the new band against band_effective
         * to re-validate the PA power factor when the band changes. Pre-setting it made that
         * comparison false, so HandlePowerLevelChange() was skipped and the power factor stayed
         * stale after a v2 frequency change crossed a band boundary. (DisplayBand() is a no-op
         * under v2, so only the power revalidation is affected.) */
    }
    UiDriver_FrequencyUpdateLOandDisplay(true);
}

void UiV2Radio_ApplyPendingFreq(void)
{
    if (df.tune_old != df.tune_new) {
        UiDriver_FrequencyUpdateLOandDisplay(false);
    }
}

uint8_t UiV2Radio_IsTxAllowed(uint32_t freq_hz)
{
    if (RadioManagement_IsTxDisabled()) {
        return 0u;
    }
    if (RadioManagement_ValidateFrequencyForTX(freq_hz) == OSC_TUNE_IMPOSSIBLE) {
        return 0u;
    }
    return 1u;
}

void UiV2Radio_TxStart(void)
{
    RadioManagement_Request_TxOn();
}

void UiV2Radio_TxStop(void)
{
    RadioManagement_Request_TxOff();
}

uint8_t UiV2Radio_IsTx(void)
{
    return (ts.txrx_mode == TRX_MODE_TX) ? 1u : 0u;
}

void UiV2Radio_SetTxDrive(uint8_t tx_on, float drive_0_to_1)
{
    if (tx_on) {
        if (RadioManagement_IsTxDisabled()) {
            return;
        }
        if (!s_swr_tx_active) {
            ts.power_temp = ts.power_level;
            ts.power_level = PA_LEVEL_MINIMAL;
            ts.tune = 1u;
            RadioManagement_SwitchTxRx(TRX_MODE_TX, true);
            s_swr_tx_active = 1u;
        }
        float d = drive_0_to_1;
        if (d < 0.02f) { d = 0.02f; }
        if (d > 1.0f)  { d = 1.0f; }
        float pf = d * (float)TX_POWER_FACTOR_MAX_INTERNAL;
        if (pf < 0.01f) { pf = 0.01f; }
        ts.tx_power_factor = pf;
    } else {
        if (s_swr_tx_active || ts.tune || ts.txrx_mode == TRX_MODE_TX) {
            RadioManagement_SwitchTxRx(TRX_MODE_RX, true);
            ts.tune = 0u;
            RadioManagement_SetPowerLevel(RadioManagement_GetBand(df.tune_new), ts.power_temp);
            s_swr_tx_active = 0u;
        }
    }
}

/* *out_swr = 0: not enough power to tell. Never a made-up 1.0: with it a missing or open antenna looked perfect. */
uint8_t UiV2Radio_ReadCoupler(float* out_fwd_w, float* out_swr)
{
    RadioManagement_UpdatePowerAndVSWR();
    if (out_fwd_w) {
        *out_fwd_w = (swrm.fwd_pwr >= 0.0f) ? swrm.fwd_pwr : 0.0f;
    }
    if (out_swr) {
        *out_swr = (swrm.fwd_pwr >= (float)SWR_MIN_CALC_POWER && swrm.vswr >= 1.0f) ? swrm.vswr : 0.0f;
    }
    return 1u;
}

/* Number of the last finished average. restart: what is half added up is thrown away, so the next number is a
 * measurement made entirely from now on. */
uint32_t UiV2Radio_CouplerSeq(uint8_t restart)
{
    if (restart) {
        swrm.p_curr   = 0;
        swrm.fwd_calc = 0;
        swrm.rev_calc = 0;
    }
    return swrm.seq;
}

/* 0: the dial is outside the bands (nothing to sweep there): min and max come back as 0 */
uint8_t UiV2Radio_GetBandBounds(uint32_t* min_hz, uint32_t* max_hz, uint32_t* center_hz)
{
    if (center_hz) { *center_hz = df.tune_new; }
    /* EA2OY CB: the CB band rides the generic band; report the CB window, not the 20m fallback */
    if (ts.band && RadioManagement_IsGenericBand(ts.band) && Cb_InBand(df.tune_new)) {
        if (min_hz)    { *min_hz = CB_MIN_HZ; }
        if (max_hz)    { *max_hz = CB_MAX_HZ; }
        return 1u;
    }
    if (ts.band && !RadioManagement_IsGenericBand(ts.band) && ts.band->size > 0u) {
        if (min_hz)    { *min_hz = ts.band->tune; }
        if (max_hz)    { *max_hz = ts.band->tune + ts.band->size; }
        return 1u;
    }
    if (min_hz) { *min_hz = 0u; }
    if (max_hz) { *max_hz = 0u; }
    return 0u;
}

static uint16_t find_wide_digi_filter_path(void)
{
    uint16_t fallback = ts.filter_path;
    for (uint16_t i = 0u; i < AUDIO_FILTER_PATH_NUM; i++) {
        if ((FilterPathInfo[i].mode & (1u << FILTER_MODE_SSB)) &&
            FilterPathInfo[i].sample_rate_dec == RX_DECIMATION_RATE_12KHZ) {
            if (FilterPathInfo[i].id == AUDIO_3P2KHZ) {
                return i;
            }
            if (FilterPathInfo[i].id == AUDIO_2P9KHZ) {
                fallback = i;
            }
        }
    }
    return fallback;
}

static void save_current_radio_state(void)
{
    if (s_saved.valid) {
        return;
    }
    s_saved.valid        = 1u;
    s_saved.freq_hz      = df.tune_new;
    s_saved.dmod_mode    = ts.dmod_mode;
    s_saved.digital_mode = ts.digital_mode;
    s_saved.digi_lsb     = ts.digi_lsb ? 1u : 0u;
    s_saved.filter_path  = ts.filter_path;
    s_saved.dsp_mode     = ts.dsp.mode;
    s_saved.dsp_active   = ts.dsp.active;
}

/* SSTV sideband by frequency, whatever the LSB/USB auto-select menu says */
static bool sstv_is_lsb(uint32_t freq_hz)
{
    return freq_hz < USB_FREQ_THRESHOLD && !(freq_hz >= 5000000u && freq_hz < 5500000u);   /* 60 m is USB */
}

/* BAND+- jumped to another SSTV frequency: 40 m <-> 20 m changes the sideband */
void UiV2Radio_SetSstvFreqHz(uint32_t freq_hz)
{
    const bool lsb = sstv_is_lsb(freq_hz);
    if ((ts.digi_lsb != 0) != lsb) {
        ts.digi_lsb = lsb;
        AudioDriver_SetProcessingChain(ts.dmod_mode, false);
    }
    UiV2Radio_SetFreqHz(freq_hz);
}

void UiV2Radio_SaveAndEnterDigiMode(uint8_t digital_mode, uint32_t freq_hz)
{
    save_current_radio_state();

    /* SSTV follows the voice sideband (LSB below 10 MHz); the data modes are always USB */
    ts.digi_lsb     = (digital_mode == DigitalMode_SSTV) && sstv_is_lsb(freq_hz > 0u ? freq_hz : df.tune_new);
    ts.digital_mode = digital_mode;
    RadioManagement_SetDemodMode(DEMOD_DIGI);

    /* Force NR and Notch OFF and select wide 3.2 kHz 12 kHz-decimated filter */
    ts.dsp.mode   = DSP_SWITCH_OFF;
    ts.dsp.active &= (uint8_t)~(DSP_NR_ENABLE | DSP_NOTCH_ENABLE | DSP_MNOTCH_ENABLE | DSP_MPEAK_ENABLE);
    ts.filter_path = find_wide_digi_filter_path();
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);

    if (freq_hz > 0u) {
        UiV2Radio_SetFreqHz(freq_hz);
    }
}

void UiV2Radio_SaveAndEnterUsbFreq(uint32_t freq_hz)
{
    save_current_radio_state();

    ts.digi_lsb = false;
    RadioManagement_SetDemodMode(DEMOD_USB);
    ts.dsp.mode   = DSP_SWITCH_OFF;
    ts.dsp.active &= (uint8_t)~(DSP_NR_ENABLE | DSP_NOTCH_ENABLE | DSP_MNOTCH_ENABLE | DSP_MPEAK_ENABLE);
    ts.filter_path = find_wide_digi_filter_path();
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);
    if (freq_hz > 0u) {
        UiV2Radio_SetFreqHz(freq_hz);
    }
}

void UiV2Radio_SetUsbFreqHz(uint32_t freq_hz)
{
    ts.digi_lsb = false;
    if (ts.dmod_mode != DEMOD_USB) {
        RadioManagement_SetDemodMode(DEMOD_USB);
    }
    if (freq_hz > 0u) {
        UiV2Radio_SetFreqHz(freq_hz);
    }
}

void UiV2Radio_RestoreSavedMode(void)
{
    if (!s_saved.valid) {
        return;
    }
    s_saved.valid = 0u;

    if (ts.txrx_mode == TRX_MODE_TX || ts.tune) {
        RadioManagement_SwitchTxRx(TRX_MODE_RX, false);
        ts.tune = 0u;
    }
    ts.digi_lsb     = s_saved.digi_lsb ? true : false;
    ts.digital_mode = s_saved.digital_mode;
    RadioManagement_SetDemodMode(s_saved.dmod_mode);

    ts.filter_path = s_saved.filter_path;
    ts.dsp.mode    = s_saved.dsp_mode;
    ts.dsp.active  = s_saved.dsp_active;
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);

    UiV2Radio_SetFreqHz(s_saved.freq_hz);
}

void UiV2Radio_AdjustNR(int delta)
{
    if (ts.dmod_mode == DEMOD_FM) { return; }
    if (delta == 0) {
        if (is_dsp_nr()) {
            UiDriver_UpdateDSPmode(DSP_SWITCH_OFF);
        } else {
            UiDriver_UpdateDSPmode(DSP_SWITCH_NR);
        }
        return;
    }
    if (!is_dsp_nr()) {
        UiDriver_UpdateDSPmode(DSP_SWITCH_NR);
    }
    int v = (int)ts.dsp.nr_strength + delta * DSP_NR_STRENGTH_STEP;
    if (v < DSP_NR_STRENGTH_MIN) { v = DSP_NR_STRENGTH_MIN; }
    if (v > DSP_NR_STRENGTH_MAX) { v = DSP_NR_STRENGTH_MAX; }
    ts.dsp.nr_strength = (uint8_t)v;
    nr_params.alpha = 0.799f + ((float32_t)ts.dsp.nr_strength / 1000.0f);
}

void UiV2Radio_AdjustNB(int delta)
{
    if (delta == 0) {
        ts.dsp.nb_setting = (ts.dsp.nb_setting > 0u) ? 0u : 5u;
    } else {
        int v = (int)ts.dsp.nb_setting + delta;
        if (v < 0) { v = 0; }
        if (v > MAX_NB_SETTING) { v = MAX_NB_SETTING; }
        ts.dsp.nb_setting = (uint8_t)v;
    }
    if (ts.dsp.nb_setting > 0u) {
        ts.dsp.active |= DSP_NB_ENABLE;
    } else {
        ts.dsp.active &= (uint8_t)~DSP_NB_ENABLE;
    }
}

void UiV2Radio_AdjustAGC(int delta)
{
    int m = (int)agc_wdsp_conf.mode + ((delta == 0) ? 1 : delta);
    if (m < 0) { m = 5; }
    if (m > 5) { m = 0; }
    agc_wdsp_conf.mode = (uint8_t)m;
    agc_wdsp_conf.switch_mode = 1u;
    AudioDriver_AgcWdsp_Set();
}

void UiV2Radio_AdjustFilter(int delta)
{
    if (ts.tune) { return; }
    uint16_t dir = (delta < 0) ? PATH_DOWN : PATH_UP;
    uint16_t query = (delta == 0) ? PATH_USE_RULES : (PATH_ALL_APPLICABLE | dir);
    AudioFilter_NextApplicableFilterPath(query, AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode), ts.filter_path);
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);
}

void UiV2Radio_AdjustPower(int delta)
{
    int cnt = (int)mchf_power_levelsInfo.count;
    if (cnt <= 0) { return; }
    int pl = (int)ts.power_level + ((delta == 0) ? 1 : delta);
    pl %= cnt;
    if (pl < 0) { pl += cnt; }
    RadioManagement_SetPowerLevel(ts.band_effective, (power_level_t)pl);
}

void UiV2Radio_AdjustAttPre(int delta)
{
    if (delta == 0) {
        ts.rf_codec_gain = (ts.rf_codec_gain < RF_CODEC_GAIN_AUTO) ? RF_CODEC_GAIN_AUTO : 4u;
    } else {
        int g = (int)ts.rf_codec_gain + delta;
        if (g < 0) { g = 0; }
        if (g > MAX_RF_CODEC_GAIN_VAL) { g = MAX_RF_CODEC_GAIN_VAL; }
        ts.rf_codec_gain = (uint8_t)g;
    }
    RadioManagement_HandleRxIQSignalCodecGain();
}

void UiV2Radio_AdjustCwWpm(int delta)
{
    int wpm = (int)ts.cw_keyer_speed + ((delta == 0) ? 2 : delta);
    if (wpm < CW_KEYER_SPEED_MIN) { wpm = CW_KEYER_SPEED_MIN; }
    if (wpm > CW_KEYER_SPEED_MAX) { wpm = CW_KEYER_SPEED_MAX; }
    ts.cw_keyer_speed = (uint8_t)wpm;
    CwGen_SetSpeed();
}

void UiV2Radio_AdjustCwDecoder(int delta)
{
    (void)delta;
    ts.cw_decoder_enable = ts.cw_decoder_enable ? 0u : 1u;
}

void UiV2Radio_AdjustCwSidetone(int delta)
{
    int hz = (int)ts.cw_sidetone_freq + ((delta == 0) ? 50 : delta * 25);
    if (hz < CW_SIDETONE_FREQ_MIN) { hz = CW_SIDETONE_FREQ_MIN; }
    if (hz > CW_SIDETONE_FREQ_MAX) { hz = CW_SIDETONE_FREQ_MAX; }
    ts.cw_sidetone_freq = (uint32_t)hz;
}

void UiV2Radio_AdjustDigiMode(int delta)
{
    static const uint8_t modes[] = { DigitalMode_RTTY, DigitalMode_BPSK, DigitalMode_NAVTEX };
    int idx = 0;
    for (int i = 0; i < 3; i++) {
        if (ts.digital_mode == modes[i]) { idx = i; break; }
    }
    idx = (idx + ((delta < 0) ? 2 : 1)) % 3;
    ts.digital_mode = modes[idx];
    RadioManagement_FixDigiSideband();
    if (ts.dmod_mode != DEMOD_DIGI) {
        RadioManagement_SetDemodMode(DEMOD_DIGI);
    }
}

void UiV2Radio_PowerString(uint8_t power_level, char* out, int cap)
{
    if (!out || cap <= 0) { return; }
    if (power_level < mchf_power_levelsInfo.count) {
        UiDriver_Power2String(out, (size_t)cap, (uint32_t)mchf_power_levelsInfo.levels[power_level].mW);
    } else {
        snprintf(out, (size_t)cap, "FULL");
    }
}

void UiV2Radio_InitMenuV2(void (*on_exit)(void*))
{
    UiMenu_InitMenuV2(on_exit);
}

/* ================================================================ Elecraft T1 KEY Jack HAL & Config Helpers */

/* ---- Elecraft T1 on the KEY jack (tip = DATA = PE1 = DIT, ring = TUNE = PE0 = DAH) ----------------
 * TUNE: open-drain, only ever pulls to ground (the T1 side is a diode into its own pull-up).
 * DATA: input with pull-down (the line idles low, manual p. 8) and an interrupt on both edges to
 *       time the 50 ms request; push-pull 3.3 V while sending the band ID. The T1 drives DATA
 *       through 3.3 kOhm, so its 5 V high is safe on these 5 V-tolerant pins.
 * The mode bits of PE1 are changed from the EXTI interrupt, so they are written with interrupts
 * masked (no HAL_GPIO_Init read-modify-write there). */
static T1_Ctrl  s_t1;
static volatile bool s_t1_inited;
static uint8_t  s_t1_last_band = 0xFFu;
static bool     s_t1_wake_pending;
static uint32_t s_t1_band_change_ms;
static uint32_t s_t1_action_ms;      /* last menu action (send band / bypass), 0 = none */

#define T1_FOLLOW_DELAY_MS  1500u     /* band must stay put this long before the T1 is woken */
#define T1_ANSWER_WAIT_MS   3000u

static uint32_t pin_index(uint32_t mask)
{
    return (uint32_t)__builtin_ctz(mask);
}

static void t1_hal_data_drive(bool drive)
{
    uint32_t pos = pin_index(PADDLE_DIT) * 2u;
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    uint32_t m = PADDLE_DIT_PIO->MODER & ~(3u << pos);
    if (drive) {
        m |= (1u << pos);                       /* general purpose output (push-pull) */
    }
    PADDLE_DIT_PIO->MODER = m;
    if (!drive) {
        /* our own edges while sending must not look like a new request */
        __HAL_GPIO_EXTI_CLEAR_IT(PADDLE_DIT);
        NVIC_ClearPendingIRQ((PADDLE_DIT == GPIO_PIN_1) ? EXTI1_IRQn : EXTI0_IRQn);
    }
    if (!pm) {
        __enable_irq();
    }
}

static void t1_hal_data_write(bool high)
{
    PADDLE_DIT_PIO->BSRR = high ? PADDLE_DIT : ((uint32_t)PADDLE_DIT << 16);
}

static bool t1_hal_data_read(void)
{
    return (PADDLE_DIT_PIO->IDR & PADDLE_DIT) != 0u;
}

static bool s_t1_tunefet;   /* TUNE through an external N-MOSFET: drive high to pull the T1 ring down */

static void t1_hal_tune_write(bool active)
{
    if (s_t1_tunefet) {
        PADDLE_DAH_PIO->BSRR = active ? PADDLE_DAH : ((uint32_t)PADDLE_DAH << 16);
    } else {
        PADDLE_DAH_PIO->BSRR = active ? ((uint32_t)PADDLE_DAH << 16) : PADDLE_DAH;
    }
}

static uint32_t t1_hal_cycles(void)
{
    return DWT->CYCCNT;
}

static uint32_t t1_hal_irq_save(void)
{
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    return pm;
}

static void t1_hal_irq_restore(uint32_t pm)
{
    if (!pm) {
        __enable_irq();
    }
}

void UiV2Radio_ApplyKeyJackMode(void)
{
    GPIO_InitTypeDef g;
    memset(&g, 0, sizeof(g));
    g.Speed = GPIO_SPEED_FREQ_LOW;

    if (ts.ea2oy_key_jack != 0u) {
        s_t1_inited = false;
        ts.paddles_active = false;
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

        s_t1_tunefet = (ts.ea2oy_t1_tunefet != 0u);
        if (s_t1_tunefet) {
            /* TUNE through an external N-MOSFET (gate on the ring of the mcHF jack, drain to the T1 ring):
             * the T1 ring is referred to its 9 V battery and anything below that reads as "pressed",
             * so it must see a truly open switch. PE0 push-pull, low = released, high = TUNE. */
            HAL_GPIO_WritePin(PADDLE_DAH_PIO, PADDLE_DAH, GPIO_PIN_RESET);
            g.Pin  = PADDLE_DAH;
            g.Mode = GPIO_MODE_OUTPUT_PP;
            g.Pull = GPIO_NOPULL;
        } else {
            /* TUNE direct: open-drain output, released (high-Z, pull-up) */
            HAL_GPIO_WritePin(PADDLE_DAH_PIO, PADDLE_DAH, GPIO_PIN_SET);
            g.Pin  = PADDLE_DAH;
            g.Mode = GPIO_MODE_OUTPUT_OD;
            /* with the pull-up the radio feeds ~3.3 V (40 kOhm) into the T1 even when it is off */
            g.Pull = (ts.ea2oy_t1_tunepull == 1u) ? GPIO_NOPULL : GPIO_PULLUP;
        }
        HAL_GPIO_Init(PADDLE_DAH_PIO, &g);
        /* TUNE edges only go to the line log (ours and any the T1 might make) */
        EXTI->RTSR |= (uint32_t)PADDLE_DAH;
        EXTI->FTSR |= (uint32_t)PADDLE_DAH;
        EXTI->IMR  |= (uint32_t)PADDLE_DAH;

        /* DATA: input with pull-down, interrupt on both edges, push-pull when driven */
        HAL_GPIO_WritePin(PADDLE_DIT_PIO, PADDLE_DIT, GPIO_PIN_RESET);
        g.Pin  = PADDLE_DIT;
        g.Mode = GPIO_MODE_IT_RISING_FALLING;
        g.Pull = (ts.ea2oy_t1_datapull == 1u) ? GPIO_PULLUP : (ts.ea2oy_t1_datapull == 2u) ? GPIO_NOPULL : GPIO_PULLDOWN;
        HAL_GPIO_Init(PADDLE_DIT_PIO, &g);
        PADDLE_DIT_PIO->OTYPER &= ~(uint32_t)PADDLE_DIT;

        T1_Hal hal;
        memset(&hal, 0, sizeof(hal));
        hal.data_drive  = t1_hal_data_drive;
        hal.data_write  = t1_hal_data_write;
        hal.data_read   = t1_hal_data_read;
        hal.tune_write  = t1_hal_tune_write;
        hal.cycles      = t1_hal_cycles;
        hal.cyc_per_us  = SystemCoreClock / 1000000u;
        hal.irq_save    = t1_hal_irq_save;
        hal.irq_restore = t1_hal_irq_restore;
        T1_Init(&s_t1, &hal);

        uint8_t b = T1_BandFromFreqHz(df.tune_new);
        s_t1_last_band = b;
        T1_SetBand(&s_t1, b);
        s_t1_wake_pending = false;
        s_t1_inited = true;
    } else {
        if (s_t1_inited) {
            t1_hal_tune_write(false);
        }
        s_t1_inited = false;
        s_t1_last_band = 0xFFu;
        s_t1_wake_pending = false;
        g.Pin  = PADDLE_DAH | PADDLE_DIT;
        g.Mode = GPIO_MODE_IT_FALLING;
        g.Pull = GPIO_PULLUP;
        HAL_GPIO_Init(GPIOE, &g);
        ts.paddles_active = true;
    }
}

/* Line log: every DATA and TUNE edge with its time, for the debug command "t1 log" */
#define T1_LOG_N 64u
static volatile uint32_t s_t1_log_cyc[T1_LOG_N];
static volatile uint8_t  s_t1_log_what[T1_LOG_N];   /* bit1: 0 = DATA, 1 = TUNE; bit0: level after the edge */
static volatile uint32_t s_t1_log_n;

static void t1_log(uint8_t tune, uint8_t level)
{
    uint32_t i = s_t1_log_n;
    s_t1_log_cyc[i % T1_LOG_N]  = DWT->CYCCNT;
    s_t1_log_what[i % T1_LOG_N] = (uint8_t)((tune ? 2u : 0u) | (level ? 1u : 0u));
    s_t1_log_n = i + 1u;
}

void UiV2Radio_T1TuneEdgeIsr(void)
{
    if (!s_t1_inited || ts.ea2oy_key_jack == 0u) {
        return;
    }
    t1_log(1u, (PADDLE_DAH_PIO->IDR & PADDLE_DAH) ? 1u : 0u);
}

uint32_t UiV2Radio_T1LogCount(void) { return s_t1_log_n; }
void     UiV2Radio_T1LogClear(void) { s_t1_log_n = 0u; }
/* k = 0 oldest kept entry; returns 0 when out of range */
uint8_t UiV2Radio_T1LogGet(uint32_t k, uint32_t* cyc, uint8_t* tune, uint8_t* level)
{
    uint32_t n = s_t1_log_n, first = (n > T1_LOG_N) ? n - T1_LOG_N : 0u;
    if (first + k >= n) { return 0u; }
    uint32_t i = (first + k) % T1_LOG_N;
    if (cyc)   { *cyc = s_t1_log_cyc[i]; }
    if (tune)  { *tune = (s_t1_log_what[i] & 2u) ? 1u : 0u; }
    if (level) { *level = s_t1_log_what[i] & 1u; }
    return 1u;
}

/* debug: pull TUNE to ground for ms (no RF from the radio) */
uint8_t UiV2Radio_T1Pulse(uint32_t ms)
{
    if (ts.ea2oy_key_jack == 0u || ts.txrx_mode != TRX_MODE_RX || ms < 20u || ms > 3000u) {
        return 0u;
    }
    if (!s_t1_inited) {
        UiV2Radio_ApplyKeyJackMode();
    }
    s_t1_wake_pending = false;
    T1_TriggerTune(&s_t1, (uint16_t)ms);
    return 1u;
}

/* From the EXTI interrupt (both edges of DATA) while the jack is in T1 mode. */
void UiV2Radio_T1DataEdgeIsr(void)
{
    if (!s_t1_inited || ts.ea2oy_key_jack == 0u) {
        return;
    }
    t1_log(0u, (PADDLE_DIT_PIO->IDR & PADDLE_DIT) ? 1u : 0u);
    if (T1_DataEdgeIsr(&s_t1)) {
        uint32_t now = HAL_GetTick();
        s_t1.last_answer_ms = now ? now : 1u;
    }
}

void UiV2Radio_T1Poll(void)
{
    if (ts.ea2oy_key_jack == 0u) {
        return;
    }
    if (!s_t1_inited) {
        UiV2Radio_ApplyKeyJackMode();
        return;
    }
    if (ts.paddles_active) {
        ts.paddles_active = false;
    }
    uint8_t b = T1_BandFromFreqHz(df.tune_new);
    if (b != s_t1_last_band) {
        s_t1_last_band = b;
        T1_SetBand(&s_t1, b);
        /* "Seguir banda": wake the T1 up (tap, no tune) once the band has settled, so it asks for
         * the band and loads the settings it stored for it, without transmitting. */
        s_t1_wake_pending = (ts.ea2oy_t1_follow != 0u) && (b != T1_BAND_NONE);
        s_t1_band_change_ms = HAL_GetTick();
    }
    if (s_t1_wake_pending && (uint32_t)(HAL_GetTick() - s_t1_band_change_ms) >= T1_FOLLOW_DELAY_MS &&
        ts.txrx_mode == TRX_MODE_RX && !T1_TuneActive(&s_t1)) {
        s_t1_wake_pending = false;
        T1_TriggerTune(&s_t1, (ts.ea2oy_t1_follow >= 2u) ? T1_TUNE_PULSE_MS : T1_WAKE_PULSE_MS);
    }
    T1_Poll(&s_t1);
}

void UiV2Radio_T1StartTune(uint32_t freq_hz, uint8_t band_id)
{
    if (ts.ea2oy_key_jack == 0u) {
        return;
    }
    if (!s_t1_inited) {
        UiV2Radio_ApplyKeyJackMode();
    }
    uint8_t b = (band_id >= T1_BAND_160M && band_id <= T1_BAND_6M) ? band_id : T1_BandFromFreqHz(freq_hz);
    T1_SetBand(&s_t1, b);
    T1_SetOneShotBand(&s_t1, 0xFFu);    /* a bypass request that got no answer must not hit the tune */
    s_t1_wake_pending = false;
    /* Hold TUNE about 1/2 s like the T1 switch: it wakes, asks for the band (answered from the
     * EXTI interrupt) and then waits about 3 s for RF. The caller keys the carrier after the pulse. */
    T1_TriggerTune(&s_t1, T1_TUNE_PULSE_MS);
}

uint8_t UiV2Radio_IsT1Enabled(void)
{
    return (ts.ea2oy_key_jack != 0u) ? 1u : 0u;
}

/* Menu actions: wake the T1 with a tap (no tune, no RF from the radio) and answer its request with
 * the current band, or once with ID 12 (L and C to 0 = bypass until the next band answer). */
uint8_t UiV2Radio_T1SendBand(uint8_t bypass)
{
    if (ts.ea2oy_key_jack == 0u || ts.txrx_mode != TRX_MODE_RX) {
        return 0u;
    }
    if (!s_t1_inited) {
        UiV2Radio_ApplyKeyJackMode();
    }
    if (bypass) {
        T1_SetOneShotBand(&s_t1, T1_BAND_BYPASS);
    }
    s_t1_wake_pending = false;
    /* Full ~0.6 s hold: the manual only promises the band request after activation by the TUNE
     * signal held about 1/2 s. The T1 then waits about 3 s for RF and switches itself off; the radio
     * does not transmit. */
    T1_TriggerTune(&s_t1, T1_TUNE_PULSE_MS);
    uint32_t now = HAL_GetTick();
    s_t1_action_ms = now ? now : 1u;
    return 1u;
}

/* 0 = no action yet, 1 = waiting for the T1, 2 = answered, 3 = no request seen */
uint8_t UiV2Radio_T1ActionState(uint8_t* band_out)
{
    if (band_out) {
        *band_out = s_t1.last_sent;
    }
    if (s_t1_action_ms == 0u) {
        return 0u;
    }
    if (s_t1.last_answer_ms != 0u && (int32_t)(s_t1.last_answer_ms - s_t1_action_ms) >= 0) {
        return 2u;
    }
    if ((uint32_t)(HAL_GetTick() - s_t1_action_ms) < T1_ANSWER_WAIT_MS) {
        return 1u;
    }
    T1_SetOneShotBand(&s_t1, 0xFFu);    /* no request came: drop a pending bypass */
    return 3u;
}

uint8_t UiV2Radio_T1AnsweredSince(uint32_t tick_ms)
{
    uint32_t a = s_t1.last_answer_ms;
    return (a != 0u && (int32_t)(a - tick_ms) >= 0) ? 1u : 0u;
}

void UiV2Radio_T1GetStats(uint32_t* requests, uint32_t* answers, uint32_t* bad, uint8_t* last_band)
{
    if (requests)  { *requests  = s_t1.requests_seen; }
    if (answers)   { *answers   = s_t1.frames_sent; }
    if (bad)       { *bad       = s_t1.bad_pulses; }
    if (last_band) { *last_band = s_t1.last_sent; }
}

/* Live line diagnostics for the menu and the debug command */
void UiV2Radio_T1GetLine(uint8_t* data_hi, uint8_t* tune_hi, uint32_t* edges, uint32_t* hi_us, uint32_t* lo_us)
{
    if (data_hi) { *data_hi = (PADDLE_DIT_PIO->IDR & PADDLE_DIT) ? 1u : 0u; }
    if (tune_hi) { *tune_hi = (PADDLE_DAH_PIO->IDR & PADDLE_DAH) ? 1u : 0u; }
    if (edges)   { *edges = s_t1.edges; }
    if (hi_us)   { *hi_us = s_t1.last_high_us; }
    if (lo_us)   { *lo_us = s_t1.last_low_us; }
}

const char* UiV2Radio_T1BandName(uint8_t band_id)
{
    return T1_BandName(band_id);
}

float UiV2Radio_GetT1TargetWatts(void)
{
    static const float k_watts[4] = { 0.5f, 1.0f, 1.5f, 2.0f };
    uint8_t idx = ts.ea2oy_t1_watts;
    if (idx > 3u) { idx = 1u; }
    return k_watts[idx];
}

uint16_t UiV2Radio_GetBatAlarmMv(void)
{
    if (ts.ea2oy_bat_alarm == 0u) {
        return 0u;
    }
    uint8_t idx = ts.ea2oy_bat_alarm;
    if (idx > 21u) { idx = 6u; }
    return (uint16_t)(10400u + (uint16_t)idx * 100u);
}

void UiV2Radio_SetBatAlarmMv(uint16_t alarm_mv)
{
    if (alarm_mv == 0u) {
        ts.ea2oy_bat_alarm = 0u;
    } else if (alarm_mv <= 10500u) {
        ts.ea2oy_bat_alarm = 1u;
    } else if (alarm_mv >= 12500u) {
        ts.ea2oy_bat_alarm = 21u;
    } else {
        ts.ea2oy_bat_alarm = (uint8_t)((alarm_mv - 10400u + 50u) / 100u);
    }
}

uint8_t UiV2Radio_GetUiTheme(void)
{
    return (ts.ea2oy_ui_theme <= 2u) ? ts.ea2oy_ui_theme : 0u;
}

void UiV2Radio_SetUiTheme(uint8_t theme_idx)
{
    ts.ea2oy_ui_theme = (theme_idx <= 2u) ? theme_idx : 0u;
}

void UiV2Radio_RebootNoSave(void)
{
    Board_Reboot();
}

/* ================================================================ EA2OY Beta 2: scope touch */

void UiV2Radio_TouchTune(int col, int ncols)
{
    if (ncols <= 0 || sd.Slayout == NULL) {
        return;
    }
    if (col < 0) { col = 0; }
    if (col >= ncols) { col = ncols - 1; }
    const int sw = (sd.Slayout->scope.w > 0) ? (int)sd.Slayout->scope.w : 256;
    UiSpectrum_RefreshPixelParameters();
    if (!(sd.hz_per_pixel > 0.0f)) {
        return;   /* geometry not initialised yet */
    }
    /* map v2 column (inside the shown crop window) to the native scope coordinate system,
     * then reuse the native action */
    int32_t q = (int32_t)s_crop_lo + ((int32_t)col * (int32_t)s_crop_n + ncols / 2) / ncols;   /* 1/1024 */
    ts.tp->hr_x = (int16_t)(sd.Slayout->scope.x + (q * sw + 512) / 1024);
    UiAction_ChangeFrequencyByTouch();
}

void UiV2Radio_ZoomStep(int dir)
{
    if (dir < 0) {
        UiAction_ChangeSpectrumZoomLevelDown();
    } else {
        UiAction_ChangeSpectrumZoomLevelUp();
    }
}
