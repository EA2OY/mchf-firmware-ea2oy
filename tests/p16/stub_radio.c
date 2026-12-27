/* EA2OY fork - simulated radio for the interface tests: every UiV2Radio_* call acts on it and is noted. GPLv3. */
#include "stub_radio.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "audio_driver.h"
#include "uhsdr_digi_buffer.h"
#include "ff.h"
#include "fatfs.h"
#include "ui_v2_radio.h"
#include "menu_v2.h"
#include "overlay.h"
#include "gfx_theme.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

stub_ts_t ts; stub_df_t df; stub_ads_t ads; BandRegs vfo[VFO_MAX];
SimRadio sim;
#define NOTE() note(__func__)
static void note(const char* f) { sim.calls++; snprintf(sim.last, sizeof sim.last, "%s", strncmp(f, "UiV2Radio_", 10) ? f : f + 10); }

static const BandInfo k_bands[MAX_BAND_NUM] = {
    { 3500000, 300000, "80m", 0 }, { 5250000, 200000, "60m", 1 }, { 7000000, 200000, "40m", 2 }, { 10100000, 50000, "30m", 3 },
    { 14000000, 350000, "20m", 4 }, { 18068000, 100000, "17m", 5 }, { 21000000, 450000, "15m", 6 }, { 24890000, 100000, "12m", 7 },
    { 28000000, 1700000, "10m", 8 }, { 50000000, 2000000, "6m", 9 }, { 70000000, 500000, "4m", 10 }, { 144000000, 2000000, "2m", 11 },
    { 430000000, 10000000, "70cm", 12 }, { 1240000000, 60000000, "23cm", 13 }, { 135700, 2100, "2200m", 14 }, { 472000, 7000, "630m", 15 },
    { 1810000, 190000, "160m", 16 }, { 0, 0, "Gen", 17 } };
static const BandInfo* band_of(uint32_t f)
{
    for (int i = 0; i < MAX_BAND_NUM - 1; i++) { if (f >= k_bands[i].tune && f <= k_bands[i].tune + k_bands[i].size) { return &k_bands[i]; } }
    return &k_bands[BAND_MODE_GEN];
}
static void set_freq(uint32_t f) { df.tune_old = df.tune_new; df.tune_new = f; ts.band = band_of(f); }

void Sim_RadioReset(void)
{
    const uint32_t ms = sim.now_ms;
    memset(&sim, 0, sizeof sim); memset(&ts, 0, sizeof ts);
    sim.now_ms = ms;
    sim.nr = 1; sim.agc = 3; sim.power = 1; sim.wpm = 20; sim.filter = 2; sim.step = 100; sim.vfo_b = 7100000; sim.zoom = 1;
    sim.ntheme = 0; sim.load_swr = 1.35f; sim.s_dbm = -63; sim.vbat = 13600; sim.sidetone = 700;
    ts.cat_band_index = 255; ts.ser_eeprom_type = 1;
    for (int v = 0; v < VFO_MAX; v++) { for (int b = 0; b < MAX_BAND_NUM; b++) { vfo[v].band[b].dial_value = k_bands[b].tune + 50000; } }
    set_freq(14200000); df.tune_old = df.tune_new;
}

/* ---- the radio ---- */
static uint8_t  s_bins[256], s_ring[56 * 256];
static uint32_t s_rowc[56], s_spec_seq, s_wf_seq; static uint16_t s_head;
void Sim_Tick(uint32_t ms)
{
    sim.now_ms += ms;
    static uint32_t acc; acc += ms;
    if (acc < 60) { return; }
    acc = 0;
    static unsigned r = 1;
    s_head = (uint16_t)((s_head + 55) % 56);
    s_rowc[s_head] = df.tune_new;
    for (int i = 0; i < 256; i++) {
        r = r * 1103515245u + 12345u;
        float v = 28.0f + (float)((r >> 16) % 14);
        static const struct { int x; float a, w; } sig[] = { { 40, 90, 4 }, { 78, 150, 1.5f }, { 128, 170, 6 }, { 170, 60, 2 }, { 214, 120, 3 } };
        for (int k = 0; k < 5; k++) { const float d = ((float)i - sig[k].x) / sig[k].w; v += sig[k].a * expf(-d * d) * (0.7f + 0.3f * sinf((float)sim.now_ms * 0.003f + (float)k)); }
        if (v > 255) { v = 255; }
        s_bins[i] = (uint8_t)v; s_ring[s_head * 256 + i] = (uint8_t)(v / 4.1f);
    }
    s_spec_seq++; s_wf_seq++;
}
uint32_t UiV2Radio_NowMs(void) { return sim.now_ms; }
uint32_t UiV2Radio_NowUs(void) { return sim.now_ms * 1000u; }
uint32_t HAL_GetTick(void) { return sim.now_ms; }
void UiV2Radio_GetSpectrum(const uint8_t** b, uint16_t* n, uint32_t* s) { *b = s_bins; *n = 256; *s = s_spec_seq; }
void UiV2Radio_GetWaterfall(const uint8_t** ring, uint16_t* w, uint16_t* st, uint16_t* rows, uint16_t* head, uint32_t* seq)
{ *ring = s_ring; *w = 256; *st = 256; *rows = 56; *head = s_head; *seq = s_wf_seq; }
const uint32_t* UiV2Radio_GetWaterfallRowCenters(void) { return s_rowc; }

static const char* const k_filt[] = { "1.8k", "2.3k", "2.7k", "3.6k", "500 Hz" };
static const uint16_t k_filt_hz[] = { 1800, 2300, 2700, 3600, 500 };
static const char* const k_pow[] = { "FULL", "5W", "2W", "1W", "0.5W" };
void UiV2Radio_PowerString(uint8_t l, char* o, int cap) { snprintf(o, (size_t)cap, "%s", k_pow[l % 5]); }
void UiV2Radio_GetSnapshot(UiV2Radio_Snapshot* o)
{
    memset(o, 0, sizeof *o);
    o->freq_hz = df.tune_new; o->vfo_b_freq_hz = sim.vfo_b; o->tx_freq_hz = sim.split ? sim.vfo_b : df.tune_new;
    o->active_vfo = sim.vfo_sel; o->split = sim.split; o->tx_active = sim.tx; o->tune_active = ts.tune;
    o->dmod_mode = ts.dmod_mode; o->digital_mode = ts.digital_mode;
    o->nr_on = sim.nr; o->nb_on = sim.nb; o->nb_setting = sim.nb; o->nr_strength = 20; o->agc_mode = sim.agc; o->att_on = sim.att; o->rf_codec_gain = sim.att ? 5 : 9;
    o->tx_power_level = sim.power; o->power_count = 5; snprintf(o->power_str, sizeof o->power_str, "%s", k_pow[sim.power]);
    o->power_state = sim.tx_dis ? 1 : 0; o->tx_disabled = sim.tx_dis;
    o->cw_keyer_speed = sim.wpm; o->cw_sidetone_freq = sim.sidetone; o->cw_sidetone_gain = 5; o->cw_decoder_enable = sim.cwdec;
    if (sim.tx) { o->po_mw = 4600; o->swr_x100 = (uint16_t)(sim.load_swr * 100); o->alc_pct = 35; o->audio_pct = 60; }
    o->po_max_mw = 10000; o->tx_meter_mode = ts.tx_meter_mode;
    o->s_dbm = sim.s_dbm; { int v = 50 + (sim.s_dbm + 73); o->s_val = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v); } o->s_count = 20;
    o->vbat_mv = sim.vbat;
    o->filter_bw_hz = k_filt_hz[sim.filter]; snprintf(o->filter_name, sizeof o->filter_name, "%s", k_filt[sim.filter]);
    o->rx_filter_lo_hz = 200; o->rx_filter_hi_hz = (int16_t)(200 + k_filt_hz[sim.filter]);
    if (ts.dmod_mode == DEMOD_LSB) { o->rx_filter_lo_hz = (int16_t)-(200 + k_filt_hz[sim.filter]); o->rx_filter_hi_hz = -200; }
    o->spec_span_hz = 48000u / sim.zoom; o->spec_center_hz = o->spec_data_center_hz = o->spec_fft_center_hz = df.tune_new;
    o->spec_magnify = (uint8_t)(sim.zoom - 1); o->spec_data_hzpp = 48000.0f / (float)sim.zoom / 256.0f;
    static const char* const el[3][2] = { { "AF", "STG" }, { "RF", "NR" }, { "RIT", "WPM" } };
    for (int i = 0; i < 3; i++) {
        snprintf(o->enc_label[i], 6, "%s", el[i][sim.enc_sel[i] & 1]); snprintf(o->enc_sec[i], 9, "%s", el[i][(sim.enc_sel[i] & 1) ^ 1]);
        o->enc_num[i] = sim.enc_val[i]; o->enc_max[i] = 30; snprintf(o->enc_value[i], 8, "%d", sim.enc_val[i]);
    }
    o->tuning_step_hz = sim.step; o->freq_lock = sim.lock;
    snprintf(o->band_name, sizeof o->band_name, "%s", ts.band->name); o->band_mode = (uint8_t)ts.band->band_mode;
    if (ts.vfo_mem_flag) { snprintf(o->mem_label, 8, "M04"); }
    snprintf(o->dsp_text, 8, sim.nr ? "NR" : "OFF"); snprintf(o->tx_src, 5, "MIC"); snprintf(o->temp_str, 8, "41C"); o->tcxo_on = 1;
    o->decoder = (ts.dmod_mode == DEMOD_CW && sim.cwdec) ? 3 : is_demod_rtty() ? 1 : is_demod_psk() ? 2 : 0;
    o->keyer_active = ts.keyer_mode.active;
}
uint32_t UiV2Radio_DecoderText(char* o, int cap) { snprintf(o, (size_t)cap, "CQ CQ DE EA1XYZ EA1XYZ PSE K"); return 1; }
void UiV2Radio_TouchTune(int c, int n) { NOTE(); set_freq((uint32_t)((int)df.tune_new + (c - n / 2) * (48000 / (int)sim.zoom) / n)); }
void UiV2Radio_ZoomStep(int d) { NOTE(); (void)d; sim.zoom = sim.zoom >= 32 ? 1 : sim.zoom * 2; }
void UiV2Radio_ToggleSplit(void) { NOTE(); sim.split ^= 1; }
void UiV2Radio_PowerLevelUp(void) { NOTE(); sim.power = (uint8_t)((sim.power + 1) % 5); }
void UiV2Radio_PowerLevelDown(void) { NOTE(); sim.power = (uint8_t)((sim.power + 4) % 5); }
void UiV2Radio_EncoderKey(uint8_t e, uint8_t h) { NOTE(); (void)h; if (e < 3) { sim.enc_sel[e]++; } }
void UiV2Radio_SaveConfig(void) { NOTE(); sim.saves++; }
void UiV2Radio_ToggleTxDisable(void) { NOTE(); sim.tx_dis ^= 1; }
void UiV2Radio_BlockTx(uint8_t on) { if (on) { sim.tx_dis |= 16; } else { sim.tx_dis &= (uint8_t)~16; } }
void UiV2Radio_MeterNext(void) { NOTE(); ts.tx_meter_mode = (uint8_t)((ts.tx_meter_mode + 1) % 3); }
const char* UiV2Radio_BandName(int b) { return (b >= 0 && b < MAX_BAND_NUM) ? k_bands[b].name : ""; }
uint8_t UiV2Radio_BandEnabled(int b) { return (uint8_t)(b <= BAND_MODE_10 || b == BAND_MODE_160); }
void UiV2Radio_SelectBand(int b) { NOTE(); UiDriver_SelectBandMemory(VFO_A, (uint8_t)b); }
void UiDriver_SelectBandMemory(vfo_name_t v, uint8_t b) { NOTE(); set_freq(vfo[v].band[b].dial_value); }
void UiV2Radio_SelectCbBand(void) { NOTE(); set_freq(27185000); }
void UiV2Radio_FreqToKhz(void) { NOTE(); set_freq(df.tune_new / 1000 * 1000); }
void UiV2Radio_ToggleVfoAB(void) { NOTE(); const uint32_t f = df.tune_new; set_freq(sim.vfo_b); sim.vfo_b = f; sim.vfo_sel ^= 1; }
void UiV2Radio_CopyVfoAB(void) { NOTE(); sim.vfo_b = df.tune_new; }
void UiV2Radio_ToggleTune(void) { NOTE(); ts.tune = !ts.tune; sim.tx = ts.tune; if (sim.tx) { sim.tx_count++; } }
void UiV2Radio_ToggleVfoMem(void) { NOTE(); ts.vfo_mem_flag ^= 1; }
void UiV2Radio_SnapCarrier(void) { NOTE(); }
uint8_t UiV2Radio_LoStatus(void) { return 0; }
void UiV2Radio_NextDemodMode(uint8_t a) { NOTE(); (void)a; ts.dmod_mode = (uint8_t)((ts.dmod_mode + 1) % 6); }
void UiV2Radio_SetFreqHz(uint32_t f) { NOTE(); set_freq(f); }
uint8_t UiV2Radio_Recall(uint32_t f, uint8_t dm, uint8_t dig, uint8_t l) { NOTE(); (void)l; if (sim.tx) { return 0; } set_freq(f); ts.dmod_mode = dm; ts.digital_mode = dig; return 1; }
uint8_t UiV2Radio_IsDigiLsb(void) { return 0; }
void UiV2Radio_SetSstvFreqHz(uint32_t f) { NOTE(); set_freq(f); }
uint8_t UiV2Radio_IsTxAllowed(uint32_t f) { (void)f; return sim.tx_dis ? 0 : 1; }
void UiV2Radio_TxStart(void) { NOTE(); if (!sim.tx) { sim.tx_count++; } sim.tx = 1; ts.txrx_mode = TRX_MODE_TX; }
void UiV2Radio_TxStop(void) { NOTE(); sim.tx = 0; ts.tune = false; ts.txrx_mode = TRX_MODE_RX; }
uint8_t UiV2Radio_IsTx(void) { return sim.tx; }
void UiV2Radio_SetTxDrive(uint8_t on, float d) { if ((on != 0) != (sim.tx != 0)) { note(on ? "TxDriveOn" : "TxDriveOff"); if (on) { sim.tx_count++; } } sim.tx = on ? 1 : 0; sim.drive = d; ts.txrx_mode = on ? TRX_MODE_TX : TRX_MODE_RX; }
uint8_t UiV2Radio_ReadCoupler(float* f, float* s)
{
    if (!sim.tx) { *f = 0; *s = 0; return 0; }
    const uint32_t f0 = k_bands[BAND_MODE_20].tune + 175000;
    *f = 12.0f * sim.drive * sim.drive; *s = sim.load_swr + fabsf((float)df.tune_new - (float)f0) / 90000.0f;
    if (*f < 0.25f) { *s = 0; }
    return 1;
}
uint32_t UiV2Radio_CouplerSeq(uint8_t r) { static uint32_t t0; if (r) { t0 = sim.now_ms; } return sim.now_ms / 15u + 0u * t0; }
uint8_t UiV2Radio_GetBandBounds(uint32_t* a, uint32_t* b, uint32_t* c)
{ const BandInfo* i = ts.band; *c = df.tune_new; if (i->band_mode == BAND_MODE_GEN) { *a = *b = 0; return 0; } *a = i->tune; *b = i->tune + i->size; return 1; }
void UiV2Radio_T1StartTune(uint32_t f, uint8_t b) { NOTE(); (void)f; (void)b; }
uint8_t UiV2Radio_IsT1Enabled(void) { return sim.t1; }
uint8_t UiV2Radio_T1AnsweredSince(uint32_t t) { (void)t; return 1; }
float UiV2Radio_GetT1TargetWatts(void) { return 1.0f; }
uint16_t UiV2Radio_GetBatAlarmMv(void) { return 11000; }
void UiV2Radio_SetBatAlarmMv(uint16_t m) { note("SetBatAlarmMv"); (void)m; }
uint8_t UiV2Radio_GetUiTheme(void) { return sim.ntheme; }
void UiV2Radio_SetUiTheme(uint8_t t) { NOTE(); sim.ntheme = (uint8_t)(t % GFX_THEME_COUNT); Gfx_SetTheme(sim.ntheme); }
void UiV2Radio_RebootNoSave(void) { NOTE(); }
void UiV2Radio_SaveAndEnterDigiMode(uint8_t d, uint32_t f)
{ NOTE(); if (!sim.saved) { sim.saved = 1; sim.sv_dmod = ts.dmod_mode; sim.sv_digi = ts.digital_mode; sim.sv_freq = df.tune_new; } ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = d; set_freq(f); }
void UiV2Radio_SaveAndEnterUsbFreq(uint32_t f)
{ NOTE(); if (!sim.saved) { sim.saved = 1; sim.sv_dmod = ts.dmod_mode; sim.sv_digi = ts.digital_mode; sim.sv_freq = df.tune_new; } ts.dmod_mode = DEMOD_USB; set_freq(f); }
void UiV2Radio_RestoreSavedMode(void) { NOTE(); if (sim.saved) { sim.saved = 0; ts.dmod_mode = sim.sv_dmod; ts.digital_mode = sim.sv_digi; set_freq(sim.sv_freq); } }
static uint8_t adj(uint8_t v, int d, int n) { return (uint8_t)(((int)v + (d ? d : 1) % n + n) % n); }
void UiV2Radio_AdjustNR(int d) { NOTE(); sim.nr = adj(sim.nr, d, 2); }
void UiV2Radio_AdjustNB(int d) { NOTE(); sim.nb = adj(sim.nb, d, 2); }
void UiV2Radio_AdjustAGC(int d) { NOTE(); sim.agc = adj(sim.agc, d, 6); }
void UiV2Radio_AdjustFilter(int d) { NOTE(); sim.filter = adj(sim.filter, d, 5); }
void UiV2Radio_AdjustPower(int d) { NOTE(); sim.power = adj(sim.power, d, 5); }
void UiV2Radio_AdjustAttPre(int d) { NOTE(); sim.att = adj(sim.att, d, 2); }
void UiV2Radio_AdjustCwWpm(int d) { NOTE(); sim.wpm = (uint8_t)(sim.wpm + d); }
void UiV2Radio_AdjustCwDecoder(int d) { NOTE(); (void)d; sim.cwdec ^= 1; }
void UiV2Radio_AdjustCwSidetone(int d) { NOTE(); sim.sidetone = (uint16_t)(sim.sidetone + 10 * d); }
void UiV2Radio_AdjustDigiMode(int d) { NOTE(); static const uint8_t m[] = { DigitalMode_RTTY, DigitalMode_BPSK, DigitalMode_NAVTEX }; int i = 0; for (int k = 0; k < 3; k++) { if (m[k] == ts.digital_mode) { i = k; } } ts.digital_mode = m[(i + d + 3) % 3]; }
void UiV2Radio_ToggleFreqLock(void) { NOTE(); sim.lock ^= 1; }
void UiV2Radio_KeyerKey(uint8_t k, uint8_t h) { NOTE(); (void)k; (void)h; }
uint8_t UiV2Radio_TxDisabled(void) { return sim.tx_dis; }
void UiV2Radio_SetDigiMode(uint8_t m) { NOTE(); ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = m; }
static uint8_t s_rsp, s_rsh, s_psp;
void UiV2Radio_DigiSpeedNext(void) { NOTE(); if (ts.digital_mode == DigitalMode_BPSK) { s_psp = (uint8_t)((s_psp + 1) % 3); } else { s_rsp ^= 1; } }
void UiV2Radio_RttyShiftNext(void) { NOTE(); s_rsh = (uint8_t)((s_rsh + 1) % 3); }
void UiV2Radio_DigiParams(float* b, uint32_t* s) { static const float p[] = { 31.25f, 62.5f, 125.0f }, r[] = { 45.45f, 50.0f }; static const uint32_t sh[] = { 170, 450, 850 }; const bool psk = ts.digital_mode == DigitalMode_BPSK; *b = psk ? p[s_psp] : r[s_rsp]; *s = psk ? 0 : sh[s_rsh]; }
uint16_t UiV2Radio_CwToneHz(void) { return 750; }
void UiV2Radio_CenterSignal(int o) { NOTE(); set_freq((uint32_t)((int)df.tune_new + o)); }
void UiV2Radio_StepChange(int d) { NOTE(); if (d > 0) { sim.step = sim.step >= 100000 ? 10 : sim.step * 10; } else { sim.step = sim.step <= 10 ? 100000 : sim.step / 10; } }

/* ---- native menu: a few rows are enough, the real tree is tested in p3 ---- */
static int s_mval[12];
static bool m_entry(void* c, uint16_t g, int r, MenuV2Entry* o)
{
    static const char* const root[] = { "Standard Menu", "Display Menu", "CW Mode Settings", "FENIX EA2OY" };
    static const char* const it[] = { "Digital Mode", "DSP NR Strength", "RX/TX Freq Xlate", "Spectrum Speed", "Waterfall Contrast", "Backlight", "TCXO Off/On/Stop", "Menu Timeout", "Tone Burst", "Beep Volume", "CAT Mode", "Step Size Marker" };
    (void)c; memset(o, 0, sizeof *o); o->enabled = true;
    if (g == 0) { if (r >= 4) { return false; } o->kind = MENUV2_KIND_GROUP; o->number = (uint16_t)(r + 1); o->label = root[r]; return true; }
    if (r >= 12) { return false; }
    o->kind = MENUV2_KIND_ITEM; o->number = (uint16_t)r; o->menuId = g; o->label = it[r]; return true;
}
static void m_eval(void* c, uint16_t sel, MenuV2Mode_t m, int row, int var, char* op, int cap, const char** t, uint32_t* clr)
{ (void)c; (void)row; (void)t; (void)clr; if (m == MENUV2_MODE_CHANGE) { note("MenuItem"); s_mval[sel % 12] += var; } if (m == MENUV2_MODE_SETDEFAULT) { note("MenuDefault"); s_mval[sel % 12] = 0; } snprintf(op, (size_t)cap, "%d", s_mval[sel % 12]); }
void UiV2Radio_InitMenuV2(void (*on_exit)(void*))
{ static MenuV2Backend b; b.root_title = "Menu"; b.get_entry = m_entry; b.eval_item = m_eval; b.on_exit = on_exit; MenuV2_Init(&b); }

/* ---- shared memory; pointers are twice as wide on the PC, so the blocks are bigger here ---- */
static uint64_t s_ovl[96 * 1024 / 8], s_sram[96 * 1024 / 8]; static uint8_t s_owner;
void* Overlay_Acquire(uint8_t o, uint32_t* n) { if (!o || (s_owner && s_owner != o)) { if (n) { *n = 0; } return NULL; } s_owner = o; if (n) { *n = sizeof s_ovl; } return s_ovl; }
void Overlay_Release(uint8_t o) { if (o && o == s_owner) { memset(s_ovl, 0, sizeof s_ovl); s_owner = 0; } }
uint8_t Overlay_IsActive(void) { return s_owner != 0; }
uint8_t Overlay_Owner(void) { return s_owner; }
void* Overlay_GetFtxSram(uint32_t* n) { if (n) { *n = sizeof s_sram; } return s_sram; }

/* ---- core odds and ends ---- */
vfo_name_t get_active_vfo(void) { return VFO_A; }
bool Board_PttDahLinePressed(void) { return false; }
void Codec_MicInRx(bool on) { (void)on; }
uint16_t ConfigStorage_CopyArray2Serial(uint32_t a, const uint8_t* b, uint16_t n) { NOTE(); (void)a; (void)b; (void)n; return 0; }
int32_t DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t s) { (void)c; (void)s; note("DigiTxChar"); return 1; }
void DigiModes_TxBufferReset(void) { }
bool RadioManagement_IsTxDisabled(void) { return sim.tx_dis != 0; }
uint32_t RadioManagement_GetTXDialFrequency(void) { return df.tune_new; }
void RadioManagement_Request_TxOn(void) { UiV2Radio_TxStart(); }
void RadioManagement_Request_TxOff(void) { UiV2Radio_TxStop(); }
void RadioManagement_MuteTemporarilyRxAudio(void) { }

/* ---- memory stick: only what the SSTV transmitter lists ---- */
char USBH_Path[4] = "0:/";
FRESULT f_open(FIL* f, const char* p, unsigned char m) { (void)m; f->fp = fopen(!strncmp(p, "0:/", 3) ? p + 3 : p, "rb"); return f->fp ? FR_OK : FR_INT_ERR; }
FRESULT f_close(FIL* f) { if (f->fp) { fclose((FILE*)f->fp); f->fp = NULL; } return FR_OK; }
FRESULT f_read(FIL* f, void* b, UINT n, UINT* r) { *r = (UINT)fread(b, 1, n, (FILE*)f->fp); return FR_OK; }
FRESULT f_lseek(FIL* f, UINT o) { return fseek((FILE*)f->fp, (long)o, SEEK_SET) == 0 ? FR_OK : FR_INT_ERR; }
FRESULT f_opendir(DIR* d, const char* p) { (void)p; d->fake_idx = 0; return FR_OK; }
FRESULT f_readdir(DIR* d, FILINFO* i)
{ static const char* const n[] = { "SST001.BMP", "CQ.BMP", "FENIX.BMP", "TARJETA.BMP" }; if (d->fake_idx >= 4) { i->fname[0] = 0; return FR_OK; } snprintf(i->fname, 13, "%s", n[d->fake_idx++]); i->fattrib = 0; return FR_OK; }
FRESULT f_closedir(DIR* d) { d->fake_idx = -1; return FR_OK; }
volatile int32_t g_enc_inject[4];
void UiDriver_InjectKey(uint8_t id, uint8_t hold) { (void)id; (void)hold; NOTE(); }
