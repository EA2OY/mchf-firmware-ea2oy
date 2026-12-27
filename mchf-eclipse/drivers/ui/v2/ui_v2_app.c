/* EA2OY fork - UI v2 central coordinator, Apps Launcher, SSTV/WEFAX, WSPR/Beacon, Timesync UI. GPLv3. */
/* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#include "uhsdr_board.h"        /* HAL_GetTick, ts */
#include "radio_management.h"   /* EA2OY CB: ts/df/vfo for the BAND± CB cycle */
#include "ui_driver.h"          /* EA2OY CB: UiDriver_SelectBandMemory */
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "cb_band.h"            /* EA2OY CB band */
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "overlay.h"
#include "screen.h"
#include "screen_main.h"
#include "osd.h"
#include "band_sel.h"
#include "menu_v2.h"
#include "quick_menu.h"
#include "bandplan_iaru_r1.h"

#include "timesync.h"
#include "timesync_util.h"
#include "timesync_wizard.h"
#include "ftx.h"
#include "ftx_qso.h"
#include "ftx_ops.h"
#include "screen_ftx.h"
#include "sstv.h"
#include "sstv_tx_screen.h"
#include "screen_jtty.h"
#include "contest.h"
#include "screen_contest.h"
#include "screen_voice.h"
#include "screen_memories.h"
#include "text_edit.h"
#include "voice_tx.h"
#include "voice_rec.h"
#include "ui_v2_kbd.h"
#include "wefax.h"
#include "fax_app.h"
#include "morse_app.h"
#include "digitext.h"
#include "digitext_view.h"
#include "cw2.h"
#include "navtex.h"
#include "psk_afc.h"
#include "wspr.h"
#include "listen_apps.h"
#include "screen_texts.h"
#include "beacon.h"
#include "elecraft_t1.h"
#include "tools_screens.h"
#include "bmp_stream.h"
#include "qso_log.h"
#include "log_util.h"
#include "log_fs.h"
#include "log_usb.h"
#include "log_storage.h"
#include "station_id.h"

#include "../../../hardware/uhsdr_keypad.h"

#include <stdio.h>
#include <string.h>

#define EA2OY_CFG_EEPROM_ADDR 0x1880u

/* EEPROM areas (FENIX.md, section 4) must not overlap: callsign 0x1880, contest 0x18C0, 96k mark 0x18F0 */
_Static_assert(EA2OY_CFG_EEPROM_ADDR + 32u <= CONTEST_EE_ADDR && CONTEST_EE_ADDR + 32u <= 0x18F0u, "EEPROM map");
_Static_assert((int)UIV2_DIGI_JTTY == (int)DigitalMode_JTTY && (int)UIV2_DIGI_LISTEN == (int)DigitalMode_LISTEN, "digital mode numbers");

static bool s_uiv2_active;
/* Empty from the factory: each operator sets their own, and FT8/WSPR/beacon do not transmit until then. */
static char s_my_call[12];
static char s_my_grid[8];
static bool s_station_dirty;

/* Pending mode launch after TimesyncWizard completes */
typedef enum {
    PEND_NONE = 0,
    PEND_FT8,
    PEND_FT4,
    PEND_FT2,
    PEND_WSPR,
    PEND_PROP,
    PEND_WSPR_RX,
    PEND_IBP
} PendingApp_t;
static PendingApp_t s_pending_app;
static uint32_t     s_pend_freq;           /* dial to come back to: the wizard may tune to RWM / WWV */
static int8_t       s_wb_return_band = -1; /* WSPR band chosen before the wizard */

/* Active standard-frequency mode for Band+/- jumping */
typedef enum {
    STD_MODE_NONE = 0,
    STD_MODE_FT8,
    STD_MODE_FT4,
    STD_MODE_FT2,
    STD_MODE_SSTV,
    STD_MODE_WSPR,
    STD_MODE_NAVTEX,
    STD_MODE_JTTY,
    STD_MODE_DSC
} StdFreqMode_t;

/* ftx protocol -> standard-frequency mode / digital-mode id (FT8/FT4 unchanged; FT2 added) */
static StdFreqMode_t std_mode_for_proto(ftx_proto_t p)
{
    if (p == FTX_FT2) { return STD_MODE_FT2; }
    if (p == FTX_FT4) { return STD_MODE_FT4; }
    return STD_MODE_FT8;
}

static uint8_t digi_id_for_proto(ftx_proto_t p)
{
    if (p == FTX_FT2) { return UIV2_DIGI_FT2; }
    if (p == FTX_FT4) { return UIV2_DIGI_FT4; }
    return UIV2_DIGI_FT8;
}

static const uint32_t k_ft8_freqs[] = {
    1840000u, 3573000u, 5357000u, 7074000u, 10136000u,
    14074000u, 18100000u, 21074000u, 24915000u, 28074000u
};
static const uint32_t k_ft4_freqs[] = {
    3575000u, 7047500u, 10140000u, 14080000u,
    18104000u, 21140000u, 24919000u, 28180000u
};
/* FT2 dial frequencies in common use (published amateur tables). Not the FT8 ones: FT2 on an FT8
 * channel disturbs every station there and nobody can answer. */
static const uint32_t k_ft2_freqs[] = {
    1843000u, 3578000u, 5360000u, 7052000u, 10144000u,
    14084000u, 18108000u, 21144000u, 24923000u, 28184000u
};
/* JTTY: the first four are the ones in use in the WSJT-X 3.2 tests; 15 and 10 m are our choice (nothing published yet) */
static const uint32_t k_jtty_freqs[] = { 1838000u, 3575000u, 7090000u, 14090000u, 21090000u, 28090000u };
/* IARU R1 image centres of activity */
static const uint32_t k_sstv_freqs[] = {
    3735000u, 7165000u, 14230000u, 21340000u, 28680000u
};
static const uint32_t k_wspr_freqs[] = {
    1836600u, 3568600u, 7038600u, 10138700u, 14095600u,
    18104600u, 21094600u, 24924600u, 28124600u
};
/* USB dial: channel (4209.5 kHz) minus the 1700 Hz centre the decoder listens at */
static const uint32_t k_navtex_freqs[] = { 4207800u };
/* DSC distress and safety channels: 2187.5, 4207.5, 6312, 8414.5, 12577 and 16804.5 kHz */
static const uint32_t k_dsc_freqs[] = {
    2187500u - DSC_CENTRE_HZ, 4207500u - DSC_CENTRE_HZ, 6312000u - DSC_CENTRE_HZ,
    8414500u - DSC_CENTRE_HZ, 12577000u - DSC_CENTRE_HZ, 16804500u - DSC_CENTRE_HZ
};

typedef struct {
    const uint32_t* freqs;
    uint8_t         count;
    uint8_t         def_idx;
} StdFreqTable;

static StdFreqTable get_std_table(StdFreqMode_t m)
{
    switch (m) {
    case STD_MODE_FT8:    return (StdFreqTable){ k_ft8_freqs,    10u, 5u };
    case STD_MODE_FT4:    return (StdFreqTable){ k_ft4_freqs,     8u, 3u };
    case STD_MODE_FT2:    return (StdFreqTable){ k_ft2_freqs,    10u, 5u };
    case STD_MODE_SSTV:   return (StdFreqTable){ k_sstv_freqs,    5u, 2u };
    case STD_MODE_WSPR:   return (StdFreqTable){ k_wspr_freqs,    9u, 4u };
    case STD_MODE_NAVTEX: return (StdFreqTable){ k_navtex_freqs,  1u, 0u };
    case STD_MODE_JTTY:   return (StdFreqTable){ k_jtty_freqs,    6u, 3u };
    case STD_MODE_DSC:    return (StdFreqTable){ k_dsc_freqs,     6u, 3u };
    default:              return (StdFreqTable){ NULL,            0u, 0u };
    }
}

static uint8_t band_id_for_freq(uint32_t hz)
{
    if (hz >=  1800000u && hz <=  2000000u) { return 0u; }  /* 160m */
    if (hz >=  3500000u && hz <=  4000000u) { return 1u; }  /* 80m */
    if (hz >=  5000000u && hz <=  5500000u) { return 2u; }  /* 60m */
    if (hz >=  7000000u && hz <=  7300000u) { return 3u; }  /* 40m */
    if (hz >= 10100000u && hz <= 10200000u) { return 4u; }  /* 30m */
    if (hz >= 14000000u && hz <= 14350000u) { return 5u; }  /* 20m */
    if (hz >= 18068000u && hz <= 18200000u) { return 6u; }  /* 17m */
    if (hz >= 21000000u && hz <= 21450000u) { return 7u; }  /* 15m */
    if (hz >= 24890000u && hz <= 24990000u) { return 8u; }  /* 12m */
    if (hz >= 28000000u && hz <= 29700000u) { return 9u; }  /* 10m */
    return 0xFFu;
}

static uint32_t std_freq_for_band(StdFreqMode_t m, uint32_t cur_freq_hz)
{
    StdFreqTable t = get_std_table(m);
    if (!t.freqs || t.count == 0u) { return cur_freq_hz; }
    uint8_t cur_b = band_id_for_freq(cur_freq_hz);
    if (cur_b != 0xFFu) {
        for (uint8_t i = 0u; i < t.count; i++) {
            if (band_id_for_freq(t.freqs[i]) == cur_b) {
                return t.freqs[i];
            }
        }
    }
    return t.freqs[t.def_idx];
}

static uint32_t std_freq_step(StdFreqMode_t m, uint32_t cur_freq_hz, int dir)
{
    StdFreqTable t = get_std_table(m);
    if (!t.freqs || t.count == 0u) { return cur_freq_hz; }
    int best = (int)t.def_idx;
    uint32_t best_diff = 0xFFFFFFFFu;
    for (uint8_t i = 0u; i < t.count; i++) {
        uint32_t d = (cur_freq_hz >= t.freqs[i]) ? (cur_freq_hz - t.freqs[i]) : (t.freqs[i] - cur_freq_hz);
        if (d < best_diff) {
            best_diff = d;
            best = (int)i;
        }
    }
    int nxt = (best + ((dir >= 0) ? 1 : -1) + (int)t.count) % (int)t.count;
    return t.freqs[nxt];
}

static StdFreqMode_t active_std_mode(const UiV2Radio_Snapshot* snap)
{
    const Screen* cs = Screen_Current();
    if (cs == &FtxScreen) {
        return std_mode_for_proto((ftx_proto_t)ScreenFtx_State()->proto);
    }
    if (cs == &Jtty_Screen) {
        return STD_MODE_JTTY;
    }
    if (cs == &SstvWefax_Screen || cs == &FaxList_Screen) {
        return STD_MODE_NONE;                                 /* its own steps, see UiV2_OnKey */
    }
    if (cs == &SstvTx_Screen) {
        return STD_MODE_SSTV;
    }
    if (cs == &WsprBeacon_Screen || cs == &WsprRx_Screen) {
        return STD_MODE_WSPR;
    }
    if (cs == &DigiTextView_Screen && DigiTextView_Mode() == DTV_MODE_DSC) {
        return STD_MODE_DSC;
    }
    if (cs == &DigiTextView_Screen && DigiTextView_Mode() == DTV_MODE_NAVTEX) {
        return STD_MODE_NAVTEX;
    }
    if (snap && snap->dmod_mode == UIV2_DEMOD_DIGI) {
        switch (snap->digital_mode) {
        case UIV2_DIGI_FT8:    return STD_MODE_FT8;
        case UIV2_DIGI_FT4:    return STD_MODE_FT4;
        case UIV2_DIGI_FT2:    return STD_MODE_FT2;
        case UIV2_DIGI_SSTV:   return STD_MODE_SSTV;
        case UIV2_DIGI_WSPR:   return STD_MODE_WSPR;
        case UIV2_DIGI_NAVTEX: return STD_MODE_NAVTEX;
        default: break;
        }
    }
    return STD_MODE_NONE;
}

/* ================================================================ Helpers */

static int softkey_hit(int x, int y)
{
    if (y < WIDGET_SOFTKEY_Y || y >= GFX_SCR_H) {
        return -1;
    }
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) {
        int kx = 1 + i * (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (x >= kx && x < kx + WIDGET_SOFTKEY_W) {
            return i;
        }
    }
    return -1;
}

static void format_utc_clock(uint64_t utc_ms, char out[16])
{
    if (Timesync_Source() == TSRC_NONE) {
        snprintf(out, 16u, "--:--:--Z");
        return;
    }
    tsu_civil_t civ;
    Tsu_MsToCivil(utc_ms, &civ);
    snprintf(out, 16u, "%02u:%02u:%02uZ",
             (unsigned)civ.hour, (unsigned)civ.min, (unsigned)civ.sec);
}

static const char* demod_pill_text(const UiV2Radio_Snapshot* s)
{
    switch (s->dmod_mode) {
    case UIV2_DEMOD_USB:  return "USB";
    case UIV2_DEMOD_LSB:  return "LSB";
    case UIV2_DEMOD_CW:   return s->cw_lsb ? "CW-L" : "CW-U";
    case UIV2_DEMOD_AM:   return "AM";
    case UIV2_DEMOD_SAM:
        if (s->sam_sideband == 1u) { return "SAM-L"; }
        if (s->sam_sideband == 2u) { return "SAM-U"; }
        return "SAM";
    case UIV2_DEMOD_FM:   return "FM";
    case UIV2_DEMOD_DIGI:
        switch (s->digital_mode) {
        case UIV2_DIGI_RTTY:   return "RTTY";
        case UIV2_DIGI_BPSK:   return "PSK";
        case UIV2_DIGI_FT8:    return "FT8";
        case UIV2_DIGI_FT4:    return "FT4";
        case UIV2_DIGI_FT2:    return "FT2";
        case UIV2_DIGI_JTTY:   return "JTTY";
        case UIV2_DIGI_SSTV:   return "SSTV";
        case UIV2_DIGI_WEFAX:  return "WFAX";
        case UIV2_DIGI_NAVTEX: return "NAVT";
        case UIV2_DIGI_LISTEN: return "RX";
        case UIV2_DIGI_WSPR:   return "WSPR";
        case UIV2_DIGI_BEACON: return "BCN";
        default:               return s->digi_lsb ? "DIG-L" : "DIG-U";
        }
    default: return "---";
    }
}

static const char* agc_pill_text(uint8_t mode)
{
    switch (mode) {
    case 0: return "AGC-VL";
    case 1: return "AGC-L";
    case 2: return "AGC-S";
    case 3: return "AGC-M";
    case 4: return "AGC-F";
    case 5: return "AGC-0";
    default: return "AGC";
    }
}

/* ================================================================ FT8 / FT4 Lifecycle */

static uint64_t s_ftx_last_slot = UINT64_MAX;
static bool     s_ftx_was_tx = false;
static bool     s_ftx_open = false;     /* the FT8/FT4/FT2 app runs, even while one of its menus covers the screen */
static uint32_t s_ftx_tx_slot_utc_s = 0u;

/* Keeps the whole signal below the exclusive beacon segments (IBP): FT2 on 18108 kHz with the usual
 * 1500 Hz would land on 18109.5 kHz. */
static uint16_t ftx_keep_off_ibp(uint16_t hz)
{
    static const uint32_t ibp_lo[3] = { 14099000u, 18109000u, 21149000u };
    const uint32_t dial = ScreenFtx_State()->freq_hz;
    for (int i = 0; i < 3; i++) {
        if (dial + 400u <= ibp_lo[i] && dial + hz + 200u > ibp_lo[i] && dial + hz < ibp_lo[i] + 2000u) {
            return (uint16_t)(ibp_lo[i] - 200u - dial);
        }
    }
    return hz;
}

static bool ftx_hook_queue_tx(const char* msg, uint16_t hz, uint8_t parity, void* ctx)
{
    (void)ctx;
    if (!Station_CallValid(s_my_call)) { return false; }   /* never on air without a callsign */
    hz = ftx_keep_off_ibp(hz);
    ScreenFtx_Qso()->cfg.tx_audio_hz = hz;   /* shown on screen and used for the logged frequency */
    return Ftx_QueueTx(msg, hz, parity);
}

static void ftx_hook_cancel_tx(void* ctx)
{
    (void)ctx;
    Ftx_TxCancel();
}

static bool ftx_hook_log_qso(const QsoRec* rec, void* ctx)
{
    (void)ctx;
    if (Log_AppendEx(rec) != LOGERR_OK) { return false; }
    FtxCty_Worked(rec->call, rec->band);
    return true;
}

static uint64_t ftx_hook_now_ms(void* ctx) { (void)ctx; return Timesync_NowMs(); }
static uint8_t  ftx_hook_time_src(void* ctx) { (void)ctx; return (uint8_t)Timesync_Source(); }

/* Width of the signal, for the free places */
static int ftx_width_hz(ftx_proto_t p) { return p == FTX_FT2 ? 170 : p == FTX_FT4 ? 90 : 50; }

static int ftx_hook_rank(const char* call, void* ctx)
{
    (void)ctx;
    if (!FtxCty_Ready()) { return -1; }            /* the log is still being read: not known who has been worked */
    if (FtxWatch_Is(call)) { return 3; }
    const ftx_cty_new_t n = FtxCty_Status(call, Log_BandFromHz(ScreenFtx_State()->freq_hz));
    return n == FTX_CTY_NEW ? 2 : n == FTX_CTY_NEW_BAND ? 1 : 0;
}

static uint16_t ftx_hook_pick_hz(uint8_t parity, uint16_t min_hz, void* ctx)
{
    (void)ctx;
    if (!ts.ea2oy_ft8_spot || !FtxSpot_Known(parity)) { return 0u; }
    return FtxSpot_Find(parity, ftx_width_hz(ScreenFtx_State()->proto), ScreenFtx_Qso()->cfg.tx_audio_hz, min_hz);
}

/* the operator moves the dial of the TX frequency: it stays where it is put, until AUTO is chosen again */
static void ftx_cb_tx_freq(uint16_t hz) { (void)hz; ts.ea2oy_ft8_spot = 0u; }

/* Directed CQ */
static const char* const k_cq_to[] = { "", "DX", "EU", "NA", "SA", "AF", "AS", "OC", "POTA", "SOTA", "WWFF", "IOTA", "QRP", "TEST" };
#define CQ_TO_COUNT (sizeof(k_cq_to) / sizeof(k_cq_to[0]))

static void ftx_set_cq_to(void)
{
    if (ts.ea2oy_ft8_cq_to >= CQ_TO_COUNT) { ts.ea2oy_ft8_cq_to = 0u; }
    snprintf(ScreenFtx_Qso()->cfg.cq_to, sizeof(ScreenFtx_Qso()->cfg.cq_to), "%s", k_cq_to[ts.ea2oy_ft8_cq_to]);
}

/* Watched stations in the EEPROM */
#define WATCH_EE_ADDR 0x1B20u                      /* up to 0x1BE5; 0x1BF0 is the write test */
typedef struct { char magic[4]; char call[FTX_WATCH_MAX][12]; uint16_t crc; } watch_rec_t;
_Static_assert(WATCH_EE_ADDR + sizeof(watch_rec_t) <= 0x1BF0u, "watch list");

static void watch_load(void)
{
    static bool loaded;
    watch_rec_t r;
    if (loaded || LogStor_Size() < 0x2000u) { return; }
    loaded = true;
    if (!LogStor_Read(WATCH_EE_ADDR, &r, sizeof(r)) || memcmp(r.magic, "EOW1", 4) != 0 ||
        r.crc != Log_Crc16(0xFFFFu, &r, offsetof(watch_rec_t, crc))) { return; }
    FtxWatch_Clear();
    for (int i = 0; i < FTX_WATCH_MAX; i++) {
        r.call[i][11] = '\0';
        if (r.call[i][0] && !FtxWatch_Has(r.call[i])) { (void)FtxWatch_Toggle(r.call[i]); }
    }
    (void)FtxWatch_TakeDirty();
}

static void watch_save_step(void)
{
    if (Log_Busy() || LogStor_Size() < 0x2000u || !FtxWatch_TakeDirty()) { return; }
    watch_rec_t r;
    memset(&r, 0, sizeof(r));
    memcpy(r.magic, "EOW1", 4);
    for (int i = 0; i < FtxWatch_Count(); i++) { snprintf(r.call[i], sizeof(r.call[i]), "%s", FtxWatch_Get(i)); }
    r.crc = Log_Crc16(0xFFFFu, &r, offsetof(watch_rec_t, crc));
    if (!LogStor_Write(WATCH_EE_ADDR, &r, sizeof(r))) { UiV2_Toast("ERROR AL GUARDAR"); }
}

static bool watch_typed(const char* text)
{
    if (!text[0]) { return true; }
    if (!FtxWatch_Toggle(text)) { UiV2_Toast(FtxWatch_Count() >= FTX_WATCH_MAX ? "LISTA LLENA" : "NO ES UN INDICATIVO"); return false; }
    UiV2_Toast(FtxWatch_Has(text) ? "VIGILADA" : "YA NO SE VIGILA");
    ScreenFtx_RefreshWorked();
    return true;
}

static void launch_ftx_now(ftx_proto_t proto);

/* Stations already worked: read from the QSO log a few records at a time (each one is an I2C read shared
 * with the codec), so the list survives leaving the screen and switching the radio off. Only the band in use
 * (the list is short), read again when it changes; the countries, of all the bands and modes. */
static uint16_t s_worked_next, s_worked_end;
static uint8_t  s_worked_band;

static uint8_t band_now(void)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    return Log_BandFromHz(snap.freq_hz);
}

void UiV2_WorkedBegin(void)
{
    FtxQso_ClearDuplicates(ScreenFtx_Qso());
    FtxCty_Clear();
    s_worked_band = band_now();
    s_worked_end  = Log_Count();
    s_worked_next = 0u;
    FtxCty_SetReady(s_worked_end == 0u);
}

bool UiV2_WorkedStep(void)                 /* true when the list has just been completed */
{
    if (Log_Busy()) { return false; }
    if (band_now() != s_worked_band) { UiV2_WorkedBegin(); }
    if (s_worked_next >= s_worked_end) { return false; }
    for (int n = 0; n < 2 && s_worked_next < s_worked_end; n++) {
        QsoRec r;
        if (!Log_Get(s_worked_next++, &r)) { continue; }
        r.call[11] = '\0';
        FtxCty_Worked(r.call, r.band);
        if (r.band == s_worked_band && (r.mode == QM_FT8 || r.mode == QM_FT4 || r.mode == QM_FT2 || r.mode == QM_JTTY)) {
            char call[13];
            memcpy(call, r.call, 12u);
            call[12] = '\0';
            FtxQso_MarkWorked(ScreenFtx_Qso(), call, r.band, r.mode);
        }
    }
    if (s_worked_next < s_worked_end) { return false; }
    FtxCty_SetReady(true);
    return true;
}

bool UiV2_IsWorked(const char* call, uint8_t band, uint8_t mode) { return FtxQso_IsDuplicate(ScreenFtx_Qso(), call, band, mode); }
void UiV2_MarkWorked(const char* call, uint8_t band, uint8_t mode) { FtxQso_MarkWorked(ScreenFtx_Qso(), call, band, mode); }

/* Sets the clock first, then wiz_finish_check() opens the app on the band the radio is on now. */
static void sync_then_open(PendingApp_t app)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    s_pend_freq   = snap.freq_hz;
    s_pending_app = app;
    Wizard_Open();
    Screen_Switch(&TimesyncWizard_Screen);
}

static void ftx_cb_exit(void)
{
    Ftx_TxAbort();
    UiV2Radio_TxStop();
    Ftx_Stop();
    Overlay_Release(OVL_FTX);
    s_ftx_open = false;
    s_ftx_was_tx = false;
    s_ftx_last_slot = UINT64_MAX;
    UiV2Radio_RestoreSavedMode();
    UiV2_ReturnToMain();
}

static void ftx_cb_need_call(void)
{
    UiV2_OpenCallGridEditor(false, &FtxScreen);
}

static bool s_qm_ftx2;                             /* second page of the FT8 quick menu */
static bool s_qm_ftx_focus;                        /* the FT8 menu left its page tile selected */

/* F1 while something is sent: the message on the air is cut, drive_ftx_slot_and_step() then unkeys */
static void ftx_cb_stop(void) { Ftx_TxAbort(); }

static void ftx_cb_menu(bool sync_requested)
{
    if (sync_requested) {
        Ftx_TxAbort();
        UiV2Radio_TxStop();
        Ftx_Stop();
        Overlay_Release(OVL_FTX);
        s_ftx_open = false;
        s_ftx_was_tx = false;
        sync_then_open((ScreenFtx_State()->proto == FTX_FT4) ? PEND_FT4 :
                       (ScreenFtx_State()->proto == FTX_FT2) ? PEND_FT2 : PEND_FT8);
    } else {
        s_qm_ftx2 = false;
        QuickMenu_SetMode(QM_MODE_FTX);
        /* F1 opens this menu and changes the selected tile: a second press only turns the page,
         * it must not switch on something that transmits */
        QuickMenu_FocusOption(QM_OPT_FTX_PAGE);
        s_qm_ftx_focus = true;
        Screen_Switch(&QuickMenu_Screen);
    }
}

/* Stops the modem and starts it with the present options. The dial is not touched. */
static void ftx_restart(ftx_proto_t p)
{
    Ftx_TxAbort();
    UiV2Radio_TxStop();
    Ftx_Stop();

    uint32_t ovl_bytes = 0u, sram_bytes = 0u;
    void* ovl  = Overlay_Acquire(OVL_FTX, &ovl_bytes);
    void* sram = Overlay_GetFtxSram(&sram_bytes);
    Ftx_SetFine(ts.ea2oy_ft8_fine != 0u);
    Ftx_StartEx(p, ovl, ovl_bytes, sram, sram_bytes);
    s_ftx_last_slot = UINT64_MAX;
    s_ftx_was_tx = false;   /* the aborted message was not sent: do not report it to the sequencer */
    FtxSpot_Clear();
}

static void ftx_cb_mode_changed(ftx_proto_t p)
{
    Ftx_TxAbort();
    UiV2Radio_TxStop();
    Ftx_Stop();

    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    StdFreqMode_t sm = std_mode_for_proto(p);
    uint32_t f = std_freq_for_band(sm, snap.freq_hz);
    UiV2Radio_SaveAndEnterDigiMode(digi_id_for_proto(p), f);
    ScreenFtx_State()->freq_hz = f;
    ScreenFtx_State()->proto = p;
    ftx_restart(p);
}

static void launch_ftx_now(ftx_proto_t proto)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    StdFreqMode_t sm = std_mode_for_proto(proto);
    uint32_t freq_hz = std_freq_for_band(sm, snap.freq_hz);

    UiV2Radio_SaveAndEnterDigiMode(digi_id_for_proto(proto), freq_hz);

    uint32_t ovl_bytes = 0u, sram_bytes = 0u;
    void* ovl  = Overlay_Acquire(OVL_FTX, &ovl_bytes);
    void* sram = Overlay_GetFtxSram(&sram_bytes);
    Ftx_SetFine(ts.ea2oy_ft8_fine != 0u);
    Ftx_StartEx(proto, ovl, ovl_bytes, sram, sram_bytes);
    s_ftx_last_slot = UINT64_MAX;
    s_ftx_was_tx = false;

    ftx_qso_cfg_t qcfg;
    memset(&qcfg, 0, sizeof(qcfg));
    snprintf(qcfg.my_call, sizeof(qcfg.my_call), "%s", s_my_call);
    snprintf(qcfg.my_grid, sizeof(qcfg.my_grid), "%.4s", s_my_grid);
    qcfg.proto        = proto;
    qcfg.dial_freq_hz = freq_hz;
    qcfg.tx_audio_hz  = 1500u;
    qcfg.auto_mode    = FTX_AUTO_SEMI;
    qcfg.dup_check    = true;

    ftx_qso_hooks_t hooks = {
        .queue_tx  = ftx_hook_queue_tx,
        .cancel_tx = ftx_hook_cancel_tx,
        .log_qso   = ftx_hook_log_qso,
        .now_ms    = ftx_hook_now_ms,
        .time_src  = ftx_hook_time_src,
        .ctx       = NULL,
        .rank      = ftx_hook_rank,
        .pick_hz   = ftx_hook_pick_hz
    };
    ScreenFtx_Init(&qcfg, &hooks);
    ScreenFtx_State()->tx_parity = ts.ea2oy_ft8_parity & 1u;
    ftx_set_cq_to();
    FtxSpot_Clear();
    watch_load();
    UiV2_WorkedBegin();

    static const FtxScreenCallbacks ftx_cb = {
        .on_exit           = ftx_cb_exit,
        .on_ft_menu        = ftx_cb_menu,
        .on_next_band      = UiV2_BandNext,
        .on_tx_freq_changed = ftx_cb_tx_freq,
        .on_mode_changed   = ftx_cb_mode_changed,
        .on_hw_key         = NULL,
        .on_hw_enc         = NULL,
        .on_stop           = ftx_cb_stop,
        .on_need_call      = ftx_cb_need_call
    };
    ScreenFtx_SetCallbacks(&ftx_cb);
    ScreenFtx_Qso()->cfg.cq_parity = ScreenFtx_State()->tx_parity;
    s_ftx_open = true;
    Screen_Switch(&FtxScreen);
}

static void open_ftx_app(ftx_proto_t proto)
{
    if (!Timesync_IsSynced()) {
        sync_then_open((proto == FTX_FT4) ? PEND_FT4 : (proto == FTX_FT2) ? PEND_FT2 : PEND_FT8);
        return;
    }
    launch_ftx_now(proto);
}

/* ================================================================ SSTV / WEFAX Screen */

static void open_sstv_tx_app(void);

#define SSTV_HDR_Y  0
#define SSTV_HDR_H  18
#define SSTV_IMG_Y  18
#define SSTV_IMG_H  202

static struct {
    bool         active;
    bool         is_wefax;
    bool         dirty_hdr;
    bool         dirty_keys;
    bool         clear_img;
    uint8_t      wefax_lpm;
    int8_t       forced_sstv_mode; /* -1 = auto VIS */
    uint32_t     last_image_id;
    char         status_msg[20];
    uint8_t      last_pct;
    uint8_t      last_st;
    char         last_id;          /* first letter of the callsign on the screen */
    bool         has_pic;          /* something received: no waiting page */
    uint8_t      hist[WEFAX_HIST];
    uint32_t     wait_ms;
    uint32_t     hdr_khz;
    bool         bmp_auto;         /* GUARDAR is on */
    bool         bmp_armed;
    bool         bmp_open;
    char         bmp_name[13];
    Bmp_Stream_t bmp;
} s_img = { .forced_sstv_mode = -1 };

static int img_bmp_wr(void* ctx, const void* data, uint32_t n)
{
    (void)ctx;
    uint32_t done = 0u;
    while (done < n) {
        uint16_t chunk = (uint16_t)((n - done > 512u) ? 512u : (n - done));
        int w = LogFs_Write((const uint8_t*)data + done, chunk);
        if (w < 0) { return -1; }
        done += (uint32_t)w;
    }
    return (int)done;
}

static int img_bmp_sk(void* ctx, uint32_t offset)
{
    (void)ctx;
    return LogFs_Seek(offset) ? 0 : -1;
}

static void fax_file_row(void);

static void img_close_bmp(bool show_msg)
{
    if (s_img.bmp_open) {
        if (s_img.is_wefax) { fax_file_row(); }
        int rc = Bmp_End(&s_img.bmp);
        bool ok = LogFs_Close() && (rc == 0);
        s_img.bmp_open = false;
        s_img.bmp_armed = s_img.bmp_auto && ok;     /* and the next one too, until GUARDAR is touched again */
        if (show_msg) {
            snprintf(s_img.status_msg, sizeof(s_img.status_msg),
                     ok ? "OK: %s" : "Error BMP", s_img.bmp_name);
            s_img.dirty_hdr = true;
        }
    } else if (s_img.bmp_armed && show_msg) {
        s_img.bmp_armed = false;
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "Ya no se guardan");
        s_img.dirty_hdr = true;
    }
}

static void img_open_bmp(void)
{
    if (s_img.bmp_open || !UsbDrive_IsReady() || UsbJob_Status() == UJ_RUNNING) {
        return;
    }
    for (uint16_t idx = 1u; idx <= 999u; idx++) {
        if (s_img.is_wefax) {
            snprintf(s_img.bmp_name, sizeof(s_img.bmp_name), "WEFAX%03u.BMP", (unsigned)idx);
        } else {
            snprintf(s_img.bmp_name, sizeof(s_img.bmp_name), "SSTV%04u.BMP", (unsigned)idx);
        }
        if (!LogFs_Exists(s_img.bmp_name)) {
            break;
        }
    }
    if (!LogFs_OpenWrite(s_img.bmp_name)) {
        s_img.bmp_armed = false;
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "Error crear BMP");
        s_img.dirty_hdr = true;
        return;
    }
    if (Bmp_Begin(&s_img.bmp, img_bmp_wr, img_bmp_sk, NULL, s_img.is_wefax ? WEFAX_WIDTH : 320u, 0u) != 0) {
        LogFs_Close();
        s_img.bmp_armed = false;
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "Error cab. BMP");
        s_img.dirty_hdr = true;
        return;
    }
    s_img.bmp_open = true;
    s_img.bmp_armed = false;
    snprintf(s_img.status_msg, sizeof(s_img.status_msg), "REC %s", s_img.bmp_name);
    s_img.dirty_hdr = true;
}

static void img_toggle_save_bmp(void)
{
    if (!UsbDrive_IsReady()) {
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "Sin pendrive USB");
        s_img.dirty_hdr = true;
        return;
    }
    if (UsbJob_Status() == UJ_RUNNING) {
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "USB ocupado");
        s_img.dirty_hdr = true;
        return;
    }
    s_img.dirty_keys = true;
    if (s_img.bmp_auto) {
        s_img.bmp_auto = false;
        img_close_bmp(true);
    } else {
        s_img.bmp_auto = s_img.bmp_armed = true;
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "Se guardaran todas");
        s_img.dirty_hdr = true;
    }
}

static void img_line_cb(void* ctx, uint16_t y, const uint16_t* rgb565, uint16_t width)
{
    (void)ctx;
    if (!s_img.active || !rgb565 || width == 0u) {
        return;
    }
    if (s_img.bmp_armed && !s_img.bmp_open) {
        img_open_bmp();
    }
    if (s_img.bmp_open) {
        if (Bmp_WriteRow565(&s_img.bmp, rgb565) != 0) {
            img_close_bmp(true);
        }
    }
    uint16_t w = (width > GFX_SCR_W) ? GFX_SCR_W : width;

    Sstv_Status_t st;
    Sstv_Status(&st);
    const uint16_t tot = st.lines_total ? st.lines_total : 240u;
    uint16_t disp_y = (uint16_t)(((uint32_t)y * (uint32_t)SSTV_IMG_H) / (uint32_t)tot);
    if (disp_y >= SSTV_IMG_H) { disp_y = SSTV_IMG_H - 1u; }
    s_img.has_pic = true;
    Gfx_Blit(0, SSTV_IMG_Y + (int)disp_y, (int)w, 1, rgb565);
}

/* ---- weather fax: lines are 960 px wide and each is 1/1810 of the width high. The screen (320) and the file
 * (960) get the mean of the lines that fall in each of their rows, so the map keeps its shape. ---- */
typedef struct {
    uint16_t acc[WEFAX_WIDTH], row[WEFAX_WIDTH];
    uint8_t  pic[SSTV_IMG_H][GFX_SCR_W / 2];              /* what is on the screen, 16 greys */
} FaxMem;
static FaxMem* s_fax;                                         /* in the shared SRAM, while the fax is open */
static struct { uint16_t n_file, n_scr, r_file, r_scr; uint16_t scr[GFX_SCR_W]; } s_faxr;

static uint16_t grey565(uint32_t g6) { return (uint16_t)(((g6 >> 1) << 11) | (g6 << 5) | (g6 >> 1)); }

static void fax_file_row(void)
{
    if (s_faxr.n_file == 0u) { return; }
    for (uint32_t i = 0; i < WEFAX_WIDTH; i++) { s_fax->row[i] = grey565(s_fax->acc[i] / s_faxr.n_file); s_fax->acc[i] = 0u; }
    s_faxr.n_file = 0u;
    if (s_img.bmp_open && Bmp_WriteRow565(&s_img.bmp, s_fax->row) != 0) { img_close_bmp(true); }
}

static void fax_draw_row(int r)                               /* from the copy */
{
    uint16_t px[GFX_SCR_W];
    for (int x = 0; x < GFX_SCR_W; x++) {
        const uint32_t g = (x & 1) ? s_fax->pic[r][x / 2] >> 4 : s_fax->pic[r][x / 2] & 15u;
        px[x] = grey565(g * 63u / 15u);
    }
    Gfx_Blit(0, SSTV_IMG_Y + r, GFX_SCR_W, 1, px);
}

static void fax_scr_row(void)
{
    if (s_faxr.n_scr == 0u) { return; }
    const int r = s_faxr.r_scr % SSTV_IMG_H;
    const uint32_t div = s_faxr.n_scr * 3u;
    for (int x = 0; x < GFX_SCR_W; x += 2) {
        const uint32_t a = s_faxr.scr[x] / div * 15u / 63u, b = s_faxr.scr[x + 1] / div * 15u / 63u;
        s_fax->pic[r][x / 2] = (uint8_t)(a | (b << 4));
    }
    memset(s_faxr.scr, 0, sizeof s_faxr.scr);
    s_faxr.n_scr = 0u;
    if (!s_img.has_pic) { s_img.has_pic = true; Gfx_Fill(0, SSTV_IMG_Y, GFX_SCR_W, SSTV_IMG_H, Gfx_Theme()->panel_alt); }
    fax_draw_row(r);
    Gfx_HLine(0, SSTV_IMG_Y + (r + 1) % SSTV_IMG_H, GFX_SCR_W, Gfx_Theme()->accent);
}

static void fax_line_cb(void* ctx, uint16_t y, const uint16_t* rgb565, uint16_t width)
{
    (void)ctx;
    if (!s_img.active || !s_fax || width != WEFAX_WIDTH) { return; }
    const uint16_t rf = (uint16_t)((uint32_t)y * WEFAX_WIDTH / WEFAX_IOC_PX), rs = (uint16_t)((uint32_t)y * GFX_SCR_W / WEFAX_IOC_PX);
    if (rf != s_faxr.r_file) { fax_file_row(); }
    if (rs != s_faxr.r_scr)  { fax_scr_row(); }
    s_faxr.r_file = rf; s_faxr.r_scr = rs;
    if (s_img.bmp_armed && !s_img.bmp_open) { img_open_bmp(); }
    for (uint32_t i = 0; i < WEFAX_WIDTH; i++) {
        const uint16_t g = (rgb565[i] >> 5) & 63u;
        s_fax->acc[i] = (uint16_t)(s_fax->acc[i] + g);
        s_faxr.scr[i / 3u] = (uint16_t)(s_faxr.scr[i / 3u] + g);
    }
    s_faxr.n_file++;
    s_faxr.n_scr++;
}

/* the touched point goes to the left edge: a map caught without its beginning starts anywhere */
static void fax_align(int x)
{
    if (!s_fax || !s_img.has_pic || x <= 0) { return; }
    for (int r = 0; r < SSTV_IMG_H; r++) {
        uint8_t o[GFX_SCR_W / 2];
        memcpy(o, s_fax->pic[r], sizeof o);
        for (int k = 0; k < GFX_SCR_W / 2; k++) { s_fax->pic[r][k] = o[(k + x / 2) % (GFX_SCR_W / 2)]; }
        fax_draw_row(r);
    }
    Wefax_NudgeLine((float)x / (float)GFX_SCR_W);
}

static void img_start_decoder(void)
{
    Sstv_Stop();
    Wefax_Stop();
    Overlay_Release(OVL_SSTV);
    Overlay_Release(OVL_WEFAX);

    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    uint32_t f = std_freq_for_band(STD_MODE_SSTV, snap.freq_hz);
    s_fax = NULL;
    memset(&s_faxr, 0, sizeof s_faxr);

    if (!s_img.is_wefax) {
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_SSTV, f);
        uint32_t ovl_bytes = 0u;
        void* ovl = Overlay_Acquire(OVL_SSTV, &ovl_bytes);
        uint32_t sram_bytes = 0u;
        void* sram = Overlay_GetFtxSram(&sram_bytes);
        (void)Sstv_StartSplit(ovl, ovl_bytes, sram, sram_bytes, img_line_cb, NULL);
        Sstv_SetClock(UiV2Radio_NowUs);
        Sstv_ForceMode(s_img.forced_sstv_mode);
    } else {
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_WEFAX, FaxApp_DialHz());
        uint32_t ovl_bytes = 0u;
        void* ovl = Overlay_Acquire(OVL_WEFAX, &ovl_bytes);
        uint32_t sram_bytes = 0u;
        void* sram = Overlay_GetFtxSram(&sram_bytes);
        if (sram && sram_bytes >= sizeof(FaxMem)) { s_fax = (FaxMem*)sram; memset(s_fax, 0, sizeof(FaxMem)); }
        Wefax_Start(ovl, ovl_bytes, fax_line_cb, NULL, s_img.wefax_lpm);
        Wefax_SetClock(UiV2Radio_NowUs);
    }
    s_img.last_image_id = 0u;
    s_img.dirty_hdr = true;
    s_img.dirty_keys = true;
}

static void img_draw_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, SSTV_HDR_Y, GFX_SCR_W, SSTV_HDR_H, t->panel);

    int x = 3;
    char m_pill[20];                                          /* the frequency: a touch goes to the next one */
    snprintf(m_pill, sizeof m_pill, "%s %lu", s_img.is_wefax ? "FAX" : "SSTV", (unsigned long)s_img.hdr_khz);
    x += Widget_PillState(x, 2, 14, m_pill, &Gfx_Font10, WPILL_ACCENT, t->panel) + 4;

    char info[28];
    uint8_t pct = 0u;
    uint8_t st_pill = WPILL_OFF;
    const char* st_txt = "ESPERA";

    if (!s_img.is_wefax) {
        Sstv_Status_t st;
        Sstv_Status(&st);
        pct = st.progress_pct;
        if (st.state == SSTV_ST_VIS)       { st_txt = "VIS"; st_pill = WPILL_WARN; }
        else if (st.state == SSTV_ST_SYNC) { st_txt = "SYNC"; st_pill = WPILL_WARN; }
        else if (st.state == SSTV_ST_RECEIVING) { st_txt = "RX"; st_pill = WPILL_OK; }
        else if (st.state == SSTV_ST_DONE) { st_txt = "LISTO"; st_pill = WPILL_OK; }

        if (st.mode >= 0 && st.mode_name && st.mode_name[0]) {
            snprintf(info, sizeof(info), "%s %u%%", st.mode_name, (unsigned)pct);
        } else if (s_img.forced_sstv_mode >= 0) {
            snprintf(info, sizeof(info), "%s %u%%", Sstv_ModeName(s_img.forced_sstv_mode), (unsigned)pct);
        } else {
            snprintf(info, sizeof(info), "Modo auto %u%%", (unsigned)pct);
        }
    } else {
        Wefax_Status_t st;
        Wefax_Status(&st);
        if (st.state == WEFAX_START_TONE)  { st_txt = "TONO"; st_pill = WPILL_WARN; }
        else if (st.state == WEFAX_PHASING){ st_txt = "FASE"; st_pill = WPILL_WARN; }
        else if (st.state == WEFAX_IMAGE)  { st_txt = "RX"; st_pill = WPILL_OK; }
        else if (st.state == WEFAX_DONE)   { st_txt = "LISTO"; st_pill = WPILL_OK; }
        snprintf(info, sizeof(info), "%s  %u LPM  %u", FaxApp_Call(), (unsigned)s_img.wefax_lpm, (unsigned)st.line);
    }

    if (s_img.status_msg[0]) {
        snprintf(info, sizeof(info), "%s", s_img.status_msg);
    }

    int pw = Widget_PillWidth(st_txt, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 4, 2, 14, st_txt, &Gfx_Font10, st_pill, t->panel);
    int avail = (GFX_SCR_W - pw - 8) - x;
    if (avail > 20) {
        Gfx_TextFixedField(x, 3, avail, info, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
    }
    s_img.dirty_hdr = false;
}

static void img_draw_keys(void)
{
    Widget_SoftKey(0, "GUARDAR", s_img.bmp_auto ? WKEY_ACTIVE : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(1, s_img.is_wefax ? "EMISORA" : "ENVIAR", WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(2, s_img.is_wefax ? "LPM" : "MODO", WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(3, s_img.is_wefax ? "EMPEZAR" : "REINIC.", WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(4, "SALIR", WKEY_NORMAL, &Gfx_Font12);
    s_img.dirty_keys = false;
}

/* ---- while nothing has arrived: what to expect and, in fax, whether it is well tuned ---- */
#define FH_X 32
#define FH_Y 96
#define FH_H 72

static void img_draw_wait(bool full)
{
    const GfxTheme* t = Gfx_Theme();
    const uint16_t bg = t->panel_alt;
    char b[64];
    if (full) {
        Gfx_Fill(0, SSTV_IMG_Y, GFX_SCR_W, SSTV_IMG_H, bg);
        if (!s_img.is_wefax) {
            Gfx_Text(160, 80, "Esperando una imagen", &Gfx_Font16, t->text, bg, GFX_ALIGN_CENTER);
            Gfx_Text(160, 112, "Toca la frecuencia para cambiar de banda", &Gfx_Font10, t->text_dim, bg, GFX_ALIGN_CENTER);
            Gfx_Text(160, 128, "El dial ajusta la sintonia", &Gfx_Font10, t->text_dim, bg, GFX_ALIGN_CENTER);
            return;
        }
        snprintf(b, sizeof b, "%s  %s", FaxApp_Call(), FaxApp_Place());
        Gfx_Text(160, 24, b, &Gfx_Font16, t->text, bg, GFX_ALIGN_CENTER);
        Gfx_Text(FH_X + 64, FH_Y + FH_H + 6, "NEGRO", &Gfx_Font10, t->warn, bg, GFX_ALIGN_CENTER);
        Gfx_Text(FH_X + 192, FH_Y + FH_H + 6, "BLANCO", &Gfx_Font10, t->warn, bg, GFX_ALIGN_CENTER);
        Gfx_Text(160, FH_Y + FH_H + 24, "Con el dial, lleva la senal entre las dos rayas", &Gfx_Font10, t->text_dim, bg, GFX_ALIGN_CENTER);
        memset(s_img.hist, 0, sizeof s_img.hist);
    }
    if (!s_img.is_wefax) { return; }
    for (int i = 0; i < 2; i++) {
        if (!FaxApp_Next(i, b, sizeof b)) { snprintf(b, sizeof b, "%s", i ? "" : FaxApp_Note()); }
        Gfx_TextFixedField(4, 50 + i * 18, 312, b, i ? &Gfx_Font10 : &Gfx_Font12, i ? t->text_dim : t->accent, bg, GFX_ALIGN_CENTER);
    }
    uint8_t h[WEFAX_HIST];
    Wefax_Hist(h);
    for (int i = 0; i < (int)WEFAX_HIST; i++) {
        const int n = h[i] * FH_H / 255, o = s_img.hist[i], x = FH_X + i * 4;
        const bool in = i >= 16 && i < 48;
        if (full || n < o) { Gfx_Fill(x, FH_Y, 3, FH_H - n, in ? t->panel : t->bg); }
        if (n > (full ? 0 : o)) { Gfx_Fill(x, FH_Y + FH_H - n, 3, n, in ? t->accent : t->text_dim); }
        s_img.hist[i] = (uint8_t)n;
    }
    if (full) {
        Gfx_Fill(FH_X + 63, FH_Y - 6, 1, FH_H + 10, t->warn);
        Gfx_Fill(FH_X + 191, FH_Y - 6, 1, FH_H + 10, t->warn);
    }
}

static void img_enter(void)
{
    s_img.active = true;
    if (s_img.wefax_lpm == 0u) {
        s_img.wefax_lpm = 120u;
    }
    s_img.status_msg[0] = '\0';
    s_img.has_pic = false;
    img_start_decoder();
    s_img.clear_img = true;
}

static void img_exit(void)
{
    s_img.active = false;
    s_img.bmp_auto = false;
    img_close_bmp(false);
    s_fax = NULL;
    Sstv_Stop();
    Wefax_Stop();
    Overlay_Release(OVL_SSTV);
    Overlay_Release(OVL_WEFAX);
    UiV2Radio_RestoreSavedMode();
}

static void img_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    img_draw_header();
    if (s_img.has_pic && s_img.is_wefax && s_fax) { for (int r = 0; r < SSTV_IMG_H; r++) { fax_draw_row(r); } }
    else                                          { s_img.has_pic = false; img_draw_wait(true); }
    Gfx_Fill(0, WIDGET_SOFTKEY_Y, GFX_SCR_W, WIDGET_SOFTKEY_H, t->bg);
    img_draw_keys();
    s_img.clear_img = false;
}

static void img_update(void)
{
    if (!s_img.active) { return; }
    if (!s_img.is_wefax) {
        Sstv_Step(3000u);
        Sstv_Status_t st;
        Sstv_Status(&st);
        if (st.id[0] != s_img.last_id) {
            s_img.last_id = st.id[0];
            if (st.id[0]) { snprintf(s_img.status_msg, sizeof(s_img.status_msg), "DE %.16s", st.id); }
            else if (!strncmp(s_img.status_msg, "DE ", 3)) { s_img.status_msg[0] = '\0'; }
            s_img.dirty_hdr = true;
        }
        if (st.progress_pct != s_img.last_pct || st.state != s_img.last_st) {
            /* with a forced mode there is no DONE: it goes on to look for the next picture */
            if (((st.state == SSTV_ST_DONE && s_img.last_st != SSTV_ST_DONE) || st.progress_pct < s_img.last_pct) && s_img.bmp_open) {
                img_close_bmp(true);
            }
            s_img.last_pct = st.progress_pct;
            s_img.last_st = st.state;
            s_img.dirty_hdr = true;
        }
        if (st.image_id != s_img.last_image_id && st.line == 0u) {
            if (s_img.bmp_open) {
                img_close_bmp(true);
            }
            s_img.last_image_id = st.image_id;
            s_img.clear_img = true;
        }
    } else {
        Wefax_Step(3000u);
        Wefax_Status_t st;
        Wefax_Status(&st);
        if ((uint8_t)(st.line / 10u) != s_img.last_pct || st.state != s_img.last_st) {
            if (st.state == WEFAX_DONE && s_img.last_st != WEFAX_DONE && s_img.bmp_open) {
                img_close_bmp(true);
            }
            s_img.last_pct = (uint8_t)(st.line / 10u);
            s_img.last_st = st.state;
            s_img.dirty_hdr = true;
        }
        if (st.image_id != s_img.last_image_id && st.line == 0u) {
            if (s_img.bmp_open) {
                img_close_bmp(true);
            }
            s_img.last_image_id = st.image_id;
            s_img.clear_img = true;
        }
    }

    UiV2Radio_Snapshot sn;
    UiV2Radio_GetSnapshot(&sn);
    if (sn.freq_hz / 1000u != s_img.hdr_khz) { s_img.hdr_khz = sn.freq_hz / 1000u; s_img.dirty_hdr = true; }
    if (s_img.clear_img) {
        s_img.has_pic = false;
        img_draw_wait(true);
        s_img.clear_img = false;
    } else if (!s_img.has_pic && (uint32_t)(UiV2Radio_NowMs() - s_img.wait_ms) >= 150u) {
        s_img.wait_ms = UiV2Radio_NowMs();
        img_draw_wait(false);
    }
    if (s_img.dirty_hdr)  { img_draw_header(); }
    if (s_img.dirty_keys) { img_draw_keys(); }
}

static bool img_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: /* GUARDAR */
        img_toggle_save_bmp();
        return true;
    case BUTTON_F2_PRESSED: /* SSTV: send. Fax: list of stations */
        if (s_img.is_wefax) { Screen_Switch(&FaxList_Screen); }
        else                { open_sstv_tx_app(); }
        return true;
    case BUTTON_F3_PRESSED: /* MODO VIS/forced or LPM */
        s_img.status_msg[0] = '\0';
        if (!s_img.is_wefax) {
            s_img.forced_sstv_mode++;
            if (s_img.forced_sstv_mode >= (int8_t)SSTV_MODE_COUNT) {
                s_img.forced_sstv_mode = -1;
            }
            Sstv_ForceMode(s_img.forced_sstv_mode);
        } else {
            s_img.wefax_lpm = (s_img.wefax_lpm == 60u) ? 90u : ((s_img.wefax_lpm == 90u) ? 120u : 60u);
            img_close_bmp(false);
            img_start_decoder();
            s_img.clear_img = true;
        }
        s_img.dirty_hdr = true;
        return true;
    case BUTTON_F4_PRESSED: /* REINIC. */
        s_img.status_msg[0] = '\0';
        if (!s_img.is_wefax) { Sstv_Restart(); }
        else                 { Wefax_ForceStart(); }
        s_img.clear_img = true;
        s_img.dirty_hdr = true;
        return true;
    case BUTTON_F5_PRESSED: /* SALIR */
        UiV2_ReturnToMain();
        return true;
    default:
        return false;
    }
}

static void img_freq_step(int dir)                            /* BAND keys, or a touch on the frequency */
{
    UiV2Radio_Snapshot sn;
    UiV2Radio_GetSnapshot(&sn);
    if (UiV2Radio_IsTx()) { return; }
    if (s_img.is_wefax) {
        FaxApp_FreqStep(dir);
        ts.ea2oy_fax = FaxApp_Cfg();
        UiV2Radio_SetFreqHz(FaxApp_DialHz());
    } else {
        UiV2Radio_SetSstvFreqHz(std_freq_step(STD_MODE_SSTV, sn.freq_hz, dir));
    }
}

static bool img_on_touch(int x, int y, bool hold)
{
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return img_on_key(kmap[sk], hold);
    }
    if (y < SSTV_IMG_Y) {
        if (x < 90)       { img_freq_step(+1); return true; }
        if (x < 240)      { return img_on_key(BUTTON_F3_PRESSED, false); }     /* mode, or lines per minute */
        return false;
    }
    if (s_img.is_wefax && s_img.has_pic && y < WIDGET_SOFTKEY_Y) { fax_align(x); return true; }
    return false;
}

const Screen SstvWefax_Screen = {
    .name      = "SSTV/WEFAX",
    .enter     = img_enter,
    .exit      = img_exit,
    .draw_full = img_draw_full,
    .update    = img_update,
    .on_key    = img_on_key,
    .on_enc    = NULL
};

/* ================================================================ WSPR / Beacon Screen */

static struct {
    bool      active;
    bool      dirty;
    bool      wspr_armed;
    bool      beacon_on;
    uint8_t   band_idx;     /* index into k_wspr_freqs */
    uint8_t   beacon_mode;  /* 0=CW, 1=QRSS3, 2=FSKCW */
    int8_t    dbm;
    bool      wspr_was_tx;
    bool      bcn_was_tx;
    bool      hopping;      /* WSPR: a different band in each slot */
    bool      tx_seen;      /* the radio did go to TX in this WSPR transmission */
    uint32_t  tx_start_ms;
    const char* note;       /* why TX was refused; NULL = usual help line */
    WsprSched sched;
} s_wb = {
    .band_idx = 4u, /* 20m */
    .dbm      = 37
};

static void wb_tune_band(uint8_t idx)
{
    if (idx >= 9u) { idx = 0u; }
    s_wb.band_idx = idx;
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_WSPR, k_wspr_freqs[idx]);
    s_wb.dirty = true;
}

static void wb_stop_all(void)
{
    s_wb.note = NULL;
    Wspr_SchedEnable(&s_wb.sched, false);
    Wspr_TxAbort();
    Beacon_Stop();
    s_wb.wspr_armed = false;
    s_wb.hopping = false;
    s_wb.beacon_on = false;
    if (s_wb.wspr_was_tx || s_wb.bcn_was_tx || UiV2Radio_IsTx()) {
        UiV2Radio_TxStop();
    }
    s_wb.wspr_was_tx = false;
    s_wb.bcn_was_tx = false;
    s_wb.dirty = true;
}

static void wb_enter(void)
{
    s_wb.active = true;
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    uint32_t f = std_freq_for_band(STD_MODE_WSPR, snap.freq_hz);
    for (uint8_t i = 0u; i < 9u; i++) {
        if (k_wspr_freqs[i] == f) { s_wb.band_idx = i; break; }
    }
    if (s_wb_return_band >= 0) {
        s_wb.band_idx = (uint8_t)s_wb_return_band;
        s_wb_return_band = -1;
    }
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_WSPR, k_wspr_freqs[s_wb.band_idx]);
    Wspr_SchedInit(&s_wb.sched, s_my_call, s_my_grid);
    s_wb.dirty = true;
}

static void wb_exit(void)
{
    wb_stop_all();
    s_wb.active = false;
    UiV2Radio_RestoreSavedMode();   /* back in RX here */
    Wspr_TxKill();
}

static void wb_draw_live(void)                                /* what changes every second */
{
    const GfxTheme* t = Gfx_Theme();
    char line[48], clk[16];
    format_utc_clock(Timesync_NowMs(), clk);
    snprintf(line, sizeof(line), "Hora UTC: %s  (%s)", clk, Timesync_IsSynced() ? "OK" : "SIN SYNC");
    Gfx_TextFixedField(16, 114, 280, line, &Gfx_Font12, Timesync_IsSynced() ? t->ok : t->warn, t->panel, GFX_ALIGN_LEFT);
    const int pct = Wspr_TxActive() ? (int)Wspr_TxProgressPct() : 0, px = pct * 288 / 100;
    Gfx_Fill(16, 144, px, 12, t->tx);
    Gfx_Fill(16 + px, 144, 288 - px, 12, t->panel_alt);
    snprintf(line, sizeof(line), "Progreso TX WSPR: %d%%", pct);
    Gfx_TextFixedField(16, 164, 288, line, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);
}

static void wb_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, "WSPR / BALIZA", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    const char* st_txt = "LISTO";
    uint8_t st_p = WPILL_OFF;
    if (Wspr_TxActive())      { st_txt = "TX WSPR"; st_p = WPILL_ALERT; }
    else if (s_wb.wspr_armed) { st_txt = s_wb.hopping ? "SALTO: ESPERA" : "ESPERA PAR"; st_p = WPILL_WARN; }
    else if (Beacon_Active()) { st_txt = "TX BALIZA"; st_p = WPILL_ALERT; }
    int pw = Widget_PillWidth(st_txt, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 4, 2, 14, st_txt, &Gfx_Font10, st_p, t->panel);

    Gfx_RRectAA(6, 24, 308, 170, 5, t->panel, t->bg);

    char line[48];
    uint32_t f = k_wspr_freqs[s_wb.band_idx];
    snprintf(line, sizeof(line), "Frec: %lu.%03lu.%03lu Hz",
             (unsigned long)(f / 1000000u), (unsigned long)((f / 1000u) % 1000u),
             (unsigned long)(f % 1000u));
    Gfx_Text(16, 34, line, &Gfx_Font16, t->accent, t->panel, GFX_ALIGN_LEFT);

    snprintf(line, sizeof(line), "Indicativo: %s   Grid: %.4s   %d dBm",
             s_my_call[0] ? s_my_call : "--", s_my_grid[0] ? s_my_grid : "--", (int)Wspr_SnapDbm(s_wb.dbm));
    Gfx_Text(16, 62, line, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    static const char* const bcn_names[3] = { "CW 12 WPM", "QRSS3 (3s)", "FSKCW (5 Hz)" };
    snprintf(line, sizeof(line), "Modo baliza: %s", bcn_names[s_wb.beacon_mode % 3u]);
    Gfx_Text(16, 88, line, &Gfx_Font12, t->text_dim, t->panel, GFX_ALIGN_LEFT);

    for (int i = 0; i < 4; i++) { Gfx_Text(306, 36 + i * 26, ">", &Gfx_Font12, t->accent, t->panel, GFX_ALIGN_RIGHT); }   /* rows that open or change */
    wb_draw_live();

    Gfx_Fill(0, 200, GFX_SCR_W, 20, t->bg);
    Gfx_Text(6, 203, s_wb.note ? s_wb.note : "Toca una linea para cambiarla. F1 larga: 9 bandas",
             &Gfx_Font10, s_wb.note ? t->warn : t->text_dim, t->bg, GFX_ALIGN_LEFT);

    const char* sk[WIDGET_SOFTKEY_COUNT] = { "WSPR", "BALIZA", "BANDA+", "PARAR", "SALIR" };
    uint8_t mask = (s_wb.wspr_armed ? 1u : 0u) | (s_wb.beacon_on ? 2u : 0u);
    Widget_SoftKeys(sk, mask, &Gfx_Font10);
    s_wb.dirty = false;
}

static void wb_update(void)
{
    if (!s_wb.active) { return; }

    uint64_t utc_ms = Timesync_NowMs();
    if (s_wb.wspr_armed) {
        uint32_t dial_hz = 0u;
        uint16_t audio_hz = 0u;
        int8_t dbm = s_wb.dbm;
        WsprSchedAction act = Wspr_SchedTick(&s_wb.sched, utc_ms, &dial_hz, &audio_hz, &dbm);
        if (act == WSPR_SCHED_TUNE_BAND && dial_hz > 0u) {
            UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_WSPR, dial_hz);
            for (uint8_t i = 0u; i < 9u; i++) {
                if (k_wspr_freqs[i] == dial_hz) { s_wb.band_idx = i; break; }
            }
            s_wb.dirty = true;
        } else if (act == WSPR_SCHED_START_TX) {
            /* EA2OY: restricted band-plan segments warn (banner / bandplan bar) but do NOT
             * block TX any more - the main screen keeps showing the restriction. */
            if (UiV2Radio_IsTxAllowed(k_wspr_freqs[s_wb.band_idx])) {
                /* the scheduler has already started the generator: only key the radio */
                s_wb.tx_seen     = false;
                s_wb.tx_start_ms = UiV2Radio_NowMs();
                UiV2Radio_TxStart();
            } else {
                Wspr_TxKill();
            }
            s_wb.dirty = true;
        } else if (act == WSPR_SCHED_STOP_TX) {
            Wspr_TxAbort();
            UiV2Radio_TxStop();
            s_wb.dirty = true;
        }
    }

    if (Wspr_TxActive()) {
        if (UiV2Radio_IsTx()) {
            s_wb.tx_seen = true;
        } else if (s_wb.tx_seen || (uint32_t)(UiV2Radio_NowMs() - s_wb.tx_start_ms) > 1000u) {
            Wspr_TxKill();   /* back in RX (stopped, or never keyed): the ISR will not finish it */
        }
    }
    bool wtx = Wspr_TxActive();
    if (s_wb.wspr_was_tx && !wtx) {
        UiV2Radio_TxStop();
        s_wb.dirty = true;
    }
    s_wb.wspr_was_tx = wtx;

    if (s_wb.beacon_on && s_wb.bcn_was_tx) {
        if (UiV2Radio_IsTx()) {
            s_wb.tx_seen = true;
        } else if (s_wb.tx_seen || (uint32_t)(UiV2Radio_NowMs() - s_wb.tx_start_ms) > 1000u) {
            wb_stop_all();   /* TX disabled, or ended by something else: nothing is on air */
            UiV2_Toast("TX INTERRUMPIDA");
        }
    }
    if (s_wb.beacon_on) {
        /* Keyed for the whole message: the keying is the envelope of the generated tone. The generator runs
         * in the TX ISR, so going to RX in the first gap stopped it there for good. */
        bool b_on = Beacon_Active();
        if (b_on && !s_wb.bcn_was_tx) {
            s_wb.tx_seen     = false;
            s_wb.tx_start_ms = UiV2Radio_NowMs();
            UiV2Radio_TxStart();
        } else if (!b_on && s_wb.bcn_was_tx) {
            UiV2Radio_TxStop();
        }
        s_wb.bcn_was_tx = b_on;
    }

    static uint32_t last_s = 0u;
    uint32_t cur_s = (uint32_t)(utc_ms / 1000u);
    if (cur_s != last_s) {
        last_s = cur_s;
        if (!s_wb.dirty) { wb_draw_live(); }
    }
    if (s_wb.dirty) {
        wb_draw_full();
    }
}

/* Station data needed to transmit. Missing: opens its editor, which comes back to this screen and band. */
static bool wb_station_ready(bool wspr)
{
    const bool no_call = !Station_CallValid(s_my_call);
    if (no_call || (wspr && !Station_GridValid(s_my_grid))) {
        s_wb_return_band = (int8_t)s_wb.band_idx;
        UiV2_OpenCallGridEditor(!no_call, &WsprBeacon_Screen);
        return false;
    }
    uint8_t syms[WSPR_SYMBOL_COUNT];
    if (wspr && !Wspr_Encode(s_my_call, s_my_grid, s_wb.dbm, syms)) {
        s_wb.note  = "Este indicativo no cabe en WSPR (sin /, max. 6)";
        s_wb.dirty = true;
        return false;
    }
    return true;
}

static bool wb_on_key(uint8_t key, bool hold)
{
    switch (key) {
    case BUTTON_F1_PRESSED: /* WSPR; hold = a different band in each 2-minute slot */
        if (s_wb.wspr_armed) {
            wb_stop_all();
            return true;
        }
        if (!wb_station_ready(true)) { return true; }
        if (!Timesync_IsSynced()) {   /* a WSPR signal out of its even minute cannot be decoded */
            s_wb_return_band = (int8_t)s_wb.band_idx;
            sync_then_open(PEND_WSPR);
            return true;
        }
        wb_stop_all();
        Wspr_SchedInit(&s_wb.sched, s_my_call, s_my_grid);
        Wspr_SchedClearHops(&s_wb.sched);
        s_wb.hopping = hold;
        for (uint8_t i = 0u; i < (hold ? 9u : 1u); i++) {
            Wspr_SchedAddHop(&s_wb.sched, k_wspr_freqs[(s_wb.band_idx + i) % 9u], WSPR_DEFAULT_AUDIO_HZ, s_wb.dbm, 100u);
        }
        Wspr_SchedEnable(&s_wb.sched, true);
        s_wb.wspr_armed = true;
        s_wb.dirty = true;
        return true;
    case BUTTON_F2_PRESSED: /* BALIZA */
        if (s_wb.beacon_on) {
            wb_stop_all();
        } else {
            wb_stop_all();
            if (!wb_station_ready(false)) { return true; }
            if (UiV2Radio_IsTxAllowed(k_wspr_freqs[s_wb.band_idx])) {
                UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_BEACON, k_wspr_freqs[s_wb.band_idx]);
                BeaconCfg cfg;
                Beacon_InitDefaults(&cfg);
                snprintf(cfg.text, sizeof(cfg.text), "VVV DE %s%s%s", s_my_call, s_my_grid[0] ? " " : "", s_my_grid);
                cfg.mode = (BeaconMode)(s_wb.beacon_mode % 3u);
                cfg.qrss_dot_ms = 3000u;
                s_wb.beacon_on = Beacon_Start(&cfg);
                s_wb.dirty = true;
            }
        }
        return true;
    case BUTTON_F3_PRESSED: /* BANDA+ */
        wb_stop_all();
        wb_tune_band((uint8_t)((s_wb.band_idx + 1u) % 9u));
        return true;
    case BUTTON_F4_PRESSED: /* PARAR */
        wb_stop_all();
        return true;
    case BUTTON_F5_PRESSED: /* SALIR */
        UiV2_ReturnToMain();
        return true;
    default:
        return false;
    }
}

static void wb_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    if (enc == UIV2_ENC2 || enc == UIV2_ENCFREQ) {
        int nb = (int)s_wb.band_idx + delta;
        nb %= 9;
        if (nb < 0) { nb += 9; }
        wb_stop_all();
        wb_tune_band((uint8_t)nb);
    } else if (enc == UIV2_ENC3) {
        int m = ((int)s_wb.beacon_mode + delta) % 3;
        if (m < 0) { m += 3; }
        s_wb.beacon_mode = (uint8_t)m;
        s_wb.dirty = true;
    }
}

static bool wb_on_touch(int x, int y, bool hold)
{
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return wb_on_key(kmap[sk], hold);
    }
    if (y < 19 && x >= 220) { wb_stop_all(); return true; }       /* the state */
    if (y < 26 || y >= 134 || UiV2Radio_IsTx()) { return false; }
    if (y < 56) { return wb_on_key(BUTTON_F3_PRESSED, false); }
    if (y < 82) {
        if (x < 170)      { wb_stop_all(); s_wb_return_band = (int8_t)s_wb.band_idx; UiV2_OpenCallGridEditor(false, &WsprBeacon_Screen); }
        else if (x < 246) { wb_stop_all(); s_wb_return_band = (int8_t)s_wb.band_idx; UiV2_OpenCallGridEditor(true, &WsprBeacon_Screen); }
        else {                                                    /* the power the message says, 20 mW to 100 W */
            int d = Wspr_SnapDbm(s_wb.dbm) + 1;
            while (Wspr_SnapDbm(d) < d) { d++; }
            wb_stop_all();
            s_wb.dbm = (int8_t)(d > 50 ? 13 : Wspr_SnapDbm(d));
        }
        return true;
    }
    if (y < 108) { wb_stop_all(); wb_on_enc(UIV2_ENC3, 1); return true; }
    wb_stop_all();
    s_wb_return_band = (int8_t)s_wb.band_idx;
    sync_then_open(PEND_WSPR);
    return true;
}

const Screen WsprBeacon_Screen = {
    .name      = "WSPR/Baliza",
    .enter     = wb_enter,
    .exit      = wb_exit,
    .draw_full = wb_draw_full,
    .update    = wb_update,
    .on_key    = wb_on_key,
    .on_enc    = wb_on_enc
};

/* ================================================================ Timesync Wizard Screen */

static bool s_wiz_active;
static bool s_wiz_dirty;
static wiz_state_t s_wiz_last_st;
static uint32_t s_wiz_last_sec;

static void wiz_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    wiz_view_t v;
    Wizard_GetView(&v);

    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, v.title ? v.title : "HORA UTC", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    const char* s_pill = Timesync_IsSynced() ? "SYNC OK" : "SIN SYNC";
    uint8_t p_st = Timesync_IsSynced() ? WPILL_OK : WPILL_WARN;
    int pw = Widget_PillWidth(s_pill, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 4, 2, 14, s_pill, &Gfx_Font10, p_st, t->panel);

    /* Status card */
    Gfx_RRectAA(6, 22, 308, 72, 5, t->panel, t->bg);
    Gfx_TextFixedField(14, 28, 292, v.l1, &Gfx_Font16, t->accent, t->panel, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(14, 52, 292, v.l2, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(14, 72, 292, v.l3, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);

    /* Options / Progress area */
    if (v.state == WIZ_MENU) {
        for (int i = 0; i < WIZ_ACT_COUNT; i++) {
            int ry = 100 + i * 24;
            bool sel = (i == (int)v.sel);
            uint16_t rbg = sel ? t->accent : t->panel;
            uint16_t rfg = sel ? t->on_accent : t->text;
            Gfx_RRectAA(6, ry, 308, 21, 4, rbg, t->bg);
            Gfx_TextFixedField(14, ry + 3, 292, v.items[i], &Gfx_Font12, rfg, rbg, GFX_ALIGN_LEFT);
        }
    } else if (v.state == WIZ_RADIO_SEL) {
        static const char* const stns[3] = {
            "RWM Moscu (4996 / 9996 / 14996 kHz)",
            "WWV Colorado (5 / 10 / 15 MHz)",
            "WWVH Hawaii (5 / 10 / 15 MHz)"
        };
        for (int i = 0; i < 3; i++) {
            int ry = 104 + i * 28;
            bool sel = (i == (int)v.sel);
            uint16_t rbg = sel ? t->accent : t->panel;
            uint16_t rfg = sel ? t->on_accent : t->text;
            Gfx_RRectAA(6, ry, 308, 24, 4, rbg, t->bg);
            Gfx_TextFixedField(14, ry + 5, 292, stns[i], &Gfx_Font10, rfg, rbg, GFX_ALIGN_LEFT);
        }
    } else if (v.state == WIZ_RADIO) {
        Gfx_RRectAA(6, 108, 308, 60, 5, t->panel, t->bg);
        Gfx_Fill(16, 126, 288, 14, t->panel_alt);
        if (v.progress > 0u) {
            Gfx_Fill(16, 126, ((int)v.progress * 288) / 100, 14, t->ok);
        }
        char pbuf[24];
        snprintf(pbuf, sizeof(pbuf), "Buscando %u%%", (unsigned)v.progress);
        Gfx_Text(160, 146, pbuf, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_CENTER);
    } else if (v.state == WIZ_EDIT || v.state == WIZ_ARMED) {
        static const char* const fnames[WIZ_F_COUNT] = { "HORA", "MIN", "DIA", "MES", "ANO" };
        Gfx_RRectAA(6, 108, 308, 60, 5, t->panel, t->bg);
        char ebuf[32];
        if (v.state == WIZ_ARMED) {
            snprintf(ebuf, sizeof(ebuf), "PULSA OK EN :00");
        } else {
            snprintf(ebuf, sizeof(ebuf), "Editando: %s (ENC3)", fnames[v.sel % WIZ_F_COUNT]);
        }
        Gfx_Text(160, 130, ebuf, &Gfx_Font12, t->warn, t->panel, GFX_ALIGN_CENTER);
    }

    Gfx_Fill(0, 200, GFX_SCR_W, 20, t->bg);
    Gfx_Text(6, 203, "ENC2/3: Mover/Editar  F1: OK  F4: Atras  F5: Salir",
             &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);

    const char* sk[WIDGET_SOFTKEY_COUNT] = { "OK", "ANT.", "SIG.", "ATRAS", "SALIR" };
    Widget_SoftKeys(sk, 0u, &Gfx_Font10);
    s_wiz_dirty = false;
}

static void launch_prop_now(void);

static void wiz_finish_check(void)
{
    wiz_view_t v;
    Wizard_GetView(&v);
    if (v.finished) {
        PendingApp_t p = s_pending_app;
        s_pending_app = PEND_NONE;
        Wizard_Close();
        if (p == PEND_FT8 || p == PEND_FT4 || p == PEND_FT2) { UiV2Radio_SetFreqHz(s_pend_freq); }
        if (p == PEND_FT8)      { launch_ftx_now(FTX_FT8); }
        else if (p == PEND_FT4) { launch_ftx_now(FTX_FT4); }
        else if (p == PEND_FT2) { launch_ftx_now(FTX_FT2); }
        else if (p == PEND_WSPR || p == PEND_PROP || p == PEND_WSPR_RX || p == PEND_IBP) {
            UiV2Radio_RestoreSavedMode();
            if (p == PEND_WSPR) { Screen_Switch(&WsprBeacon_Screen); }
            else if (p == PEND_WSPR_RX) { Screen_Switch(&WsprRx_Screen); }
            else if (p == PEND_IBP)     { Screen_Switch(&Ibp_Screen); }
            else                { launch_prop_now(); }
        }
        else                    { UiV2Radio_RestoreSavedMode(); UiV2_ReturnToMain(); }
    }
}

static void wiz_enter(void)
{
    s_wiz_active = true;
    s_wiz_dirty = true;
    s_wiz_last_st = Wizard_State();
    if (s_wiz_last_st == WIZ_CLOSED) {
        Wizard_Open();
    }
}

static void wiz_exit(void)
{
    s_wiz_active = false;
    if (Wizard_State() != WIZ_CLOSED) {
        Wizard_Close();
    }
}

static void wiz_update(void)
{
    if (!s_wiz_active) { return; }
    if (Wizard_State() == WIZ_RADIO) {
        Wizard_Tick();
    }
    wiz_state_t st = Wizard_State();
    uint32_t sec = (uint32_t)(Timesync_NowMs() / 1000u);
    if (st != s_wiz_last_st || sec != s_wiz_last_sec) {
        s_wiz_last_st = st;
        s_wiz_last_sec = sec;
        s_wiz_dirty = true;
    }
    if (st == WIZ_DONE || st == WIZ_OMITTED) {
        wiz_finish_check();
        return;
    }
    if (s_wiz_dirty) {
        wiz_draw_full();
    }
}

static bool wiz_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: /* OK / SYNC */
        if (Wizard_State() == WIZ_RADIO_SEL) {
            wiz_view_t v;
            Wizard_GetView(&v);
            /* USB dial. RWM is a plain carrier: 1 kHz below it for the 1000 Hz tone the detector expects.
             * WWV/WWVH carry their 1000/1200 Hz tones as modulation. */
            uint32_t f = (v.sel == 0u) ? 9995000u : 10000000u;
            UiV2Radio_SaveAndEnterUsbFreq(f);
        }
        Wizard_Ok();
        wiz_finish_check();
        s_wiz_dirty = true;
        return true;
    case BUTTON_F2_PRESSED: /* ANT. */
        Wizard_Encoder(-1);
        s_wiz_dirty = true;
        return true;
    case BUTTON_F3_PRESSED: /* SIG. */
        Wizard_Encoder(+1);
        s_wiz_dirty = true;
        return true;
    case BUTTON_F4_PRESSED: /* ATRAS */
        Wizard_Back();
        wiz_finish_check();
        s_wiz_dirty = true;
        return true;
    case BUTTON_F5_PRESSED: /* SALIR */
        s_pending_app = PEND_NONE;
        s_wb_return_band = -1;
        Wizard_Close();
        UiV2Radio_RestoreSavedMode();
        UiV2_ReturnToMain();
        return true;
    default:
        return false;
    }
}

static void wiz_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    if (enc == UIV2_ENC2 || enc == UIV2_ENC3 || enc == UIV2_ENCFREQ) {
        Wizard_Encoder((delta > 0) ? 1 : -1);
        s_wiz_dirty = true;
    }
}

static bool wiz_on_touch(int x, int y, bool hold)
{
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return wiz_on_key(kmap[sk], hold);
    }
    wiz_view_t v;
    Wizard_GetView(&v);
    if (v.state == WIZ_MENU && y >= 100 && y < 100 + WIZ_ACT_COUNT * 24) {
        int idx = (y - 100) / 24;
        while ((int)v.sel != idx) {
            Wizard_Encoder(idx > (int)v.sel ? 1 : -1);
            Wizard_GetView(&v);
        }
        return wiz_on_key(BUTTON_F1_PRESSED, false);
    }
    if (v.state == WIZ_RADIO_SEL && y >= 104 && y < 104 + 3 * 28) {
        int idx = (y - 104) / 28;
        while ((int)v.sel != idx) {
            Wizard_Encoder(idx > (int)v.sel ? 1 : -1);
            Wizard_GetView(&v);
        }
        return wiz_on_key(BUTTON_F1_PRESSED, false);
    }
    return false;
}

const Screen TimesyncWizard_Screen = {
    .name      = "HORA UTC",
    .enter     = wiz_enter,
    .exit      = wiz_exit,
    .draw_full = wiz_draw_full,
    .update    = wiz_update,
    .on_key    = wiz_on_key,
    .on_enc    = wiz_on_enc
};

/* ================================================================ Log / USB Screen */

static struct {
    bool     active;
    bool     dirty;
    bool     last_usb;
    uint8_t  last_jst;
    uint8_t  last_pct;
    uint8_t  confirm;     /* 0=none, 1=restore, 2=clear log */
    uint16_t cached_cnt;
    QsoRec   recent[3];
    uint8_t  recent_n;
    char     msg[40];
    uint16_t back;          /* contacts skipped from the newest */
} s_logui;

static void logui_refresh_cache(void)
{
    s_logui.cached_cnt = Log_Count();
    s_logui.recent_n = 0u;
    if (!Log_Busy() && s_logui.cached_cnt > 0u) {
        const uint16_t most = s_logui.cached_cnt > 3u ? (uint16_t)(s_logui.cached_cnt - 3u) : 0u;
        if (s_logui.back > most) { s_logui.back = most; }
        uint8_t want = (s_logui.cached_cnt < 3u) ? (uint8_t)s_logui.cached_cnt : 3u;
        for (uint8_t i = 0u; i < want; i++) {
            uint16_t idx = (uint16_t)(s_logui.cached_cnt - 1u - i - s_logui.back);
            if (Log_Get(idx, &s_logui.recent[s_logui.recent_n])) {
                s_logui.recent_n++;
            }
        }
    }
}

static const char* logui_err_text(UsbJobErr e)
{
    switch (e) {
    case UJE_NO_STICK:  return "Sin pendrive USB";
    case UJE_BUSY:      return "USB ocupado";
    case UJE_FILE:      return "Error de fichero";
    case UJE_IO:        return "Error E/S EEPROM";
    case UJE_BAD_IMAGE: return "Copia CFG invalida";
    case UJE_NO_EEPROM: return "EEPROM no soportada";
    case UJE_ABORTED:   return "Cancelado";
    default:            return "Error USB";
    }
}

static void logui_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, "LOG QSO / USB", &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    bool usb_ok = UsbDrive_IsReady();
    const char* u_txt = usb_ok ? "USB OK" : "SIN USB";
    Gfx_Text(GFX_SCR_W - 6, 3, u_txt, &Gfx_Font10, usb_ok ? t->ok : t->text_dim, t->panel, GFX_ALIGN_RIGHT);

    Gfx_RRectAA(6, 24, 308, 172, 5, t->panel, t->bg);

    char line[56];
    uint16_t cap = Log_Capacity();
    if (cap == 0u) {
        snprintf(line, sizeof(line), "Log EEPROM deshabilitado (sin 24LC)");
    } else {
        snprintf(line, sizeof(line), "QSOs en EEPROM: %u / %u",
                 (unsigned)s_logui.cached_cnt, (unsigned)cap);
    }
    Gfx_TextFixedField(14, 32, 292, line, &Gfx_Font12, t->accent, t->panel, GFX_ALIGN_LEFT);

    Gfx_HLine(14, 52, 292, t->panel_alt);
    for (uint8_t i = 0u; i < 3u; i++) {
        int ry = 58 + (int)i * 20;
        if (i < s_logui.recent_n) {
            const QsoRec* r = &s_logui.recent[i];
            tsu_civil_t civ;
            Tsu_MsToCivil((uint64_t)r->utc_s * 1000ULL, &civ);
            const char* bname = Log_BandName(r->band);
            const char* mname = Log_ModeName(r->mode);
            char rst[14];
            if (r->flags & QSOF_CONTEST) { snprintf(rst, sizeof(rst), "%u/%.4s", (unsigned)Qso_SentSerial(r), r->grid); }
            else                         { snprintf(rst, sizeof(rst), "%+d", (int)r->rst_sent); }
            snprintf(line, sizeof(line), "%02u:%02uZ  %-10.10s %-4s %-4s %s",
                     (unsigned)civ.hour, (unsigned)civ.min, r->call,
                     bname ? bname : "?", mname ? mname : "?", rst);
            Gfx_TextFixedField(14, ry, 292, line, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
        } else if (i == 0u) {
            Gfx_TextFixedField(14, ry, 292, "(Sin QSOs recientes)",
                               &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);
        }
    }

    if (s_logui.cached_cnt > 3u) {                                /* place in the log */
        const int h = 60 * 3 / s_logui.cached_cnt > 6 ? 60 * 3 / s_logui.cached_cnt : 6;
        Gfx_Fill(308, 56, 3, 60, t->panel_alt);
        Gfx_Fill(308, 56 + (60 - h) * s_logui.back / (s_logui.cached_cnt - 3), 3, h, t->accent);
    }

    UsbJobState jst = UsbJob_Status();
    uint8_t pct = UsbJob_Percent();
    Gfx_Fill(14, 130, 292, 12, t->panel_alt);
    if (jst == UJ_RUNNING && pct > 0u) {
        Gfx_Fill(14, 130, ((int)pct * 292) / 100, 12, t->accent);
    } else if (jst == UJ_DONE) {
        Gfx_Fill(14, 130, 292, 12, t->ok);
    }

    if (jst == UJ_RUNNING) {
        const char* kstr = (UsbJob_Kind() == UJK_EXPORT) ? "Exp. ADIF"
                         : ((UsbJob_Kind() == UJK_BACKUP) ? "Copia CFG" : "Rest. CFG");
        snprintf(line, sizeof(line), "%s %u%%", kstr, (unsigned)pct);
    } else if (s_logui.msg[0]) {
        snprintf(line, sizeof(line), "%s", s_logui.msg);
    } else {
        snprintf(line, sizeof(line), "EXP.ADIF->LOG.ADI  CFG->CFGBAK.BIN");
    }
    Gfx_TextFixedField(14, 150, 292, line, &Gfx_Font12,
                       (jst == UJ_ERROR) ? t->alert : t->text, t->panel, GFX_ALIGN_LEFT);

    Gfx_Fill(0, 200, GFX_SCR_W, 20, t->bg);
    Gfx_Text(6, 203, "Dial o tacto en la lista: contactos anteriores",
             &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);

    static const char* const sk[WIDGET_SOFTKEY_COUNT] = {
        "EXP. ADIF", "COPIA CFG", "REST. CFG", "BORRAR", "SALIR"
    };
    uint8_t mask = (s_logui.confirm == 1u) ? (1u << 2)
                 : ((s_logui.confirm == 2u) ? (1u << 3) : 0u);
    Widget_SoftKeys(sk, mask, &Gfx_Font10);
    s_logui.dirty = false;
}

static void logui_enter(void)
{
    s_logui.active = true;
    s_logui.confirm = 0u;
    s_logui.msg[0] = '\0';
    s_logui.back = 0u;
    logui_refresh_cache();
    s_logui.last_usb = UsbDrive_IsReady();
    s_logui.last_jst = (uint8_t)UsbJob_Status();
    s_logui.last_pct = UsbJob_Percent();
    s_logui.dirty = true;
}

static void logui_exit(void)
{
    s_logui.active = false;
}

static void logui_update(void)
{
    if (!s_logui.active) { return; }
    bool usb = UsbDrive_IsReady();
    UsbJobState jst = UsbJob_Status();
    uint8_t pct = UsbJob_Percent();
    if (usb != s_logui.last_usb || (uint8_t)jst != s_logui.last_jst || pct != s_logui.last_pct) {
        s_logui.last_usb = usb;
        s_logui.last_jst = (uint8_t)jst;
        s_logui.last_pct = pct;
        if (jst == UJ_DONE) {
            if (ConfigRestore_RebootRequired()) {
                snprintf(s_logui.msg, sizeof(s_logui.msg), "Restaurado! Reiniciando...");
                logui_draw_full();
                UiV2Radio_RebootNoSave();
            }
            if (UsbJob_Kind() == UJK_EXPORT) {
                snprintf(s_logui.msg, sizeof(s_logui.msg), "OK: %s", UsbJob_FileName());
            } else {
                snprintf(s_logui.msg, sizeof(s_logui.msg), "Copia CFGBAK.BIN OK");
            }
            UsbJob_Reset();
        } else if (jst == UJ_ERROR) {
            snprintf(s_logui.msg, sizeof(s_logui.msg), "%s", logui_err_text(UsbJob_Error()));
            UsbJob_Reset();
        }
        s_logui.dirty = true;
    }
    if (s_logui.dirty) {
        logui_draw_full();
    }
}

static bool logui_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: /* EXP. ADIF */
        s_logui.confirm = 0u;
        if (!LogExport_Start()) {
            snprintf(s_logui.msg, sizeof(s_logui.msg), "%s", logui_err_text(UsbJob_Error()));
            UsbJob_Reset();
        }
        s_logui.dirty = true;
        return true;
    case BUTTON_F2_PRESSED: /* COPIA CFG */
        s_logui.confirm = 0u;
        if (!ConfigBackup_Start()) {
            snprintf(s_logui.msg, sizeof(s_logui.msg), "%s", logui_err_text(UsbJob_Error()));
            UsbJob_Reset();
        }
        s_logui.dirty = true;
        return true;
    case BUTTON_F3_PRESSED: /* REST. CFG */
        if (UiV2Radio_IsTx()) {
            snprintf(s_logui.msg, sizeof(s_logui.msg), "Solo en RX!");
            s_logui.confirm = 0u;
        } else if (s_logui.confirm != 1u) {
            s_logui.confirm = 1u;
            snprintf(s_logui.msg, sizeof(s_logui.msg), "Pulsa REST. CFG otra vez");
        } else {
            s_logui.confirm = 0u;
            if (!ConfigRestore_Start()) {
                snprintf(s_logui.msg, sizeof(s_logui.msg), "%s", logui_err_text(UsbJob_Error()));
                UsbJob_Reset();
            }
        }
        s_logui.dirty = true;
        return true;
    case BUTTON_F4_PRESSED: /* BORRAR LOG */
        if (UiV2Radio_IsTx()) {
            snprintf(s_logui.msg, sizeof(s_logui.msg), "Solo en RX!");
            s_logui.confirm = 0u;
        } else if (s_logui.confirm != 2u) {
            s_logui.confirm = 2u;
            snprintf(s_logui.msg, sizeof(s_logui.msg), "Pulsa BORRAR otra vez");
        } else {
            s_logui.confirm = 0u;
            if (Log_Clear(LOG_CLEAR_TOKEN)) {
                logui_refresh_cache();
                snprintf(s_logui.msg, sizeof(s_logui.msg), "Log borrado");
            } else {
                snprintf(s_logui.msg, sizeof(s_logui.msg), "Error al borrar");
            }
        }
        s_logui.dirty = true;
        return true;
    case BUTTON_F5_PRESSED:
        UiV2_ReturnToMain();
        return true;
    default:
        return false;
    }
}

static void logui_on_enc(uint8_t enc, int delta)
{
    (void)enc;
    const int b = (int)s_logui.back + delta;
    if (delta == 0 || UsbJob_Status() == UJ_RUNNING) { return; }
    s_logui.back = (uint16_t)(b < 0 ? 0 : b);
    logui_refresh_cache();
    s_logui.dirty = true;
}

static bool logui_on_touch(int x, int y, bool hold)
{
    if (y >= 52 && y < 122) { logui_on_enc(0u, y < 87 ? -3 : 3); return true; }
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return logui_on_key(kmap[sk], hold);
    }
    return false;
}

const Screen LogUsb_Screen = {
    .name      = "Log/USB",
    .enter     = logui_enter,
    .exit      = logui_exit,
    .draw_full = logui_draw_full,
    .update    = logui_update,
    .on_key    = logui_on_key,
    .on_enc    = logui_on_enc
};

/* ================================================================ Callsign / Locator Editor Screen */

static struct {
    bool          active;
    bool          dirty;
    bool          edit_grid;
    bool          fresh;      /* nothing changed yet: see TextEdit_TypeKey */
    uint8_t       cursor;
    char          buf[12];
    bool          invalid;    /* GUARDAR refused: explain the format */
    const Screen* return_to;
} s_cgedit;

static char cg_step_char(bool is_grid, uint8_t pos, char cur, int delta)
{
    static const char k_call_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/ ";
    const char* alpha = k_call_chars;
    int len = (int)(sizeof(k_call_chars) - 1u);
    if (is_grid) {
        if (pos < 2u)      { alpha = "ABCDEFGHIJKLMNOPQR"; len = 18; }
        else if (pos < 4u) { alpha = "0123456789"; len = 10; }
        else               { alpha = "abcdefghijklmnopqrstuvwx"; len = 24; }
    }
    int idx = 0;
    for (int i = 0; i < len; i++) {
        if (alpha[i] == cur) { idx = i; break; }
    }
    if (cur == '\0' && delta > 0) { idx = -1; }   /* empty box: the first step gives the first character */
    idx = (idx + delta) % len;
    if (idx < 0) { idx += len; }
    return alpha[idx];
}

static void cg_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, s_cgedit.edit_grid ? "EDITAR LOCATOR" : "EDITAR INDICATIVO",
             &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    Gfx_RRectAA(6, 28, 308, 152, 5, t->panel, t->bg);
    Gfx_Text(16, 40, s_cgedit.edit_grid ? "Maidenhead (6 car., ej. IN83lh):"
                                        : "Indicativo (max 10 car.):",
             &Gfx_Font12, t->text_dim, t->panel, GFX_ALIGN_LEFT);

    int max_len = s_cgedit.edit_grid ? 6 : 10;
    int box_w = 24;
    int gap = 4;
    int start_x = 160 - (max_len * (box_w + gap) - gap) / 2;
    for (int i = 0; i < max_len; i++) {
        int bx = start_x + i * (box_w + gap);
        bool sel = ((int)s_cgedit.cursor == i);
        uint16_t bg = sel ? t->accent : t->panel_alt;
        uint16_t fg = sel ? t->on_accent : t->text;
        Gfx_RRectAA(bx, 76, box_w, 34, 4, bg, t->panel);
        char ch[2] = { s_cgedit.buf[i] ? s_cgedit.buf[i] : ' ', '\0' };
        Gfx_Text(bx + box_w / 2, 84, ch, &Gfx_Font16, fg, bg, GFX_ALIGN_CENTER);
    }

    Gfx_Text(160, 134, "ENC2: Mover cursor   ENC3: Cambiar caracter",
             &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_CENTER);
    if (s_cgedit.invalid) {
        Gfx_Text(160, 154, s_cgedit.edit_grid ? "No valido: 4 o 6 caracteres (IN83 o IN83lh)"
                                              : "No valido: letras, numeros y /, sin huecos",
                 &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_CENTER);
    } else if (!s_cgedit.edit_grid && s_my_call[0] == '\0') {
        Gfx_Text(160, 154, "Hace falta para transmitir FT8, WSPR y baliza",
                 &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_CENTER);
    } else if (s_cgedit.edit_grid && s_my_grid[0] == '\0') {
        Gfx_Text(160, 154, "Hace falta para transmitir WSPR",
                 &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_CENTER);
    }

    const char* sk[WIDGET_SOFTKEY_COUNT] = { "GUARDAR", "CAR -", "CAR +", "BORRAR", "SALIR" };
    Widget_SoftKeys(sk, 0u, &Gfx_Font10);
    s_cgedit.dirty = false;
}

static void cg_enter(void) { s_cgedit.active = true; s_cgedit.dirty = true; }
static void cg_exit(void)  { s_cgedit.active = false; }
static void cg_update(void){ if (s_cgedit.active && s_cgedit.dirty) { cg_draw_full(); } }

static void cg_finish(bool save)
{
    if (save) {
        Station_TrimField(s_cgedit.buf, s_cgedit.edit_grid ? 6 : 10);
        if (s_cgedit.buf[0] == '\0') {
            UiV2_ResetCallGridDefault(!s_cgedit.edit_grid, s_cgedit.edit_grid);
        } else if (!(s_cgedit.edit_grid ? Station_GridValid(s_cgedit.buf) : Station_CallValid(s_cgedit.buf))) {
            s_cgedit.invalid = true;
            s_cgedit.dirty   = true;
            return;
        } else {
            if (s_cgedit.edit_grid) { UiV2_SetCallGrid(NULL, s_cgedit.buf); }
            else                    { UiV2_SetCallGrid(s_cgedit.buf, NULL); }
            UiV2_SaveStationConfig();
        }
    }
    const Screen* ret = s_cgedit.return_to ? s_cgedit.return_to : &MainScreen;
    Screen_Switch(ret);
}

static bool cg_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: cg_finish(true); return true;
    case BUTTON_F2_PRESSED:
        s_cgedit.buf[s_cgedit.cursor] = cg_step_char(s_cgedit.edit_grid, s_cgedit.cursor,
                                                     s_cgedit.buf[s_cgedit.cursor], -1);
        s_cgedit.dirty = true;
        return true;
    case BUTTON_F3_PRESSED:
        s_cgedit.buf[s_cgedit.cursor] = cg_step_char(s_cgedit.edit_grid, s_cgedit.cursor,
                                                     s_cgedit.buf[s_cgedit.cursor], +1);
        s_cgedit.dirty = true;
        return true;
    case BUTTON_F4_PRESSED:
        memset(s_cgedit.buf, 0, sizeof(s_cgedit.buf));
        s_cgedit.cursor = 0u;
        s_cgedit.dirty = true;
        return true;
    case BUTTON_F5_PRESSED:
        cg_finish(false);
        return true;
    default:
        return false;
    }
}

static void cg_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    s_cgedit.fresh = false;
    int max_len = s_cgedit.edit_grid ? 6 : 10;
    if (enc == UIV2_ENC2 || enc == UIV2_ENCFREQ) {
        int c = ((int)s_cgedit.cursor + delta) % max_len;
        if (c < 0) { c += max_len; }
        s_cgedit.cursor = (uint8_t)c;   /* an empty box stays empty: passing over it must not add a letter */
        s_cgedit.dirty = true;
    } else if (enc == UIV2_ENC3) {
        s_cgedit.buf[s_cgedit.cursor] = cg_step_char(s_cgedit.edit_grid, s_cgedit.cursor,
                                                     s_cgedit.buf[s_cgedit.cursor], delta);
        s_cgedit.dirty = true;
    }
}

static bool cg_on_touch(int x, int y, bool hold)
{
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return cg_on_key(kmap[sk], hold);
    }
    int max_len = s_cgedit.edit_grid ? 6 : 10;
    int box_w = 24, gap = 4;
    int start_x = 160 - (max_len * (box_w + gap) - gap) / 2;
    if (y >= 72 && y <= 114) {
        for (int i = 0; i < max_len; i++) {
            int bx = start_x + i * (box_w + gap);
            if (x >= bx && x < bx + box_w) {
                s_cgedit.cursor = (uint8_t)i;
                s_cgedit.dirty = true;
                return true;
            }
        }
    }
    return false;
}

const Screen CallGridEditor_Screen = {
    .name      = "Call/Grid",
    .enter     = cg_enter,
    .exit      = cg_exit,
    .draw_full = cg_draw_full,
    .update    = cg_update,
    .on_key    = cg_on_key,
    .on_enc    = cg_on_enc
};

/* ================================================================ Apps Launcher (pages of 3x4 tiles) */

enum { APP_FT8 = 0, APP_SSTV, APP_TEXT, APP_WSPR, APP_SWR, APP_PROP, APP_SUN, APP_TIME, APP_LOG, APP_JTTY, APP_CONTEST, APP_MEM,
       APP_WSPRRX, APP_IBP, APP_DSC, APP_TEXTS, APP_NAVTEX, APP_SSTVTX, APP_FAX, APP_MORSE, APP_PANEL, APP_COUNT };
static void apps_launch(int idx);
#define APP_PAGE  12
#define APP_PAGES ((APP_COUNT + APP_PAGE - 1) / APP_PAGE)
#define APP_TILE_Y(row) (22 + (row) * 44)
#define APP_TILE_H 41

typedef struct {
    const char* title;
    const char* sub;
    const char* help;
} AppTileDef;

static const AppTileDef k_app_tiles[APP_COUNT] = {
    { "FT8 / FT4",    "QSO Digital",    "Decodificador y secuenciador FT8/FT4/FT2" },
    { "SSTV RX",      "Imagenes",       "Recibir imagenes SSTV y guardarlas en USB" },
    { "CW PSK RTTY",  "Descifrar",      "Texto recibido en CW, PSK31/63/125 y RTTY" },
    { "WSPR / BALIZA","Baliza TX",      "Transmisor WSPR-2 y baliza CW/QRSS" },
    { "ANALIZ. ROE",  "Curva + T1",     "Barrido 1W de ROE y acoplador T1" },
    { "PROPAG. FT8",  "10 Bandas",      "Escaner de propagacion FT8 multibanda" },
    { "SOL / BAT.",   "Efem. + Vbat",   "Orto, ocaso, grayline y alarma bat." },
    { "HORA UTC",     "Sync Reloj",     "Asistente UTC (SYNC / Manual / Radio)" },
    { "LOG / USB",    "ADIF + CFG",     "Log EEPROM, export ADIF y copia USB" },
    { "JTTY",         "RTTY moderno",   "QSO de concurso en JTTY (WSJT-X 3.2)" },
    { "CONCURSO",     "Voz y numeros",  "CQ de voz desde USB y numero de serie" },
    { "MEMORIAS",     "Nombre y scan",  "40 memorias con nombre y escaneo" },
    { "WSPR RX",      "Quien se oye",   "Descifra WSPR: estacion, dB y distancia" },
    { "BALIZAS",      "NCDXF 14-28",    "18 balizas: que bandas estan abiertas" },
    { "DSC",          "Barcos MF/HF",   "Llamadas digitales maritimas y socorro" },
    { "TEXTOS",       "CW RTTY PSK",    "Textos preparados con los dos indicativos" },
    { "NAVTEX",       "Avisos barcos",  "Avisos a la navegacion: temporales, rescates" },
    { "SSTV TX",      "Enviar foto",    "Enviar por SSTV una imagen del pendrive" },
    { "FAX",          "Mapas tiempo",   "Mapas del tiempo de 18 emisoras, con horarios" },
    { "MORSE",        "Entrenador",     "Aprender y practicar: suena, no transmite" },
    { "PANEL",        "Cambia el aspecto", "Clasico, aguja con dos VFO, o relieve 3D" },
};

static struct {
    bool active;
    bool dirty;
    int  selected;
} s_apps;

/* SSTV TX screen (APPS tile 1 held): enters SSTV digital mode at the standard
 * band frequency when not already there, then switches. The screen itself never
 * keys the radio (explicit Send only). */
static void open_sstv_tx_app(void)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    if (!(snap.dmod_mode == UIV2_DEMOD_DIGI && snap.digital_mode == UIV2_DIGI_SSTV)) {
        uint32_t f = std_freq_for_band(STD_MODE_SSTV, snap.freq_hz);
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_SSTV, f);
    }
    Screen_Switch(&SstvTx_Screen);
}

/* ---- received text: CW, PSK, RTTY, NAVTEX, DSC ---- */
static void open_dtv(dtv_mode_t m)
{
    DigiTextView_SetCwTarget(UiV2Radio_CwToneHz());
    DigiTextView_SetHiddenKinds(ts.ea2oy_navtex_hide);
    DigiTextView_Init(m);
    Screen_Switch(&DigiTextView_Screen);
}

static dtv_mode_t dtv_mode_of(const UiV2Radio_Snapshot* s)       /* what the radio is receiving now */
{
    if (s->dmod_mode == UIV2_DEMOD_CW) { return DTV_MODE_CW; }
    if (s->dmod_mode == UIV2_DEMOD_DIGI && s->digital_mode == UIV2_DIGI_RTTY) { return DTV_MODE_RTTY; }
    if (s->dmod_mode == UIV2_DEMOD_DIGI && s->digital_mode == UIV2_DIGI_BPSK) {
        float bd; uint32_t sh;
        UiV2Radio_DigiParams(&bd, &sh);
        return bd < 40.0f ? DTV_MODE_PSK31 : bd < 80.0f ? DTV_MODE_PSK63 : DTV_MODE_PSK125;
    }
    return DTV_MODE_COUNT;
}

static void open_text_view(void)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    if (dtv_mode_of(&snap) == DTV_MODE_COUNT) {                  /* from voice: PSK, on the same frequency */
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_BPSK, 0u);
        UiV2Radio_GetSnapshot(&snap);
    }
    open_dtv(dtv_mode_of(&snap));
}

static void dtv_action(dtv_action_t a, int value)
{
    UiV2Radio_Snapshot snap;
    switch (a) {
    case DTV_ACT_MODE:                                           /* PSK <-> RTTY */
        UiV2Radio_GetSnapshot(&snap);
        if (UiV2Radio_IsTx()) { break; }
        UiV2Radio_SetDigiMode(snap.digital_mode == UIV2_DIGI_RTTY ? UIV2_DIGI_BPSK : UIV2_DIGI_RTTY);
        break;                                                   /* dtv_step() follows the radio */
    case DTV_ACT_SPEED:  UiV2Radio_DigiSpeedNext(); break;
    case DTV_ACT_SHIFT:  UiV2Radio_RttyShiftNext(); break;
    case DTV_ACT_CENTER: UiV2Radio_CenterSignal(value); break;
    case DTV_ACT_KINDS:  ts.ea2oy_navtex_hide = (uint16_t)value; break;
    default: break;
    }
}

/* each pass of the main loop with the text screen open */
static void dtv_step(const UiV2Radio_Snapshot* s, uint64_t utc_ms)
{
    dtv_mode_t m = DigiTextView_Mode();
    if (m == DTV_MODE_DSC) { DscApp_Step(s->freq_hz); return; }
    if (m == DTV_MODE_NAVTEX) {
        DigiTextView_SetNavtex(s->freq_hz < 505000u ? 4u : s->freq_hz < 1000000u ? 5u : 1u, (uint32_t)(utc_ms / 60000u));
        Navtex_Step(2000u);
        return;
    }
    const dtv_mode_t now = dtv_mode_of(s);                       /* the mode or the speed may change with a key or from the PC */
    if (now != DTV_MODE_COUNT && now != m) { DigiTextView_SetMode(now); m = now; }
    float bd; uint32_t sh;
    UiV2Radio_DigiParams(&bd, &sh);
    if (m == DTV_MODE_CW)        { Cw2_Step(2000u); }
    else if (m == DTV_MODE_RTTY) { DigiTextView_SetRtty(bd, sh); }
    else {
        if (PskAfc_Baud() != bd) { PskAfc_SetBaud(bd); }
        PskAfc_Step(2000u);
    }
}

static void launch_prop_now(void)
{
    uint32_t ovl_bytes = 0u, sram_bytes = 0u;
    void* ovl  = Overlay_Acquire(OVL_FTX, &ovl_bytes);
    void* sram = Overlay_GetFtxSram(&sram_bytes);
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_FT8, std_freq_for_band(STD_MODE_FT8, snap.freq_hz));
    Ftx_SetFine(ts.ea2oy_ft8_fine != 0u);
    Ftx_StartEx(FTX_FT8, ovl, ovl_bytes, sram, sram_bytes);
    s_ftx_last_slot = UINT64_MAX;
    Screen_Switch(&PropScannerScreen);
}

static void swr_configure_from_radio(void)
{
    uint32_t lo = 0u, hi = 0u, dial = 0u;
    (void)UiV2Radio_GetBandBounds(&lo, &hi, &dial);
    Tools_SwrConfigureBand(lo, hi, dial);
}

static void apps_launch(int idx)
{
    if (s_ftx_open) { return; }   /* the FT8 engine owns the shared buffers until its own SALIR */
    switch (idx) {
    case APP_FT8:
        open_ftx_app(FTX_FT8);
        break;
    case APP_SSTV:
        s_img.is_wefax = false;
        Screen_Switch(&SstvWefax_Screen);
        break;
    case APP_TEXT:
        open_text_view();
        break;
    case APP_NAVTEX: {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_NAVTEX, std_freq_for_band(STD_MODE_NAVTEX, snap.freq_hz));
        open_dtv(DTV_MODE_NAVTEX);
        break;
    }
    case APP_PANEL:                                           /* the next one, shown at once */
        ts.ea2oy_panel = (uint8_t)((ts.ea2oy_panel + 1u) % MAINSCR_PANEL_COUNT);
        MainScreen_SetPanel(ts.ea2oy_panel);
        UiV2_ReturnToMain();
        UiV2_Toast(MainScreen_PanelName(ts.ea2oy_panel));
        break;
    case APP_MORSE:
        Screen_Switch(&Morse_Screen);
        break;
    case APP_FAX: {
        const uint64_t ms = Timesync_NowMs();
        FaxApp_Load(ts.ea2oy_fax);
        FaxApp_SetTime((uint32_t)(ms / 60000u % 1440u));
        Screen_Switch(&FaxList_Screen);
        break;
    }
    case APP_SSTVTX:
        open_sstv_tx_app();
        break;
    case APP_WSPR:
        Screen_Switch(&WsprBeacon_Screen);
        break;
    case APP_SWR: {
        uint32_t ovl_bytes = 0u;
        (void)Overlay_Acquire(OVL_TOOLS, &ovl_bytes);
        Tools_SwrSetT1TargetWatts(UiV2Radio_GetT1TargetWatts());
        swr_configure_from_radio();
        Screen_Switch(&SwrAnalyzerScreen);
        break;
    }
    case APP_PROP:
        if (!Timesync_IsSynced()) {   /* FT8 needs the time to find its 15 s slots */
            sync_then_open(PEND_PROP);
        } else {
            launch_prop_now();
        }
        break;
    case APP_SUN: {
        uint32_t ovl_bytes = 0u;
        (void)Overlay_Acquire(OVL_TOOLS, &ovl_bytes);
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        Tools_SetLocator(s_my_grid);
        Tools_SetUtcMs(Timesync_NowMs());
        Tools_BatteryUpdate(snap.vbat_mv);
        Screen_Switch(&SunBatteryScreen);
        break;
    }
    case APP_TIME:
        s_pending_app = PEND_NONE;
        Wizard_Open();
        Screen_Switch(&TimesyncWizard_Screen);
        break;
    case APP_LOG:
        Screen_Switch(&LogUsb_Screen);
        break;
    case APP_JTTY: {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        JttyScreen_SetDial(std_freq_for_band(STD_MODE_JTTY, snap.freq_hz));
        Screen_Switch(&Jtty_Screen);
        break;
    }
    case APP_CONTEST:
        Screen_Switch(&Contest_Screen);
        break;
    case APP_MEM:
        Screen_Switch(&Memories_Screen);
        break;
    case APP_WSPRRX: {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        WsprRxApp_SetDial(std_freq_for_band(STD_MODE_WSPR, snap.freq_hz));
        if (!Timesync_IsSynced()) { sync_then_open(PEND_WSPR_RX); }
        else                      { Screen_Switch(&WsprRx_Screen); }
        break;
    }
    case APP_IBP:
        if (!Timesync_IsSynced()) { sync_then_open(PEND_IBP); }
        else                      { Screen_Switch(&Ibp_Screen); }
        break;
    case APP_DSC: {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        if (!DscApp_Open(std_freq_for_band(STD_MODE_DSC, snap.freq_hz))) { UiV2_Toast("SIN MEMORIA"); break; }
        open_dtv(DTV_MODE_DSC);
        break;
    }
    case APP_TEXTS:
        Screen_Switch(&Texts_Screen);
        break;
    default:
        break;
    }
}

static void apps_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);

    /* Header */
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_HLine(0, 19, GFX_SCR_W, t->accent);
    int hx = 4;
    hx += Widget_PillState(hx, 2, 15, "APPS", &Gfx_Font10, WPILL_ACCENT, t->panel) + 6;
    Gfx_Text(hx, 3, "APLICACIONES EA2OY", &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);

    char cnt[12];
    const int page = s_apps.selected / APP_PAGE;
    snprintf(cnt, sizeof(cnt), "PAG. %d/%d  >", page + 1, APP_PAGES);
    Gfx_TextFixedField(232, 3, 82, cnt, &Gfx_Font10, t->accent, t->panel, GFX_ALIGN_RIGHT);

    /* 3x4 tile grid */
    for (int i = page * APP_PAGE; i < APP_COUNT && i < (page + 1) * APP_PAGE; i++) {
        int col = i % 3;
        int row = (i % APP_PAGE) / 3;
        int tx  = 6 + col * 104;
        int ty  = APP_TILE_Y(row);
        bool sel = (i == s_apps.selected);
        uint16_t bg  = sel ? t->accent : t->panel;
        uint16_t tfg = sel ? t->on_accent : t->text;
        uint16_t sfg = sel ? t->on_accent : t->accent;

        Gfx_RRectAA(tx, ty, 100, APP_TILE_H, 5, bg, t->bg);
        Gfx_TextFixedField(tx + 6, ty + 6, 88, k_app_tiles[i].title, &Gfx_Font10, tfg, bg, GFX_ALIGN_LEFT);
        Gfx_TextFixedField(tx + 6, ty + 22, 88, k_app_tiles[i].sub, &Gfx_Font10, sfg, bg, GFX_ALIGN_LEFT);
    }

    /* Footer */
    Gfx_Fill(0, 200, GFX_SCR_W, 20, t->bg);
    Gfx_HLine(0, 200, GFX_SCR_W, t->panel);
    Gfx_TextFixedField(6, 205, GFX_SCR_W - 12, k_app_tiles[s_apps.selected].help,
                       &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);

    /* Softkeys */
    static const char* const sk[WIDGET_SOFTKEY_COUNT] = {
        "ABRIR", "ANT.", "SIG.", "MENU", "SALIR"
    };
    Widget_SoftKeys(sk, 0u, &Gfx_Font12);
    s_apps.dirty = false;
}

static void apps_enter(void)  { s_apps.active = true; s_apps.dirty = true; }
static void apps_exit(void)   { s_apps.active = false; }
static void apps_update(void) { if (s_apps.active && s_apps.dirty) { apps_draw_full(); } }

static bool apps_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED:
        apps_launch(s_apps.selected);
        return true;
    case BUTTON_F2_PRESSED:
        s_apps.selected = (s_apps.selected + APP_COUNT - 1) % APP_COUNT;
        s_apps.dirty = true;
        return true;
    case BUTTON_F3_PRESSED:
        s_apps.selected = (s_apps.selected + 1) % APP_COUNT;
        s_apps.dirty = true;
        return true;
    case BUTTON_F4_PRESSED:
        UiV2_OpenMenu();
        return true;
    case BUTTON_F5_PRESSED:
        UiV2_ReturnToMain();
        return true;
    default:
        return false;
    }
}

static void apps_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    if (enc == UIV2_ENC2 || enc == UIV2_ENCFREQ) {
        int n = (s_apps.selected + delta) % APP_COUNT;
        if (n < 0) { n += APP_COUNT; }
        s_apps.selected = n;
        s_apps.dirty = true;
    } else if (enc == UIV2_ENC3 && delta > 0) {
        apps_launch(s_apps.selected);
    }
}

static bool apps_on_touch(int x, int y, bool hold)
{
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return apps_on_key(kmap[sk], hold);
    }
    const int page = s_apps.selected / APP_PAGE;
    if (y < 20 && x >= 210) {                  /* page number: next page */
        s_apps.selected = ((page + 1) % APP_PAGES) * APP_PAGE;
        s_apps.dirty = true;
        return true;
    }
    for (int i = page * APP_PAGE; i < APP_COUNT && i < (page + 1) * APP_PAGE; i++) {
        int col = i % 3;
        int row = (i % APP_PAGE) / 3;
        int tx  = 6 + col * 104;
        int ty  = APP_TILE_Y(row);
        if (x >= tx && x < tx + 100 && y >= ty && y < ty + APP_TILE_H) {
            s_apps.selected = i;
            apps_launch(i); /* 1-tap access */
            return true;
        }
    }
    return false;
}

const Screen AppsLauncher_Screen = {
    .name      = "APPS",
    .enter     = apps_enter,
    .exit      = apps_exit,
    .draw_full = apps_draw_full,
    .update    = apps_update,
    .on_key    = apps_on_key,
    .on_enc    = apps_on_enc
};

/* ================================================================ QuickMenu Backend */

static void fax_listen(void)
{
    ts.ea2oy_fax = FaxApp_Cfg();
    s_img.is_wefax = true;
    Screen_Switch(&SstvWefax_Screen);
}

static bool s_psk_afc_hold;   /* AFC frozen from the quick menu */

static QuickMenuMode_t qm_get_mode(void* ctx)
{
    (void)ctx;
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    if (s.dmod_mode == UIV2_DEMOD_CW) { return QM_MODE_CW; }
    if (s.dmod_mode == UIV2_DEMOD_DIGI) {
        if (s.digital_mode == UIV2_DIGI_FT8 || s.digital_mode == UIV2_DIGI_FT4 ||
            s.digital_mode == UIV2_DIGI_FT2) { return s_qm_ftx2 ? QM_MODE_FTX2 : QM_MODE_FTX; }
        if (s.digital_mode == UIV2_DIGI_SSTV || s.digital_mode == UIV2_DIGI_WEFAX) { return QM_MODE_SSTV; }
        return QM_MODE_DIGI;
    }
    return QM_MODE_SSB;
}

static void qm_get_value(void* ctx, QuickMenuMode_t mode, uint16_t opt_id,
                         char* val_out, int val_cap, MenuV2Color_t* clr_out)
{
    (void)ctx; (void)mode;
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    *clr_out = MENUV2_CLR_NORMAL;

    switch (opt_id) {
    case QM_OPT_NR:
        if (s.nr_on) {
            snprintf(val_out, (size_t)val_cap, "ON (%u)", (unsigned)s.nr_strength);
            *clr_out = MENUV2_CLR_OK;
        } else {
            snprintf(val_out, (size_t)val_cap, "OFF");
            *clr_out = MENUV2_CLR_DIM;
        }
        break;
    case QM_OPT_NB:
        if (s.nb_on) {
            snprintf(val_out, (size_t)val_cap, "ON (%u)", (unsigned)s.nb_setting);
            *clr_out = MENUV2_CLR_OK;
        } else {
            snprintf(val_out, (size_t)val_cap, "OFF");
            *clr_out = MENUV2_CLR_DIM;
        }
        break;
    case QM_OPT_AGC:
        snprintf(val_out, (size_t)val_cap, "%s", agc_pill_text(s.agc_mode));
        *clr_out = (s.agc_mode == 5u) ? MENUV2_CLR_WARN : MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_FILTER:
        snprintf(val_out, (size_t)val_cap, "%s", s.filter_name);
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_POWER:
        UiV2Radio_PowerString(s.tx_power_level, val_out, val_cap);
        *clr_out = MENUV2_CLR_WARN;
        break;
    case QM_OPT_ATT_PRE:
        if (s.rf_codec_gain >= 9u) {
            snprintf(val_out, (size_t)val_cap, "AUTO");
            *clr_out = MENUV2_CLR_OK;
        } else {
            snprintf(val_out, (size_t)val_cap, "GAIN %u", (unsigned)s.rf_codec_gain);
            *clr_out = MENUV2_CLR_WARN;
        }
        break;
    case QM_OPT_THEME: {
        static const char* const tn[3] = { "Oscuro", "Alto Contr.", "Noct. Rojo" };
        int th = Gfx_GetTheme();
        snprintf(val_out, (size_t)val_cap, "%s", tn[(th >= 0 && th < 3) ? th : 0]);
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    }
    case QM_OPT_TIME_SYNC:
        format_utc_clock(Timesync_NowMs(), val_out);
        *clr_out = Timesync_IsSynced() ? MENUV2_CLR_OK : MENUV2_CLR_WARN;
        break;
    case QM_OPT_CW_WPM:
        snprintf(val_out, (size_t)val_cap, "%u WPM", (unsigned)s.cw_keyer_speed);
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_CW_DECODER:
        snprintf(val_out, (size_t)val_cap, "%s", s.cw_decoder_enable ? "ON" : "OFF");
        *clr_out = s.cw_decoder_enable ? MENUV2_CLR_OK : MENUV2_CLR_DIM;
        break;
    case QM_OPT_CW_SIDETONE:
        snprintf(val_out, (size_t)val_cap, "%u Hz", (unsigned)s.cw_sidetone_freq);
        break;
    case QM_OPT_CW_BEACON:
        snprintf(val_out, (size_t)val_cap, "Abrir Baliza");
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_FTX_PROTO:
        snprintf(val_out, (size_t)val_cap, "%s",
                 (ScreenFtx_State()->proto == FTX_FT2) ? "FT2" :
                 (ScreenFtx_State()->proto == FTX_FT4) ? "FT4" : "FT8");
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_FTX_AUTO:
        snprintf(val_out, (size_t)val_cap, "%s", FtxQso_AutoName(ScreenFtx_Qso()->cfg.auto_mode));
        *clr_out = MENUV2_CLR_OK;
        break;
    case QM_OPT_FTX_FINE: {              /* mode, time of the last decoding and whether it was cut short */
        ftx_stats_t st;
        Ftx_GetStats(&st);
        snprintf(val_out, (size_t)val_cap, "%s %u.%us%s", ts.ea2oy_ft8_fine ? "FINA" : "NORMAL",
                 st.decode_ms / 1000u, (st.decode_ms % 1000u) / 100u, st.cut ? " CORTA" : "");
        *clr_out = st.cut ? MENUV2_CLR_WARN : MENUV2_CLR_OK;
        break;
    }
    case QM_OPT_FTX_CQ_TO:
        snprintf(val_out, (size_t)val_cap, "%s", ts.ea2oy_ft8_cq_to ? k_cq_to[ts.ea2oy_ft8_cq_to % CQ_TO_COUNT] : "TODOS");
        break;
    case QM_OPT_FTX_SPOT:
        snprintf(val_out, (size_t)val_cap, "%s", ts.ea2oy_ft8_spot ? "AUTO" : "FIJA");
        *clr_out = ts.ea2oy_ft8_spot ? MENUV2_CLR_OK : MENUV2_CLR_NORMAL;
        break;
    case QM_OPT_FTX_ANSWER:
        snprintf(val_out, (size_t)val_cap, "%s", ScreenFtx_Qso()->cfg.auto_answer ? "SI" : "NO");
        *clr_out = ScreenFtx_Qso()->cfg.auto_answer ? MENUV2_CLR_ALERT : MENUV2_CLR_DIM;
        break;
    case QM_OPT_FTX_HOUND:
        snprintf(val_out, (size_t)val_cap, "%s", ScreenFtx_Qso()->cfg.hound ? "SI" : "NO");
        *clr_out = ScreenFtx_Qso()->cfg.hound ? MENUV2_CLR_WARN : MENUV2_CLR_DIM;
        break;
    case QM_OPT_FTX_WATCH: {
        char c[16];
        if (ScreenFtx_SelectedCall(c)) {
            snprintf(val_out, (size_t)val_cap, "%.11s %s", c, FtxWatch_Is(c) ? "SI" : "NO");
            *clr_out = FtxWatch_Is(c) ? MENUV2_CLR_WARN : MENUV2_CLR_NORMAL;
        } else {
            snprintf(val_out, (size_t)val_cap, "%d EN LISTA", FtxWatch_Count());
        }
        break;
    }
    case QM_OPT_FTX_PAGE:
        snprintf(val_out, (size_t)val_cap, "%s", s_qm_ftx2 ? "1/2" : "2/2");
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_FTX_PARITY:
        snprintf(val_out, (size_t)val_cap, "%s", ScreenFtx_State()->tx_parity ? "IMPAR" : "PAR");
        break;
    case QM_OPT_SSTV_MODE:
        snprintf(val_out, (size_t)val_cap, "%s",
                 s_img.forced_sstv_mode >= 0 ? Sstv_ModeName(s_img.forced_sstv_mode) : "Auto VIS");
        break;
    case QM_OPT_SSTV_SAVE:
        snprintf(val_out, (size_t)val_cap, "Guardar BMP");
        break;
    case QM_OPT_DIGI_MODE:
        snprintf(val_out, (size_t)val_cap, "%s", demod_pill_text(&s));
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_DIGI_AFC:
        snprintf(val_out, (size_t)val_cap, "%s", s_psk_afc_hold ? "FIJO" : PskAfc_IsLocked() ? "LOCK" : "AUTO");
        *clr_out = MENUV2_CLR_OK;
        break;
    default:
        snprintf(val_out, (size_t)val_cap, "--");
        *clr_out = MENUV2_CLR_DIM;
        break;
    }
}

static void qm_adjust(void* ctx, QuickMenuMode_t mode, uint16_t opt_id, int delta)
{
    (void)ctx; (void)mode;
    switch (opt_id) {
    case QM_OPT_NR:       UiV2Radio_AdjustNR(delta); break;
    case QM_OPT_NB:       UiV2Radio_AdjustNB(delta); break;
    case QM_OPT_AGC:      UiV2Radio_AdjustAGC(delta); break;
    case QM_OPT_FILTER:   UiV2Radio_AdjustFilter(delta); break;
    case QM_OPT_POWER:    UiV2Radio_AdjustPower(delta); break;
    case QM_OPT_ATT_PRE:  UiV2Radio_AdjustAttPre(delta); break;
    case QM_OPT_THEME: {
        int th = (Gfx_GetTheme() + ((delta < 0) ? (GFX_THEME_COUNT - 1) : 1)) % GFX_THEME_COUNT;
        Gfx_SetTheme(th);
        UiV2_SyncThemeFromTs((uint8_t)th);
        break;
    }
    case QM_OPT_TIME_SYNC:
        if (s_ftx_open) { ftx_cb_menu(true); break; }   /* stops FT8 cleanly and comes back to it */
        s_pending_app = PEND_NONE;
        Wizard_Open();
        Screen_Switch(&TimesyncWizard_Screen);
        break;
    case QM_OPT_CW_WPM:      UiV2Radio_AdjustCwWpm(delta); break;
    case QM_OPT_CW_DECODER:  UiV2Radio_AdjustCwDecoder(delta); break;
    case QM_OPT_CW_SIDETONE: UiV2Radio_AdjustCwSidetone(delta); break;
    case QM_OPT_CW_BEACON:   Screen_Switch(&WsprBeacon_Screen); break;
    case QM_OPT_FTX_PROTO: {
        /* cycle FT8 -> FT4 -> FT2 -> FT8 */
        ftx_proto_t cur = (ftx_proto_t)ScreenFtx_State()->proto;
        ftx_proto_t nxt = (cur == FTX_FT8) ? FTX_FT4 : (cur == FTX_FT4) ? FTX_FT2 : FTX_FT8;
        ftx_cb_mode_changed(nxt);
        break;
    }
    case QM_OPT_FTX_FINE:
        ts.ea2oy_ft8_fine ^= 1u;
        ftx_restart((ftx_proto_t)ScreenFtx_State()->proto);    /* the waterfall has another shape: start again */
        break;
    case QM_OPT_FTX_AUTO:    FtxQso_CycleAutoMode(ScreenFtx_Qso()); break;
    case QM_OPT_FTX_PARITY:
        ScreenFtx_State()->tx_parity ^= 1u;
        ts.ea2oy_ft8_parity = ScreenFtx_State()->tx_parity;
        ScreenFtx_Qso()->cfg.cq_parity = ScreenFtx_State()->tx_parity;   /* used from the next CQ on */
        break;
    case QM_OPT_FTX_CQ_TO:                                     /* used from the next CQ on */
        ts.ea2oy_ft8_cq_to = (uint8_t)((ts.ea2oy_ft8_cq_to + (delta < 0 ? CQ_TO_COUNT - 1u : 1u)) % CQ_TO_COUNT);
        ftx_set_cq_to();
        break;
    case QM_OPT_FTX_SPOT:    ts.ea2oy_ft8_spot ^= 1u; break;
    case QM_OPT_FTX_ANSWER:
        if (!Station_CallValid(s_my_call)) { UiV2_Toast("FALTA EL INDICATIVO"); break; }
        if (ScreenFtx_Qso()->cfg.auto_answer) { FtxQso_Abort(ScreenFtx_Qso()); }
        else                                  { FtxQso_SetAutoAnswer(ScreenFtx_Qso(), true); }
        break;
    case QM_OPT_FTX_HOUND:   FtxQso_SetHound(ScreenFtx_Qso(), !ScreenFtx_Qso()->cfg.hound); break;
    case QM_OPT_FTX_WATCH: {
        char c[16];
        if (delta != 0 || !ScreenFtx_SelectedCall(c)) {
            TextEdit_Open("VIGILAR INDICATIVO O PREFIJO", "", FTX_WATCH_LEN, true, watch_typed, &QuickMenu_Screen);
        } else if (FtxWatch_Is(c) && !FtxWatch_Has(c)) {
            UiV2_Toast("ESTA POR SU PREFIJO");
        } else {
            (void)watch_typed(c);
        }
        break;
    }
    case QM_OPT_FTX_PAGE:    s_qm_ftx2 = !s_qm_ftx2; break;
    case QM_OPT_SSTV_MODE:
        s_img.forced_sstv_mode = (int8_t)(s_img.forced_sstv_mode + ((delta < 0) ? -1 : 1));
        if (s_img.forced_sstv_mode >= (int8_t)SSTV_MODE_COUNT) { s_img.forced_sstv_mode = -1; }
        if (s_img.forced_sstv_mode < -1) { s_img.forced_sstv_mode = (int8_t)SSTV_MODE_COUNT - 1; }
        (void)Sstv_ForceMode(s_img.forced_sstv_mode);
        break;
    case QM_OPT_DIGI_AFC:
        s_psk_afc_hold = !s_psk_afc_hold;
        PskAfc_Hold(s_psk_afc_hold);
        break;
    case QM_OPT_SSTV_SAVE:   img_toggle_save_bmp(); Screen_Switch(&SstvWefax_Screen); break;
    case QM_OPT_DIGI_MODE:   UiV2Radio_AdjustDigiMode(delta); break;
    default: break;
    }
}

static void qm_on_open_menu(void* ctx) { (void)ctx; UiV2_OpenMenu(); }
static void qm_on_close(void* ctx)     { (void)ctx; UiV2_ReturnToMain(); }

static const QuickMenuBackend s_qm_backend = {
    .ctx          = NULL,
    .get_mode     = qm_get_mode,
    .get_value    = qm_get_value,
    .adjust       = qm_adjust,
    .on_open_menu = qm_on_open_menu,
    .on_close     = qm_on_close
};

/* ================================================================ Tools & Menu Exit Callbacks */

static void on_menu_exit(void* ctx)
{
    (void)ctx;
    UiV2_ReturnToMain();
}

static void on_dtv_exit(void)
{
    DscApp_Close();
    UiV2Radio_RestoreSavedMode();
    UiV2_ReturnToMain();
}

static void swr_cb_set_freq(uint32_t hz)               { UiV2Radio_SetFreqHz(hz); }
static void swr_cb_set_tx(bool on, float d)            { UiV2Radio_SetTxDrive(on ? 1u : 0u, d); }
static bool swr_cb_read_coupler(float* fw, float* swr) { return UiV2Radio_ReadCoupler(fw, swr) != 0u; }
static uint32_t swr_cb_coupler_seq(bool restart)       { return UiV2Radio_CouplerSeq(restart ? 1u : 0u); }
static void swr_cb_t1_tune_start(uint32_t hz, uint8_t band_id)
{
    UiV2Radio_T1StartTune(hz, band_id);
}
static void swr_cb_exit(void)
{
    Overlay_Release(OVL_TOOLS);
    UiV2_ReturnToMain();
}

static const ToolsSwrCallbacks s_swr_cb = {
    .set_freq_hz     = swr_cb_set_freq,
    .set_tx_drive    = swr_cb_set_tx,
    .read_coupler    = swr_cb_read_coupler,
    .on_t1_tune_start = swr_cb_t1_tune_start,
    .on_exit         = swr_cb_exit,
    .coupler_seq     = swr_cb_coupler_seq,
    .on_next_band    = UiV2_BandNext
};

static void prop_cb_set_freq(uint32_t hz) { UiV2Radio_SetFreqHz(hz); }
static void prop_cb_tune_band(uint8_t idx, uint32_t hz)
{
    (void)idx;
    UiV2Radio_SetFreqHz(hz);
}
static void prop_cb_exit(void)
{
    Ftx_Stop();
    Overlay_Release(OVL_FTX);
    s_ftx_last_slot = UINT64_MAX;
    UiV2Radio_RestoreSavedMode();
    UiV2_ReturnToMain();
}

static const ToolsPropCallbacks s_prop_cb = {
    .set_freq_hz  = prop_cb_set_freq,
    .on_tune_band = prop_cb_tune_band,
    .on_exit      = prop_cb_exit
};

static void sb_cb_edit_loc(void)
{
    UiV2_OpenCallGridEditor(true, &SunBatteryScreen);
}

static void sb_cb_exit(void)
{
    UiV2_SyncBatAlarmFromTs();
    Overlay_Release(OVL_TOOLS);
    UiV2_ReturnToMain();
}

static const ToolsSunBatCallbacks s_sb_cb = {
    .on_edit_locator = sb_cb_edit_loc,
    .on_exit         = sb_cb_exit
};

/* ================================================================ MainScreen Elecraft T1 Auto-Tune */

static struct {
    bool       active;
    bool       carrier;      /* false: TUNE pulse running, carrier not keyed yet */
    uint32_t   start_ms;
    T1_Limiter lim;
    uint32_t   last_us;
    uint32_t   settled_ms;
    uint8_t    prev_meter_mode;
} s_main_t1;

static void main_t1_stop(void)
{
    if (!s_main_t1.active) {
        return;
    }
    UiV2Radio_SetTxDrive(0u, 0.0f);
    T1_LimiterStop(&s_main_t1.lim);
    MainScreen_State()->meter_mode = s_main_t1.prev_meter_mode;
    s_main_t1.active = false;
}

static void main_t1_toggle(void)
{
    if (s_main_t1.active) {
        main_t1_stop();
        return;
    }
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    if (!UiV2Radio_IsTxAllowed(snap.freq_hz)) {
        return;
    }
    s_main_t1.prev_meter_mode = MainScreen_State()->meter_mode;
    MainScreen_State()->meter_mode = MAINSCR_METER_PO_SWR;

    uint8_t band_id = T1_BandFromFreqHz(snap.freq_hz);
    UiV2Radio_T1StartTune(snap.freq_hz, band_id);

    /* The T1 starts tuning when RF arrives after TUNE is released (manual p. 6: transmit while the
     * green LED flashes, about 3 s). Key the carrier shortly after the end of the pulse. */
    s_main_t1.carrier    = false;
    s_main_t1.start_ms   = HAL_GetTick();
    s_main_t1.settled_ms = 0u;
    s_main_t1.active     = true;
}

static void main_t1_key_carrier(void)
{
    T1_LimiterCfg cfg;
    T1_LimiterInitTuneCfg(&cfg, UiV2Radio_GetT1TargetWatts());
    T1_LimiterStart(&s_main_t1.lim, &cfg);
    s_main_t1.last_us    = UiV2Radio_NowUs();
    s_main_t1.settled_ms = 0u;
    s_main_t1.carrier    = true;
    UiV2Radio_SetTxDrive(1u, s_main_t1.lim.drive);
}

static void main_t1_step(void)
{
    if (!s_main_t1.active) {
        return;
    }
    if (Screen_Current() != &MainScreen) {
        main_t1_stop();
        return;
    }
    if (!s_main_t1.carrier) {
        /* key once the TUNE hold is over and the T1 got its band (or 1 s later without an answer) */
        uint32_t el = (uint32_t)(HAL_GetTick() - s_main_t1.start_ms);
        if ((el >= T1_CARRIER_DELAY_MS && UiV2Radio_T1AnsweredSince(s_main_t1.start_ms)) ||
            el >= T1_TUNE_PULSE_MS + 1000u) {
            main_t1_key_carrier();
        }
        return;
    }
    uint32_t now_us = UiV2Radio_NowUs();
    uint32_t dt_ms  = (now_us - s_main_t1.last_us) / 1000u;
    if (dt_ms < 15u) {
        return;
    }
    if (dt_ms > 200u) { dt_ms = 20u; }
    s_main_t1.last_us = now_us;

    float fwd_w = 0.0f, swr = 1.0f;
    if (!UiV2Radio_ReadCoupler(&fwd_w, &swr)) {
        return;
    }
    float drive = T1_LimiterStep(&s_main_t1.lim, fwd_w, swr, dt_ms);
    if (!T1_LimiterIsActive(&s_main_t1.lim)) {
        main_t1_stop();
        return;
    }
    UiV2Radio_SetTxDrive(1u, drive);
    if (fwd_w >= 0.35f && swr >= 1.0f && swr <= 1.50f) {      /* 0 = not measured */
        s_main_t1.settled_ms += dt_ms;
        /* manual p. 8: once SWR has stayed stable for a few seconds, stop transmitting */
        if (s_main_t1.settled_ms >= T1_SETTLED_MS) {
            main_t1_stop();
        }
    } else {
        s_main_t1.settled_ms = 0u;
    }
}

/* ================================================================ MainScreen Callbacks */

/* Opens the quick menu with the tile of `opt` pre-selected (0 = no preselection). */
static void open_quick_menu_for(uint16_t opt)
{
    if (s_qm_ftx_focus) { s_qm_ftx_focus = false; QuickMenu_FocusFirst(); }   /* in CW that tile is the beacon */
    if (opt) { QuickMenu_FocusOption(opt); }
    UiV2_OpenQuickMenu();
}

static void main_cb_softkey(int idx, bool hold)
{
    if (ts.keyer_mode.active) {                       /* the keys show the keyer: do what they say */
        static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
        UiV2Radio_KeyerKey(k[idx], hold ? 1u : 0u);
        return;
    }
    switch (idx) {
    case 0: /* F1: short = QuickMenu, long = MenuV2 */
        if (hold) { UiV2_OpenMenu(); }
        else      { open_quick_menu_for(0); }
        break;
    case 1: /* F2: SPLIT (hold = snap carrier, native F2) */
        if (hold) {
            UiV2Radio_SnapCarrier();
            UiV2_Toast("AJUSTE A LA PORTADORA");
        } else {
            UiV2Radio_ToggleSplit();
        }
        break;
    case 2: /* F3: VFO A/B (long = copy) */
        if (hold) { UiV2Radio_CopyVfoAB(); }
        else      { UiV2Radio_ToggleVfoAB(); }
        break;
    case 3: /* F4: TUNE (long = native F5-hold: TX disable toggle) */
        if (hold) { UiV2Radio_ToggleTxDisable(); }
        else if (UiV2Radio_IsT1Enabled()) { main_t1_toggle(); }
        else                         { UiV2Radio_ToggleTune(); }
        break;
    case 4: /* F5: short = MODO+, long = APPS */
        if (hold) { UiV2_OpenApps(); }
        else      { UiV2Radio_NextDemodMode(0u); }
        break;
    default:
        break;
    }
}

/* Status-bar pills: tap = act on the setting, long press = quick menu focused on that setting. */
static void main_cb_pill_touch(int pill_id, bool hold)
{
    switch (pill_id) {
    case MAINSCR_PILL_APPS:   UiV2_OpenApps(); break;
    case MAINSCR_PILL_MODE:   if (hold) { open_quick_menu_for(0); }                 else { UiV2Radio_NextDemodMode(0u); } break;
    case MAINSCR_PILL_FILTER: if (hold) { open_quick_menu_for(QM_OPT_FILTER); }     else { UiV2Radio_AdjustFilter(+1); }  break;
    case MAINSCR_PILL_AGC:    if (hold) { open_quick_menu_for(QM_OPT_AGC); }        else { UiV2Radio_AdjustAGC(+1); }     break;
    case MAINSCR_PILL_NR:     if (hold) { open_quick_menu_for(QM_OPT_NR); }         else { UiV2Radio_AdjustNR(0); }       break;
    case MAINSCR_PILL_NB:     if (hold) { open_quick_menu_for(QM_OPT_NB); }         else { UiV2Radio_AdjustNB(0); }       break;
    case MAINSCR_PILL_ATT:    if (hold) { open_quick_menu_for(QM_OPT_ATT_PRE); }    else { UiV2Radio_AdjustAttPre(0); }   break;
    default: break;
    }
}

/* TX power pill (VFO header): tap = native next power level, long press = one level down */
static void main_cb_power_touch(bool hold)
{
    if (hold) { UiV2Radio_PowerLevelDown(); }
    else      { UiV2Radio_PowerLevelUp(); }
}

static int s_cur_band = -1;

/* EA2OY CB: pseudo band id of the CB cell in the v2 band selector grid (not a native band_mode). */
#define UIV2_CB_BAND_ID 255

/* Frequency digits: MHz/kHz = band selector (native virtual keypad cannot take touches under v2),
 * last three digits = native "round down to kHz". */
static void main_cb_freq_touch(int zone, bool hold)
{
    if (zone == MAINSCR_FZ_STEP) {
        UiV2Radio_StepChange(hold ? -1 : +1);   /* tap = bigger step, long press = smaller step */
        return;
    }
    if (zone == MAINSCR_FZ_LAST3) {
        UiV2Radio_FreqToKhz();
        return;
    }
    /* EA2OY CB: the CB cell sits at its frequency position (after 12m, before 10m) */
    static const uint8_t order[BANDSEL_MAX_ITEMS] = { 14, 15, 16, 0, 1, 2, 3, 4, 5, 6, 7,
                                                      UIV2_CB_BAND_ID, 8, 9, 10, 11, 12, 13 };
    BandSelItem items[BANDSEL_MAX_ITEMS];
    int n = 0;
    for (int i = 0; i < BANDSEL_MAX_ITEMS; i++) {
        int id = order[i];
        if (id == UIV2_CB_BAND_ID) {
            snprintf(items[n].name, sizeof items[n].name, "CB");
            items[n].id = UIV2_CB_BAND_ID;
            items[n].enabled = 1;   /* CB is a v2 virtual band: always offered */
        } else {
            snprintf(items[n].name, sizeof items[n].name, "%s", UiV2Radio_BandName(id));
            items[n].id = (uint8_t)id;
            items[n].enabled = UiV2Radio_BandEnabled(id);
        }
        n++;
    }
    /* EA2OY CB: highlight the CB cell while tuned inside the CB band (native band = GEN) */
    int cur = (s_cur_band == BAND_MODE_GEN && Cb_InBand(df.tune_new)) ? UIV2_CB_BAND_ID : s_cur_band;
    MainScreen_OpenBandSel(items, n, cur);
}

static void main_cb_band_select(int band_id)
{
    if (band_id == UIV2_CB_BAND_ID) {
        UiV2Radio_SelectCbBand();   /* EA2OY CB: v2 virtual band (GEN carrier) */
        return;
    }
    UiV2Radio_SelectBand(band_id);
}

static void main_cb_clock_touch(bool hold)
{
    if (hold) {
        UiV2Radio_SaveConfig();   /* native F1-hold: save configuration (result shown as a message) */
        return;
    }
    s_pending_app = PEND_NONE;
    Wizard_Open();
    Screen_Switch(&TimesyncWizard_Screen);
}

static void main_cb_meter_touch(bool hold);
static void main_cb_volts_touch(bool hold)
{
    (void)hold;
    apps_launch(APP_SUN);                             /* its battery page */
}

static void main_cb_hdr_touch(int id, bool hold)
{
    switch (id) {
    case MAINSCR_HDR_BAND:  main_cb_freq_touch(MAINSCR_FZ_MHZ_KHZ, false); break;
    case MAINSCR_HDR_LOCK:  UiV2Radio_ToggleFreqLock(); break;
    case MAINSCR_HDR_SPLIT: UiV2Radio_ToggleSplit(); break;
    case MAINSCR_HDR_MEM:   main_cb_meter_touch(true); break;
    case MAINSCR_HDR_TRX:   /* RX / NO TX / TX / TUNE */
        if (s_main_t1.active)                             { main_t1_stop(); }
        else if (MainScreen_State()->tune_active)         { UiV2Radio_ToggleTune(); }
        else if (UiV2Radio_IsTx())                        { if (!UiV2_StopOwnTx()) { UiV2_Toast("TRANSMITE EL PTT O EL CAT:\nSUELTALO PARA PARAR"); } }
        else if (hold || UiV2Radio_TxDisabled())          { UiV2Radio_ToggleTxDisable(); }
        else                                              { UiV2_Toast("MANTENER: BLOQUEA LA EMISION"); }
        break;
    default: break;
    }
}

static void main_cb_decoder_touch(bool hold)
{
    (void)hold;
    if (UiV2Kbd_Line()) { apps_launch(APP_TEXTS); }   /* what is being typed */
    else                { apps_launch(APP_TEXT); }
}

static void main_cb_vfo_touch(bool hold)
{
    if (hold) { UiV2Radio_CopyVfoAB(); }
    else      { UiV2Radio_ToggleVfoAB(); }
}

static void main_cb_meter_touch(bool hold)
{
    if (hold) {
        /* EA2OY G1: memory mode on/off (native F3-hold ToggleVfoMem); "MEM" pill + toast */
        UiV2Radio_ToggleVfoMem();
        UiV2_Toast(ts.vfo_mem_flag ? "MODO MEMORIA" : "MODO VFO");
        return;
    }
    UiV2Radio_MeterNext();   /* native ts.tx_meter_mode; the screen follows the snapshot */
}

static void main_cb_spectrum_touch(int x, int y, uint32_t freq_hz, bool hold)
{
    (void)y; (void)freq_hz;
    if (hold) {
        /* long press on scope/waterfall: next zoom level (native magnify, wraps) */
        UiV2Radio_ZoomStep(+1);
        MainScreen_Invalidate();
        return;
    }
    UiV2Radio_TouchTune(x - MAINSCR_SPEC_X, MAINSCR_SPEC_W);
}

static int8_t s_touch_enc = -1;

/* Encoder cell: same as pressing M1/M2/M3 (long press = native M-hold action); shows the popup. */
static void main_cb_enc_touch(int idx, bool hold)
{
    MainScreen_State()->enc_active = (int8_t)idx;
    s_touch_enc = (int8_t)idx;
    if (idx == 0 && hold) {
        return;   /* native M1-hold toggles the CW keyer F-key set, which v2 does not use */
    }
    UiV2Radio_EncoderKey((uint8_t)idx, hold ? 1u : 0u);
}

/* EA2OY CB: tap the CB band pill -> next region plan, hold -> previous; toast = regional note */
static void main_cb_cbregion_touch(bool hold)
{
    Cb_RegionCycle(hold ? -1 : +1);
    UiV2_Toast(Cb_RegionNote(Cb_RegionGet()));
    MainScreen_Invalidate();
}

static const MainScreenCallbacks s_main_cb = {
    .on_softkey        = main_cb_softkey,
    .on_pill_touch     = main_cb_pill_touch,
    .on_freq_touch     = main_cb_freq_touch,
    .on_power_touch    = main_cb_power_touch,
    .on_band_select    = main_cb_band_select,
    .on_clock_touch    = main_cb_clock_touch,
    .on_vfo_touch      = main_cb_vfo_touch,
    .on_volts_touch    = main_cb_volts_touch,
    .on_hdr_touch      = main_cb_hdr_touch,
    .on_decoder_touch  = main_cb_decoder_touch,
    .on_meter_touch    = main_cb_meter_touch,
    .on_cb_region_touch = main_cb_cbregion_touch,
    .on_spectrum_touch = main_cb_spectrum_touch,
    .on_enc_touch      = main_cb_enc_touch,
    .on_hw_key         = NULL,
    .on_hw_enc         = NULL
};

/* ================================================================ State Synchronization */

/* ---- Beta 2: Icom-style value popup. Compares the previous and the current native snapshot and shows
 * the changed user-facing value (also when the change came from CAT). S-meter, clock, voltage and
 * anything that flips with PTT/TUNE (bass/treble TX values, power during tune) never trigger. ---- */
typedef struct {
    bool     primed;
    uint8_t  tx_or_tune;
    char     enc_label[MAINSCR_ENC_COUNT][6];
    char     enc_value[MAINSCR_ENC_COUNT][8];
    char     power[6];
    char     filter[10];
    char     dsp[8];
    uint32_t step;
    uint8_t  lock, split, vfo, meter, dmod, digi, band, agc, nb, att, tx_dis;
    char     tx_src[5];
} OsdPrev;
static OsdPrev s_op;

static const char* enc_title(const char* l)
{
    static const struct { const char* s; const char* t; } m[] = {
        { "AF", "VOLUMEN" }, { "RF", "GANANCIA RF" }, { "SQL", "SILENCIADOR" }, { "NB", "ANTIRRUIDO NB" },
        { "NR", "REDUC. RUIDO" }, { "RIT", "RIT" }, { "WPM", "VELOCIDAD CW" }, { "PSK", "VELOCIDAD PSK" },
        { "BD", "VELOCIDAD RTTY" }, { "SFT", "SEPARACION RTTY" }, { "STG", "TONO CW" }, { "CMP", "COMPRESOR" },
        { "BAS", "GRAVES" }, { "TRE", "AGUDOS" }, { "NTC", "FREC. NOTCH" }, { "PK", "FREC. PICO" },
        { "MIC", "GANANCIA MICRO" }, { "L>L", "GANANCIA LINEA" }, { "L>R", "GANANCIA LINEA" }, { "DIG", "ENTRADA DIGITAL" },
        { "DIQ", "IQ DIGITAL" }, { "vLO", "CAIDA AGC" }, { "LON", "CAIDA AGC" }, { "SLO", "CAIDA AGC" },
        { "MED", "CAIDA AGC" }, { "FAS", "CAIDA AGC" }, { "OFF", "CAIDA AGC" } };
    for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) {
        if (strcmp(l, m[i].s) == 0) { return m[i].t; }
    }
    return l;
}

static void osd_enc(const UiV2Radio_Snapshot* s, int i, uint32_t now)
{
    char val[16];
    const char* unit = "";
    if (strcmp(s->enc_label[i], "RIT") == 0 || strcmp(s->enc_label[i], "NTC") == 0 ||
        strcmp(s->enc_label[i], "PK") == 0) {
        unit = " Hz";
    }
    snprintf(val, sizeof val, "%s%s", s->enc_value[i], unit);
    int pct = -1;
    if (s->enc_max[i] > s->enc_min[i]) {
        pct = (int)(((int32_t)s->enc_num[i] - s->enc_min[i]) * 100 / ((int32_t)s->enc_max[i] - s->enc_min[i]));
        if (pct < 0) { pct = 0; }
    }
    Osd_Show(enc_title(s->enc_label[i]), val, pct, now);
}

static void osd_store(const UiV2Radio_Snapshot* s)
{
    OsdPrev* p = &s_op;
    for (int i = 0; i < MAINSCR_ENC_COUNT; i++) {
        snprintf(p->enc_label[i], sizeof p->enc_label[i], "%s", s->enc_label[i]);
        snprintf(p->enc_value[i], sizeof p->enc_value[i], "%s", s->enc_value[i]);
    }
    snprintf(p->power, sizeof p->power, "%s", s->power_str);
    snprintf(p->filter, sizeof p->filter, "%s", s->filter_name);
    snprintf(p->dsp, sizeof p->dsp, "%s", s->dsp_text);
    p->step = s->tuning_step_hz;
    p->lock = s->freq_lock; p->split = s->split; p->vfo = s->active_vfo;
    p->meter = s->tx_meter_mode; p->dmod = s->dmod_mode; p->digi = s->digital_mode;
    p->band = s->band_mode; p->agc = s->agc_mode; p->nb = s->nb_on; p->att = s->att_on;
    p->tx_dis = s->tx_disabled;
    snprintf(p->tx_src, sizeof p->tx_src, "%s", s->tx_src);
    p->tx_or_tune = (uint8_t)((s->tx_active || s->tune_active) ? 1u : 0u);
}

static void osd_track(const UiV2Radio_Snapshot* s, MainScreenState* ms, uint32_t now)
{
    OsdPrev* p = &s_op;
    const uint8_t txt = (uint8_t)((s->tx_active || s->tune_active) ? 1u : 0u);
    if (!p->primed || txt != p->tx_or_tune) {
        osd_store(s);          /* first frame, or PTT/TUNE edge: take the new baseline silently */
        p->primed = true;
        s_touch_enc = -1;
        return;
    }
    char b[24];
    bool enc_shown[MAINSCR_ENC_COUNT] = { false, false, false };
    for (int i = 0; i < MAINSCR_ENC_COUNT; i++) {
        if (strcmp(s->enc_label[i], p->enc_label[i]) != 0 || strcmp(s->enc_value[i], p->enc_value[i]) != 0) {
            ms->enc_active = (int8_t)i;      /* the encoder that was just used/selected is the active one */
            osd_enc(s, i, now);
            enc_shown[i] = true;
        }
    }
    if (s_touch_enc >= 0) {
        if (!enc_shown[s_touch_enc]) { osd_enc(s, s_touch_enc, now); }
        s_touch_enc = -1;
    }
    if (strcmp(s->power_str, p->power) != 0) {
        int pct = (s->power_count > 1u) ? (int)((unsigned)s->tx_power_level * 100u / (s->power_count - 1u)) : -1;
        Osd_Show("POTENCIA", s->power_str, pct, now);
    }
    if (s->tuning_step_hz != p->step) {
        if (s->tuning_step_hz >= 1000000u)     { snprintf(b, sizeof b, "%lu MHz", (unsigned long)(s->tuning_step_hz / 1000000u)); }
        else if (s->tuning_step_hz >= 1000u)   { snprintf(b, sizeof b, "%lu kHz", (unsigned long)(s->tuning_step_hz / 1000u)); }
        else                                   { snprintf(b, sizeof b, "%lu Hz", (unsigned long)s->tuning_step_hz); }
        Osd_Show("PASO", b, -1, now);
    }
    if (strcmp(s->filter_name, p->filter) != 0) { Osd_Show("FILTRO", s->filter_name, -1, now); }
    if (s->agc_mode != p->agc)                  { Osd_Show("AGC", agc_pill_text(s->agc_mode), -1, now); }
    if (strcmp(s->dsp_text, p->dsp) != 0)       { Osd_Show("DSP", s->dsp_text, -1, now); }
    if (s->nb_on != p->nb)                      { Osd_Show("ANTIRRUIDO NB", s->nb_on ? "SI" : "NO", -1, now); }
    if (s->att_on != p->att)                    { Osd_Show("ATENUADOR", s->att_on ? "SI" : "NO", -1, now); }
    if (strcmp(s->tx_src, p->tx_src) != 0)      { Osd_Show("ENTRADA TX", s->tx_src, -1, now); }
    if (s->tx_disabled != p->tx_dis)            { Osd_Show("EMISION", s->tx_disabled ? "BLOQUEADA" : "PERMITIDA", -1, now); }
    if (s->split != p->split)                   { Osd_Show("SPLIT", s->split ? "SI" : "NO", -1, now); }
    if (s->active_vfo != p->vfo)                { Osd_Show("VFO", s->active_vfo ? "B" : "A", -1, now); }
    if (s->freq_lock != p->lock)                { Osd_Show("BLOQUEO DIAL", s->freq_lock ? "SI" : "NO", -1, now); }
    if (s->tx_meter_mode != p->meter) {
        Osd_Show("MEDIDOR TX", s->tx_meter_mode == 1u ? "AUDIO" : (s->tx_meter_mode == 2u ? "ALC" : "ROE"), -1, now);
    }
    if (s->dmod_mode != p->dmod || s->digital_mode != p->digi) { Osd_Show("MODO", demod_pill_text(s), -1, now); }
    if (s->band_mode != p->band)                { Osd_Show("BANDA", s->band_name, -1, now); }
    osd_store(s);
}

static void sync_main_state(const UiV2Radio_Snapshot* s, uint64_t utc_ms)
{
    MainScreenState* ms = MainScreen_State();
    ms->freq_hz         = s->freq_hz;
    ms->vfo_b_freq_hz   = s->vfo_b_freq_hz;
    ms->tx_freq_hz      = s->tx_freq_hz;
    ms->active_vfo      = s->active_vfo;
    ms->split           = (s->split != 0u);
    ms->tx_active       = (s->tx_active != 0u);
    ms->tune_active     = (s->tune_active != 0u);
    ms->rit_hz          = s->rit_hz;
    ms->rx_filter_lo_hz = s->rx_filter_lo_hz;
    ms->rx_filter_hi_hz = s->rx_filter_hi_hz;
    ms->spec_center_hz  = s->spec_center_hz;
    ms->spec_span_hz    = s->spec_span_hz;
    ms->spec_crop_lo    = s->spec_crop_lo;
    ms->spec_crop_n     = s->spec_crop_n;
    ms->spec_data_center_hz = s->spec_data_center_hz;
    ms->spec_fft_center_hz  = s->spec_fft_center_hz;
    ms->spec_data_hzpp      = s->spec_data_hzpp;
    ms->wfall_row_center_hz = UiV2Radio_GetWaterfallRowCenters();

    MainScreen_SetPill(0, MAINSCR_PILL_MODE,   demod_pill_text(s), WPILL_ACCENT);
    MainScreen_SetPill(1, MAINSCR_PILL_FILTER, s->filter_name, WPILL_ON);
    MainScreen_SetPill(2, MAINSCR_PILL_AGC,    agc_pill_text(s->agc_mode), (s->agc_mode == 5u) ? WPILL_OFF : WPILL_ON);
    MainScreen_SetPill(3, MAINSCR_PILL_NR,     "NR", s->nr_on ? WPILL_OK : WPILL_OFF);
    if (s->att_on) { MainScreen_SetPill(4, MAINSCR_PILL_ATT, "ATT", WPILL_WARN); }
    else           { MainScreen_SetPill(4, MAINSCR_PILL_NB,  "NB", s->nb_on ? WPILL_ON : WPILL_OFF); }
    MainScreen_SetPill(5, MAINSCR_PILL_APPS,   "APPS", WPILL_ACCENT);
    ms->npills   = 6u;

    format_utc_clock(utc_ms, ms->clock_str);
    snprintf(ms->volts_str, sizeof(ms->volts_str), "%u.%uV",
             (unsigned)(s->vbat_mv / 1000u), (unsigned)((s->vbat_mv % 1000u) / 100u));
    ms->volts_state = (s->undervoltage || Tools_BatteryAlarmActive()) ? WPILL_ALERT : WPILL_OFF;

    ms->s_val = s->s_val;
    if (s->s_val >= ms->s_peak) {
        ms->s_peak = s->s_val;
    } else if (ms->s_peak > 0u) {
        ms->s_peak--;
    }
    if (s->s_dbm <= -73) {
        int su = 1 + ((int)s->s_dbm + 121) / 6;
        if (su < 0) { su = 0; }
        if (su > 9) { su = 9; }
        snprintf(ms->s_text, sizeof(ms->s_text), "S%d", su);
    } else {
        snprintf(ms->s_text, sizeof(ms->s_text), "S9+%d", (int)s->s_dbm + 73);
    }
    ms->po_mw     = s->po_mw;
    ms->po_max_mw = s->po_max_mw;
    ms->swr_x100  = s->swr_x100;
    ms->alc_pct   = s->alc_pct;
    ms->audio_pct = s->audio_pct;
    ms->meter_mode = s->tx_meter_mode;       /* native ts.tx_meter_mode */

    if (!Overlay_IsActive()) {
        UiV2Radio_GetSpectrum(&ms->spectrum_bins, &ms->spec_len, &ms->spectrum_seq);
        UiV2Radio_GetWaterfall(&ms->waterfall_ring, &ms->wfall_w, &ms->wfall_stride,
                               &ms->wfall_rows, &ms->wfall_head, &ms->waterfall_seq);
    }

    /* encoder bar: exactly the native encoder boxes (what M1/M2/M3 selected) */
    for (int i = 0; i < MAINSCR_ENC_COUNT; i++) {
        snprintf(ms->enc_labels[i], sizeof(ms->enc_labels[i]), "%s", s->enc_label[i]);
        snprintf(ms->enc_values[i], sizeof(ms->enc_values[i]), "%s", s->enc_value[i]);
        snprintf(ms->enc_sec[i], sizeof(ms->enc_sec[i]), "%s", s->enc_sec[i]);
    }

    /* VFO header / frequency extras */
    snprintf(ms->band_name, sizeof ms->band_name, "%s", s->band_name);
    snprintf(ms->mem_label, sizeof ms->mem_label, "%s", s->mem_label);
    snprintf(ms->tx_src, sizeof ms->tx_src, "%s", s->tx_src);
    snprintf(ms->power_str, sizeof ms->power_str, "%s", s->power_str);
    ms->power_state    = s->power_state;
    ms->freq_lock      = s->freq_lock;
    ms->step_temp      = s->step_temp;
    ms->dyn_tune       = s->dyn_tune;
    ms->tuning_step_hz = s->tuning_step_hz;
    snprintf(ms->temp_str, sizeof ms->temp_str, "%s", s->temp_str);
    ms->tcxo_on        = s->tcxo_on;
    s_cur_band         = s->band_mode;

    /* decoder text line (native RTTY/PSK/CW decoders buffer it in UiDriver_TextMsgPutChar) */
    ms->decoder_active = (s->decoder != 0u);
    const char* typed = UiV2Kbd_Line();
    if (typed) {                          /* line being typed on the USB keyboard: its end, with a cursor */
        const size_t n = strlen(typed), room = 44u;
        ms->decoder_active = true;
        snprintf(ms->decoder_text, sizeof ms->decoder_text, "> %s_", typed + (n > room ? n - room : 0u));
    } else if (ms->decoder_active) {
        (void)UiV2Radio_DecoderText(ms->decoder_text, (int)sizeof ms->decoder_text);
    }

    if (s->keyer_active) {
        /* EA2OY G2: keyer F-key set engaged -> the softkeys mirror the native keyer labels
         * (F1..F3 macro captions, F4 unused in the keyer set, F5 = TX/RX like native) */
        snprintf(ms->softkeys[0], sizeof(ms->softkeys[0]), "%s", s->keyer_cap[0]);
        snprintf(ms->softkeys[1], sizeof(ms->softkeys[1]), "%s", s->keyer_cap[1]);
        snprintf(ms->softkeys[2], sizeof(ms->softkeys[2]), "%s", s->keyer_cap[2]);
        snprintf(ms->softkeys[3], sizeof(ms->softkeys[3]), "--");
        snprintf(ms->softkeys[4], sizeof(ms->softkeys[4]), s->keyer_buffered_tx ? "TXRX B" : "TXRX U");
        ms->softkey_disabled_mask = (uint8_t)(ms->softkey_disabled_mask | (1u << 3));
        ms->softkey_active_mask   = 0u;
    } else {
        snprintf(ms->softkeys[0], sizeof(ms->softkeys[0]), "MENU");
        snprintf(ms->softkeys[1], sizeof(ms->softkeys[1]), "SPLIT");
        snprintf(ms->softkeys[2], sizeof(ms->softkeys[2]), "VFO A/B");
        snprintf(ms->softkeys[3], sizeof(ms->softkeys[3]), "TUNE");
        snprintf(ms->softkeys[4], sizeof(ms->softkeys[4]), "MODO+");
        ms->softkey_disabled_mask = (uint8_t)(ms->softkey_disabled_mask & ~(1u << 3));
        ms->softkey_active_mask = (uint8_t)((s->split ? (1u << 1) : 0u) |
                                            (s->tune_active ? (1u << 3) : 0u));
    }

    osd_track(s, ms, UiV2Radio_NowMs());
}

void UiV2_Toast(const char* text)
{
    Osd_ShowMsg(text, UiV2Radio_NowMs());
}

static bool     s_ftx_tx_seen;       /* the radio did go to TX in this transmission */
static uint32_t s_ftx_tx_start_ms;

static void drive_ftx_slot_and_step(bool feed_screen, bool feed_prop, uint8_t prop_band,
                                    const UiV2Radio_Snapshot* s, uint64_t utc_ms)
{
    ftx_proto_t proto = feed_screen ? ScreenFtx_State()->proto : FTX_FT8;
    tsu_proto_t tsu_p = (proto == FTX_FT4) ? TSU_PROTO_FT4 :
                        (proto == FTX_FT2) ? TSU_PROTO_FT2 : TSU_PROTO_FT8;
    uint64_t slot_len = Tsu_SlotLengthMs(tsu_p);
    uint64_t slot_idx = Tsu_SlotIndex(utc_ms, tsu_p);
    uint32_t slot_utc_s = (uint32_t)((slot_idx * slot_len) / 1000ULL);

    if (slot_idx != s_ftx_last_slot) {
        s_ftx_last_slot = slot_idx;
        Ftx_SlotStart(slot_utc_s);
    }

    const uint8_t dec_state = Ftx_State();
    const bool decoding = dec_state == FTX_ST_SEARCH || dec_state == FTX_ST_DECODE;
    if (feed_screen) {
        const ftx_qso_t* q = ScreenFtx_Qso();
        Ftx_SetKnown(q->cfg.my_call, q->dx_call);
        /* the previous slot may still be in decoding and change the message: it ends by itself within a second.
         * The second condition: never wait for ever if the audio stops coming */
        if (Ftx_TxDue() && !Ftx_TxActive() && (!Ftx_RxPending() || (uint32_t)(utc_ms % slot_len) > FTX_LATE_MS_FT8 + 300u)) {
            /* EA2OY: restricted band-plan segments (beacon/guard/OOB) warn on the main screen
             * but do NOT block FT8/FT4/FT2 TX any more (was: BandPlan_IsTxAllowed gate). */
            if (UiV2Radio_IsTxAllowed(s->freq_hz)) {
                uint32_t ms_into_slot = (uint32_t)(utc_ms % slot_len);
                s_ftx_tx_slot_utc_s = slot_utc_s;
                /* key only when the signal really starts: a start refused for being too late in the
                 * slot would leave the radio transmitting with nothing to end it */
                if (Ftx_TxStart(ms_into_slot)) {
                    s_ftx_tx_seen     = false;
                    s_ftx_tx_start_ms = UiV2Radio_NowMs();
                    UiV2Radio_TxStart();
                }
            } else {
                Ftx_TxCancel();
            }
        }
        bool tx_now = Ftx_TxActive();
        if (tx_now) {
            if (s->tx_active) {
                s_ftx_tx_seen = true;
            } else if (s_ftx_tx_seen || (uint32_t)(UiV2Radio_NowMs() - s_ftx_tx_start_ms) > 1000u) {
                /* the radio did not key, or something else ended the transmission: message not sent */
                Ftx_TxKill();
                UiV2Radio_TxStop();
                UiV2_Toast("TX INTERRUMPIDA");
                s_ftx_was_tx = false;
                tx_now = false;
            }
        }
        if (s_ftx_was_tx && !tx_now) {
            UiV2Radio_TxStop();
            FtxQso_OnTxSent(ScreenFtx_Qso(), s_ftx_tx_slot_utc_s);
        }
        s_ftx_was_tx = tx_now;
        if (!tx_now) {
            if (UiV2_WorkedStep()) { ScreenFtx_RefreshWorked(); }
            watch_save_step();
        }
    }

    /* more of the processor while there is something to decode: the answer is due in the next slot */
    if (Ftx_Step(decoding ? 6000u : 2500u)) {
        ftx_decode_t decs[40];
        int n = Ftx_Decodes(decs, 40);
        ftx_stats_t st;
        Ftx_GetStats(&st);
        if (n > 0) {
            int16_t dts[40];
            int8_t best_snr = -127;
            for (int i = 0; i < n; i++) {
                dts[i] = decs[i].dt_10ms;
                if (decs[i].snr > best_snr) {
                    best_snr = decs[i].snr;
                }
            }
            Timesync_FeedFtxDt(dts, n, (uint8_t)st.proto);
            if (feed_prop) {
                Tools_PropScanFeedDecodes(prop_band, n, best_snr, utc_ms);
            }
        }
        if (feed_screen) {
            uint8_t lv[FTX_SPOT_CELLS];
            const uint8_t par = Ftx_SlotParity(proto, st.slot_utc_s);
            Ftx_Levels(lv);
            FtxSpot_Heard(par, lv);
            for (int i = 0; i < n; i++) { FtxSpot_Signal(par, decs[i].freq_hz, ftx_width_hz(proto)); }
            ScreenFtx_FeedDecodes(st.slot_utc_s, decs, n);
        }
    }

    if (feed_screen) {
        FtxScreenState* fst = ScreenFtx_State();
        fst->freq_hz       = s->freq_hz;
        fst->s_val         = s->s_val;
        fst->s_dbm         = s->s_dbm;
        fst->tx_active     = (s->tx_active != 0u) || Ftx_TxActive();
        fst->tx_queued     = Ftx_TxDue();
        fst->auto_spot     = ts.ea2oy_ft8_spot != 0u;
        fst->slot_progress = Ftx_Progress();
        fst->utc_ms        = utc_ms;
        fst->time_src      = (uint8_t)Timesync_Source();
        fst->time_unc_ms   = Timesync_UncertaintyMs();
    }
}

/* ================================================================ Public API */

void UiV2_Init(void)
{
    s_uiv2_active = true;
    Osd_Reset();
    s_pending_app = PEND_NONE;

    Wspr_TxInit();
    Ftx_SetTimeSource(UiV2Radio_NowUs);
    UiV2Radio_InitMenuV2(on_menu_exit);
    QuickMenu_Init(&s_qm_backend);

    MainScreen_InitDefaults(MainScreen_State());
    MainScreen_SetCallbacks(&s_main_cb);
    MainScreen_SetPanel(ts.ea2oy_panel);

    Tools_SwrSetCallbacks(&s_swr_cb);
    Tools_PropSetCallbacks(&s_prop_cb);
    Tools_SunBatSetCallbacks(&s_sb_cb);

    DigiTextView_SetFonts(&Gfx_Font10, &Gfx_Font12);
    DigiTextView_SetExitCallback(on_dtv_exit);
    DigiTextView_SetActionCallback(dtv_action);
    FaxApp_Init(fax_listen, UiV2_ReturnToMain);
    FaxApp_RegisterTouch();
    MorseApp_Init((uint16_t*)ts.ea2oy_morse, HAL_GetTick, UiV2_ReturnToMain, UiV2Radio_BlockTx);
    Screen_SetTouchHandler(&Morse_Screen, MorseApp_OnTouch);

    Screen_SetTouchHandler(&MenuV2_Screen, MenuV2_OnTouch);
    Screen_SetTouchHandler(&QuickMenu_Screen, QuickMenu_OnTouch);
    Screen_SetTouchHandler(&AppsLauncher_Screen, apps_on_touch);
    Screen_SetTouchHandler(&SstvWefax_Screen, img_on_touch);
    SstvTx_RegisterTouch();
    JttyScreen_RegisterTouch();
    ContestScreen_RegisterTouch();
    TextsScreen_RegisterTouch();
    VoiceScreen_RegisterTouch();
    MemScreen_RegisterTouch();
    TextEdit_RegisterTouch();
    Contest_Load();
    Screen_SetTouchHandler(&WsprBeacon_Screen, wb_on_touch);
    ListenApps_RegisterTouch();
    Screen_SetTouchHandler(&TimesyncWizard_Screen, wiz_on_touch);
    Screen_SetTouchHandler(&LogUsb_Screen, logui_on_touch);
    Screen_SetTouchHandler(&CallGridEditor_Screen, cg_on_touch);

    UiV2_LoadStationConfig();
    Screen_Switch(&MainScreen);
}

bool UiV2_IsActive(void)
{
    return s_uiv2_active;
}

bool UiV2_OwnsFtxStep(void)
{
    const Screen* cs = Screen_Current();
    return s_uiv2_active && (s_ftx_open || cs == &FtxScreen || cs == &PropScannerScreen);
}

bool UiV2_OwnsDecoderStep(void)
{
    const Screen* cs = Screen_Current();
    return s_uiv2_active && (cs == &SstvWefax_Screen || cs == &DigiTextView_Screen);
}

void UiV2_OpenMenu(void)
{
    Screen_Switch(&MenuV2_Screen);
}

void UiV2_OpenQuickMenu(void)
{
    Screen_Switch(&QuickMenu_Screen);
}

void UiV2_OpenApps(void)
{
    Screen_Switch(&AppsLauncher_Screen);
}

void UiV2_OpenLogUsb(void)
{
    Screen_Switch(&LogUsb_Screen);
}

void UiV2_OpenCallGridEditor(bool edit_grid, const Screen* return_to)
{
    s_cgedit.edit_grid = edit_grid;
    s_cgedit.cursor    = 0u;
    s_cgedit.fresh     = true;
    s_cgedit.invalid   = false;
    s_cgedit.return_to = return_to ? return_to : &MainScreen;
    memset(s_cgedit.buf, 0, sizeof(s_cgedit.buf));
    snprintf(s_cgedit.buf, sizeof(s_cgedit.buf), "%s", edit_grid ? s_my_grid : s_my_call);
    Screen_Switch(&CallGridEditor_Screen);
}

bool UiV2_OnUsbKeyEditor(const usbkbd_key_t* k)
{
    if (Screen_Current() != &CallGridEditor_Screen) { return false; }
    if (k->usage == UK_ESC) { cg_finish(false); return true; }
    if (k->usage == UK_ENTER || k->usage == UK_KP_ENTER) { if (!k->repeat) { cg_finish(true); } return true; }
    if (k->usage == UK_UP || k->usage == UK_DOWN) { cg_on_enc(UIV2_ENC3, k->usage == UK_UP ? 1 : -1); return true; }
    int cur = s_cgedit.cursor;
    const int pos = s_cgedit.fresh ? 0 : cur;
    char ch = k->ch;
    const bool letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    if (letter) { ch = (char)((s_cgedit.edit_grid && pos >= 4) ? (ch | 0x20) : (ch & ~0x20)); }
    else if (!((ch >= '0' && ch <= '9') || (ch == '/' && !s_cgedit.edit_grid))) { ch = '\0'; }
    if (TextEdit_TypeKey(s_cgedit.buf, s_cgedit.edit_grid ? 6 : 10, &cur, &s_cgedit.fresh, k, ch)) {
        s_cgedit.cursor  = (uint8_t)cur;
        s_cgedit.invalid = false;
        s_cgedit.dirty   = true;
    }
    return true;
}

bool UiV2_OnMainScreen(void) { return Screen_Current() == &MainScreen; }

bool UiV2_StopOwnTx(void)
{
    if (s_main_t1.active) { main_t1_stop(); return true; }
    if (s_ftx_open && (Ftx_TxActive() || UiV2Radio_IsTx())) {   /* FT8 under one of its menus: this message and the ones that would follow */
        FtxQso_Abort(ScreenFtx_Qso());
        Ftx_TxAbort();
        UiV2Radio_TxStop();
        return true;
    }
    return false;
}

void UiV2_ReturnToMain(void)
{
    /* a menu opened from FT8 goes back to FT8: only its own SALIR stops the decoder and restores the radio */
    Screen_Switch(s_ftx_open ? &FtxScreen : &MainScreen);
}

/* FT8 may be open behind the editor: it keeps its own copy, and a queued message carries the old data */
static void station_changed(void)
{
    s_station_dirty = true;
    Tools_SetLocator(s_my_grid);
    if (s_ftx_open) {
        ftx_qso_t* q = ScreenFtx_Qso();
        FtxQso_Abort(q);
        snprintf(q->cfg.my_call, sizeof(q->cfg.my_call), "%s", s_my_call);
        snprintf(q->cfg.my_grid, sizeof(q->cfg.my_grid), "%.4s", s_my_grid);
    }
}

void UiV2_SetCallGrid(const char* callsign, const char* grid)
{
    if (callsign && callsign[0]) {
        snprintf(s_my_call, sizeof(s_my_call), "%s", callsign);
        station_changed();
    }
    if (grid && grid[0]) {
        snprintf(s_my_grid, sizeof(s_my_grid), "%s", grid);
        station_changed();
    }
}

const char* UiV2_GetCallsign(void) { return s_my_call; }
const char* UiV2_GetGrid(void)     { return s_my_grid; }

void UiV2_ResetCallGridDefault(bool reset_call, bool reset_grid)
{
    if (reset_call) {
        s_my_call[0] = '\0';
        station_changed();
    }
    if (reset_grid) {
        s_my_grid[0] = '\0';
        station_changed();
    }
    UiV2_SaveStationConfig();
}

typedef struct {
    char     magic[4];
    char     call[12];
    char     grid[8];
    uint16_t crc16;
} Ea2oyStationCfg;

void UiV2_LoadStationConfig(void)
{
    Ea2oyStationCfg cfg;
    if (LogStor_Size() >= 0x2000u && LogStor_Read(EA2OY_CFG_EEPROM_ADDR, &cfg, (uint16_t)sizeof(cfg))) {
        if (memcmp(cfg.magic, "EOY1", 4) == 0) {
            uint16_t c = Log_Crc16(0xFFFFu, &cfg, (uint32_t)(sizeof(cfg) - 2u));
            if (c == cfg.crc16) {
                cfg.call[sizeof(cfg.call) - 1u] = '\0';
                cfg.grid[sizeof(cfg.grid) - 1u] = '\0';
                if (Station_CallValid(cfg.call)) { snprintf(s_my_call, sizeof(s_my_call), "%s", cfg.call); }
                if (Station_GridValid(cfg.grid)) { snprintf(s_my_grid, sizeof(s_my_grid), "%s", cfg.grid); }
            }
        }
    }
    s_station_dirty = false;
    Tools_SetLocator(s_my_grid);
    Tools_BatterySetAlarmMv(UiV2Radio_GetBatAlarmMv());
    Tools_SwrSetT1TargetWatts(UiV2Radio_GetT1TargetWatts());
    Gfx_SetTheme((int)UiV2Radio_GetUiTheme());
}

void UiV2_SaveStationConfig(void)
{
    if (!s_station_dirty || UiV2Radio_IsTx() || LogStor_Size() < 0x2000u) {
        return;
    }
    Ea2oyStationCfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    memcpy(cfg.magic, "EOY1", 4);
    snprintf(cfg.call, sizeof(cfg.call), "%s", s_my_call);
    snprintf(cfg.grid, sizeof(cfg.grid), "%s", s_my_grid);
    cfg.crc16 = Log_Crc16(0xFFFFu, &cfg, (uint32_t)(sizeof(cfg) - 2u));
    if (LogStor_Write(EA2OY_CFG_EEPROM_ADDR, &cfg, (uint16_t)sizeof(cfg))) {
        s_station_dirty = false;
    }
}

void UiV2_SyncThemeFromTs(uint8_t theme_idx)
{
    UiV2Radio_SetUiTheme(theme_idx);
}

void UiV2_SyncBatAlarmFromTs(void)
{
    UiV2Radio_SetBatAlarmMv(Tools_SunBatState()->alarm_mv);
}

void UiV2_Update(void)
{
    if (!s_uiv2_active) {
        return;
    }

    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    uint64_t utc_ms = Timesync_NowMs();

    static uint32_t s_last_bat_s = 0u;
    uint32_t cur_s = (uint32_t)(utc_ms / 1000u);
    if (cur_s != s_last_bat_s) {
        s_last_bat_s = cur_s;
        Tools_SetUtcMs(utc_ms);
        Tools_BatteryUpdate(snap.vbat_mv);
        FaxApp_SetTime(cur_s / 60u % 1440u);
    }

    Contest_Tick(UiV2Radio_NowMs());
    const Screen* cs = Screen_Current();
    Osd_Tick(UiV2Radio_NowMs());
    if (DscApp_IsOpen() && cs != &DigiTextView_Screen) { DscApp_Close(); }     /* left by another way than SALIR */
    if (cs != &MainScreen) {
        s_op.primed = false;     /* changes made elsewhere (menus) must not pop up when returning */
    }
    if (cs == &MainScreen) {
        main_t1_step();
        const voice_err_t ve = VoiceTx_LastError();
        if (ve != VT_OK) { UiV2_Toast(VoiceTx_ErrText(ve)); }
        sync_main_state(&snap, utc_ms);
    } else if (cs == &FtxScreen || s_ftx_open) {   /* also under its quick menu: a message on air must end */
        drive_ftx_slot_and_step(true, false, 0u, &snap, utc_ms);
    } else if (cs == &PropScannerScreen) {
        Tools_PropScanStep(utc_ms);
        const ToolsPropState* ps = Tools_PropState();
        if (ps->scanning) {
            drive_ftx_slot_and_step(false, true, ps->active_band, &snap, utc_ms);
        }
    } else if (cs == &SwrAnalyzerScreen) {
        static uint32_t s_last_swr_us = 0u;
        uint32_t now_us = UiV2Radio_NowUs();
        uint32_t dt_ms = (now_us - s_last_swr_us) / 1000u;
        if (dt_ms >= 15u) {
            if (dt_ms > 200u) { dt_ms = 20u; }
            s_last_swr_us = now_us;
            Tools_SwrStep(dt_ms);
        }
    } else if (cs == &DigiTextView_Screen) {
        dtv_step(&snap, utc_ms);
    }

    Screen_Update();
}

/* EA2OY CB: BAND± band cycle including the CB virtual band. The native band table has no CB;
 * CB rides the generic-coverage band and is inserted at its frequency position (after 12m).
 * Mirrors UiDriver_ChangeBand: RX only, saves dial+mode of the band being left (skipped in CAT
 * mode), wraps around, honours band_enabled[] (unless USE_MEMORY_MODE). The CB frequency is
 * kept in the GEN band memory; entering CB does not change the demod mode. */
static bool UiV2_BandStep(bool up)
{
    if (ts.txrx_mode == TRX_MODE_TX) {
        return true;   /* native ignores band changes during TX; consume the key either way */
    }
    vfo_name_t vfo_sel = get_active_vfo();
    bool in_cb = Cb_InBand(df.tune_new);
    /* current cycle position: CB stop while in CB; -1 for GEN-outside-CB (like native from GEN) */
    int curr = in_cb ? (int)BAND_MODE_GEN
                     : ((ts.band && ts.band->band_mode < MAX_BANDS) ? (int)ts.band->band_mode : -1);
    /* Cycle the bands in FREQUENCY order (the same order the band grid uses), not BAND_MODE
     * enum order. The enum order puts 2200m/630m/160m at the end, which made BAND± jump around
     * (e.g. 160 -> 80 -> 20). CB (GEN) sits at its frequency position (after 12m). */
    /* EA2OY: mcHF v0.6 cycle = HF (160 m..10 m) + CB (GEN), in FREQUENCY order, hard-coded.
     * History: up to 2.7.9 this used band_enabled[] and cycled 160-80-20-CB-10-430. The cause was
     * not the array but this file seeing `bool` as 1 byte while the core uses 4 (<stdbool.h> before
     * the core headers): only entries 0,4,8,12,16 read true. Fixed in 2.7.11 (see uhsdr_types.h).
     * The literal list stays: the mcHF band set is fixed by its hardware. */
    static const uint8_t band_freq_order[] = {
        BAND_MODE_160, BAND_MODE_80, BAND_MODE_60, BAND_MODE_40, BAND_MODE_30,
        BAND_MODE_20, BAND_MODE_17, BAND_MODE_15, BAND_MODE_12, BAND_MODE_GEN,
        BAND_MODE_10
    };
    int stops[MAX_BANDS + 1];
    int n = 0;
    for (unsigned k = 0; k < sizeof(band_freq_order) / sizeof(band_freq_order[0]); k++) {
        stops[n++] = band_freq_order[k];
    }
    if (n == 0) { return true; }
    int pos = -1;
    for (int i = 0; i < n; i++) {
        if (stops[i] == curr) { pos = i; break; }
    }
    int npos = (pos < 0) ? (up ? 0 : n - 1) : (pos + (up ? 1 : n - 1)) % n;
    int target = stops[npos];
    /* save the band being left - same rules as UiDriver_ChangeBand (tune_old, CAT skip).
     * The CB frequency (GEN slot) is saved as tune_new: it is this feature's own memory. */
    if (in_cb) {
        vfo[vfo_sel].band[BAND_MODE_GEN].dial_value = df.tune_new;
        if (ts.cat_band_index != 255) { ts.cat_band_index = 255; }
    } else if (curr >= 0 && curr < MAX_BANDS && ts.cat_band_index == 255) {   /* EA2OY: in general coverage outside CB, curr=-1; band[-1] would be out of bounds */
        vfo[vfo_sel].band[curr].dial_value = df.tune_old;
        vfo[vfo_sel].band[curr].decod_mode = ts.dmod_mode;
        vfo[vfo_sel].band[curr].digital_mode = ts.digital_mode;
    } else {
        ts.cat_band_index = 255;
    }
    if (target == (int)BAND_MODE_GEN) {
        /* enter CB: last CB frequency (GEN memory) or the default channel (ch 19) */
        uint32_t f = vfo[vfo_sel].band[BAND_MODE_GEN].dial_value;
        if (!Cb_InBand(f)) { f = CB_DEFAULT_FREQ_HZ; }
        RadioManagement_MuteTemporarilyRxAudio();
        UiV2Radio_SetFreqHz(f);
    } else {
        UiDriver_SelectBandMemory(vfo_sel, (uint8_t)target);
    }
    return true;
}

/* somebody is in front of the radio: FT8's count of unattended transmissions starts again */
void UiV2_OperatorHere(void)
{
    if (s_ftx_open) { FtxQso_Touched(ScreenFtx_Qso()); }
}

bool UiV2_OnKey(uint8_t key, bool hold)
{
    if (!s_uiv2_active) {
        return false;
    }
    UiV2_OperatorHere();
    if (VoiceTx_Repeating()) {          /* any key ends a repeated voice message, and does nothing else */
        VoiceTx_Stop();
        UiV2_Toast("REPETICION PARADA");
        return true;
    }
    if (VoiceRec_Active() && (key == BUTTON_BNDP_PRESSED || key == BUTTON_BNDM_PRESSED)) { return true; }

    /* Band+/- standard frequency stepping when in a standard digital mode */
    if (!hold && (key == BUTTON_BNDP_PRESSED || key == BUTTON_BNDM_PRESSED)) {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        const int step = ((key == BUTTON_BNDP_PRESSED) != (snap.band_swap != 0u)) ? +1 : -1;
        if (Screen_Current() == &SstvWefax_Screen) { img_freq_step(step); return true; }
        if (Screen_Current() == &FaxList_Screen)   { FaxApp_FreqStep(step); return true; }
        StdFreqMode_t sm = active_std_mode(&snap);
        if (sm != STD_MODE_NONE) {
            if (UiV2Radio_IsTx()) { return true; }   /* never move the LO to another band on air */
            bool up = (key == BUTTON_BNDP_PRESSED);
            if (snap.band_swap) { up = !up; }
            uint32_t nxt = std_freq_step(sm, snap.freq_hz, up ? +1 : -1);
            if (sm == STD_MODE_SSTV) { UiV2Radio_SetSstvFreqHz(nxt); }
            else                     { UiV2Radio_SetFreqHz(nxt); }
            if (Screen_Current() == &WsprRx_Screen) { WsprRxApp_BandChanged(nxt); }
            if (Screen_Current() == &WsprBeacon_Screen) {
                wb_stop_all();   /* the armed schedule belongs to the previous band */
                for (uint8_t i = 0u; i < 9u; i++) {
                    if (k_wspr_freqs[i] == nxt) { s_wb.band_idx = i; break; }
                }
                s_wb.dirty = true;
            }
            return true;
        }
        if (Screen_Current() == &Ibp_Screen) { return Screen_OnKey(BUTTON_F1_PRESSED, false); }     /* its five bands */
        /* EA2OY CB: otherwise step the band cycle (CB included) instead of the native one */
        bool up = (key == BUTTON_BNDP_PRESSED);
        if (snap.band_swap) { up = !up; }
        if (Screen_Current() == &SwrAnalyzerScreen) {
            if (UiV2Radio_IsTx()) { return true; }
            Tools_SwrStop();                      /* also a T1 tune still waiting to key */
            UiV2_BandStep(up);
            swr_configure_from_radio();
            return true;
        }
        UiV2_BandStep(up);
        return true;
    }

    const Screen* cs = Screen_Current();
    if (cs == &MainScreen) {
        if (key == BUTTON_F1_PRESSED || key == BUTTON_F2_PRESSED ||
            key == BUTTON_F3_PRESSED || key == BUTTON_F4_PRESSED ||
            key == BUTTON_F5_PRESSED) {
            /* EA2OY G2: with the native keyer F-key set engaged (M1-hold), F1..F5 belong to
             * the keyer (macros / TX) - do not consume them here; UiDriver_HandleKeyboard
             * then falls through to key_sets[2] (keyactions_keyer), as in the native UI. */
            if (ts.keyer_mode.active) {
                return false;
            }
            return Screen_OnKey(key, hold);
        }
        return false;
    }

    /* Secondary screens: F1..F5 handled by active screen (F5 = SALIR everywhere) */
    if (Screen_OnKey(key, hold)) {
        return true;
    }
    if (key == BUTTON_F5_PRESSED) {
        UiV2_ReturnToMain();
        return true;
    }
    return false;
}

/* a touch on the band of a screen: the same as its BAND+ key */
void UiV2_BandNext(void)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    (void)UiV2_OnKey(snap.band_swap ? BUTTON_BNDM_PRESSED : BUTTON_BNDP_PRESSED, false);
}

void UiV2_OpenSstvRx(void) { s_img.is_wefax = false; Screen_Switch(&SstvWefax_Screen); }

bool UiV2_OnEnc(uint8_t enc, int delta)
{
    if (!s_uiv2_active || delta == 0) {
        return false;
    }
    UiV2_OperatorHere();
    const Screen* cs = Screen_Current();
    if (cs == &MainScreen) {
        return false; /* MainScreen uses UHSDR native encoder handlers */
    }
    if (enc == UIV2_ENC1) {
        return false; /* Keep AF volume active on secondary screens */
    }
    if (enc == UIV2_ENCFREQ) {
        if (cs == &DigiTextView_Screen || cs == &SstvWefax_Screen || (cs == &SstvTx_Screen && SstvTx_DialTunes())) { return false; }     /* the dial tunes, with the native step */
        if (cs == &MenuV2_Screen || cs == &QuickMenu_Screen || cs == &LogUsb_Screen) { enc = UIV2_ENC2; }
    }
    if ((cs == &MenuV2_Screen || cs == &QuickMenu_Screen) && enc == UIV2_ENC2) {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        if (snap.inv_scroll) {
            delta = -delta;
        }
    }
    Screen_OnEnc(enc, delta);
    return true;
}

bool UiV2_OnTouch(int x, int y, bool hold)
{
    if (!s_uiv2_active) {
        return false;
    }
    UiV2_OperatorHere();
    if (VoiceTx_Repeating()) { VoiceTx_Stop(); UiV2_Toast("REPETICION PARADA"); return true; }
    return Screen_OnTouch(x, y, hold);
}
