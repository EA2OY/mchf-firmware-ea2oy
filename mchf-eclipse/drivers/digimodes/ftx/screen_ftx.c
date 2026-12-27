/* EA2OY fork - FT8/FT4 full-screen UI (320x240, differential redraws + touch). GPLv3. */
#ifndef GFX_SIM
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "screen_ftx.h"
#include "ftx_cty.h"
#include "ftx_geo.h"
#include "ftx_ops.h"
#include "log_util.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"

#include <stdio.h>
#include <string.h>

#ifndef GFX_SIM
#include "uhsdr_board.h"
#include "uhsdr_keypad.h"
#include "ui_rotary.h"
#else
enum {
    BUTTON_F3_PRESSED = 9,
    BUTTON_F1_PRESSED = 10,
    BUTTON_F2_PRESSED = 11,
    BUTTON_F4_PRESSED = 12,
    BUTTON_F5_PRESSED = 14
};
enum { ENC1 = 0, ENC2 = 1, ENC3 = 2, ENCFREQ = 3 };
#endif

/* Layout Y coordinates (320x240) */
#define Y_STATUS      0
#define H_STATUS      18
#define Y_SEP_TOP     18
#define Y_LIST        19
#define ROW_H         17
#define H_LIST        (FTXSCR_VISIBLE_ROWS * ROW_H) /* 170 -> y=19..188 */
#define Y_PROGRESS    189
#define H_PROGRESS    2
#define Y_TXBAR       191
#define H_TXBAR       29                           /* y=191..219 */
#define Y_SOFTKEY     WIDGET_SOFTKEY_Y             /* 220..239 */

/* Decode row column X/W */
#define COL_TIME_X    2
#define COL_TIME_W    36
#define COL_SNR_X     40
#define COL_SNR_W     20
#define COL_DT_X      62
#define COL_DT_W      22
#define COL_HZ_X      88
#define COL_HZ_W      25
#define COL_MSG_X     117
#define COL_MSG_W     132
#define COL_CTY_X     250
#define COL_CTY_W     22
#define COL_KM_X      273
#define COL_KM_W      42
#define SCROLL_X      316
#define SCROLL_W      4

/* Status bar X/W */
#define SB_PROTO_X    2
#define SB_BAND_X     34
#define SB_BAND_W     24
#define SB_FREQ_X     59
#define SB_FREQ_W     58
#define SB_MODE_X     119
#define SB_SMETER_X   150
#define SB_SBAR_W     22
#define SB_SDBM_X     174
#define SB_SDBM_W     23
#define SB_CLOCK_X    199
#define SB_CLOCK_W    55
#define SB_UNC_X      256
#define SB_UNC_W      62

typedef struct {
    ftx_decode_t raw;
    char         cty[8];
    uint16_t     dist_km;
    uint8_t      has_dist;
    uint8_t      is_calling;
    uint8_t      is_cq;
    uint8_t      is_dup;
    uint8_t      news;        /* ftx_cty_new_t */
    uint8_t      watched;
} ftx_row_cache_t;

typedef struct {
    ftx_qso_state_t state;
    ftx_qso_auto_t  auto_mode;
    uint16_t        tx_audio_hz;
    uint8_t         tx_parity;
    bool            tx_active;
    bool            tx_armed;
    bool            manual_ready;
    bool            cq_only;
    bool            cq_new;
    bool            hound;
    bool            auto_answer;
    bool            auto_spot;
    bool            log_blocked;
    bool            no_call;
    bool            limit_hit;
    char            tx_msg[FTX_MSG_LEN];
} txbar_snap_t;

static FtxScreenState     cur_state;
static FtxScreenState     drawn_state;
static FtxScreenCallbacks callbacks;
static ftx_qso_t          qso;

static ftx_row_cache_t    all_decs[FTXSCR_MAX_DECODES];
static int                all_count;
static int                vis_idx[FTXSCR_MAX_DECODES];
static int                vis_count;
static int                list_first;
static int                list_selected;

static uint32_t           list_gen = 1u;
static uint32_t           drawn_list_gen;
static int                drawn_first = -1;
static int                drawn_selected = -1;
static uint8_t            drawn_theme = 0xFFu;
static uint8_t            drawn_progress = 0xFFu;
static uint8_t            drawn_softkey_mask = 0xFFu;
static txbar_snap_t       drawn_txbar;
static WBarMeter          sb_smeter;

static bool               cq_new;            /* with cq_only: and only stations not worked yet */
static bool               screen_active;
static bool               dirty_all = true;

/* ---------------------------------------------------------------- helpers */

static const char* time_src_tag(uint8_t src)
{
    switch ((tsrc_t)src) {
    case TSRC_EEPROM_EST: return "EST";
    case TSRC_MANUAL:     return "MAN";
    case TSRC_FT8:        return "FT8";
    case TSRC_RWM:        return "RWM";
    case TSRC_WWV:        return "WWV";
    case TSRC_CAT:        return "CAT";
    default:              return "---";
    }
}

static void format_utc_hms(uint64_t utc_ms, char out[12])
{
    uint32_t sec_day = (uint32_t)((utc_ms / 1000u) % 86400u);
    uint32_t hh = sec_day / 3600u;
    uint32_t mm = (sec_day / 60u) % 60u;
    uint32_t ss = sec_day % 60u;
    snprintf(out, 12u, "%02u:%02u:%02uZ", (unsigned)hh, (unsigned)mm, (unsigned)ss);
}

static void format_slot_hhmmss(uint32_t slot_utc_s, char out[8])
{
    uint32_t sec_day = slot_utc_s % 86400u;
    uint32_t hh = sec_day / 3600u;
    uint32_t mm = (sec_day / 60u) % 60u;
    uint32_t ss = sec_day % 60u;
    snprintf(out, 8u, "%02u%02u%02u", (unsigned)hh, (unsigned)mm, (unsigned)ss);
}

static void format_dt_10ms(int16_t dt_10ms, char out[8])
{
    int dt = (int)dt_10ms;
    int tenths = (dt >= 0) ? (dt + 5) / 10 : -((-dt + 5) / 10);
    if (tenths < 0) {
        int a = -tenths;
        snprintf(out, 8u, "-%d.%d", a / 10, a % 10);
    } else {
        snprintf(out, 8u, "%d.%d", tenths / 10, tenths % 10);
    }
}

static void rebuild_visible_list(bool jump_to_bottom)
{
    vis_count = 0;
    for (int i = 0; i < all_count; i++) {
        const ftx_row_cache_t* r = &all_decs[i];
        if (qso.cfg.cq_only && !r->is_calling && !r->watched && (!r->is_cq || (cq_new && r->is_dup))) {
            continue;
        }
        vis_idx[vis_count++] = i;
    }

    if (vis_count == 0) {
        list_first = 0;
        list_selected = -1;
    } else {
        if (list_selected < 0) {
            list_selected = vis_count - 1;
        } else if (list_selected >= vis_count) {
            list_selected = vis_count - 1;
        }
        if (jump_to_bottom) {
            list_selected = vis_count - 1;
            list_first = vis_count - FTXSCR_VISIBLE_ROWS;
            if (list_first < 0) {
                list_first = 0;
            }
        } else {
            if (list_selected < list_first) {
                list_first = list_selected;
            }
            if (list_selected >= list_first + FTXSCR_VISIBLE_ROWS) {
                list_first = list_selected - FTXSCR_VISIBLE_ROWS + 1;
            }
            if (list_first > vis_count - FTXSCR_VISIBLE_ROWS) {
                list_first = vis_count - FTXSCR_VISIBLE_ROWS;
            }
            if (list_first < 0) {
                list_first = 0;
            }
        }
    }
    list_gen++;
}

static void refresh_dup_flags(void)
{
    uint8_t band = Log_BandFromHz(cur_state.freq_hz);
    uint8_t mode = (cur_state.proto == FTX_FT2) ? (uint8_t)QM_FT2 : (cur_state.proto == FTX_FT4) ? (uint8_t)QM_FT4 : (uint8_t)QM_FT8;
    for (int i = 0; i < all_count; i++) {
        ftx_parsed_msg_t p;
        if (FtxQso_ParseMsg(all_decs[i].raw.text, qso.cfg.my_call, &p) && p.from_call[0]) {
            all_decs[i].is_dup = FtxQso_IsDuplicate(&qso, p.from_call, band, mode) ? 1u : 0u;
            all_decs[i].news = (uint8_t)FtxCty_Status(p.from_call, band);
            all_decs[i].watched = FtxWatch_Is(p.from_call) ? 1u : 0u;
        }
    }
}

void ScreenFtx_RefreshWorked(void)
{
    refresh_dup_flags();
    rebuild_visible_list(false);
}

/* Something is being sent, or will be without another key press: F1 is then PARAR */
static bool ftx_busy(void)
{
    return qso.state != FTX_QSO_IDLE || qso.tx_armed || qso.manual_ready || qso.cfg.auto_answer ||
           cur_state.tx_active || cur_state.tx_queued;
}

static uint8_t current_softkey_mask(void)
{
    uint8_t mask = 0u;
    if (ftx_busy()) {
        mask |= 1u << 0;
    }
    if ((qso.state != FTX_QSO_IDLE && qso.state != FTX_QSO_CQ) || qso.manual_ready) {
        mask |= 1u << 1;
    }
    if (qso.cfg.auto_mode != FTX_AUTO_MANUAL) {
        mask |= 1u << 2;
    }
    if (qso.cfg.cq_only) {
        mask |= 1u << 3;
    }
    return mask;
}

static txbar_snap_t make_txbar_snap(void)
{
    txbar_snap_t s;
    memset(&s, 0, sizeof(s));
    s.state = qso.state;
    s.auto_mode = qso.cfg.auto_mode;
    s.tx_audio_hz = qso.cfg.tx_audio_hz;
    s.tx_parity = (qso.state == FTX_QSO_IDLE) ? cur_state.tx_parity : qso.tx_parity;
    s.tx_active = cur_state.tx_active;
    s.tx_armed = qso.tx_armed || cur_state.tx_queued;
    s.manual_ready = qso.manual_ready;
    s.cq_only = qso.cfg.cq_only;
    s.cq_new = cq_new;
    s.hound = qso.cfg.hound;
    s.auto_answer = qso.cfg.auto_answer;
    s.auto_spot = cur_state.auto_spot;
    s.log_blocked = qso.last_log_blocked_time;
    s.no_call = (qso.cfg.my_call[0] == '\0');
    s.limit_hit = qso.limit_hit;
    snprintf(s.tx_msg, sizeof(s.tx_msg), "%s", qso.tx_msg);
    return s;
}

/* ---------------------------------------------------------------- drawing */

static void draw_status_clock(void)
{
    const GfxTheme* t = Gfx_Theme();
    char clk[12];
    format_utc_hms(cur_state.utc_ms, clk);
    Gfx_TextFixedField(SB_CLOCK_X, (H_STATUS - Gfx_Font10.height) / 2,
                       SB_CLOCK_W, clk, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_RIGHT);
}

static void draw_status_unc(void)
{
    const GfxTheme* t = Gfx_Theme();
    char unc[16];
    uint16_t col = t->text_dim;
    if (cur_state.time_src == (uint8_t)TSRC_NONE) {
        snprintf(unc, sizeof(unc), "SIN HORA");
        col = t->alert;
    } else if (cur_state.time_src == (uint8_t)TSRC_EEPROM_EST) {
        snprintf(unc, sizeof(unc), "HORA EST!");
        col = t->warn;
    } else {
        uint32_t tenths = ((uint32_t)cur_state.time_unc_ms + 50u) / 100u;
        if (tenths < 100u) {
            snprintf(unc, sizeof(unc), "~%u.%us %s",
                     (unsigned)(tenths / 10u), (unsigned)(tenths % 10u),
                     time_src_tag(cur_state.time_src));
        } else {
            snprintf(unc, sizeof(unc), "~%us %s",
                     (unsigned)(tenths / 10u),
                     time_src_tag(cur_state.time_src));
        }
        if (cur_state.time_src == (uint8_t)TSRC_FT8 ||
            cur_state.time_src == (uint8_t)TSRC_RWM ||
            cur_state.time_src == (uint8_t)TSRC_WWV ||
            cur_state.time_src == (uint8_t)TSRC_CAT) {
            col = t->ok;
        }
    }
    Gfx_TextFixedField(SB_UNC_X, (H_STATUS - Gfx_Font10.height) / 2,
                       SB_UNC_W, unc, &Gfx_Font10, col, t->panel, GFX_ALIGN_RIGHT);
}

static void draw_status_bar(bool full)
{
    const GfxTheme* t = Gfx_Theme();
    int ty = (H_STATUS - Gfx_Font10.height) / 2;

    if (full) {
        Gfx_Fill(0, Y_STATUS, GFX_SCR_W, H_STATUS, t->panel);
        sb_smeter = (WBarMeter){
            SB_SMETER_X, 4, SB_SBAR_W, 10, 100, 6, 4, 5, NULL, 0, &Gfx_Font10, -1, -1
        };
    }

    if (full || cur_state.proto != drawn_state.proto) {
        const char* pstr = (cur_state.proto == FTX_FT2) ? "FT2" : (cur_state.proto == FTX_FT4) ? "FT4" : "FT8";
        Widget_PillState(SB_PROTO_X, 2, H_STATUS - 4, pstr, &Gfx_Font10, WPILL_ACCENT, t->panel);
    }

    if (full || cur_state.freq_hz != drawn_state.freq_hz) {
        uint8_t band = Log_BandFromHz(cur_state.freq_hz);
        const char* bname = Log_BandName(band);
        char fstr[16];
        uint32_t mhz = cur_state.freq_hz / 1000000u;
        uint32_t khz = (cur_state.freq_hz / 1000u) % 1000u;
        uint32_t hz  = cur_state.freq_hz % 1000u;
        snprintf(fstr, sizeof(fstr), "%lu.%03lu.%03lu",
                 (unsigned long)mhz, (unsigned long)khz, (unsigned long)hz);
        Gfx_TextFixedField(SB_BAND_X, ty, SB_BAND_W, bname ? bname : "OOB",
                           &Gfx_Font10, bname ? t->accent : t->alert, t->panel, GFX_ALIGN_LEFT);
        Gfx_TextFixedField(SB_FREQ_X, ty, SB_FREQ_W, fstr,
                           &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
    }

    if (full || cur_state.tx_active != drawn_state.tx_active ||
        cur_state.mode_label != drawn_state.mode_label) {
        const char* mstr = cur_state.tx_active ? "TX"
                           : (cur_state.mode_label && cur_state.mode_label[0] ? cur_state.mode_label : "USB");
        uint8_t st = cur_state.tx_active ? WPILL_ALERT : WPILL_ON;
        Gfx_Fill(SB_MODE_X, 2, 30, H_STATUS - 4, t->panel);
        Widget_PillState(SB_MODE_X, 2, H_STATUS - 4, mstr, &Gfx_Font10, st, t->panel);
    }

    if (full || cur_state.s_val != drawn_state.s_val || cur_state.s_dbm != drawn_state.s_dbm) {
        int sv = cur_state.s_val > 100u ? 100 : (int)cur_state.s_val;
        Widget_BarMeter(&sb_smeter, sv, sv);
        char sstr[8];
        snprintf(sstr, sizeof(sstr), "%d", (int)cur_state.s_dbm);
        Gfx_TextFixedField(SB_SDBM_X, ty, SB_SDBM_W, sstr, &Gfx_Font10,
                           t->text_dim, t->panel, GFX_ALIGN_RIGHT);
    }

    if (full || (cur_state.utc_ms / 1000u) != (drawn_state.utc_ms / 1000u)) {
        draw_status_clock();
    }

    if (full || cur_state.time_src != drawn_state.time_src ||
        cur_state.time_unc_ms != drawn_state.time_unc_ms) {
        draw_status_unc();
    }
}

static void draw_decode_row(int vrow)
{
    const GfxTheme* t = Gfx_Theme();
    int idx = list_first + vrow;
    int y = Y_LIST + vrow * ROW_H;
    int ty = y + (ROW_H - Gfx_Font10.height) / 2;

    if (idx < 0 || idx >= vis_count) {
        Gfx_Fill(0, y, GFX_SCR_W - SCROLL_W, ROW_H, t->bg);
        return;
    }

    const ftx_row_cache_t* r = &all_decs[vis_idx[idx]];
    bool is_sel = (idx == list_selected);

    uint16_t bg;
    uint16_t fg_meta;
    uint16_t fg_msg;
    uint16_t fg_cty;
    if (is_sel) {
        bg = t->accent;
        fg_meta = t->on_accent;
        fg_msg = t->on_accent;
        fg_cty = t->on_accent;
    } else if (r->is_calling) {
        bg = t->pill_on;
        fg_meta = t->pill_text;
        fg_msg = t->pill_text;
        fg_cty = t->pill_text;
    } else if (r->watched) {                 /* a watched station: the whole row stands out */
        bg = t->warn;
        fg_meta = t->bg;
        fg_msg = t->bg;
        fg_cty = t->bg;
    } else {
        bg = (idx & 1) ? t->panel_alt : t->panel;
        fg_meta = t->text_dim;
        if (r->is_dup) {
            fg_msg = t->text_dim;
        } else if (r->is_cq) {
            fg_msg = t->ok;
        } else {
            fg_msg = t->text;
        }
        fg_cty = (r->news != (uint8_t)FTX_CTY_KNOWN) ? t->warn : t->text_dim;
    }
    /* country: never worked, in reverse; new on this band, in colour */
    uint16_t bg_cty = bg;
    if (r->news == (uint8_t)FTX_CTY_NEW && r->cty[0]) {
        bg_cty = fg_cty;
        fg_cty = bg;
    }

    /* Row background margins (top/bottom 2px + column gaps) */
    Gfx_Fill(0, y, GFX_SCR_W - SCROLL_W, ty - y, bg);
    int below = (y + ROW_H) - (ty + Gfx_Font10.height);
    if (below > 0) {
        Gfx_Fill(0, ty + Gfx_Font10.height, GFX_SCR_W - SCROLL_W, below, bg);
    }
    Gfx_Fill(0, ty, COL_TIME_X, Gfx_Font10.height, bg);
    Gfx_Fill(COL_TIME_X + COL_TIME_W, ty, COL_SNR_X - (COL_TIME_X + COL_TIME_W), Gfx_Font10.height, bg);
    Gfx_Fill(COL_SNR_X + COL_SNR_W, ty, COL_DT_X - (COL_SNR_X + COL_SNR_W), Gfx_Font10.height, bg);
    Gfx_Fill(COL_DT_X + COL_DT_W, ty, COL_HZ_X - (COL_DT_X + COL_DT_W), Gfx_Font10.height, bg);
    Gfx_Fill(COL_HZ_X + COL_HZ_W, ty, COL_MSG_X - (COL_HZ_X + COL_HZ_W), Gfx_Font10.height, bg);
    Gfx_Fill(COL_MSG_X + COL_MSG_W, ty, COL_CTY_X - (COL_MSG_X + COL_MSG_W), Gfx_Font10.height, bg);
    Gfx_Fill(COL_CTY_X + COL_CTY_W, ty, COL_KM_X - (COL_CTY_X + COL_CTY_W), Gfx_Font10.height, bg);
    Gfx_Fill(COL_KM_X + COL_KM_W, ty, (GFX_SCR_W - SCROLL_W) - (COL_KM_X + COL_KM_W), Gfx_Font10.height, bg);

    char tbuf[8], sbuf[8], dbuf[8], hbuf[8], kbuf[10];
    format_slot_hhmmss(r->raw.slot_utc_s, tbuf);
    snprintf(sbuf, sizeof(sbuf), "%+d", (int)r->raw.snr);
    format_dt_10ms(r->raw.dt_10ms, dbuf);
    snprintf(hbuf, sizeof(hbuf), "%u", (unsigned)r->raw.freq_hz);
    if (r->has_dist) {
        if (r->dist_km < 10000u) {
            snprintf(kbuf, sizeof(kbuf), "%ukm", (unsigned)r->dist_km);
        } else {
            snprintf(kbuf, sizeof(kbuf), "%uk", (unsigned)r->dist_km);
        }
    } else {
        kbuf[0] = '\0';
    }

    Gfx_TextFixedField(COL_TIME_X, ty, COL_TIME_W, tbuf, &Gfx_Font10, fg_meta, bg, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(COL_SNR_X,  ty, COL_SNR_W,  sbuf, &Gfx_Font10, fg_meta, bg, GFX_ALIGN_RIGHT);
    Gfx_TextFixedField(COL_DT_X,   ty, COL_DT_W,   dbuf, &Gfx_Font10, fg_meta, bg, GFX_ALIGN_RIGHT);
    Gfx_TextFixedField(COL_HZ_X,   ty, COL_HZ_W,   hbuf, &Gfx_Font10, fg_meta, bg, GFX_ALIGN_RIGHT);
    Gfx_TextFixedField(COL_MSG_X,  ty, COL_MSG_W,  r->raw.text, &Gfx_Font10, fg_msg, bg, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(COL_CTY_X,  ty, COL_CTY_W,  r->cty, &Gfx_Font10, fg_cty, bg_cty, GFX_ALIGN_CENTER);
    Gfx_TextFixedField(COL_KM_X,   ty, COL_KM_W,   kbuf, &Gfx_Font10, fg_meta, bg, GFX_ALIGN_RIGHT);
}

static void draw_scrollbar(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(SCROLL_X, Y_LIST, SCROLL_W, H_LIST, t->panel_alt);
    if (vis_count > FTXSCR_VISIBLE_ROWS) {
        int len = (H_LIST * FTXSCR_VISIBLE_ROWS) / vis_count;
        if (len < 8) {
            len = 8;
        }
        int pos = ((H_LIST - len) * list_first) / (vis_count - FTXSCR_VISIBLE_ROWS);
        Gfx_Fill(SCROLL_X, Y_LIST + pos, SCROLL_W, len, t->accent);
    }
}

static void draw_decode_list(void)
{
    for (int r = 0; r < FTXSCR_VISIBLE_ROWS; r++) {
        draw_decode_row(r);
    }
    draw_scrollbar();
}

static void draw_progress_bar(void)
{
    const GfxTheme* t = Gfx_Theme();
    uint8_t p = cur_state.slot_progress > 100u ? 100u : cur_state.slot_progress;
    int fill_w = ((int)p * GFX_SCR_W) / 100;
    uint16_t fg = cur_state.tx_active ? t->tx : t->accent;
    if (fill_w > 0) {
        Gfx_Fill(0, Y_PROGRESS, fill_w, H_PROGRESS, fg);
    }
    if (fill_w < GFX_SCR_W) {
        Gfx_Fill(fill_w, Y_PROGRESS, GFX_SCR_W - fill_w, H_PROGRESS, t->panel_alt);
    }
}

static void draw_tx_bar(const txbar_snap_t* s)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, Y_TXBAR, GFX_SCR_W, H_TXBAR, t->panel);

    /* Line 1: TX > <message> and TX audio frequency */
    char msg_line[48];
    if (s->tx_msg[0]) {
        snprintf(msg_line, sizeof(msg_line), "TX > %s", s->tx_msg);
    } else if (s->limit_hit) {
        snprintf(msg_line, sizeof(msg_line), "PARADO: %u TX SIN TOCAR LA RADIO", (unsigned)qso.cfg.tx_limit);
    } else if (s->no_call) {
        snprintf(msg_line, sizeof(msg_line), "SIN INDICATIVO: manten F1 y ponlo");
    } else if (!s->hound && s->state == FTX_QSO_IDLE && !s->tx_active) {
        snprintf(msg_line, sizeof(msg_line), "Manten F1 para llamar CQ");
    } else {
        snprintf(msg_line, sizeof(msg_line), "TX > (sin mensaje)");
    }
    char hz_buf[12];
    snprintf(hz_buf, sizeof(hz_buf), "%s%uHz", s->auto_spot ? "A " : "", (unsigned)s->tx_audio_hz);

    uint16_t msg_col = ((s->no_call || s->limit_hit) && !s->tx_msg[0]) ? t->warn
                       : s->tx_active ? t->tx
                       : (s->tx_armed ? t->text : t->text_dim);
    Gfx_TextFixedField(4, Y_TXBAR + 1, 252, msg_line, &Gfx_Font10, msg_col, t->panel, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(258, Y_TXBAR + 1, 58, hz_buf, &Gfx_Font10, t->accent, t->panel, GFX_ALIGN_RIGHT);

    /* Line 2: Queue/TX pill + QSO state + AUTO mode */
    char qpill[16];
    uint8_t qst;
    if (s->tx_active) {
        snprintf(qpill, sizeof(qpill), "TX %s", s->tx_parity ? "IMP" : "PAR");
        qst = WPILL_ALERT;
    } else if (s->tx_armed) {
        snprintf(qpill, sizeof(qpill), "COLA %s", s->tx_parity ? "IMP" : "PAR");
        qst = WPILL_WARN;
    } else if (s->manual_ready) {
        snprintf(qpill, sizeof(qpill), "LISTO");
        qst = WPILL_OK;
    } else {
        snprintf(qpill, sizeof(qpill), "RX");
        qst = WPILL_OFF;
    }
    int px = 4;
    px += Widget_PillState(px, Y_TXBAR + 14, 14, qpill, &Gfx_Font10, qst, t->panel) + 4;

    if (s->log_blocked) {
        px += Widget_PillState(px, Y_TXBAR + 14, 14, "HORA!", &Gfx_Font10, WPILL_ALERT, t->panel) + 4;
    }

    char st_txt[20];
    if (qso.dx_call[0]) {
        snprintf(st_txt, sizeof(st_txt), "%s %s", FtxQso_StateName(s->state), qso.dx_call);
    } else {
        snprintf(st_txt, sizeof(st_txt), "%s", FtxQso_StateName(s->state));
    }
    int right_w = 112;
    int mid_w = GFX_SCR_W - right_w - 4 - px;
    if (mid_w > 20) {
        Gfx_TextFixedField(px, Y_TXBAR + 15, mid_w, st_txt, &Gfx_Font10,
                           t->text_dim, t->panel, GFX_ALIGN_LEFT);
    }

    char auto_txt[24];
    snprintf(auto_txt, sizeof(auto_txt), "%s%s%s",
             s->hound ? "HOUND " : s->cq_only ? (s->cq_new ? "NUEVOS " : "CQ ") : "",
             s->auto_answer ? "" : "AUTO:",
             s->auto_answer ? "RESP. CQ" : FtxQso_AutoName(s->auto_mode));
    uint16_t acol = (s->auto_mode == FTX_AUTO_FULL) ? t->ok
                    : (s->auto_mode == FTX_AUTO_SEMI ? t->accent : t->text_dim);
    Gfx_TextFixedField(GFX_SCR_W - right_w - 2, Y_TXBAR + 15, right_w, auto_txt,
                       &Gfx_Font10, acol, t->panel, GFX_ALIGN_RIGHT);
}

static void draw_softkeys(uint8_t mask)
{
    const char* const labels[WIDGET_SOFTKEY_COUNT] = {
        (mask & 1u) ? "PARAR" : "MENU", "RESPON.", "AUTO", "SOLO CQ", "SALIR"
    };
    Widget_SoftKeys(labels, mask, &Gfx_Font10);
}

/* ---------------------------------------------------------------- actions */

/* Nothing can be sent without a callsign: ask for it instead of ignoring the key */
static bool call_missing(void)
{
    if (qso.cfg.my_call[0] != '\0') {
        return false;
    }
    if (callbacks.on_need_call) {
        callbacks.on_need_call();
    }
    return true;
}

static void stop_all(void)
{
    FtxQso_Abort(&qso);          /* nothing more will be sent ... */
    if (callbacks.on_stop) {
        callbacks.on_stop();     /* ... and the message on the air ends now */
    }
}

static void trigger_softkey(int idx, bool hold)
{
    switch (idx) {
    case 0: /* F1: quick menu as on the main screen; held = CQ. While busy, any press stops */
        if (ftx_busy()) {
            stop_all();
        } else if (!hold || qso.cfg.hound) {      /* a hound never calls CQ */
            if (callbacks.on_ft_menu) {
                callbacks.on_ft_menu(false);
            }
        } else if (!call_missing()) {
            FtxQso_StartCq(&qso);
        }
        break;

    case 1: /* F2: RESPON. */
        if (qso.manual_ready) {
            (void)FtxQso_SendNext(&qso);
        } else if (list_selected >= 0 && list_selected < vis_count && !call_missing()) {
            int raw_i = vis_idx[list_selected];
            (void)FtxQso_ReplyTo(&qso, &all_decs[raw_i].raw);
        }
        break;

    case 2: /* F3: AUTO (cycles MANUAL -> SEMI -> AUTO) */
        FtxQso_CycleAutoMode(&qso);
        break;

    case 3: /* F4: everything -> CQ -> CQ of stations not worked yet */
        if (!qso.cfg.cq_only) {
            FtxQso_ToggleCqOnly(&qso);
            cq_new = false;
        } else if (!cq_new) {
            cq_new = true;
        } else {
            FtxQso_ToggleCqOnly(&qso);
        }
        rebuild_visible_list(false);
        break;

    case 4: /* F5: SALIR */
        FtxQso_Abort(&qso);
        if (callbacks.on_exit) {
            callbacks.on_exit();
        }
        break;

    default:
        break;
    }
}

/* ---------------------------------------------------------------- Screen callbacks */

static bool ftx_on_touch(int x, int y, bool hold)
{
    if (x < 0 || x >= GFX_SCR_W || y < 0 || y >= GFX_SCR_H) {
        return false;
    }

    /* 1. Status bar */
    if (y < Y_SEP_TOP) {
        if (x < SB_BAND_X && callbacks.on_mode_changed) {
            /* cycle FT8 -> FT4 -> FT2 -> FT8 */
            cur_state.proto = (cur_state.proto == FTX_FT8) ? FTX_FT4 :
                              (cur_state.proto == FTX_FT4) ? FTX_FT2 : FTX_FT8;
            qso.cfg.proto = cur_state.proto;
            callbacks.on_mode_changed(cur_state.proto);
            return true;
        }
        if (x >= SB_CLOCK_X && callbacks.on_ft_menu) {
            callbacks.on_ft_menu(true);
            return true;
        }
        if (x < SB_MODE_X && callbacks.on_next_band) {
            callbacks.on_next_band();
            return true;
        }
        return false;
    }

    /* 2. Decode list */
    if (y >= Y_LIST && y < Y_LIST + H_LIST) {
        if (x >= SCROLL_X - 4 && vis_count > FTXSCR_VISIBLE_ROWS) {
            int mid = Y_LIST + H_LIST / 2;
            if (y < mid) {
                list_first -= FTXSCR_VISIBLE_ROWS;
                if (list_first < 0) {
                    list_first = 0;
                }
                if (list_selected >= list_first + FTXSCR_VISIBLE_ROWS) {
                    list_selected = list_first + FTXSCR_VISIBLE_ROWS - 1;
                }
            } else {
                list_first += FTXSCR_VISIBLE_ROWS;
                if (list_first > vis_count - FTXSCR_VISIBLE_ROWS) {
                    list_first = vis_count - FTXSCR_VISIBLE_ROWS;
                }
                if (list_selected < list_first) {
                    list_selected = list_first;
                }
            }
            return true;
        }

        int vrow = (y - Y_LIST) / ROW_H;
        int idx = list_first + vrow;
        if (idx >= 0 && idx < vis_count) {
            bool was_selected = (idx == list_selected);
            list_selected = idx;
            if ((was_selected || hold) && !call_missing()) {
                int raw_i = vis_idx[idx];
                (void)FtxQso_ReplyTo(&qso, &all_decs[raw_i].raw);
            }
            return true;
        }
        return false;
    }

    /* 3. TX preview & AUTO status bar */
    if (y >= Y_PROGRESS && y < Y_SOFTKEY) {
        if (hold) {
            stop_all();
        } else if (qso.manual_ready) {
            (void)FtxQso_SendNext(&qso);
        } else if (x >= 250 && callbacks.on_ft_menu) {
            callbacks.on_ft_menu(false);
        } else {
            FtxQso_CycleAutoMode(&qso);
        }
        return true;
    }

    /* 4. F1..F5 softkeys */
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) {
        int kx = 1 + i * (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (x >= kx && x < kx + WIDGET_SOFTKEY_W) {
            trigger_softkey(i, hold);
            return true;
        }
    }
    return false;
}

static void ftx_enter(void)
{
    screen_active = true;
    dirty_all = true;
    Screen_SetTouchHandler(&FtxScreen, ftx_on_touch);
}

static void ftx_exit(void)
{
    screen_active = false;
}

static void ftx_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_HLine(0, Y_SEP_TOP, GFX_SCR_W, t->panel_alt);

    draw_status_bar(true);
    draw_decode_list();
    draw_progress_bar();
    txbar_snap_t snap = make_txbar_snap();
    draw_tx_bar(&snap);
    uint8_t smask = current_softkey_mask();
    draw_softkeys(smask);

    drawn_state = cur_state;
    drawn_theme = (uint8_t)Gfx_GetTheme();
    drawn_list_gen = list_gen;
    drawn_first = list_first;
    drawn_selected = list_selected;
    drawn_progress = cur_state.slot_progress;
    drawn_softkey_mask = smask;
    drawn_txbar = snap;
    dirty_all = false;
}

static void ftx_update(void)
{
    qso.cfg.dial_freq_hz = cur_state.freq_hz;
    qso.cfg.proto = cur_state.proto;
    FtxQso_Tick(&qso);

    uint8_t cur_theme = (uint8_t)Gfx_GetTheme();
    if (dirty_all || cur_theme != drawn_theme) {
        ftx_draw_full();
        return;
    }

    /* 1. Status bar */
    bool status_full_dirty =
        (cur_state.proto != drawn_state.proto) ||
        (cur_state.freq_hz != drawn_state.freq_hz) ||
        (cur_state.tx_active != drawn_state.tx_active) ||
        (cur_state.mode_label != drawn_state.mode_label) ||
        (cur_state.s_val != drawn_state.s_val) ||
        (cur_state.s_dbm != drawn_state.s_dbm) ||
        (cur_state.time_src != drawn_state.time_src) ||
        (cur_state.time_unc_ms != drawn_state.time_unc_ms);

    if (status_full_dirty) {
        draw_status_bar(false);
    } else if ((cur_state.utc_ms / 1000u) != (drawn_state.utc_ms / 1000u)) {
        draw_status_clock();
    }

    /* 2. Decode list */
    if (list_gen != drawn_list_gen || list_first != drawn_first) {
        draw_decode_list();
    } else if (list_selected != drawn_selected) {
        if (drawn_selected >= list_first && drawn_selected < list_first + FTXSCR_VISIBLE_ROWS) {
            draw_decode_row(drawn_selected - list_first);
        }
        if (list_selected >= list_first && list_selected < list_first + FTXSCR_VISIBLE_ROWS) {
            draw_decode_row(list_selected - list_first);
        }
    }

    /* 3. Slot progress */
    if (cur_state.slot_progress != drawn_progress ||
        cur_state.tx_active != drawn_state.tx_active) {
        draw_progress_bar();
    }

    /* 4. TX preview & AUTO status bar */
    txbar_snap_t snap = make_txbar_snap();
    if (memcmp(&snap, &drawn_txbar, sizeof(snap)) != 0) {
        draw_tx_bar(&snap);
        drawn_txbar = snap;
    }

    /* 5. Softkeys */
    uint8_t smask = current_softkey_mask();
    if (smask != drawn_softkey_mask) {
        draw_softkeys(smask);
        drawn_softkey_mask = smask;
    }

    drawn_state = cur_state;
    drawn_list_gen = list_gen;
    drawn_first = list_first;
    drawn_selected = list_selected;
    drawn_progress = cur_state.slot_progress;
}

static bool ftx_on_key(uint8_t key, bool hold)
{
    int sk = -1;
    switch (key) {
    case BUTTON_F1_PRESSED: sk = 0; break;
    case BUTTON_F2_PRESSED: sk = 1; break;
    case BUTTON_F3_PRESSED: sk = 2; break;
    case BUTTON_F4_PRESSED: sk = 3; break;
    case BUTTON_F5_PRESSED: sk = 4; break;
    default: break;
    }
    if (sk >= 0) {
        trigger_softkey(sk, hold);
        return true;
    }
    if (callbacks.on_hw_key) {
        return callbacks.on_hw_key(key, hold);
    }
    return false;
}

static void ftx_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) {
        return;
    }
    if (enc == ENCFREQ) {
        if (vis_count > 0) {
            int nsel = list_selected + delta;
            if (nsel < 0) {
                nsel = 0;
            } else if (nsel >= vis_count) {
                nsel = vis_count - 1;
            }
            list_selected = nsel;
            if (list_selected < list_first) {
                list_first = list_selected;
            }
            if (list_selected >= list_first + FTXSCR_VISIBLE_ROWS) {
                list_first = list_selected - FTXSCR_VISIBLE_ROWS + 1;
            }
        }
        return;
    }
    if (enc == ENC3) {
        int32_t hz = (int32_t)qso.cfg.tx_audio_hz + delta * 10;
        if (hz < 200) {
            hz = 200;
        } else if (hz > 2500) {
            hz = 2500;
        }
        FtxQso_SetTxAudioHz(&qso, (uint16_t)hz);
        if (callbacks.on_tx_freq_changed) {
            callbacks.on_tx_freq_changed(qso.cfg.tx_audio_hz);
        }
        return;
    }
    if (callbacks.on_hw_enc) {
        callbacks.on_hw_enc(enc, delta);
    }
}

const Screen FtxScreen = {
    .name      = "FT8/FT4",
    .enter     = ftx_enter,
    .exit      = ftx_exit,
    .draw_full = ftx_draw_full,
    .update    = ftx_update,
    .on_key    = ftx_on_key,
    .on_enc    = ftx_on_enc
};

/* ---------------------------------------------------------------- public API */

void ScreenFtx_Init(const ftx_qso_cfg_t* qso_cfg, const ftx_qso_hooks_t* hooks)
{
    memset(&cur_state, 0, sizeof(cur_state));
    cur_state.freq_hz = qso_cfg ? qso_cfg->dial_freq_hz : 14074000u;
    cur_state.proto = qso_cfg ? qso_cfg->proto : FTX_FT8;
    cur_state.mode_label = "USB";
    cur_state.s_dbm = -120;

    FtxQso_Init(&qso, qso_cfg, hooks);
    all_count = 0;
    vis_count = 0;
    list_first = 0;
    list_selected = -1;
    list_gen++;
    dirty_all = true;
    Screen_SetTouchHandler(&FtxScreen, ftx_on_touch);
}

FtxScreenState* ScreenFtx_State(void)
{
    return &cur_state;
}

ftx_qso_t* ScreenFtx_Qso(void)
{
    return &qso;
}

void ScreenFtx_SetCallbacks(const FtxScreenCallbacks* cb)
{
    if (cb) {
        callbacks = *cb;
    } else {
        memset(&callbacks, 0, sizeof(callbacks));
    }
}

void ScreenFtx_FeedDecodes(uint32_t slot_utc_s, const ftx_decode_t* decs, int n_decs)
{
    qso.cfg.dial_freq_hz = cur_state.freq_hz;
    qso.cfg.proto = cur_state.proto;
    if (decs && n_decs > 0) {
        if (n_decs > FTXSCR_MAX_DECODES) {
            decs += (n_decs - FTXSCR_MAX_DECODES);
            n_decs = FTXSCR_MAX_DECODES;
        }
        if (all_count + n_decs > FTXSCR_MAX_DECODES) {
            int drop = (all_count + n_decs) - FTXSCR_MAX_DECODES;
            int keep = all_count - drop;
            if (keep > 0) {
                memmove(&all_decs[0], &all_decs[drop], (size_t)keep * sizeof(all_decs[0]));
            }
            all_count = keep > 0 ? keep : 0;
        }

        for (int i = 0; i < n_decs; i++) {
            ftx_row_cache_t* c = &all_decs[all_count++];
            memset(c, 0, sizeof(*c));
            c->raw = decs[i];
            if (c->raw.slot_utc_s == 0u) {
                c->raw.slot_utc_s = slot_utc_s;
            }

            ftx_parsed_msg_t p;
            if (FtxQso_ParseMsg(c->raw.text, qso.cfg.my_call, &p)) {
                c->is_calling = p.is_for_me ? 1u : 0u;
                c->is_cq = (p.kind == FTX_MSG_CQ) ? 1u : 0u;
                if (p.from_call[0]) {
                    (void)Ftx_LookupCountry(p.from_call, c->cty, sizeof(c->cty));
                }
                if (p.grid[0] && qso.cfg.my_grid[0]) {
                    uint32_t km = 0u;
                    if (Ftx_GridDistanceBearing(qso.cfg.my_grid, p.grid, &km, NULL)) {
                        c->dist_km = (km > 65535u) ? 65535u : (uint16_t)km;
                        c->has_dist = 1u;
                    }
                }
            }
        }
    }

    FtxQso_OnSlotDecodes(&qso, slot_utc_s, decs, n_decs);
    refresh_dup_flags();
    rebuild_visible_list(decs != NULL && n_decs > 0);
}

bool ScreenFtx_SelectedCall(char out[16])
{
    ftx_parsed_msg_t p;
    if (list_selected < 0 || list_selected >= vis_count ||
        !FtxQso_ParseMsg(all_decs[vis_idx[list_selected]].raw.text, qso.cfg.my_call, &p) ||
        !p.from_call[0] || p.unknown_hash) {
        return false;
    }
    snprintf(out, 16u, "%s", p.from_call);
    return true;
}

void ScreenFtx_ClearDecodes(void)
{
    all_count = 0;
    vis_count = 0;
    list_first = 0;
    list_selected = -1;
    list_gen++;
}

void ScreenFtx_Invalidate(void)
{
    dirty_all = true;
}
