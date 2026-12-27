/* EA2OY fork - UHSDR radio/DSP/spectrum bridge for UI v2 (ABI-safe, no bool). GPLv3. */
#ifndef UI_V2_RADIO_H
#define UI_V2_RADIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct UiV2Radio_Snapshot {
    uint32_t freq_hz;
    uint32_t vfo_b_freq_hz;
    uint32_t tx_freq_hz;
    uint8_t  active_vfo;       /* 0=A, 1=B */
    uint8_t  split;
    uint8_t  tx_active;
    uint8_t  tune_active;

    uint8_t  dmod_mode;
    uint8_t  digital_mode;
    uint8_t  digi_lsb;
    uint8_t  cw_lsb;
    uint8_t  sam_sideband;

    uint8_t  nr_on;
    uint8_t  nr_strength;
    uint8_t  nb_on;
    uint8_t  nb_setting;
    uint8_t  notch_on;
    uint8_t  agc_mode;
    uint8_t  att_on;           /* 1 if rf_codec_gain < AUTO */
    uint8_t  rf_codec_gain;
    uint8_t  rx_gain_spkr;
    int16_t  agc_thresh;
    int16_t  rit_hz;

    uint8_t  enc_one_mode;
    uint8_t  enc_two_mode;
    uint8_t  enc_thr_mode;
    uint8_t  tx_power_level;
    uint8_t  tx_audio_source;
    uint8_t  tx_gain;
    uint8_t  cw_keyer_speed;
    uint16_t cw_sidetone_freq;
    uint8_t  cw_sidetone_gain;
    int16_t  tx_comp_level;
    uint8_t  cw_decoder_enable;

    uint16_t po_mw;
    uint16_t po_max_mw;
    uint16_t swr_x100;
    uint8_t  alc_pct;
    uint8_t  s_val;
    int16_t  s_dbm;
    uint8_t  s_count;

    uint16_t vbat_mv;
    uint8_t  undervoltage;
    uint8_t  inv_scroll;
    uint8_t  band_swap;

    uint16_t filter_bw_hz;
    int16_t  rx_filter_lo_hz;
    int16_t  rx_filter_hi_hz;
    char     filter_name[10];

    /* EA2OY Beta 2: real scope geometry (LO-centred, IF offset + zoom aware) */
    uint32_t spec_center_hz;
    uint32_t spec_span_hz;
    uint8_t  spec_magnify;
    uint16_t spec_crop_lo;   /* 1/1024 of the data width, see MainScreenState */
    uint16_t spec_crop_n;
    uint32_t spec_data_center_hz;   /* centre of the full (uncropped) scope data */
    uint32_t spec_fft_center_hz;    /* same, when the last spectrum frame was taken */
    float    spec_data_hzpp;        /* Hz per data pixel (256 px wide) */

    /* EA2OY Beta 2: native encoder boxes (what M1/M2/M3 selected), formatted like the native UI.
     * One cell per encoder = the function currently under that encoder. enc_min == enc_max: no bar. */
    char     enc_label[3][6];
    char     enc_value[3][8];
    int16_t  enc_num[3];
    int16_t  enc_min[3];
    int16_t  enc_max[3];
    char     enc_sec[3][9];    /* dimmed secondary box of the pair (native lower/upper box), "" = none */

    /* TX power (native UiDriver_Power2String of ts.power) */
    char     power_str[6];
    uint8_t  power_state;      /* 0 normal, 1 TX disabled, 2 power factor 0, 3 power reduced/modified */
    uint8_t  power_count;      /* number of native power levels */

    /* Tuning step / lock / dynamic tuning */
    uint32_t tuning_step_hz;
    uint8_t  step_temp;        /* press-and-hold (temporary) step */
    uint8_t  step_marker;      /* native FREQ_STEP_SHOW_MARKER */
    uint8_t  dyn_tune;
    uint8_t  freq_lock;

    /* Band / memory label */
    char     band_name[8];
    uint8_t  band_mode;
    char     mem_label[8];     /* "" (plain band memory), "CAT" or "Mnn" */

    /* TX meter selection (native ts.tx_meter_mode: 0 SWR, 1 AUDIO, 2 ALC) and audio peak */
    uint8_t  tx_meter_mode;
    uint8_t  audio_pct;

    /* DSP box text, TX disable, decoder, temperature */
    char     dsp_text[8];
    uint8_t  tx_disabled;
    char     tx_src[5];        /* native TX audio source label: MIC, L>L, L>R, DIG, DIQ */
    uint8_t  decoder;          /* 0 none, 1 RTTY, 2 PSK, 3 CW (native decoders that write TextMsg) */
    char     temp_str[8];      /* "" = no sensor / TCXO function off */
    uint8_t  tcxo_on;

    /* EA2OY gap-fix G2: native keyer F-key set (M1-hold) engaged -> the v2 softkeys
     * mirror the native keyer labels (macro captions, TXRX). Transient stack data. */
    uint8_t  keyer_active;
    uint8_t  keyer_buffered_tx;
    char     keyer_cap[3][8];  /* F1..F3 macro caption: recorded text / "empty" / "REC" */
} UiV2Radio_Snapshot;

/* Tune by touching the scope/waterfall: col in [0, ncols) across the v2 scope width.
 * Uses the native UHSDR logic (zoom-dependent step, AM 5 kHz, CW/digi marker offset, freq lock). */
void UiV2Radio_TouchTune(int col, int ncols);
/* Cycle scope zoom (native magnify levels). */
void UiV2Radio_ZoomStep(int dir);

/* Demod / Digital mode constants matching uhsdr_board.h / radio_management.h */
enum {
    UIV2_DEMOD_USB  = 0,
    UIV2_DEMOD_LSB  = 1,
    UIV2_DEMOD_CW   = 2,
    UIV2_DEMOD_AM   = 3,
    UIV2_DEMOD_SAM  = 4,
    UIV2_DEMOD_FM   = 5,
    UIV2_DEMOD_DIGI = 6
};

enum {
    UIV2_DIGI_NONE = 0,
    UIV2_DIGI_RTTY = 1,
    UIV2_DIGI_BPSK = 2,
    UIV2_DIGI_FT8  = 3,
    UIV2_DIGI_FT4  = 4,
    UIV2_DIGI_SSTV = 5,
    UIV2_DIGI_WEFAX = 6,
    UIV2_DIGI_NAVTEX = 7,
    UIV2_DIGI_WSPR = 8,
    UIV2_DIGI_BEACON = 9,
    UIV2_DIGI_FT2 = 10   /* mirrors DigitalMode_FT2 (appended in radio_management.h) */
    , UIV2_DIGI_JTTY = 11
    , UIV2_DIGI_LISTEN = 12
};

void     UiV2Radio_GetSnapshot(UiV2Radio_Snapshot* out);
uint32_t UiV2Radio_NowUs(void);

/* Spectrum / Waterfall feeds from sd */
void UiV2Radio_SpectrumNotify(uint8_t what); /* bit0 = spec, bit1 = wfall */
void UiV2Radio_GetSpectrum(const uint8_t** bins_out, uint16_t* len_out, uint32_t* seq_out);
void UiV2Radio_GetWaterfall(const uint8_t** ring_out, uint16_t* w_out, uint16_t* stride_out,
                            uint16_t* rows_out, uint16_t* head_out, uint32_t* seq_out);

/* Radio control actions */
void    UiV2Radio_ToggleSplit(void);
uint32_t    UiV2Radio_NowMs(void);                      /* HAL tick, monotonic ms (wraps after 49 days) */
uint32_t    UiV2Radio_DecoderText(char* out, int cap);  /* native decoder text line; returns change counter */
void        UiV2Radio_PowerLevelUp(void);               /* native UiAction_ChangePowerLevel */
void        UiV2Radio_EncoderKey(uint8_t enc, uint8_t hold);   /* native M1/M2/M3 press / hold */
void        UiV2Radio_SaveConfig(void);                 /* native UiAction_SaveConfigurationToMemory */
void        UiV2Radio_ToggleTxDisable(void);            /* native UiAction_ToggleTxDisable */
void        UiV2Radio_ToggleFreqLock(void);
void        UiV2Radio_KeyerKey(uint8_t key, uint8_t hold);     /* native keyer F1..F5 */
void        UiV2Radio_SetDigiMode(uint8_t digital_mode);
void        UiV2Radio_BlockTx(uint8_t on);              /* no RF from the PTT, the paddle or CAT while an application is open; the user's own block is another bit */
uint8_t     UiV2Radio_TxDisabled(void);
void        UiV2Radio_DigiSpeedNext(void);              /* PSK / RTTY speed, wraps */
void        UiV2Radio_RttyShiftNext(void);
void        UiV2Radio_DigiParams(float* baud, uint32_t* shift_hz);   /* of the active RTTY / PSK mode */
uint16_t    UiV2Radio_CwToneHz(void);                   /* tone of a centred CW signal */
void        UiV2Radio_CenterSignal(int offset_hz);      /* tune by the offset of the audio tone, either sideband */
void        UiV2Radio_MeterNext(void);                  /* native UiAction_ChangeLowerMeterUp */
/* Band selector data (native band table / band_enabled[]). idx order = native band_mode id. */
int         UiV2Radio_BandCount(void);
const char* UiV2Radio_BandName(int band_mode);
uint8_t     UiV2Radio_BandEnabled(int band_mode);
void        UiV2Radio_SelectBand(int band_mode);   /* native UiDriver_SelectBandMemory on the active VFO */
void        UiV2Radio_SelectCbBand(void);          /* EA2OY CB: tune the active VFO into the CB band (GEN carrier) */
void        UiV2Radio_FreqToKhz(void);             /* native UiAction_ChangeFrequencyToNextKhz */
void        UiV2Radio_PowerLevelDown(void);        /* long press on the power pill: one level down */
void    UiV2Radio_ToggleVfoAB(void);
void    UiV2Radio_CopyVfoAB(void);
void    UiV2Radio_ToggleTune(void);
void    UiV2Radio_ToggleVfoMem(void);      /* EA2OY G1: native memory-mode toggle (F3-hold action) */
void    UiV2Radio_SnapCarrier(void);       /* EA2OY G3: native F2 snap (sc.snap = 1) */
uint8_t UiV2Radio_LoStatus(void);          /* EA2OY G4: ts.last_lo_result for the v2 digit colours */
void    UiV2Radio_NextDemodMode(uint8_t alt);
void    UiV2Radio_SetFreqHz(uint32_t freq_hz);
/* memories: mode + dial, in RX only. 0 = refused */
uint8_t UiV2Radio_Recall(uint32_t freq_hz, uint8_t dmod, uint8_t digital_mode, uint8_t digi_lsb);
uint8_t UiV2Radio_IsDigiLsb(void);
void    UiV2Radio_SetSstvFreqHz(uint32_t freq_hz);      /* also sets the sideband SSTV uses there */
void    UiV2Radio_ApplyPendingFreq(void);
uint8_t UiV2Radio_IsTxAllowed(uint32_t freq_hz);
void    UiV2Radio_TxStart(void);
void    UiV2Radio_TxStop(void);
uint8_t UiV2Radio_IsTx(void);

/* SWR analyzer / T1 coupler hooks */
void    UiV2Radio_SetTxDrive(uint8_t tx_on, float drive_0_to_1);
uint8_t UiV2Radio_ReadCoupler(float* out_fwd_w, float* out_swr);
uint8_t UiV2Radio_GetBandBounds(uint32_t* min_hz, uint32_t* max_hz, uint32_t* center_hz);
uint32_t UiV2Radio_CouplerSeq(uint8_t restart);

/* Elecraft T1 ATU on KEY jack (PE1=DATA, PE0=TUNE) & EA2OY config helpers */
void    UiV2Radio_ApplyKeyJackMode(void);
void    UiV2Radio_T1Poll(void);
void    UiV2Radio_T1StartTune(uint32_t freq_hz, uint8_t band_id);
uint8_t UiV2Radio_IsT1Enabled(void);
void    UiV2Radio_T1DataEdgeIsr(void);
void    UiV2Radio_T1TuneEdgeIsr(void);
uint32_t UiV2Radio_T1LogCount(void);
void    UiV2Radio_T1LogClear(void);
uint8_t UiV2Radio_T1LogGet(uint32_t k, uint32_t* cyc, uint8_t* tune, uint8_t* level);
uint8_t UiV2Radio_T1Pulse(uint32_t ms);
uint8_t UiV2Radio_T1AnsweredSince(uint32_t tick_ms);
uint8_t UiV2Radio_T1SendBand(uint8_t bypass);
uint8_t UiV2Radio_T1ActionState(uint8_t* band_out);
void    UiV2Radio_T1GetStats(uint32_t* requests, uint32_t* answers, uint32_t* bad, uint8_t* last_band);
const char* UiV2Radio_T1BandName(uint8_t band_id);
void    UiV2Radio_T1GetLine(uint8_t* data_hi, uint8_t* tune_hi, uint32_t* edges, uint32_t* hi_us, uint32_t* lo_us);
float   UiV2Radio_GetT1TargetWatts(void);
uint16_t UiV2Radio_GetBatAlarmMv(void);
void    UiV2Radio_SetBatAlarmMv(uint16_t alarm_mv);
uint8_t UiV2Radio_GetUiTheme(void);
void    UiV2Radio_SetUiTheme(uint8_t theme_idx);
void    UiV2Radio_RebootNoSave(void);

/* Standard mode save/force/restore */
void UiV2Radio_SaveAndEnterDigiMode(uint8_t digital_mode, uint32_t freq_hz);
void UiV2Radio_RestoreSavedMode(void);
void UiV2Radio_SetUsbFreqHz(uint32_t freq_hz);
void UiV2Radio_SaveAndEnterUsbFreq(uint32_t freq_hz);

/* Quick Menu radio/DSP controls */
void UiV2Radio_AdjustNR(int delta);
void UiV2Radio_AdjustNB(int delta);
void UiV2Radio_AdjustAGC(int delta);
void UiV2Radio_AdjustFilter(int delta);
void UiV2Radio_AdjustPower(int delta);
void UiV2Radio_AdjustAttPre(int delta);
void UiV2Radio_AdjustCwWpm(int delta);
void UiV2Radio_AdjustCwDecoder(int delta);
void UiV2Radio_AdjustCwSidetone(int delta);
void UiV2Radio_AdjustDigiMode(int delta);
void UiV2Radio_PowerString(uint8_t power_level, char* out, int cap);

/* Menu v2 initialization bridge */
void UiV2Radio_InitMenuV2(void (*on_exit)(void*));

#ifdef __cplusplus
}
#endif

const uint32_t* UiV2Radio_GetWaterfallRowCenters(void);   /* FENIX: data centre (Hz) per waterfall row */
void UiV2Radio_ClearWaterfallRowCenters(void);
void UiV2Radio_StepChange(int dir);   /* FENIX: native tuning step up (+1) / down (-1) */
#endif /* UI_V2_RADIO_H */
