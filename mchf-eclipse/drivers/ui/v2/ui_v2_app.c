/* EA2OY fork - UI v2 central coordinator, Apps Launcher, SSTV/WEFAX, WSPR/Beacon, Timesync UI. GPLv3. */
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "overlay.h"
#include "screen.h"
#include "screen_main.h"
#include "menu_v2.h"
#include "quick_menu.h"
#include "bandplan_iaru_r1.h"

#include "timesync.h"
#include "timesync_util.h"
#include "timesync_wizard.h"
#include "ftx.h"
#include "ftx_qso.h"
#include "screen_ftx.h"
#include "sstv.h"
#include "wefax.h"
#include "digitext.h"
#include "digitext_view.h"
#include "cw2.h"
#include "navtex.h"
#include "psk_afc.h"
#include "wspr.h"
#include "beacon.h"
#include "tools_screens.h"
#include "qso_log.h"
#include "log_util.h"

#include "../../../hardware/uhsdr_keypad.h"

#include <stdio.h>
#include <string.h>

#define EA2OY_DEFAULT_CALL "EA2OY"
#define EA2OY_DEFAULT_GRID "IN83lh"

static bool s_uiv2_active;
static char s_my_call[12] = EA2OY_DEFAULT_CALL;
static char s_my_grid[8]  = EA2OY_DEFAULT_GRID;

/* Pending mode launch after TimesyncWizard completes */
typedef enum {
    PEND_NONE = 0,
    PEND_FT8,
    PEND_FT4
} PendingApp_t;
static PendingApp_t s_pending_app;

/* Active standard-frequency mode for Band+/- jumping */
typedef enum {
    STD_MODE_NONE = 0,
    STD_MODE_FT8,
    STD_MODE_FT4,
    STD_MODE_SSTV,
    STD_MODE_WSPR,
    STD_MODE_NAVTEX
} StdFreqMode_t;

static const uint32_t k_ft8_freqs[] = {
    1840000u, 3573000u, 5357000u, 7074000u, 10136000u,
    14074000u, 18100000u, 21074000u, 24915000u, 28074000u
};
static const uint32_t k_ft4_freqs[] = {
    3575500u, 7047500u, 10140000u, 14080000u,
    18104000u, 21140000u, 24919000u, 28180000u
};
static const uint32_t k_sstv_freqs[] = {
    3730000u, 7171000u, 14230000u, 21340000u, 28680000u
};
static const uint32_t k_wspr_freqs[] = {
    1836600u, 3568600u, 7038600u, 10138700u, 14095600u,
    18104600u, 21094600u, 24924600u, 28124600u
};
static const uint32_t k_navtex_freqs[] = { 4209500u };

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
    case STD_MODE_SSTV:   return (StdFreqTable){ k_sstv_freqs,    5u, 2u };
    case STD_MODE_WSPR:   return (StdFreqTable){ k_wspr_freqs,    9u, 4u };
    case STD_MODE_NAVTEX: return (StdFreqTable){ k_navtex_freqs,  1u, 0u };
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
        return (ScreenFtx_State()->proto == FTX_FT4) ? STD_MODE_FT4 : STD_MODE_FT8;
    }
    if (cs == &SstvWefax_Screen) {
        return STD_MODE_SSTV;
    }
    if (cs == &WsprBeacon_Screen) {
        return STD_MODE_WSPR;
    }
    if (cs == &DigiTextView_Screen && DigiTextView_Mode() == DTV_MODE_NAVTEX) {
        return STD_MODE_NAVTEX;
    }
    if (snap && snap->dmod_mode == UIV2_DEMOD_DIGI) {
        switch (snap->digital_mode) {
        case UIV2_DIGI_FT8:    return STD_MODE_FT8;
        case UIV2_DIGI_FT4:    return STD_MODE_FT4;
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
        case UIV2_DIGI_SSTV:   return "SSTV";
        case UIV2_DIGI_WEFAX:  return "WFAX";
        case UIV2_DIGI_NAVTEX: return "NAVT";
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
static uint32_t s_ftx_tx_slot_utc_s = 0u;

static bool ftx_hook_queue_tx(const char* msg, uint16_t hz, uint8_t parity, void* ctx)
{
    (void)ctx;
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
    return Log_AppendEx(rec) == LOGERR_OK;
}

static uint64_t ftx_hook_now_ms(void* ctx) { (void)ctx; return Timesync_NowMs(); }
static uint8_t  ftx_hook_time_src(void* ctx) { (void)ctx; return (uint8_t)Timesync_Source(); }

static void launch_ftx_now(ftx_proto_t proto);

static void ftx_cb_exit(void)
{
    Ftx_TxAbort();
    UiV2Radio_TxStop();
    Ftx_Stop();
    Overlay_Release(OVL_FTX);
    s_ftx_was_tx = false;
    s_ftx_last_slot = UINT64_MAX;
    UiV2Radio_RestoreSavedMode();
    UiV2_ReturnToMain();
}

static void ftx_cb_menu(bool sync_requested)
{
    if (sync_requested) {
        Ftx_TxAbort();
        UiV2Radio_TxStop();
        Ftx_Stop();
        Overlay_Release(OVL_FTX);
        s_pending_app = (ScreenFtx_State()->proto == FTX_FT4) ? PEND_FT4 : PEND_FT8;
        Wizard_Open();
        Screen_Switch(&TimesyncWizard_Screen);
    } else {
        QuickMenu_SetMode(QM_MODE_FTX);
        Screen_Switch(&QuickMenu_Screen);
    }
}

static void ftx_cb_mode_changed(ftx_proto_t p)
{
    Ftx_TxAbort();
    UiV2Radio_TxStop();
    Ftx_Stop();

    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    StdFreqMode_t sm = (p == FTX_FT4) ? STD_MODE_FT4 : STD_MODE_FT8;
    uint32_t f = std_freq_for_band(sm, snap.freq_hz);
    UiV2Radio_SaveAndEnterDigiMode((p == FTX_FT4) ? UIV2_DIGI_FT4 : UIV2_DIGI_FT8, f);

    uint32_t ovl_bytes = 0u, sram_bytes = 0u;
    void* ovl  = Overlay_Acquire(OVL_FTX, &ovl_bytes);
    void* sram = Overlay_GetFtxSram(&sram_bytes);
    Ftx_StartEx(p, ovl, ovl_bytes, sram, sram_bytes);
    ScreenFtx_State()->freq_hz = f;
    ScreenFtx_State()->proto = p;
    s_ftx_last_slot = UINT64_MAX;
}

static void launch_ftx_now(ftx_proto_t proto)
{
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    StdFreqMode_t sm = (proto == FTX_FT4) ? STD_MODE_FT4 : STD_MODE_FT8;
    uint32_t freq_hz = std_freq_for_band(sm, snap.freq_hz);

    UiV2Radio_SaveAndEnterDigiMode((proto == FTX_FT4) ? UIV2_DIGI_FT4 : UIV2_DIGI_FT8, freq_hz);

    uint32_t ovl_bytes = 0u, sram_bytes = 0u;
    void* ovl  = Overlay_Acquire(OVL_FTX, &ovl_bytes);
    void* sram = Overlay_GetFtxSram(&sram_bytes);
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
        .ctx       = NULL
    };
    ScreenFtx_Init(&qcfg, &hooks);

    static const FtxScreenCallbacks ftx_cb = {
        .on_exit           = ftx_cb_exit,
        .on_ft_menu        = ftx_cb_menu,
        .on_tx_freq_changed = NULL,
        .on_mode_changed   = ftx_cb_mode_changed,
        .on_hw_key         = NULL,
        .on_hw_enc         = NULL
    };
    ScreenFtx_SetCallbacks(&ftx_cb);
    Screen_Switch(&FtxScreen);
}

static void open_ftx_app(ftx_proto_t proto)
{
    if (!Timesync_IsSynced()) {
        s_pending_app = (proto == FTX_FT4) ? PEND_FT4 : PEND_FT8;
        Wizard_Open();
        Screen_Switch(&TimesyncWizard_Screen);
        return;
    }
    launch_ftx_now(proto);
}

/* ================================================================ SSTV / WEFAX Screen */

#define SSTV_HDR_Y  0
#define SSTV_HDR_H  18
#define SSTV_IMG_Y  18
#define SSTV_IMG_H  202

static struct {
    bool     active;
    bool     is_wefax;
    bool     dirty_hdr;
    bool     dirty_keys;
    bool     clear_img;
    uint8_t  wefax_lpm;
    int8_t   forced_sstv_mode; /* -1 = auto VIS */
    uint16_t last_disp_y;
    uint32_t last_image_id;
    char     status_msg[20];
    uint8_t  last_pct;
    uint8_t  last_st;
} s_img;

static void img_line_cb(void* ctx, uint16_t y, const uint16_t* rgb565, uint16_t width)
{
    (void)ctx;
    if (!s_img.active || !rgb565 || width == 0u) {
        return;
    }
    uint16_t w = (width > GFX_SCR_W) ? GFX_SCR_W : width;
    uint16_t disp_y;

    if (!s_img.is_wefax) {
        Sstv_Status_t st;
        Sstv_Status(&st);
        uint16_t tot = st.lines_total ? st.lines_total : 240u;
        disp_y = (uint16_t)(((uint32_t)y * (uint32_t)SSTV_IMG_H) / (uint32_t)tot);
        if (disp_y >= SSTV_IMG_H) { disp_y = SSTV_IMG_H - 1u; }
    } else {
        disp_y = (uint16_t)(y % SSTV_IMG_H);
    }

    Gfx_Blit(0, SSTV_IMG_Y + (int)disp_y, (int)w, 1, rgb565);
    s_img.last_disp_y = disp_y;

    if (s_img.is_wefax) {
        int next_y = (int)((disp_y + 1u) % SSTV_IMG_H);
        Gfx_HLine(0, SSTV_IMG_Y + next_y, GFX_SCR_W, Gfx_Theme()->accent);
    }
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

    if (!s_img.is_wefax) {
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_SSTV, f);
        uint32_t ovl_bytes = 0u;
        void* ovl = Overlay_Acquire(OVL_SSTV, &ovl_bytes);
        Sstv_Start(ovl, ovl_bytes, img_line_cb, NULL);
        Sstv_SetClock(UiV2Radio_NowUs);
        Sstv_ForceMode(s_img.forced_sstv_mode);
    } else {
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_WEFAX, snap.freq_hz);
        uint32_t ovl_bytes = 0u;
        void* ovl = Overlay_Acquire(OVL_WEFAX, &ovl_bytes);
        Wefax_Start(ovl, ovl_bytes, img_line_cb, NULL, s_img.wefax_lpm);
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
    const char* m_pill = s_img.is_wefax ? "WEFAX" : "SSTV";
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
            snprintf(info, sizeof(info), "Auto VIS %u%%", (unsigned)pct);
        }
    } else {
        Wefax_Status_t st;
        Wefax_Status(&st);
        if (st.state == WEFAX_START_TONE)  { st_txt = "TONO"; st_pill = WPILL_WARN; }
        else if (st.state == WEFAX_PHASING){ st_txt = "FASE"; st_pill = WPILL_WARN; }
        else if (st.state == WEFAX_IMAGE)  { st_txt = "RX"; st_pill = WPILL_OK; }
        else if (st.state == WEFAX_DONE)   { st_txt = "LISTO"; st_pill = WPILL_OK; }
        snprintf(info, sizeof(info), "%u LPM  L%u", (unsigned)s_img.wefax_lpm, (unsigned)st.line);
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
    const char* labels[WIDGET_SOFTKEY_COUNT] = {
        "GUARDAR",
        s_img.is_wefax ? "SSTV" : "WEFAX",
        s_img.is_wefax ? "LPM" : "MODO",
        "REINIC.",
        "SALIR"
    };
    Widget_SoftKeys(labels, 0u, &Gfx_Font10);
    s_img.dirty_keys = false;
}

static void img_enter(void)
{
    s_img.active = true;
    if (s_img.wefax_lpm == 0u) {
        s_img.wefax_lpm = 120u;
    }
    s_img.forced_sstv_mode = -1;
    s_img.status_msg[0] = '\0';
    img_start_decoder();
    s_img.clear_img = true;
}

static void img_exit(void)
{
    s_img.active = false;
    Sstv_Stop();
    Wefax_Stop();
    Overlay_Release(OVL_SSTV);
    Overlay_Release(OVL_WEFAX);
    UiV2Radio_RestoreSavedMode();
}

static void img_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    img_draw_header();
    Gfx_Fill(0, SSTV_IMG_Y, GFX_SCR_W, SSTV_IMG_H, t->panel_alt);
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
        if (st.progress_pct != s_img.last_pct || st.state != s_img.last_st) {
            s_img.last_pct = st.progress_pct;
            s_img.last_st = st.state;
            s_img.dirty_hdr = true;
        }
        if (st.image_id != s_img.last_image_id && st.line == 0u) {
            s_img.last_image_id = st.image_id;
            s_img.clear_img = true;
        }
    } else {
        Wefax_Step(3000u);
        Wefax_Status_t st;
        Wefax_Status(&st);
        if ((uint8_t)st.line != s_img.last_pct || st.state != s_img.last_st) {
            s_img.last_pct = (uint8_t)st.line;
            s_img.last_st = st.state;
            s_img.dirty_hdr = true;
        }
    }

    if (s_img.clear_img) {
        Gfx_Fill(0, SSTV_IMG_Y, GFX_SCR_W, SSTV_IMG_H, Gfx_Theme()->panel_alt);
        s_img.clear_img = false;
    }
    if (s_img.dirty_hdr)  { img_draw_header(); }
    if (s_img.dirty_keys) { img_draw_keys(); }
}

static bool img_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: /* GUARDAR */
        snprintf(s_img.status_msg, sizeof(s_img.status_msg), "USB BMP listo");
        s_img.dirty_hdr = true;
        return true;
    case BUTTON_F2_PRESSED: /* Toggle SSTV / WEFAX */
        s_img.is_wefax = !s_img.is_wefax;
        s_img.status_msg[0] = '\0';
        img_start_decoder();
        s_img.clear_img = true;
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
            img_start_decoder();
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

static bool img_on_touch(int x, int y, bool hold)
{
    int sk = softkey_hit(x, y);
    if (sk >= 0) {
        static const uint8_t kmap[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        return img_on_key(kmap[sk], hold);
    }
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
    Wspr_SchedEnable(&s_wb.sched, false);
    Wspr_TxAbort();
    Beacon_Stop();
    s_wb.wspr_armed = false;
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
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_WSPR, k_wspr_freqs[s_wb.band_idx]);
    Wspr_SchedInit(&s_wb.sched, s_my_call, s_my_grid);
    s_wb.dirty = true;
}

static void wb_exit(void)
{
    wb_stop_all();
    s_wb.active = false;
    UiV2Radio_RestoreSavedMode();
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
    else if (s_wb.wspr_armed) { st_txt = "ESPERA PAR"; st_p = WPILL_WARN; }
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
             s_my_call, s_my_grid, (int)Wspr_SnapDbm(s_wb.dbm));
    Gfx_Text(16, 62, line, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);

    static const char* const bcn_names[3] = { "CW 12 WPM", "QRSS3 (3s)", "FSKCW (5 Hz)" };
    snprintf(line, sizeof(line), "Modo baliza: %s", bcn_names[s_wb.beacon_mode % 3u]);
    Gfx_Text(16, 88, line, &Gfx_Font12, t->text_dim, t->panel, GFX_ALIGN_LEFT);

    char clk[16];
    format_utc_clock(Timesync_NowMs(), clk);
    snprintf(line, sizeof(line), "Hora UTC: %s  (%s)",
             clk, Timesync_IsSynced() ? "OK" : "SIN SYNC");
    Gfx_Text(16, 114, line, &Gfx_Font12,
             Timesync_IsSynced() ? t->ok : t->warn, t->panel, GFX_ALIGN_LEFT);

    uint8_t pct = Wspr_TxActive() ? Wspr_TxProgressPct() : 0u;
    Gfx_Fill(16, 144, 288, 12, t->panel_alt);
    if (pct > 0u) {
        Gfx_Fill(16, 144, ((int)pct * 288) / 100, 12, t->tx);
    }
    snprintf(line, sizeof(line), "Progreso TX WSPR: %u%%", (unsigned)pct);
    Gfx_Text(16, 164, line, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);

    Gfx_Fill(0, 200, GFX_SCR_W, 20, t->bg);
    Gfx_Text(6, 203, "ENC2: Banda  ENC3: Modo baliza  F5: Salir",
             &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);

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
        } else if (act == WSPR_SCHED_START_TX) {
            if (UiV2Radio_IsTxAllowed(k_wspr_freqs[s_wb.band_idx]) &&
                BandPlan_IsTxAllowed(k_wspr_freqs[s_wb.band_idx])) {
                UiV2Radio_TxStart();
                Wspr_TxStart(s_my_call, s_my_grid, dbm, audio_hz ? audio_hz : WSPR_DEFAULT_AUDIO_HZ, 0u);
                s_wb.dirty = true;
            }
        } else if (act == WSPR_SCHED_STOP_TX) {
            Wspr_TxAbort();
            UiV2Radio_TxStop();
            s_wb.dirty = true;
        }
    }

    bool wtx = Wspr_TxActive();
    if (s_wb.wspr_was_tx && !wtx) {
        UiV2Radio_TxStop();
        s_wb.dirty = true;
    }
    s_wb.wspr_was_tx = wtx;

    if (s_wb.beacon_on) {
        bool b_on = Beacon_Active() && Beacon_IsCarrierOn();
        if (b_on && !s_wb.bcn_was_tx) {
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
        s_wb.dirty = true;
    }
    if (s_wb.dirty) {
        wb_draw_full();
    }
}

static bool wb_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: /* WSPR */
        wb_stop_all();
        Wspr_SchedInit(&s_wb.sched, s_my_call, s_my_grid);
        Wspr_SchedClearHops(&s_wb.sched);
        Wspr_SchedAddHop(&s_wb.sched, k_wspr_freqs[s_wb.band_idx], WSPR_DEFAULT_AUDIO_HZ, s_wb.dbm, 100u);
        Wspr_SchedEnable(&s_wb.sched, true);
        s_wb.wspr_armed = true;
        s_wb.dirty = true;
        return true;
    case BUTTON_F2_PRESSED: /* BALIZA */
        if (s_wb.beacon_on) {
            wb_stop_all();
        } else {
            wb_stop_all();
            if (UiV2Radio_IsTxAllowed(k_wspr_freqs[s_wb.band_idx])) {
                UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_BEACON, k_wspr_freqs[s_wb.band_idx]);
                BeaconCfg cfg;
                Beacon_InitDefaults(&cfg);
                snprintf(cfg.text, sizeof(cfg.text), "VVV DE %s %s", s_my_call, s_my_grid);
                cfg.mode = (BeaconMode)(s_wb.beacon_mode % 3u);
                cfg.qrss_dot_ms = 3000u;
                Beacon_Start(&cfg);
                s_wb.beacon_on = true;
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
    return false;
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

static void wiz_finish_check(void)
{
    wiz_view_t v;
    Wizard_GetView(&v);
    if (v.finished) {
        PendingApp_t p = s_pending_app;
        s_pending_app = PEND_NONE;
        Wizard_Close();
        if (p == PEND_FT8)      { launch_ftx_now(FTX_FT8); }
        else if (p == PEND_FT4) { launch_ftx_now(FTX_FT4); }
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
            uint32_t f = (v.sel == 0u) ? 9996000u : 10000000u;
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

/* ================================================================ Apps Launcher (2x4 grid) */

#define APP_COUNT 8

typedef struct {
    const char* title;
    const char* sub;
    const char* help;
} AppTileDef;

static const AppTileDef k_app_tiles[APP_COUNT] = {
    { "FT8 / FT4",    "QSO Digital",    "Decodificador y secuenciador FT8/FT4" },
    { "SSTV / WEFAX", "Imagen HF",      "Receptor SSTV VIS y Weather Fax" },
    { "NAVTEX / CW",  "Texto Digi",     "Decodificador NAVTEX, CW2 y PSK" },
    { "WSPR / BALIZA","Baliza TX",      "Transmisor WSPR-2 y baliza CW/QRSS" },
    { "ANALIZ. ROE",  "Curva + T1",     "Barrido 1W de ROE y acoplador T1" },
    { "PROPAG. FT8",  "10 Bandas",      "Escaner de propagacion FT8 multibanda" },
    { "SOL / BAT.",   "Efem. + Vbat",   "Orto, ocaso, grayline y alarma bat." },
    { "HORA UTC",     "Sync Reloj",     "Asistente UTC (SYNC / Manual / Radio)" },
};

static struct {
    bool active;
    bool dirty;
    int  selected;
} s_apps;

static void apps_launch(int idx)
{
    switch (idx) {
    case 0:
        open_ftx_app(FTX_FT8);
        break;
    case 1:
        s_img.is_wefax = false;
        Screen_Switch(&SstvWefax_Screen);
        break;
    case 2: {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        const GfxTheme* gt = Gfx_Theme();
        DigiTextView_Theme dt = {
            gt->bg, gt->panel, gt->panel_alt, gt->text, gt->text_dim,
            gt->accent, gt->on_accent, gt->ok, gt->warn, gt->alert
        };
        DigiTextView_SetTheme(&dt);
        if (snap.dmod_mode == UIV2_DEMOD_CW) {
            DigiTextView_Init(DTV_MODE_CW);
        } else if (snap.dmod_mode == UIV2_DEMOD_DIGI && snap.digital_mode == UIV2_DIGI_BPSK) {
            DigiTextView_Init(DTV_MODE_PSK31);
        } else {
            uint32_t f = std_freq_for_band(STD_MODE_NAVTEX, snap.freq_hz);
            UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_NAVTEX, f);
            DigiTextView_Init(DTV_MODE_NAVTEX);
        }
        Screen_Switch(&DigiTextView_Screen);
        break;
    }
    case 3:
        Screen_Switch(&WsprBeacon_Screen);
        break;
    case 4: {
        uint32_t ovl_bytes = 0u;
        (void)Overlay_Acquire(OVL_TOOLS, &ovl_bytes);
        uint32_t bmin = 0u, bmax = 0u, bc = 0u;
        UiV2Radio_GetBandBounds(&bmin, &bmax, &bc);
        Tools_SwrConfigureBand(bmin, bmax, bc);
        Screen_Switch(&SwrAnalyzerScreen);
        break;
    }
    case 5: {
        uint32_t ovl_bytes = 0u, sram_bytes = 0u;
        void* ovl  = Overlay_Acquire(OVL_FTX, &ovl_bytes);
        void* sram = Overlay_GetFtxSram(&sram_bytes);
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_FT8, std_freq_for_band(STD_MODE_FT8, snap.freq_hz));
        Ftx_StartEx(FTX_FT8, ovl, ovl_bytes, sram, sram_bytes);
        s_ftx_last_slot = UINT64_MAX;
        Screen_Switch(&PropScannerScreen);
        break;
    }
    case 6: {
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
    case 7:
        s_pending_app = PEND_NONE;
        Wizard_Open();
        Screen_Switch(&TimesyncWizard_Screen);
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
    snprintf(cnt, sizeof(cnt), "%d/%d", s_apps.selected + 1, APP_COUNT);
    Gfx_TextFixedField(262, 3, 52, cnt, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_RIGHT);

    /* 2x4 tile grid (identical geometry to QuickMenu) */
    for (int i = 0; i < APP_COUNT; i++) {
        int col = i % 2;
        int row = i / 2;
        int tx  = 6 + col * (152 + 4);
        int ty  = 22 + row * (42 + 3);
        bool sel = (i == s_apps.selected);
        uint16_t bg  = sel ? t->accent : t->panel;
        uint16_t tfg = sel ? t->on_accent : t->text;
        uint16_t sfg = sel ? t->on_accent : t->accent;

        Gfx_RRectAA(tx, ty, 152, 42, 5, bg, t->bg);
        Gfx_TextFixedField(tx + 8, ty + 5, 136, k_app_tiles[i].title, &Gfx_Font12, tfg, bg, GFX_ALIGN_LEFT);
        Gfx_TextFixedField(tx + 8, ty + 23, 136, k_app_tiles[i].sub, &Gfx_Font10, sfg, bg, GFX_ALIGN_LEFT);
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
    for (int i = 0; i < APP_COUNT; i++) {
        int col = i % 2;
        int row = i / 2;
        int tx  = 6 + col * (152 + 4);
        int ty  = 22 + row * (42 + 3);
        if (x >= tx && x < tx + 152 && y >= ty && y < ty + 42) {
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

static QuickMenuMode_t qm_get_mode(void* ctx)
{
    (void)ctx;
    UiV2Radio_Snapshot s;
    UiV2Radio_GetSnapshot(&s);
    if (s.dmod_mode == UIV2_DEMOD_CW) { return QM_MODE_CW; }
    if (s.dmod_mode == UIV2_DEMOD_DIGI) {
        if (s.digital_mode == UIV2_DIGI_FT8 || s.digital_mode == UIV2_DIGI_FT4) { return QM_MODE_FTX; }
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
        snprintf(val_out, (size_t)val_cap, "%s", (ScreenFtx_State()->proto == FTX_FT4) ? "FT4" : "FT8");
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_FTX_AUTO:
        snprintf(val_out, (size_t)val_cap, "%s", FtxQso_AutoName(ScreenFtx_Qso()->cfg.auto_mode));
        *clr_out = MENUV2_CLR_OK;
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
        snprintf(val_out, (size_t)val_cap, "%s", PskAfc_IsLocked() ? "LOCK" : "AUTO");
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
        break;
    }
    case QM_OPT_TIME_SYNC:
        s_pending_app = PEND_NONE;
        Wizard_Open();
        Screen_Switch(&TimesyncWizard_Screen);
        break;
    case QM_OPT_CW_WPM:      UiV2Radio_AdjustCwWpm(delta); break;
    case QM_OPT_CW_DECODER:  UiV2Radio_AdjustCwDecoder(delta); break;
    case QM_OPT_CW_SIDETONE: UiV2Radio_AdjustCwSidetone(delta); break;
    case QM_OPT_CW_BEACON:   Screen_Switch(&WsprBeacon_Screen); break;
    case QM_OPT_FTX_PROTO:
        ftx_cb_mode_changed((ScreenFtx_State()->proto == FTX_FT4) ? FTX_FT8 : FTX_FT4);
        break;
    case QM_OPT_FTX_AUTO:    FtxQso_CycleAutoMode(ScreenFtx_Qso()); break;
    case QM_OPT_FTX_PARITY:  ScreenFtx_State()->tx_parity ^= 1u; break;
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
    UiV2Radio_RestoreSavedMode();
    UiV2_ReturnToMain();
}

static void swr_cb_set_freq(uint32_t hz)               { UiV2Radio_SetFreqHz(hz); }
static void swr_cb_set_tx(bool on, float d)            { UiV2Radio_SetTxDrive(on ? 1u : 0u, d); }
static bool swr_cb_read_coupler(float* fw, float* swr) { return UiV2Radio_ReadCoupler(fw, swr) != 0u; }
static void swr_cb_exit(void)
{
    Overlay_Release(OVL_TOOLS);
    UiV2_ReturnToMain();
}

static const ToolsSwrCallbacks s_swr_cb = {
    .set_freq_hz     = swr_cb_set_freq,
    .set_tx_drive    = swr_cb_set_tx,
    .read_coupler    = swr_cb_read_coupler,
    .on_t1_tune_start = NULL, /* P12-C wires Elecraft T1 KEY jack HAL here */
    .on_exit         = swr_cb_exit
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

static void sb_cb_exit(void)
{
    Overlay_Release(OVL_TOOLS);
    UiV2_ReturnToMain();
}

static const ToolsSunBatCallbacks s_sb_cb = {
    .on_edit_locator = NULL,
    .on_exit         = sb_cb_exit
};

/* ================================================================ MainScreen Callbacks */

static void main_cb_softkey(int idx, bool hold)
{
    switch (idx) {
    case 0: /* F1: short = QuickMenu, long = MenuV2 */
        if (hold) { UiV2_OpenMenu(); }
        else      { UiV2_OpenQuickMenu(); }
        break;
    case 1: /* F2: SPLIT */
        UiV2Radio_ToggleSplit();
        break;
    case 2: /* F3: VFO A/B (long = copy) */
        if (hold) { UiV2Radio_CopyVfoAB(); }
        else      { UiV2Radio_ToggleVfoAB(); }
        break;
    case 3: /* F4: TUNE */
        UiV2Radio_ToggleTune();
        break;
    case 4: /* F5: short = MODO+, long = APPS */
        if (hold) { UiV2_OpenApps(); }
        else      { UiV2Radio_NextDemodMode(0u); }
        break;
    default:
        break;
    }
}

static void main_cb_pill_touch(int idx, bool hold)
{
    (void)hold;
    MainScreenState* ms = MainScreen_State();
    if (idx >= 0 && idx < (int)ms->npills && ms->pills[idx].text) {
        if (strcmp(ms->pills[idx].text, "APPS") == 0) {
            UiV2_OpenApps();
            return;
        }
    }
    switch (idx) {
    case 0: UiV2Radio_NextDemodMode(0u); break;
    case 1: UiV2Radio_AdjustFilter(+1);  break;
    case 2: UiV2Radio_AdjustAGC(+1);     break;
    case 3: UiV2Radio_AdjustNR(0);       break;
    case 4: UiV2Radio_AdjustNB(0);       break;
    default: break;
    }
}

static void main_cb_clock_touch(bool hold)
{
    (void)hold;
    s_pending_app = PEND_NONE;
    Wizard_Open();
    Screen_Switch(&TimesyncWizard_Screen);
}

static void main_cb_vfo_touch(bool hold)
{
    if (hold) { UiV2Radio_CopyVfoAB(); }
    else      { UiV2Radio_ToggleVfoAB(); }
}

static void main_cb_meter_touch(bool hold)
{
    (void)hold;
    MainScreenState* ms = MainScreen_State();
    ms->meter_mode = (uint8_t)((ms->meter_mode + 1u) % 3u);
}

static void main_cb_spectrum_touch(int x, int y, uint32_t freq_hz, bool hold)
{
    (void)x; (void)y; (void)hold;
    uint32_t rounded = ((freq_hz + 250u) / 500u) * 500u;
    UiV2Radio_SetFreqHz(rounded);
}

static void main_cb_enc_touch(int idx, bool hold)
{
    (void)hold;
    if (idx == 0)      { UiV2_OpenQuickMenu(); }
    else if (idx == 1) { UiV2Radio_AdjustNR(0); }
}

static const MainScreenCallbacks s_main_cb = {
    .on_softkey        = main_cb_softkey,
    .on_pill_touch     = main_cb_pill_touch,
    .on_clock_touch    = main_cb_clock_touch,
    .on_vfo_touch      = main_cb_vfo_touch,
    .on_meter_touch    = main_cb_meter_touch,
    .on_spectrum_touch = main_cb_spectrum_touch,
    .on_enc_touch      = main_cb_enc_touch,
    .on_hw_key         = NULL,
    .on_hw_enc         = NULL
};

/* ================================================================ State Synchronization */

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

    ms->pills[0] = (WPill){ demod_pill_text(s), WPILL_ACCENT };
    ms->pills[1] = (WPill){ s->filter_name, WPILL_ON };
    ms->pills[2] = (WPill){ agc_pill_text(s->agc_mode), (s->agc_mode == 5u) ? WPILL_OFF : WPILL_ON };
    ms->pills[3] = (WPill){ "NR", s->nr_on ? WPILL_OK : WPILL_OFF };
    ms->pills[4] = s->att_on ? (WPill){ "ATT", WPILL_WARN }
                             : (WPill){ "NB", s->nb_on ? WPILL_ON : WPILL_OFF };
    ms->pills[5] = (WPill){ "APPS", WPILL_ACCENT };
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

    if (!Overlay_IsActive()) {
        UiV2Radio_GetSpectrum(&ms->spectrum_bins, &ms->spec_len, &ms->spectrum_seq);
        UiV2Radio_GetWaterfall(&ms->waterfall_ring, &ms->wfall_w, &ms->wfall_stride,
                               &ms->wfall_rows, &ms->wfall_head, &ms->waterfall_seq);
    }

    snprintf(ms->enc_labels[0], sizeof(ms->enc_labels[0]), "AF");
    snprintf(ms->enc_values[0], sizeof(ms->enc_values[0]), "%u", (unsigned)s->rx_gain_spkr);
    if (s->nr_on) {
        snprintf(ms->enc_labels[1], sizeof(ms->enc_labels[1]), "NR");
        snprintf(ms->enc_values[1], sizeof(ms->enc_values[1]), "%u", (unsigned)s->nr_strength);
    } else if (s->nb_on) {
        snprintf(ms->enc_labels[1], sizeof(ms->enc_labels[1]), "NB");
        snprintf(ms->enc_values[1], sizeof(ms->enc_values[1]), "%u", (unsigned)s->nb_setting);
    } else {
        snprintf(ms->enc_labels[1], sizeof(ms->enc_labels[1]), "RF");
        snprintf(ms->enc_values[1], sizeof(ms->enc_values[1]), "%d", (int)s->agc_thresh);
    }
    if (s->dmod_mode == UIV2_DEMOD_CW && s->rit_hz == 0) {
        snprintf(ms->enc_labels[2], sizeof(ms->enc_labels[2]), "WPM");
        snprintf(ms->enc_values[2], sizeof(ms->enc_values[2]), "%u", (unsigned)s->cw_keyer_speed);
    } else {
        snprintf(ms->enc_labels[2], sizeof(ms->enc_labels[2]), "RIT");
        snprintf(ms->enc_values[2], sizeof(ms->enc_values[2]), "%d", (int)s->rit_hz);
    }

    snprintf(ms->softkeys[0], sizeof(ms->softkeys[0]), "MENU");
    snprintf(ms->softkeys[1], sizeof(ms->softkeys[1]), "SPLIT");
    snprintf(ms->softkeys[2], sizeof(ms->softkeys[2]), "VFO A/B");
    snprintf(ms->softkeys[3], sizeof(ms->softkeys[3]), "TUNE");
    snprintf(ms->softkeys[4], sizeof(ms->softkeys[4]), "MODO+");
    ms->softkey_active_mask = (uint8_t)((s->split ? (1u << 1) : 0u) |
                                        (s->tune_active ? (1u << 3) : 0u));
}

static void drive_ftx_slot_and_step(bool feed_screen, bool feed_prop, uint8_t prop_band,
                                    const UiV2Radio_Snapshot* s, uint64_t utc_ms)
{
    ftx_proto_t proto = feed_screen ? ScreenFtx_State()->proto : FTX_FT8;
    tsu_proto_t tsu_p = (proto == FTX_FT4) ? TSU_PROTO_FT4 : TSU_PROTO_FT8;
    uint64_t slot_len = Tsu_SlotLengthMs(tsu_p);
    uint64_t slot_idx = Tsu_SlotIndex(utc_ms, tsu_p);
    uint32_t slot_utc_s = (uint32_t)((slot_idx * slot_len) / 1000ULL);

    if (slot_idx != s_ftx_last_slot) {
        s_ftx_last_slot = slot_idx;
        Ftx_SlotStart(slot_utc_s);
    }

    if (feed_screen) {
        if (Ftx_TxDue() && !Ftx_TxActive()) {
            if (BandPlan_IsTxAllowed(s->freq_hz) && UiV2Radio_IsTxAllowed(s->freq_hz)) {
                uint32_t ms_into_slot = (uint32_t)(utc_ms % slot_len);
                s_ftx_tx_slot_utc_s = slot_utc_s;
                UiV2Radio_TxStart();
                (void)Ftx_TxStart(ms_into_slot);
            } else {
                Ftx_TxCancel();
            }
        }
        bool tx_now = Ftx_TxActive();
        if (s_ftx_was_tx && !tx_now) {
            UiV2Radio_TxStop();
            FtxQso_OnTxSent(ScreenFtx_Qso(), s_ftx_tx_slot_utc_s);
        }
        s_ftx_was_tx = tx_now;
    }

    if (Ftx_Step(2500u)) {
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
    s_pending_app = PEND_NONE;

    Wspr_TxInit();
    Ftx_SetTimeSource(UiV2Radio_NowUs);
    UiV2Radio_InitMenuV2(on_menu_exit);
    QuickMenu_Init(&s_qm_backend);

    MainScreen_InitDefaults(MainScreen_State());
    MainScreen_SetCallbacks(&s_main_cb);

    Tools_SwrSetCallbacks(&s_swr_cb);
    Tools_PropSetCallbacks(&s_prop_cb);
    Tools_SunBatSetCallbacks(&s_sb_cb);

    DigiTextView_SetFonts(&Gfx_Font10, &Gfx_Font12);
    DigiTextView_SetExitCallback(on_dtv_exit);

    Screen_SetTouchHandler(&MenuV2_Screen, MenuV2_OnTouch);
    Screen_SetTouchHandler(&QuickMenu_Screen, QuickMenu_OnTouch);
    Screen_SetTouchHandler(&AppsLauncher_Screen, apps_on_touch);
    Screen_SetTouchHandler(&SstvWefax_Screen, img_on_touch);
    Screen_SetTouchHandler(&WsprBeacon_Screen, wb_on_touch);
    Screen_SetTouchHandler(&TimesyncWizard_Screen, wiz_on_touch);

    Screen_Switch(&MainScreen);
}

bool UiV2_IsActive(void)
{
    return s_uiv2_active;
}

bool UiV2_OwnsFtxStep(void)
{
    const Screen* cs = Screen_Current();
    return s_uiv2_active && (cs == &FtxScreen || cs == &PropScannerScreen);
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

void UiV2_ReturnToMain(void)
{
    Screen_Switch(&MainScreen);
}

void UiV2_SetCallGrid(const char* callsign, const char* grid)
{
    if (callsign && callsign[0]) {
        snprintf(s_my_call, sizeof(s_my_call), "%s", callsign);
    }
    if (grid && grid[0]) {
        snprintf(s_my_grid, sizeof(s_my_grid), "%s", grid);
    }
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
    }

    const Screen* cs = Screen_Current();
    if (cs == &MainScreen) {
        sync_main_state(&snap, utc_ms);
    } else if (cs == &FtxScreen) {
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
        dtv_mode_t dm = DigiTextView_Mode();
        if (dm == DTV_MODE_NAVTEX) {
            Navtex_Step(2000u);
        } else if (dm == DTV_MODE_CW) {
            Cw2_Step(2000u);
        } else if (dm == DTV_MODE_PSK31 || dm == DTV_MODE_PSK63 || dm == DTV_MODE_PSK125) {
            PskAfc_Step(2000u);
        }
    }

    Screen_Update();
}

bool UiV2_OnKey(uint8_t key, bool hold)
{
    if (!s_uiv2_active) {
        return false;
    }

    /* Band+/- standard frequency stepping when in a standard digital mode */
    if (!hold && (key == BUTTON_BNDP_PRESSED || key == BUTTON_BNDM_PRESSED)) {
        UiV2Radio_Snapshot snap;
        UiV2Radio_GetSnapshot(&snap);
        StdFreqMode_t sm = active_std_mode(&snap);
        if (sm != STD_MODE_NONE) {
            bool up = (key == BUTTON_BNDP_PRESSED);
            if (snap.band_swap) { up = !up; }
            uint32_t nxt = std_freq_step(sm, snap.freq_hz, up ? +1 : -1);
            UiV2Radio_SetFreqHz(nxt);
            if (Screen_Current() == &WsprBeacon_Screen) {
                for (uint8_t i = 0u; i < 9u; i++) {
                    if (k_wspr_freqs[i] == nxt) { s_wb.band_idx = i; break; }
                }
                s_wb.dirty = true;
            }
            return true;
        }
    }

    const Screen* cs = Screen_Current();
    if (cs == &MainScreen) {
        if (key == BUTTON_F1_PRESSED || key == BUTTON_F2_PRESSED ||
            key == BUTTON_F3_PRESSED || key == BUTTON_F4_PRESSED ||
            key == BUTTON_F5_PRESSED) {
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

bool UiV2_OnEnc(uint8_t enc, int delta)
{
    if (!s_uiv2_active || delta == 0) {
        return false;
    }
    const Screen* cs = Screen_Current();
    if (cs == &MainScreen) {
        return false; /* MainScreen uses UHSDR native encoder handlers */
    }
    if (enc == UIV2_ENC1) {
        return false; /* Keep AF volume active on secondary screens */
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
    return Screen_OnTouch(x, y, hold);
}
