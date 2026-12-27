/* EA2OY fork - Icom-style 320x240 main screen for UI v2. GPLv3. */
#ifndef GFX_SIM
#include "uhsdr_board.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "screen_main.h"
#include "bandplan_iaru_r1.h"
#include "cb_band.h"   /* EA2OY CB channel display + region selector */
#include "osd.h"
#include "band_sel.h"
#include "ui_v2_radio.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef GFX_SIM
#include "uhsdr_board.h"
#include "../../../hardware/uhsdr_keypad.h"
#include "../encoder/ui_rotary.h"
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

/* Layout Y coordinates (total 320x240) */
#define Y_STATUS     0
#define H_STATUS     18
#define Y_VFO        18
#define H_VFO        60
#define X_METER      218
#define W_METER      100
#define Y_SPEC_TOP   (Y_SPEC - 1)
#define Y_SPEC       (L->y_spec)
#define H_SPEC       (L->h_spec)
#define Y_BANDPLAN   (L->y_bp)
#define H_BANDPLAN   8                /* y=135..143 */
#define Y_WFALL      (L->y_wf)
#define H_WFALL      (L->h_wf)
#define X_VFO        (L->x_vfo)        /* the big digits go from here ... */
#define R_VFO        (L->r_vfo)        /* ... to here */
#define Y_ENC        200
#define H_ENC        20
#define Y_SOFTKEY    WIDGET_SOFTKEY_Y /* 220..240 */

#define Y_STRIP      ((L->relief ? Y_SPEC + H_SPEC : Y_WFALL + H_WFALL) - H_STRIP)
#define H_STRIP      14               /* decoder text strip at the bottom of the waterfall */

#define X_SPEC       MAINSCR_SPEC_X
#define W_SPEC       MAINSCR_SPEC_W   /* 316 */

/* EA2OY G4: native "Orange" of ui_lcd_hy28.h, RGB(0xFF,0xA8,0x20) in RGB565 */
#define LO_CLR_ORANGE 0xFD44u

typedef struct {
    int16_t y_spec, h_spec, y_bp, y_wf, h_wf, x_vfo, r_vfo, r_hdr;     /* r_hdr: right end of the row of labels */
    bool    needle, relief;
    const char* name;
} Layout;
static const Layout k_lay[MAINSCR_PANEL_COUNT] = {
    {  79, MAINSCR_SPEC_H, 135, 143, MAINSCR_WFALL_H,   4, X_METER,   X_METER,   false, false, "CLASICO" },
    { 120, 42,             162, 170, 30,              142, GFX_SCR_W, GFX_SCR_W, true,  false, "AGUJA Y 2 VFO" },
    {  79, 112,            191, 199, 0,                 4, X_METER,   X_METER,   false, true,  "RELIEVE 3D" },
};
static const Layout* L = &k_lay[0];

static MainScreenState     cur_state;
static MainScreenState     drawn_state;
static MainScreenCallbacks callbacks;

static bool       active;
static bool       dirty_all = true;
static uint8_t    drawn_theme = 0xFFu;
static int        drawn_vfo_big_w;
static uint16_t   pill_x0[MAINSCR_MAX_PILLS];
static uint16_t   pill_x1[MAINSCR_MAX_PILLS];
static uint8_t    pill_slot[MAINSCR_MAX_PILLS];   /* state slot of each pill on the screen */
static uint8_t    pill_shown_count;
static int        needle_val = -1;          /* drawn; -1 = the face too */
static int        freq_split_x = X_METER;   /* x of the "last 3 digits" boundary of the big VFO digits */
static int        step_lbl_x   = X_METER;   /* x of the small step label ("1k") right of the big digits */
static int        pwr_x0, pwr_x1;           /* hit zone of the power pill in the VFO header */
static struct { int16_t x0, x1; uint8_t id; } hdr_hit[5];   /* other labels of the VFO header */
static uint8_t    hdr_hits;
static bool       btag_cb;                  /* EA2OY CB: band-tag pill currently shows the CB band */

static WBarMeter  rx_s_meter;
static WBarMeter  tx_po_meter;
static WBarMeter  tx_swr_meter;
static WBarMeter  tx_alc_meter;

/* ---------------------------------------------------------------- helpers */

static uint32_t effective_tx_freq(const MainScreenState* st)
{
    return st->tx_freq_hz ? st->tx_freq_hz : st->freq_hz;
}

static uint32_t effective_center_freq(const MainScreenState* st)
{
    return st->spec_center_hz ? st->spec_center_hz : st->freq_hz;
}

static uint32_t effective_span_hz(const MainScreenState* st)
{
    return st->spec_span_hz ? st->spec_span_hz : 48000u;
}

static bool compute_oob_warning(const MainScreenState* st)
{
    /* EA2OY: restricted segments (beacon/guard/OOB) now WARN ONLY - TX is allowed there
     * (operator responsibility). This drives the banner/indicator, not a TX block. */
    if (st->force_oob_warning) {
        return true;
    }
    return !BandPlan_IsTxAllowed(effective_tx_freq(st));
}

static uint8_t fitted_pills(const MainScreenState* st)
{
    const int max_x = GFX_SCR_W - 3 - WIDGET_VOLT_W - 4 - WIDGET_CLOCK_W - 2; /* matches Widget_StatusBar clock left */
    int x = 3;
    uint8_t n = st->npills > MAINSCR_MAX_PILLS ? MAINSCR_MAX_PILLS : st->npills;
    uint8_t count = 0;
    /* the last one (APPS) has no other place to be touched: with long names another one gives up its place */
    const int last_w = n ? Widget_PillWidth(st->pill_txt[n - 1], &Gfx_Font10) : 0;
    for (uint8_t i = 0; i < n; i++) {
        int pw = Widget_PillWidth(st->pill_txt[i], &Gfx_Font10);
        if (x + pw + (i + 1 < n ? 3 + last_w : 0) > max_x) {
            continue;
        }
        pill_x0[count] = (uint16_t)x;
        pill_x1[count] = (uint16_t)(x + pw);
        pill_slot[count] = i;
        x += pw + 3;
        count++;
    }
    return count;
}

static void init_meters(void)
{
    static const WScaleMark s_marks[] = {
        { 5, "1" }, { 27, "5" }, { 50, "9" }, { 70, "+20" }, { 92, "40" }
    };
    rx_s_meter = (WBarMeter){
        220, 21, 96, 32, 100, 22, 15, 18, s_marks, 5, &Gfx_Font10, -1, -1
    };
    tx_po_meter = (WBarMeter){
        246, 22, 40, 10, 100, 10, 9, 0, NULL, 0, &Gfx_Font10, -1, -1
    };
    tx_swr_meter = (WBarMeter){
        246, 40, 40, 10, 200, 12, 5, 9, NULL, 0, &Gfx_Font10, -1, -1
    };
    tx_alc_meter = (WBarMeter){
        246, 58, 40, 10, 100, 10, 8, 9, NULL, 0, &Gfx_Font10, -1, -1
    };
}

static uint16_t waterfall_color(uint8_t v, int theme_id)
{
    uint8_t r, g, b;
    if (v > 63u) { v = 63u; }
    if (theme_id == GFX_THEME_NIGHT_RED) {
        if (v < 32u) {
            r = (uint8_t)(v * 6u);
            g = 0u;
            b = 0u;
        } else {
            r = (uint8_t)(192u + (v - 32u) * 2u);
            g = (uint8_t)((v - 32u) * 3u);
            b = 0u;
        }
        return GFX_RGB(r, g, b);
    }
    /* Classic blue -> cyan -> yellow -> red/white waterfall */
    if (v < 16u) {
        r = 0u;
        g = 0u;
        b = (uint8_t)(v * 12u);
    } else if (v < 32u) {
        uint8_t k = (uint8_t)(v - 16u);
        r = 0u;
        g = (uint8_t)(k * 14u);
        b = (uint8_t)(192u + k * 4u);
    } else if (v < 48u) {
        uint8_t k = (uint8_t)(v - 32u);
        r = (uint8_t)(k * 16u);
        g = 240u;
        b = (uint8_t)(252u - k * 16u);
    } else {
        uint8_t k = (uint8_t)(v - 48u);
        r = 255u;
        g = (uint8_t)(240u - k * 14u);
        b = (uint8_t)(k > 10u ? (k - 10u) * 40u : 0u);
    }
    return GFX_RGB(r, g, b);
}

/* ---------------------------------------------------------------- zone drawing */

static void draw_status_bar(bool clock_only)
{
    if (clock_only) {
        Widget_StatusBarClock(cur_state.clock_str);
        return;
    }
    WPill pl[MAINSCR_MAX_PILLS];
    pill_shown_count = fitted_pills(&cur_state);
    for (uint8_t i = 0; i < pill_shown_count; i++) {
        pl[i].text  = cur_state.pill_txt[pill_slot[i]];
        pl[i].state = cur_state.pill_state[pill_slot[i]];
    }
    Widget_StatusBar(pl, pill_shown_count, cur_state.clock_str,
                     cur_state.volts_str, cur_state.volts_state);
}

/* one label of the header; the frequency of the other VFO comes first in split (reserve) */
static int hdr_pill(int x, const char* txt, uint8_t state, uint8_t id, int reserve)
{
    const int pw = Widget_PillWidth(txt, &Gfx_Font10);
    if (x + pw + reserve > L->r_hdr - 4 || hdr_hits >= sizeof hdr_hit / sizeof hdr_hit[0]) { return x; }
    (void)Widget_PillState(x, Y_VFO + 2, 14, txt, &Gfx_Font10, state, Gfx_Theme()->bg);
    hdr_hit[hdr_hits].x0 = (int16_t)(x - 1);
    hdr_hit[hdr_hits].x1 = (int16_t)(x + pw + 2);
    hdr_hit[hdr_hits].id = id;
    hdr_hits++;
    return x + pw + 3;
}

/* needle panel: the other VFO, with a box of its own under the big digits. A touch changes to it. */
#define VB_Y 82
#define VB_H 34
static void draw_vfo_b(void)
{
    if (BandSel_IsOpen()) { return; }
    const GfxTheme* t = Gfx_Theme();
    const uint32_t f = cur_state.vfo_b_freq_hz;
    const int x = X_VFO, w = GFX_SCR_W - 2 - x;
    char b[20];
    Gfx_RRectAA(x, VB_Y, w, VB_H, 5, t->panel, t->bg);
    (void)Widget_PillState(x + 6, VB_Y + 10, 14, cur_state.active_vfo ? "A" : "B", &Gfx_Font10, cur_state.split ? WPILL_WARN : WPILL_ON, t->panel);
    if (f) { snprintf(b, sizeof b, "%lu.%03lu.%02lu", (unsigned long)(f / 1000000u), (unsigned long)(f / 1000u % 1000u), (unsigned long)(f / 10u % 100u)); }
    else   { snprintf(b, sizeof b, "---"); }
    Gfx_Text(x + 34, VB_Y + (VB_H - Gfx_Font16.height) / 2, b, &Gfx_Font16, cur_state.split ? t->warn : t->text_dim, t->panel, GFX_ALIGN_LEFT);
    if (cur_state.split) { Gfx_Text(x + w - 6, VB_Y + 11, "TX", &Gfx_Font10, t->tx, t->panel, GFX_ALIGN_RIGHT); }
}

static void draw_vfo_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    const int x_max = L->r_hdr - 4;
    Gfx_Fill(0, Y_VFO, L->r_hdr, 18, t->bg);
    pwr_x0 = pwr_x1 = 0;
    hdr_hits = 0;
    btag_cb = false;

    int x = 4;
    int pw;
    /* in split the TX (VFO-B) frequency is essential: optional pills must leave room for it */
    const int reserve = (cur_state.split && cur_state.vfo_b_freq_hz > 0u && !L->needle) ? 50 : 0;
    const char* vfo_lbl = (cur_state.split || cur_state.vfo_b_freq_hz > 0u)
                          ? (cur_state.active_vfo ? "B" : "A")
                          : (cur_state.active_vfo ? "VFO B" : "VFO A");
    x += Widget_PillState(x, Y_VFO + 2, 14, vfo_lbl,
                          &Gfx_Font10, WPILL_ACCENT, t->bg) + 3;

    char trx[12];
    uint8_t trx_st;
    if (cur_state.tune_active) {
        snprintf(trx, sizeof trx, "TUNE");
        trx_st = WPILL_WARN;
    } else if (cur_state.tx_active) {
        if (cur_state.tx_src[0]) { snprintf(trx, sizeof trx, "TX %s", cur_state.tx_src); }
        else                     { snprintf(trx, sizeof trx, "TX"); }
        trx_st = WPILL_ALERT;
    } else if (cur_state.power_state == 1u) {
        snprintf(trx, sizeof trx, "NO TX");
        trx_st = WPILL_WARN;
    } else {
        snprintf(trx, sizeof trx, "RX");
        trx_st = WPILL_OK;
    }
    x = hdr_pill(x, trx, trx_st, MAINSCR_HDR_TRX, 0);

    /* native TX power level (touch: next level; hold: previous level) */
    if (cur_state.power_str[0]) {
        uint8_t pst = cur_state.power_state == 1u ? WPILL_OFF
                    : cur_state.power_state == 2u ? WPILL_ALERT
                    : cur_state.power_state == 3u ? WPILL_WARN : WPILL_ON;
        pw = Widget_PillWidth(cur_state.power_str, &Gfx_Font10);
        if (x + pw <= x_max) {
            pwr_x0 = x;
            x += Widget_PillState(x, Y_VFO + 2, 14, cur_state.power_str, &Gfx_Font10, pst, t->bg) + 3;
            pwr_x1 = x - 3;
        }
    }

    /* native band name + IARU R1 segment type of the TX frequency */
    uint32_t tf = effective_tx_freq(&cur_state);
    const BandPlanBand* b = BandPlan_FindBand(tf);
    BandPlanMode bm = BandPlan_ModeAt(tf);
    char btag[20];
    const char* bname = cur_state.band_name[0] ? cur_state.band_name : (b ? b->name : "");
    /* EA2OY CB: tuned inside the CB band -> show the VFO's channel + region plan;
     * the pill is then the touch target of the CB region selector. */
    btag_cb = (bm == BP_MODE_CB);
    int cb_ch = btag_cb ? Cb_ChannelAt(cur_state.freq_hz) : -1;
    if (btag_cb && b) { bname = b->name; }   /* "CB", not the generic-band carrier name */
    if (b) {
        if (cb_ch > 0) {
            snprintf(btag, sizeof btag, "%s CH%d %s", bname, cb_ch, Cb_RegionName(Cb_RegionGet()));
        } else {
            snprintf(btag, sizeof btag, "%s %s", bname, BandPlan_ModeName(bm));
        }
        /* keep room for the VFO-B frequency in split mode: then only the band name */
        if ((cur_state.split && !L->needle) || x + Widget_PillWidth(btag, &Gfx_Font10) > x_max) {
            snprintf(btag, sizeof btag, "%s", bname);
        }
    } else {
        snprintf(btag, sizeof btag, "F. BANDA");
    }
    uint8_t bst = (!b || bm == BP_MODE_GUARD) ? WPILL_ALERT
                  : (bm == BP_MODE_BEACON ? WPILL_WARN : WPILL_OFF);
    x = hdr_pill(x, btag, bst, MAINSCR_HDR_BAND, 0);
    if (cur_state.freq_lock)    { x = hdr_pill(x, "LOCK", WPILL_ALERT, MAINSCR_HDR_LOCK, reserve); }
    if (cur_state.split)        { x = hdr_pill(x, "SPL", WPILL_WARN, MAINSCR_HDR_SPLIT, reserve); }
    if (cur_state.mem_label[0]) { x = hdr_pill(x, cur_state.mem_label, WPILL_WARN, MAINSCR_HDR_MEM, reserve); }

    if (!L->needle && cur_state.vfo_b_freq_hz > 0u) {
        uint32_t bf = cur_state.vfo_b_freq_hz;
        char bstr[20];
        snprintf(bstr, sizeof bstr, "%lu.%03lu.%01lu",
                 (unsigned long)(bf / 1000000u),
                 (unsigned long)((bf / 1000u) % 1000u),
                 (unsigned long)((bf / 100u) % 10u));
        int avail = x_max - x;
        if (avail >= 48) {
            Gfx_TextFixedField(x, Y_VFO + 3, avail, bstr, &Gfx_Font10,
                               cur_state.split ? t->warn : t->text_dim, t->bg, GFX_ALIGN_RIGHT);
        }
    }
}

/* Native step sizes: 1,10,100,500 Hz, 1,5,9,10,100 kHz, 1,10 MHz -> index of the 10^n digit it edits */
static int step_pow10(uint32_t step)
{
    int p = 0;
    while (step >= 10u) { step /= 10u; p++; }
    return p;
}

static void step_label(uint32_t step, char* out, size_t cap)
{
    if (step >= 1000000u)      { snprintf(out, cap, "%luM", (unsigned long)(step / 1000000u)); }
    else if (step >= 1000u)    { snprintf(out, cap, "%luk", (unsigned long)(step / 1000u)); }
    else                       { snprintf(out, cap, "%lu", (unsigned long)step); }
}

/* Underline of the digit the tuning knob changes (native UiDriver_DisplayFreqStepSize marker). */
static void draw_step_underline(const char* big, int big_x, const char* small, int small_x,
                                uint32_t step, uint16_t col)
{
    int p = step_pow10(step);
    int ux = -1, uw = 0;
    if (p >= 2) {
        int k = p - 2;                       /* 0 = 100 Hz digit = last char of big */
        int c = (int)strlen(big) - 1;
        while (c >= 0 && (k > 0 || big[c] == '.')) {
            if (big[c] != '.') { k--; }
            c--;
        }
        if (c >= 0 && big[c] != '.') {
            char pre[16];
            memcpy(pre, big, (size_t)c);
            pre[c] = '\0';
            char one[2] = { big[c], '\0' };
            ux = big_x + Gfx_TextWidth(pre, &Gfx_FontVfo32);
            uw = Gfx_TextWidth(one, &Gfx_FontVfo32);
        }
    } else {
        int c = (p == 1) ? 0 : 1;            /* small digits: "10 Hz" "1 Hz" */
        char pre[3];
        memcpy(pre, small, (size_t)c);
        pre[c] = '\0';
        char one[2] = { small[c], '\0' };
        ux = small_x + Gfx_TextWidth(pre, &Gfx_Font16);
        uw = Gfx_TextWidth(one, &Gfx_Font16);
    }
    if (ux >= 0 && uw > 0 && ux + uw <= R_VFO) {
        Gfx_Fill(ux, Y_VFO + 20 + Gfx_FontVfo32.height, uw, 2, col);   /* y = 76..77, below the glyph field */
    }
}

static void draw_vfo_freq(bool force_clear)
{
    const GfxTheme* t = Gfx_Theme();
    uint32_t f = cur_state.freq_hz;
    uint32_t mhz = f / 1000000u;
    uint32_t khz = (f / 1000u) % 1000u;
    uint32_t h100 = (f / 100u) % 10u;
    uint32_t sub = f % 100u;

    char big[16];
    char small[8];
    snprintf(big, sizeof big, "%lu.%03lu.%01lu",
             (unsigned long)mhz, (unsigned long)khz, (unsigned long)h100);
    snprintf(small, sizeof small, "%02lu", (unsigned long)sub);

    int big_w = Gfx_TextWidth(big, &Gfx_FontVfo32);
    if (force_clear || big_w != drawn_vfo_big_w) {
        Gfx_Fill(L->needle ? X_VFO - 2 : 0, Y_VFO + 18, R_VFO - (L->needle ? X_VFO - 2 : 0), H_VFO - 18, t->bg);
        drawn_vfo_big_w = big_w;
    }

    /* frozen (frequency lock) digits are dimmed; TX colour wins */
    uint16_t fcol = cur_state.tx_active ? t->tx : (cur_state.freq_lock ? t->text_dim : t->text);
#ifndef GFX_SIM
    /* EA2OY G4: native LO status colours (UiDriver_UpdateFrequency): OK = normal,
     * tune limited = amber, tune impossible = orange, LO/I2C error = red. */
    if (!cur_state.tx_active) {
        switch ((Oscillator_ResultCodes_t)UiV2Radio_LoStatus()) {
        case OSC_TUNE_IMPOSSIBLE: fcol = LO_CLR_ORANGE; break;
        case OSC_TUNE_LIMITED:    fcol = t->warn;       break;
        case OSC_OK:
        case OSC_LARGE_STEP:      fcol = cur_state.freq_lock ? t->text_dim : t->text; break;
        default:                  fcol = t->alert;      break;   /* OSC_COMM_ERROR / OSC_ERROR_VERIFY */
        }
    }
#endif
    Gfx_TextFixedField(X_VFO, Y_VFO + 20, big_w, big, &Gfx_FontVfo32, fcol, t->bg, GFX_ALIGN_LEFT);

    int sub_x = X_VFO + big_w + 2;
    step_lbl_x = sub_x;
    int sub_y = (Y_VFO + 20) + Gfx_FontVfo32.baseline - Gfx_Font16.baseline;
    int sub_w = R_VFO - 4 - sub_x;
    if (sub_w > 0) {
        Gfx_TextFixedField(sub_x, sub_y, sub_w, small, &Gfx_Font16, t->text_dim, t->bg, GFX_ALIGN_LEFT);
    }
    /* touch boundary: everything right of the second dot = "last 3 digits" */
    {
        char pre[16];
        size_t n = strlen(big);
        memcpy(pre, big, n - 1);
        pre[n - 1] = '\0';
        freq_split_x = X_VFO + Gfx_TextWidth(pre, &Gfx_FontVfo32);
    }

    /* tuning step: underline under the edited digit + compact step label and DYN tag */
    if (cur_state.tuning_step_hz) {
        draw_step_underline(big, X_VFO, small, sub_x, cur_state.tuning_step_hz,
                            cur_state.step_temp ? t->warn : t->accent);
        if (sub_w >= 20) {
            char sl[10];
            step_label(cur_state.tuning_step_hz, sl, sizeof sl);
            int lw = Gfx_TextWidth(sl, &Gfx_Font10);
            Gfx_TextFixedField(sub_x, Y_VFO + 20, lw, sl, &Gfx_Font10,
                               cur_state.step_temp ? t->warn : t->text_dim, t->bg, GFX_ALIGN_LEFT);
            const char* tag = cur_state.freq_lock ? "LOCK" : (cur_state.dyn_tune ? "DYN" : "");
            if (tag[0] && lw + 4 + Gfx_TextWidth(tag, &Gfx_Font10) <= sub_w) {
                Gfx_TextFixedField(sub_x + lw + 4, Y_VFO + 20, sub_w - lw - 4, tag, &Gfx_Font10,
                                   cur_state.freq_lock ? t->alert : t->accent, t->bg, GFX_ALIGN_LEFT);
            }
        }
    }
}

/* ---- needle panel: a round meter. The needle only crosses an empty part of the face, so it is moved by drawing
 * again the few points of each row it leaves and takes: no copy of the picture, and it does not blink. ---- */
#define ND_X   2
#define ND_Y   37
#define ND_W   134
#define ND_H   80
#define ND_CX  (ND_X + ND_W / 2)
#define ND_CY  147                 /* below the box */
#define ND_R   88                  /* the scale */
#define ND_Y0  62                  /* rows of the needle */
#define ND_Y1  98
#define ND_RAD(v) (((float)(v) - 50.0f) * 0.0143f)      /* 0..100 -> +-41 degrees */

static int needle_x(int v, int y)  /* centre of the needle in that row, or -1 */
{
    const float a = ND_RAD(v);
    if (v < 0 || (float)(ND_CY - y) > (float)(ND_R - 5) * cosf(a)) { return -1; }
    return ND_CX + (int)floorf((float)(ND_CY - y) * tanf(a) + 0.5f);
}

static void needle_move(int v)
{
    const GfxTheme* t = Gfx_Theme();
    if (v == needle_val) { return; }
    for (int y = ND_Y0; y <= ND_Y1; y++) {
        uint16_t px[ND_W];
        const int a = needle_x(needle_val, y), b = needle_x(v, y);
        if (a == b) { continue; }
        int x0 = (a < 0 ? b : b < 0 ? a : a < b ? a : b) - 1, x1 = (a > b ? a : b) + 1;
        if (x0 < ND_X + 1)         { x0 = ND_X + 1; }
        if (x1 > ND_X + ND_W - 2)  { x1 = ND_X + ND_W - 2; }
        for (int x = x0; x <= x1; x++) { px[x - x0] = b >= 0 && x >= b - 1 && x <= b + 1 ? (x == b ? t->alert : Gfx_Blend16(t->alert, t->panel, 8)) : t->panel; }
        Gfx_Blit(x0, y, x1 - x0 + 1, 1, px);
    }
    needle_val = v;
}

static void needle_face(void)
{
    static const WScaleMark s_marks[] = { { 5, "1" }, { 16, "3" }, { 27, "5" }, { 38, "7" }, { 50, "9" }, { 70, "+20" }, { 90, "+40" } };
    static const WScaleMark p_marks[] = { { 0, "" }, { 25, "25" }, { 50, "50%" }, { 75, "75" }, { 100, "" } };
    const GfxTheme* t = Gfx_Theme();
    const bool tx = cur_state.tx_active;
    const WScaleMark* m = tx ? p_marks : s_marks;
    const int nm = tx ? 5 : 7, red = tx ? (cur_state.meter_mode == MAINSCR_METER_PO_SWR ? 101 : 75) : 50;
    Gfx_RRectAA(ND_X, ND_Y, ND_W, ND_H, 6, t->panel, t->bg);
    for (int v = 0; v <= 100; v++) {                        /* the arc */
        const float a = ND_RAD(v);
        Gfx_Fill(ND_CX + (int)floorf((float)ND_R * sinf(a) + 0.5f), ND_CY - (int)floorf((float)ND_R * cosf(a) + 0.5f), 2, 2, v > red ? t->alert : t->text);
    }
    for (int i = 0; i < nm; i++) {
        const float a = ND_RAD(m[i].pos), sa = sinf(a), ca = cosf(a);
        const uint16_t c = m[i].pos > red ? t->alert : t->text;
        for (int r = ND_R; r < ND_R + 5; r++) { Gfx_Fill(ND_CX + (int)floorf((float)r * sa + 0.5f), ND_CY - (int)floorf((float)r * ca + 0.5f), 1, 1, c); }
        Gfx_Text(ND_CX + (int)((float)(ND_R + 12) * sa), ND_CY - (int)((float)(ND_R + 12) * ca) - Gfx_Font10.height / 2, m[i].label, &Gfx_Font10, c, t->panel, GFX_ALIGN_CENTER);
    }
    needle_val = -1;
}

static void draw_needle_meter(bool full_reset)
{
    const GfxTheme* t = Gfx_Theme();
    char a[16];
    if (BandSel_IsOpen()) { return; }
    if (full_reset) { needle_face(); }
    if (!cur_state.tx_active) {
        needle_move(cur_state.s_val > 100u ? 100 : cur_state.s_val);
        if (full_reset || strcmp(cur_state.s_text, drawn_state.s_text) != 0) {
            Gfx_TextFixedField(ND_X + 8, ND_Y1 + 3, 64, cur_state.s_text, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
        }
        if (full_reset || strcmp(cur_state.temp_str, drawn_state.temp_str) != 0 || cur_state.tcxo_on != drawn_state.tcxo_on) {
            Gfx_TextFixedField(ND_X + 76, ND_Y1 + 4, ND_W - 84, cur_state.temp_str, &Gfx_Font10, cur_state.tcxo_on ? t->ok : t->warn, t->panel, GFX_ALIGN_RIGHT);
        }
        return;
    }
    const uint32_t max_mw = cur_state.po_max_mw ? cur_state.po_max_mw : 10000u, mw = cur_state.po_mw;
    const int v = cur_state.meter_mode == MAINSCR_METER_AUDIO ? (int)cur_state.audio_pct
                : cur_state.meter_mode == MAINSCR_METER_ALC ? (int)cur_state.alc_pct : (int)((mw * 100u + max_mw / 2u) / max_mw);
    needle_move(v > 100 ? 100 : v);
    if (cur_state.meter_mode == MAINSCR_METER_AUDIO)    { snprintf(a, sizeof a, "AUD %d%%", v); }
    else if (cur_state.meter_mode == MAINSCR_METER_ALC) { snprintf(a, sizeof a, "ALC %d%%", v); }
    else { snprintf(a, sizeof a, "Po %u.%uW", (unsigned)(mw / 1000u), (unsigned)(mw % 1000u / 100u)); }
    Gfx_TextFixedField(ND_X + 6, ND_Y1 + 4, 58, a, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
    const uint16_t s = cur_state.swr_x100;
    if (s < 100u) { snprintf(a, sizeof a, "ROE --"); }
    else          { snprintf(a, sizeof a, "ROE %u.%u", (unsigned)(s / 100u), (unsigned)(s % 100u / 10u)); }
    Gfx_TextFixedField(ND_X + 66, ND_Y1 + 4, ND_W - 72, a, &Gfx_Font10, s < 100u ? t->text_dim : s >= 250u ? t->alert : s >= 200u ? t->warn : t->ok, t->panel, GFX_ALIGN_RIGHT);
}

static void draw_meter(bool full_reset)
{
    if (L->needle) { draw_needle_meter(full_reset); return; }
    const GfxTheme* t = Gfx_Theme();
    if (full_reset) {
        Gfx_Fill(X_METER, Y_VFO, GFX_SCR_W - X_METER, H_VFO, t->bg);
        rx_s_meter.drawn_val = -1;
        tx_po_meter.drawn_val = -1;
        tx_swr_meter.drawn_val = -1;
        tx_alc_meter.drawn_val = -1;
    }

    if (!cur_state.tx_active) {
        int sv = cur_state.s_val > 100u ? 100 : (int)cur_state.s_val;
        int sp = cur_state.s_peak > 100u ? 100 : (int)cur_state.s_peak;
        Widget_BarMeter(&rx_s_meter, sv, sp);
        if (full_reset || strcmp(cur_state.s_text, drawn_state.s_text) != 0) {
            Gfx_TextFixedField(220, 57, 46, cur_state.s_text, &Gfx_Font12,
                               t->text, t->bg, GFX_ALIGN_LEFT);
        }
        /* LO temperature + TCXO state (native UiDriver_DisplayTemperature), right of the S text */
        if (full_reset || strcmp(cur_state.temp_str, drawn_state.temp_str) != 0 ||
            cur_state.tcxo_on != drawn_state.tcxo_on) {
            Gfx_TextFixedField(268, 59, 48, cur_state.temp_str, &Gfx_Font10,
                               cur_state.tcxo_on ? t->ok : t->warn, t->bg, GFX_ALIGN_RIGHT);
        }
        return;
    }

    /* TX multifunction meter: Po + SWR + ALC */
    uint16_t max_mw = cur_state.po_max_mw ? cur_state.po_max_mw : 10000u;
    int po_pct = (int)(((uint32_t)cur_state.po_mw * 100u + max_mw / 2u) / max_mw);
    if (po_pct > 100) { po_pct = 100; }

    int swr_val = (int)cur_state.swr_x100 - 100;
    if (swr_val < 0) { swr_val = 0; }
    if (swr_val > 200) { swr_val = 200; }

    const bool audio = (cur_state.meter_mode == MAINSCR_METER_AUDIO);
    int alc = (audio ? cur_state.audio_pct : cur_state.alc_pct) > 100u
              ? 100 : (int)(audio ? cur_state.audio_pct : cur_state.alc_pct);

    /* the lower meter selected by native ts.tx_meter_mode is highlighted (SWR row, or ALC/AUD row) */
    if (full_reset) {
        Gfx_Text(220, 21, "Po",  &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
        Gfx_Text(220, 39, "SWR", &Gfx_Font10,
                 cur_state.meter_mode == MAINSCR_METER_PO_SWR ? t->accent : t->text_dim, t->bg, GFX_ALIGN_LEFT);
        Gfx_Text(220, 57, audio ? "AUD" : "ALC", &Gfx_Font10,
                 cur_state.meter_mode == MAINSCR_METER_PO_SWR ? t->text_dim : t->accent, t->bg, GFX_ALIGN_LEFT);
    }

    Widget_BarMeter(&tx_po_meter, po_pct, po_pct);
    Widget_BarMeter(&tx_swr_meter, swr_val, swr_val);
    Widget_BarMeter(&tx_alc_meter, alc, alc);

    char buf[12];
    if (full_reset || cur_state.po_mw != drawn_state.po_mw) {
        uint16_t mw = cur_state.po_mw;
        snprintf(buf, sizeof buf, "%u.%uW", (unsigned)(mw / 1000u), (unsigned)((mw % 1000u) / 100u));
        Gfx_TextFixedField(287, 21, 31, buf, &Gfx_Font10, t->text, t->bg, GFX_ALIGN_RIGHT);
    }
    if (full_reset || cur_state.swr_x100 != drawn_state.swr_x100) {
        uint16_t s = cur_state.swr_x100;
        uint16_t col = s < 100u ? t->text_dim : s >= 250u ? t->alert : (s >= 200u ? t->warn : t->ok);
        if (s < 100u) { snprintf(buf, sizeof buf, "--"); }       /* not enough power to measure it */
        else { snprintf(buf, sizeof buf, "%u.%u", (unsigned)(s / 100u), (unsigned)((s % 100u) / 10u)); }
        Gfx_TextFixedField(287, 39, 31, buf, &Gfx_Font10, col, t->bg, GFX_ALIGN_RIGHT);
    }
    if (full_reset || cur_state.alc_pct != drawn_state.alc_pct || cur_state.audio_pct != drawn_state.audio_pct) {
        uint16_t col = alc >= 85 ? t->alert : (alc >= 70 ? t->warn : t->text);
        snprintf(buf, sizeof buf, "%u%%", (unsigned)alc);
        Gfx_TextFixedField(287, 57, 31, buf, &Gfx_Font10, col, t->bg, GFX_ALIGN_RIGHT);
    }
}

/* screen column -> data index inside the shown crop window (whole width when no crop) */
static int crop_index(int col, uint16_t len)
{
    uint32_t lo = cur_state.spec_crop_n ? cur_state.spec_crop_lo : 0u;
    uint32_t n  = cur_state.spec_crop_n ? cur_state.spec_crop_n  : 1024u;
    uint32_t q  = lo + ((uint32_t)col * n) / (uint32_t)W_SPEC;     /* 1/1024 */
    return (int)((q * (uint32_t)len) / 1024u);
}

static int freq_to_spec_col(uint32_t target_hz, uint32_t center_hz, uint32_t span_hz)
{
    int64_t half = (int64_t)(span_hz / 2u);
    int64_t diff = (int64_t)target_hz - (int64_t)center_hz;
    if (diff < -half || diff > half) {
        return -1;
    }
    return (int)(((diff + half) * (int64_t)W_SPEC) / (int64_t)span_hz);
}

/* RX marker column and receive passband columns (-1 = not visible). Shared by scope and waterfall. */
static void spec_passband_cols(int* rx_col, int* pb_lo, int* pb_hi)
{
    uint32_t center = effective_center_freq(&cur_state);
    uint32_t span   = effective_span_hz(&cur_state);
    *rx_col = freq_to_spec_col(cur_state.freq_hz, center, span);
    *pb_lo = -1;
    *pb_hi = -1;
    if (cur_state.rx_filter_lo_hz != 0 || cur_state.rx_filter_hi_hz != 0) {
        int32_t f_lo = (int32_t)cur_state.freq_hz + cur_state.rx_filter_lo_hz;
        int32_t f_hi = (int32_t)cur_state.freq_hz + cur_state.rx_filter_hi_hz;
        if (f_lo > f_hi) { int32_t tmp = f_lo; f_lo = f_hi; f_hi = tmp; }
        int64_t half = (int64_t)(span / 2u);
        int64_t lo = (int64_t)f_lo - (int64_t)center, hi = (int64_t)f_hi - (int64_t)center;
        if (hi < -half || lo > half) {
            return;                       /* passband entirely outside the view */
        }
        if (lo < -half) { lo = -half; }
        if (hi >  half) { hi =  half; }
        *pb_lo = (int)(((lo + half) * (int64_t)W_SPEC) / (int64_t)span);
        *pb_hi = (int)(((hi + half) * (int64_t)W_SPEC) / (int64_t)span);
        if (*pb_hi >= W_SPEC) { *pb_hi = W_SPEC - 1; }
        if (*pb_hi < *pb_lo) { *pb_hi = *pb_lo; }
    }
}

/* FENIX: the span label and the TX warning banner sit on top of the scope. Repainting the scope
 * columns under them and then redrawing them every frame made them flicker on the HY28, so their
 * rectangles are now left out of the column blits and they are only redrawn when they change. */
static bool        s_ovl_valid;          /* false after a full-screen repaint */
static char        s_ovl_label[12];
static const char* s_ovl_banner;
#define OVL_LBL_X   (X_SPEC + 2)
#define OVL_LBL_W   32
#define OVL_BAN_X   36
#define OVL_BAN_W   248
#define OVL_BAN_H   22

static uint16_t waterfall_shift(uint16_t src_row, int* shift);

/* ---- relief panel: the lines of the waterfall as a landscape, the newest one in front. Seen from the front, the line
 * that shows at a height is the nearest one that reaches it, and going up a column that line only gets farther: so the
 * rows are made one by one from the bottom, with one number per column and no copy of the picture. ---- */
#define RL_N     44                /* lines shown */
#define RL_DEPTH 50                /* rows between the first and the last */
typedef struct {
    const uint8_t* src[RL_N];
    int16_t  shift[RL_N];
    uint16_t line_c[64], fill_c[64];
    uint8_t  k[W_SPEC], top[W_SPEC];   /* per column: the line that shows now and its height */
    int      n, h, amp;                /* lines, rows and height of the strongest signal */
    uint16_t ww;
} Relief;

static int relief_top(const Relief* r, int c, int k)
{
    const int cc = W_SPEC / 2 + (c - W_SPEC / 2) * (256 + k * 2) / 256;     /* the farther, the narrower */
    if (cc < 0 || cc >= W_SPEC) { return 0; }
    const int bi = crop_index(cc, r->ww) + r->shift[k];
    const int v = (bi >= 0 && bi < (int)r->ww) ? (r->src[k][bi] > 63u ? 63 : r->src[k][bi]) : 0;
    return 1 + k * RL_DEPTH / RL_N + v * r->amp / 63;
}

static void relief_start(Relief* r, int h)
{
    const GfxTheme* t = Gfx_Theme();
    const int th = Gfx_GetTheme();
    r->h = h;
    r->amp = h - RL_DEPTH - 4;
    r->ww = cur_state.wfall_w ? cur_state.wfall_w : W_SPEC;
    r->n = !cur_state.waterfall_ring ? 0 : cur_state.wfall_rows < RL_N ? cur_state.wfall_rows : RL_N;
    for (int k = 0; k < r->n; k++) {
        int sh = 0;
        const uint16_t row = (uint16_t)((cur_state.wfall_head + cur_state.wfall_rows - (uint16_t)k) % cur_state.wfall_rows);
        const uint16_t stride = waterfall_shift(row, &sh);
        r->src[k] = cur_state.waterfall_ring + (uint32_t)row * stride;
        r->shift[k] = (int16_t)(sh < -2000 ? -2000 : sh > 2000 ? 2000 : sh);
    }
    for (int i = 0; i < 64; i++) {
        const uint16_t c = waterfall_color((uint8_t)(i < 14 ? 14 : i), th);
        r->line_c[i] = Gfx_Blend16(t->text, c, 4);
        r->fill_c[i] = Gfx_Blend16(c, t->bg, 9);
    }
    for (int c = 0; c < W_SPEC; c++) { r->k[c] = 0u; r->top[c] = (uint8_t)(r->n ? relief_top(r, c, 0) : 0); }
}

static void relief_row(Relief* r, int up, uint16_t* px)                  /* up: rows from the bottom */
{
    const GfxTheme* t = Gfx_Theme();
    for (int c = 0; c < W_SPEC; c++) {
        while (r->k[c] < r->n && r->top[c] < up) {
            r->k[c]++;
            if (r->k[c] < r->n) { r->top[c] = (uint8_t)relief_top(r, c, r->k[c]); }
        }
        if (r->k[c] >= r->n) { px[c] = t->bg; continue; }
        int lv = (up - r->k[c] * RL_DEPTH / RL_N) * 63 / r->amp;
        lv = lv < 0 ? 0 : lv > 63 ? 63 : lv;
        px[c] = up == r->top[c] ? r->line_c[lv] : r->fill_c[lv];
    }
}

static void draw_spectrum(void)
{
    const GfxTheme* t = Gfx_Theme();
    uint32_t center = effective_center_freq(&cur_state);
    uint32_t span   = effective_span_hz(&cur_state);
    uint16_t slen   = cur_state.spec_len ? cur_state.spec_len : W_SPEC;

    int rx_col, pb_lo, pb_hi;
    spec_passband_cols(&rx_col, &pb_lo, &pb_hi);
    int tx_col = cur_state.split ? freq_to_spec_col(effective_tx_freq(&cur_state), center, span) : -1;

    /* FENIX: clearly visible receive passband (native "filter band" highlight) with edge lines */
    uint16_t pb_bg   = Gfx_Blend16(t->accent, t->panel_alt, 6);
    uint16_t pb_edge = Gfx_Blend16(t->accent, t->panel_alt, 11);
    uint16_t fill_norm = Gfx_Blend16(t->accent, t->panel_alt, 6);
    uint16_t fill_pb   = Gfx_Blend16(t->accent, pb_bg, 7);
    const bool osd_on  = Osd_Visible();
    const int  osd_c0  = POP_X - X_SPEC, osd_c1 = POP_X + POP_W - X_SPEC;   /* covered columns */
    const int  osd_rows = POP_Y + POP_H - Y_SPEC;                            /* covered rows from the top */
    static bool osd_prev;
    if (osd_prev && !osd_on) {
        s_ovl_valid = false;   /* popup gone: redraw the overlays it may have covered */
    }
    osd_prev = osd_on;

    Gfx_HLine(0, Y_SPEC_TOP, GFX_SCR_W, t->panel);
    Gfx_Fill(0, Y_SPEC, X_SPEC, H_SPEC, t->bg);
    Gfx_Fill(X_SPEC + W_SPEC, Y_SPEC, GFX_SCR_W - (X_SPEC + W_SPEC), H_SPEC, t->bg);

    /* overlays: span label (always) and TX warning banner (when needed, not under the popup) */
    char sbuf[12];
    snprintf(sbuf, sizeof sbuf, "%luk", (unsigned long)(span / 1000u));
    const char* banner = NULL;
    if (compute_oob_warning(&cur_state) && !osd_on) {
        uint32_t tf = effective_tx_freq(&cur_state);
        BandPlanMode bm = BandPlan_ModeAt(tf);
        /* EA2OY: warn-but-allow - TX in restricted segments is permitted, the banner only
         * tells the operator the segment is restricted (was: "TX INHIBITED" / "DO NOT TX"). */
        banner = "! FUERA DE BANDA !";
        if (!cur_state.force_oob_warning) {
            if (bm == BP_MODE_BEACON) {
                banner = "! TRAMO DE BALIZAS !";
            } else if (bm == BP_MODE_GUARD) {
                banner = "! CANAL DE GUARDA !";
            } else if (cur_state.tx_active) {
                banner = "! TX FUERA DE BANDA !";
            }
        }
    }
    const int lbl_c0 = OVL_LBL_X - X_SPEC, lbl_c1 = lbl_c0 + OVL_LBL_W;
    const int lbl_r0 = 1, lbl_r1 = 2 + Gfx_Font10.height;
    const int ban_c0 = OVL_BAN_X - X_SPEC, ban_c1 = ban_c0 + OVL_BAN_W;
    const int ban_r0 = L->relief ? 16 : (H_SPEC - OVL_BAN_H) / 2 - 1, ban_r1 = ban_r0 + OVL_BAN_H;

    /* FENIX: while tuning, move the last trace by the tuning change until the next FFT frame */
    int trace_shift = 0;
    if (cur_state.spec_fft_center_hz != 0u && cur_state.spec_data_center_hz != 0u && cur_state.spec_data_hzpp > 0.0f) {
        float d = ((float)(int32_t)(cur_state.spec_data_center_hz - cur_state.spec_fft_center_hz)) / cur_state.spec_data_hzpp;
        trace_shift = (int)(d >= 0.0f ? d + 0.5f : d - 0.5f);
        trace_shift = (trace_shift * (int)slen) / 256;   /* data pixels -> trace bins */
    }

    /* by rows: 56 LCD windows a frame, not 316 */
    uint8_t top[W_SPEC];
    Relief rel;
    const int rows = L->relief && cur_state.decoder_active ? H_SPEC - H_STRIP : H_SPEC;
    if (L->relief) { relief_start(&rel, rows); }
    for (int col = 0; col < W_SPEC && !L->relief; col++) {
        int sig_h = 0;
        if (cur_state.spectrum_bins) {
            int bi = crop_index(col, slen) + trace_shift;
            if (bi >= 0 && bi < (int)slen) {
                sig_h = ((int)cur_state.spectrum_bins[bi] * (H_SPEC - 3)) / 255;
            }
        }
        top[col] = (uint8_t)((H_SPEC - 1) - sig_h);
    }
    for (int i = 0; i < rows; i++) {
        uint16_t rbuf[W_SPEC];
        const int row = L->relief ? rows - 1 - i : i;
        const bool hgrid = (row > 0 && row % (H_SPEC / 4) == 0 && row < H_SPEC - 4);
        if (L->relief) {
            relief_row(&rel, i, rbuf);
            const bool front = i < 6;                       /* the marks: over the front edge and on the sky */
            for (int m = 0; m < 4; m++) {
                const int c = m == 0 ? pb_lo : m == 1 ? pb_hi : m == 2 ? tx_col : rx_col;
                if (c < 0 || c >= W_SPEC || !(front || rel.k[c] >= rel.n)) { continue; }
                if (m >= 2 || (row & 1) == 0) { rbuf[c] = m == 3 ? t->warn : m == 2 ? t->tx : pb_edge; }
            }
        }
        for (int col = 0; col < W_SPEC && !L->relief; col++) {
            const int  top_row = top[col];
            const bool in_pb = (pb_lo >= 0 && col >= pb_lo && col <= pb_hi);
            const uint16_t fill_c = in_pb ? fill_pb : fill_norm;
            uint16_t px = in_pb ? pb_bg : t->panel_alt;
            if (hgrid || (col > 0 && (col % 39) == 0)) {
                px = t->panel;
            }
            if (cur_state.spectrum_bins) {
                if (row > top_row) {
                    px = fill_c;
                } else if (row == top_row || (top_row < H_SPEC - 2 && row == top_row + 1)) {
                    px = t->accent;
                }
            }
            if (col == rx_col) {
                px = t->warn;
            } else if (in_pb && (col == pb_lo || col == pb_hi) && row <= top_row) {
                px = pb_edge;
            } else if (col == tx_col) {
                px = t->tx;
            }
            rbuf[col] = px;
        }
        /* columns to leave alone in this row: label, then popup or banner (left to right) */
        int c0 = 0;
        if (row >= lbl_r0 && row < lbl_r1) {
            Gfx_Blit(X_SPEC, Y_SPEC + row, lbl_c0, 1, rbuf);
            c0 = lbl_c1;
        }
        int s0 = 0, s1 = 0;
        if (osd_on && row < osd_rows)                    { s0 = osd_c0; s1 = osd_c1; }
        else if (banner && row >= ban_r0 && row < ban_r1) { s0 = ban_c0; s1 = ban_c1; }
        if (s1 > s0) {
            if (s0 > c0) { Gfx_Blit(X_SPEC + c0, Y_SPEC + row, s0 - c0, 1, rbuf + c0); }
            c0 = s1;
        }
        Gfx_Blit(X_SPEC + c0, Y_SPEC + row, W_SPEC - c0, 1, rbuf + c0);
    }

    /* label: drawn only when its text changes (or after a full repaint) */
    if (!s_ovl_valid || strcmp(sbuf, s_ovl_label) != 0) {
        const uint16_t lbg = L->relief ? t->bg : t->panel_alt;
        Gfx_Fill(OVL_LBL_X, Y_SPEC + lbl_r0, OVL_LBL_W, lbl_r1 - lbl_r0, lbg);
        Gfx_Text(X_SPEC + 4, Y_SPEC + 2, sbuf, &Gfx_Font10, t->text_dim, lbg, GFX_ALIGN_LEFT);
        snprintf(s_ovl_label, sizeof s_ovl_label, "%s", sbuf);
    }
    /* Out-of-band / beacon / guard TX warning banner: drawn only when it appears or changes */
    if (banner && (!s_ovl_valid || banner != s_ovl_banner)) {
        const int bx = OVL_BAN_X, by = Y_SPEC + ban_r0, bw = OVL_BAN_W, bh = OVL_BAN_H;
        Gfx_RRectAA(bx, by, bw, bh, 4, t->alert, L->relief ? t->bg : t->panel_alt);
        Gfx_Text(bx + bw / 2, by + (bh - Gfx_Font12.height) / 2, banner,
                 &Gfx_Font12, t->pill_text, t->alert, GFX_ALIGN_CENTER);
    }
    s_ovl_banner = banner;
    s_ovl_valid  = true;
}

static void draw_bandplan_bar(void)
{
    const GfxTheme* t = Gfx_Theme();
    uint32_t center = effective_center_freq(&cur_state);
    uint32_t span   = effective_span_hz(&cur_state);
    uint64_t lo_hz  = (center > span / 2u) ? (uint64_t)(center - span / 2u) : 0ULL;
    int rx_col = freq_to_spec_col(cur_state.freq_hz, center, span);

    Gfx_Fill(0, Y_BANDPLAN, GFX_SCR_W, 1, t->bg);
    Gfx_Fill(0, Y_BANDPLAN + 1, X_SPEC, 5, t->bg);
    Gfx_Fill(X_SPEC + W_SPEC, Y_BANDPLAN + 1, GFX_SCR_W - (X_SPEC + W_SPEC), 5, t->bg);

    uint16_t edge_row[W_SPEC];
    uint16_t mid_row[W_SPEC];

    int seg_idx = 0;
    const int nseg = BandPlan_SegmentCount();
    BandPlanMode prev_mode = BP_MODE_OUT_OF_BAND;

    for (int col = 0; col < W_SPEC; col++) {
        uint32_t f_col = (uint32_t)(lo_hz + ((uint64_t)col * (uint64_t)span) / (uint64_t)W_SPEC);
        while (seg_idx < nseg) {
            const BandPlanSegment* s = BandPlan_GetSegment(seg_idx);
            if (f_col < s->max_hz || (f_col == s->max_hz && BandPlan_FindBand(f_col) &&
                BandPlan_FindBand(f_col)->max_hz == s->max_hz)) {
                break;
            }
            seg_idx++;
        }
        BandPlanMode m = BP_MODE_OUT_OF_BAND;
        if (seg_idx < nseg) {
            const BandPlanSegment* s = BandPlan_GetSegment(seg_idx);
            if (f_col >= s->min_hz &&
                (f_col < s->max_hz || (f_col == s->max_hz && BandPlan_FindBand(f_col) != NULL))) {
                m = (BandPlanMode)s->mode;
            }
        }

        uint16_t ec, mc;
        switch (m) {
        case BP_MODE_CW:     ec = mc = t->accent; break;
        case BP_MODE_DIGI:   ec = mc = t->warn;   break;
        case BP_MODE_PHONE:
        case BP_MODE_CB:     ec = mc = t->ok;     break;   /* CB: TX allowed (citizen band) */
        case BP_MODE_BEACON:
        case BP_MODE_GUARD:  ec = mc = t->alert;  break;
        default:             ec = t->alert; mc = t->panel_alt; break;
        }
        if (col > 0 && m != prev_mode) {
            ec = mc = t->bg;
        }
        if (col == rx_col) {
            ec = mc = t->text;
        }
        edge_row[col] = ec;
        mid_row[col]  = mc;
        prev_mode = m;
    }

    Gfx_Blit(X_SPEC, Y_BANDPLAN + 1, W_SPEC, 1, edge_row);
    Gfx_Blit(X_SPEC, Y_BANDPLAN + 2, W_SPEC, 1, mid_row);
    Gfx_Blit(X_SPEC, Y_BANDPLAN + 3, W_SPEC, 1, mid_row);
    Gfx_Blit(X_SPEC, Y_BANDPLAN + 4, W_SPEC, 1, mid_row);
    Gfx_Blit(X_SPEC, Y_BANDPLAN + 5, W_SPEC, 1, edge_row);

    Gfx_Fill(0, Y_BANDPLAN + 6, GFX_SCR_W, 2, t->bg);
}

/* Last line of the native RTTY / PSK / CW decoder text (buffered by UiDriver_TextMsgPutChar). */
static void draw_decoder_strip(void)
{
    if (!cur_state.decoder_active) { return; }
    const GfxTheme* t = Gfx_Theme();
    char buf[56];
    const char* txt = cur_state.decoder_text;
    while (*txt && Gfx_TextWidth(txt, &Gfx_Font10) > W_SPEC - 8) { txt++; }   /* show the newest characters */
    snprintf(buf, sizeof buf, " %s", txt);
    Gfx_Fill(X_SPEC, Y_STRIP, W_SPEC, 1, t->panel);
    Gfx_TextFixedField(X_SPEC, Y_STRIP + 1, W_SPEC, buf, &Gfx_Font10,
                       t->warn, t->bg, GFX_ALIGN_LEFT);
}

/* FENIX: shift old rows by the tuning change since they were taken, so signals stay on their frequency while the VFO
 * moves (as on modern SDRs). Returns the bytes from a row to the next. */
static uint16_t waterfall_shift(uint16_t src_row, int* shift)
{
    const uint32_t rc = cur_state.wfall_row_center_hz ? cur_state.wfall_row_center_hz[src_row] : 0u;
    *shift = 0;
    if (rc != 0u && cur_state.spec_data_center_hz != 0u && cur_state.spec_data_hzpp > 0.0f) {
        const float d = ((float)(int32_t)(cur_state.spec_data_center_hz - rc)) / cur_state.spec_data_hzpp;
        *shift = (int)(d >= 0.0f ? d + 0.5f : d - 0.5f);
    }
    const uint16_t ww = cur_state.wfall_w ? cur_state.wfall_w : W_SPEC;
    return cur_state.wfall_stride ? cur_state.wfall_stride : ww;
}

static void draw_waterfall(void)
{
    if (L->relief) { return; }                              /* draw_spectrum shows both */
    const GfxTheme* t = Gfx_Theme();
    int theme_id = Gfx_GetTheme();

    Gfx_Fill(0, Y_WFALL, X_SPEC, H_WFALL, t->bg);
    Gfx_Fill(X_SPEC + W_SPEC, Y_WFALL, GFX_SCR_W - (X_SPEC + W_SPEC), H_WFALL, t->bg);

    if (!cur_state.waterfall_ring || cur_state.wfall_rows == 0u) {
        Gfx_Fill(X_SPEC, Y_WFALL, W_SPEC, H_WFALL, t->panel_alt);
        Gfx_Fill(0, Y_WFALL + H_WFALL, GFX_SCR_W, 1, t->bg);
        return;
    }

    uint16_t ww     = cur_state.wfall_w ? cur_state.wfall_w : W_SPEC;
    uint16_t stride = cur_state.wfall_stride ? cur_state.wfall_stride : ww;
    uint16_t nrows  = cur_state.wfall_rows;
    uint16_t head   = cur_state.wfall_head % nrows;

    const int wf_rows = cur_state.decoder_active ? H_WFALL - H_STRIP : H_WFALL;
    /* FENIX: passband edges (dotted) and RX line (dashed) continue down the waterfall */
    int rx_col, pb_lo, pb_hi;
    spec_passband_cols(&rx_col, &pb_lo, &pb_hi);
    const uint16_t pb_edge = Gfx_Blend16(t->accent, t->panel_alt, 11);
    for (int r = 0; r < wf_rows; r++) {
        uint16_t row_buf[W_SPEC];
        if (r >= (int)nrows) {
            for (int c = 0; c < W_SPEC; c++) { row_buf[c] = t->panel_alt; }
        } else {
            uint16_t src_row = (uint16_t)((head + nrows - (uint16_t)r) % nrows);
            const uint8_t* src = cur_state.waterfall_ring + (uint32_t)src_row * stride;
            if (ww == W_SPEC && cur_state.spec_crop_n == 0u && cur_state.wfall_row_center_hz == NULL) {
                for (int c = 0; c < W_SPEC; c++) {
                    row_buf[c] = waterfall_color(src[c], theme_id);
                }
            } else {
                int shift;
                (void)waterfall_shift(src_row, &shift);
                for (int c = 0; c < W_SPEC; c++) {
                    int bi = crop_index(c, ww) + shift;
                    row_buf[c] = (bi >= 0 && bi < (int)ww) ? waterfall_color(src[bi], theme_id) : t->panel_alt;
                }
            }
        }
        if ((r & 1) == 0) {
            if (pb_lo >= 0) { row_buf[pb_lo] = pb_edge; }
            if (pb_hi >= 0) { row_buf[pb_hi] = pb_edge; }
        }
        if (rx_col >= 0 && (r & 3) < 2) { row_buf[rx_col] = t->warn; }
        Gfx_Blit(X_SPEC, Y_WFALL + r, W_SPEC, 1, row_buf);
    }
    Gfx_Fill(0, Y_WFALL + H_WFALL, GFX_SCR_W, 1, t->bg);
}

static void draw_enc_bar(void)
{
    const GfxTheme* t = Gfx_Theme();
    const char* labs[MAINSCR_ENC_COUNT];
    const char* vals[MAINSCR_ENC_COUNT];
    for (int i = 0; i < MAINSCR_ENC_COUNT; i++) {
        labs[i] = cur_state.enc_labels[i];
        vals[i] = cur_state.enc_values[i];
    }
    Gfx_Fill(0, Y_ENC, GFX_SCR_W, 1, t->bg);
    Gfx_Fill(0, Y_ENC + 1, 2, 18, t->bg);
    Gfx_Fill(318, Y_ENC + 1, 2, 18, t->bg);
    Widget_ValueBar(2, Y_ENC + 1, 316, 18, MAINSCR_ENC_COUNT,
                    labs, vals, cur_state.enc_active, &Gfx_Font12);
    /* secondary (other box of the native pair), right-aligned and dimmed inside each cell */
    for (int i = 0; i < MAINSCR_ENC_COUNT; i++) {
        if (!cur_state.enc_sec[i][0]) { continue; }
        bool act = (i == cur_state.enc_active);
        int cx1 = 2 + ((i + 1) * 316) / MAINSCR_ENC_COUNT - (i + 1 < MAINSCR_ENC_COUNT ? 2 : 0);
        Gfx_Text(cx1 - 4, Y_ENC + 1 + (18 - Gfx_Font10.height) / 2, cur_state.enc_sec[i], &Gfx_Font10,
                 act ? t->on_accent : t->text_dim, act ? t->accent : t->panel, GFX_ALIGN_RIGHT);
    }
    Gfx_Fill(0, Y_ENC + 19, GFX_SCR_W, 1, t->bg);
}

static uint8_t softkey_state(const MainScreenState* st, int idx)
{
    if ((st->softkey_disabled_mask >> idx) & 1u) { return WKEY_DISABLED; }
    if ((st->softkey_active_mask   >> idx) & 1u) { return WKEY_ACTIVE; }
    return WKEY_NORMAL;
}

static void draw_softkeys(bool force_all)
{
    const GfxTheme* t = Gfx_Theme();
    if (force_all) {
        Gfx_Fill(0, Y_SOFTKEY, GFX_SCR_W, WIDGET_SOFTKEY_H, t->bg);
    }
    for (int i = 0; i < MAINSCR_SOFTKEY_COUNT; i++) {
        uint8_t ns = softkey_state(&cur_state, i);
        uint8_t os = softkey_state(&drawn_state, i);
        if (force_all || ns != os ||
            strcmp(cur_state.softkeys[i], drawn_state.softkeys[i]) != 0) {
            Widget_SoftKey(i, cur_state.softkeys[i], ns, &Gfx_Font12);
        }
    }
}

/* ---------------------------------------------------------------- Screen callbacks */

static bool main_on_touch(int x, int y, bool hold);

static void main_enter(void)
{
    active = true;
    dirty_all = true;
    init_meters();
    Screen_SetTouchHandler(&MainScreen, main_on_touch);
}

static void main_exit(void)
{
    active = false;
    BandSel_Close();
}

static void main_draw_full(void)
{
    s_ovl_valid = false;   /* scope overlays must be redrawn after the full repaint */
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    drawn_vfo_big_w = -1;

    draw_status_bar(false);
    draw_vfo_header();
    if (L->needle) { draw_vfo_b(); }
    draw_vfo_freq(true);
    draw_meter(true);
    draw_spectrum();
    draw_bandplan_bar();
    draw_waterfall();
    draw_decoder_strip();
    draw_enc_bar();
    draw_softkeys(true);
    if (BandSel_IsOpen()) {
        BandSel_Draw();
    } else if (Osd_Visible()) {
        Osd_Draw(true);
    }
    (void)Osd_TakeEvent();

    drawn_state = cur_state;
    drawn_theme = (uint8_t)Gfx_GetTheme();
    dirty_all = false;
}

/* what the label of the band says: band, segment and CB channel */
static uint32_t band_tag_key(const MainScreenState* st)
{
    const uint32_t tf = effective_tx_freq(st);
    const BandPlanBand* b = BandPlan_FindBand(tf);
    const BandPlanMode m = BandPlan_ModeAt(tf);
    return (b ? b->min_hz : 0u) + (uint32_t)m + (m == BP_MODE_CB ? 16u * (uint32_t)(1 + Cb_ChannelAt(st->freq_hz)) : 0u);
}

static void main_update(void)
{
    if (!active) { return; }
    if (dirty_all || (uint8_t)Gfx_GetTheme() != drawn_theme) {
        main_draw_full();
        return;
    }

    /* Status bar: fast clock-only path when only UTC text changed */
    bool pills_or_volts_changed =
        (cur_state.npills != drawn_state.npills) ||
        (cur_state.volts_state != drawn_state.volts_state) ||
        (strcmp(cur_state.volts_str, drawn_state.volts_str) != 0);
    if (!pills_or_volts_changed) {
        for (uint8_t i = 0; i < cur_state.npills && i < MAINSCR_MAX_PILLS; i++) {
            if (cur_state.pill_state[i] != drawn_state.pill_state[i] ||
                cur_state.pill_id[i] != drawn_state.pill_id[i] ||
                strcmp(cur_state.pill_txt[i], drawn_state.pill_txt[i]) != 0) {
                pills_or_volts_changed = true;
                break;
            }
        }
    }
    if (pills_or_volts_changed) {
        draw_status_bar(false);
    } else if (strcmp(cur_state.clock_str, drawn_state.clock_str) != 0) {
        draw_status_bar(true);
    }

    /* VFO header & frequency */
    bool vfo_hdr_changed =
        (cur_state.active_vfo != drawn_state.active_vfo) ||
        (cur_state.split != drawn_state.split) ||
        (cur_state.tx_active != drawn_state.tx_active) ||
        (cur_state.tune_active != drawn_state.tune_active) ||
        (cur_state.vfo_b_freq_hz != drawn_state.vfo_b_freq_hz) ||
        band_tag_key(&cur_state) != band_tag_key(&drawn_state) ||      /* not at every step of the dial: it would blink */
        (cur_state.power_state != drawn_state.power_state) ||
        (cur_state.freq_lock != drawn_state.freq_lock) ||
        (strcmp(cur_state.power_str, drawn_state.power_str) != 0) ||
        (strcmp(cur_state.band_name, drawn_state.band_name) != 0) ||
        (strcmp(cur_state.mem_label, drawn_state.mem_label) != 0) ||
        (strcmp(cur_state.tx_src, drawn_state.tx_src) != 0);
    if (vfo_hdr_changed) {
        draw_vfo_header();
    }
    if (L->needle && (cur_state.vfo_b_freq_hz != drawn_state.vfo_b_freq_hz || cur_state.split != drawn_state.split ||
                      cur_state.active_vfo != drawn_state.active_vfo)) {
        draw_vfo_b();
    }
    bool step_changed =
        (cur_state.tuning_step_hz != drawn_state.tuning_step_hz) ||
        (cur_state.step_temp != drawn_state.step_temp) ||
        (cur_state.dyn_tune != drawn_state.dyn_tune) ||
        (cur_state.freq_lock != drawn_state.freq_lock);
    if (step_changed) {
        draw_vfo_freq(true);   /* clears the old underline, redraws digits + step */
    } else if (cur_state.freq_hz != drawn_state.freq_hz ||
               cur_state.tx_active != drawn_state.tx_active) {
        draw_vfo_freq(false);
    }

    /* Meter */
    bool meter_mode_changed =
        (cur_state.tx_active != drawn_state.tx_active) ||
        (cur_state.meter_mode != drawn_state.meter_mode);
    bool meter_val_changed = meter_mode_changed ||
        (!cur_state.tx_active && (cur_state.s_val != drawn_state.s_val ||
                                  cur_state.s_peak != drawn_state.s_peak ||
                                  strcmp(cur_state.s_text, drawn_state.s_text) != 0 ||
                                  strcmp(cur_state.temp_str, drawn_state.temp_str) != 0 ||
                                  cur_state.tcxo_on != drawn_state.tcxo_on)) ||
        (cur_state.tx_active && (cur_state.po_mw != drawn_state.po_mw ||
                                 cur_state.swr_x100 != drawn_state.swr_x100 ||
                                 cur_state.alc_pct != drawn_state.alc_pct ||
                                 cur_state.audio_pct != drawn_state.audio_pct));
    if (meter_val_changed) {
        draw_meter(meter_mode_changed);
    }

    /* Encoder bar and softkeys stay live; the scope area is owned by the band selector while it is open */
    const bool modal = BandSel_IsOpen();

    /* Spectrum + bandplan bar */
    bool bp_changed =
        (effective_center_freq(&cur_state) != effective_center_freq(&drawn_state)) ||
        (effective_span_hz(&cur_state) != effective_span_hz(&drawn_state)) ||
        (cur_state.freq_hz != drawn_state.freq_hz);
    const bool wf_changed = cur_state.waterfall_seq != drawn_state.waterfall_seq || cur_state.waterfall_ring != drawn_state.waterfall_ring ||
        cur_state.wfall_head != drawn_state.wfall_head || cur_state.spec_data_center_hz != drawn_state.spec_data_center_hz;
    bool spec_changed = bp_changed ||
        (L->relief ? wf_changed || cur_state.decoder_active != drawn_state.decoder_active
                   : cur_state.spectrum_seq != drawn_state.spectrum_seq || cur_state.spectrum_bins != drawn_state.spectrum_bins) ||
        (cur_state.rx_filter_lo_hz != drawn_state.rx_filter_lo_hz) ||
        (cur_state.rx_filter_hi_hz != drawn_state.rx_filter_hi_hz) ||
        (cur_state.split != drawn_state.split) ||
        (cur_state.tx_freq_hz != drawn_state.tx_freq_hz) ||
        (cur_state.tx_active != drawn_state.tx_active) ||
        (cur_state.force_oob_warning != drawn_state.force_oob_warning);
    const uint8_t osd_ev = Osd_TakeEvent();
    if (!modal) {
        if (spec_changed || osd_ev == OSD_EV_EXPIRED) {
            draw_spectrum();     /* after EXPIRED this repaints the area the popup covered */
        }
        if (bp_changed) {
            draw_bandplan_bar();
        }

        /* Waterfall + decoder strip */
        bool dec_changed = (cur_state.decoder_active != drawn_state.decoder_active);
        if (dec_changed || (wf_changed && !L->relief) ||
            cur_state.rx_filter_lo_hz != drawn_state.rx_filter_lo_hz ||   /* its edges go down the waterfall */
            cur_state.rx_filter_hi_hz != drawn_state.rx_filter_hi_hz) {
            draw_waterfall();
            /* the strip rows are not touched by the waterfall rows: repaint it only when needed */
            if (dec_changed || strcmp(cur_state.decoder_text, drawn_state.decoder_text) != 0 || !cur_state.waterfall_ring || cur_state.wfall_rows == 0u) {
                draw_decoder_strip();
            }
        } else if (cur_state.decoder_active &&
                   strcmp(cur_state.decoder_text, drawn_state.decoder_text) != 0) {
            draw_decoder_strip();
        }

        /* Value popup / message (drawn once, then only value + bar) */
        if (osd_ev == OSD_EV_FULL) {
            Osd_Draw(true);
        } else if (osd_ev == OSD_EV_VALUE) {
            Osd_Draw(false);
        }
    }

    /* Encoder bar */
    bool enc_changed = (cur_state.enc_active != drawn_state.enc_active);
    for (int i = 0; i < MAINSCR_ENC_COUNT && !enc_changed; i++) {
        if (strcmp(cur_state.enc_sec[i], drawn_state.enc_sec[i]) != 0 ||
            strcmp(cur_state.enc_labels[i], drawn_state.enc_labels[i]) != 0 ||
            strcmp(cur_state.enc_values[i], drawn_state.enc_values[i]) != 0) {
            enc_changed = true;
        }
    }
    if (enc_changed) {
        draw_enc_bar();
    }

    /* Softkeys */
    draw_softkeys(false);

    drawn_state = cur_state;
}

static void fire_softkey(int idx, bool hold)
{
    if (idx < 0 || idx >= MAINSCR_SOFTKEY_COUNT) { return; }
    if ((cur_state.softkey_disabled_mask >> idx) & 1u) { return; }
    if (callbacks.on_softkey) {
        callbacks.on_softkey(idx, hold);
    }
}

static bool main_on_key(uint8_t key, bool hold)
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
        fire_softkey(sk, hold);
        return true;
    }
    if (callbacks.on_hw_key) {
        return callbacks.on_hw_key(key, hold);
    }
    return false;
}

static void main_on_enc(uint8_t enc, int delta)
{
    if (delta != 0 && callbacks.on_hw_enc) {
        callbacks.on_hw_enc(enc, delta);
    }
}

static bool main_on_touch(int x, int y, bool hold)
{
    if (x < 0 || x >= GFX_SCR_W || y < 0 || y >= GFX_SCR_H) {
        return false;
    }

    /* v2 band selector (modal over the scope area) */
    if (BandSel_IsOpen()) {
        if (y >= Y_ENC) {
            /* encoder bar / softkeys keep working: close the grid and process normally */
            BandSel_Close();
            dirty_all = true;
        } else {
            int r = BandSel_OnTouch(x, y);
            if (r != BANDSEL_NONE) {
                dirty_all = true;               /* grid closed: one full repaint */
                if (r >= 0 && callbacks.on_band_select) { callbacks.on_band_select(r); }
            }
            return true;
        }
    }

    /* Zone 1: Status bar (y = 0..17) */
    if (y < Y_VFO) {
        for (uint8_t i = 0; i < pill_shown_count; i++) {
            if (x >= (int)pill_x0[i] && x < (int)pill_x1[i]) {
                if (callbacks.on_pill_touch) { callbacks.on_pill_touch((int)cur_state.pill_id[pill_slot[i]], hold); }
                return true;
            }
        }
        if (x >= GFX_SCR_W - 3 - WIDGET_VOLT_W - 2) {
            if (callbacks.on_volts_touch) { callbacks.on_volts_touch(hold); }
            return true;
        }
        if (x >= GFX_SCR_W - 3 - WIDGET_VOLT_W - 4 - WIDGET_CLOCK_W) {
            if (callbacks.on_clock_touch) { callbacks.on_clock_touch(hold); }
            return true;
        }
        return false;
    }

    /* Zone 2: VFO header / frequency digits / meter (y = 18..77) */
    if (L->needle && y >= Y_VFO + 18 && y < Y_SPEC_TOP && x >= X_VFO - 4 && y >= VB_Y - 2) {      /* the other VFO */
        if (callbacks.on_vfo_touch) { callbacks.on_vfo_touch(hold); }
        return true;
    }
    if (y < Y_SPEC_TOP) {
        if (L->needle ? (x < X_VFO - 4 && y >= Y_VFO + 18) : x >= X_METER) {
            if (callbacks.on_meter_touch) { callbacks.on_meter_touch(hold); }
        } else if (y < Y_VFO + 18) {
            /* header row: each label does its own thing (CB band: region selector), the rest is VFO A/B */
            int id = -1;
            for (uint8_t i = 0; i < hdr_hits; i++) {
                if (x >= hdr_hit[i].x0 && x < hdr_hit[i].x1) { id = hdr_hit[i].id; }
            }
            if (pwr_x1 > pwr_x0 && x >= pwr_x0 - 2 && x < pwr_x1 + 2) {
                if (callbacks.on_power_touch) { callbacks.on_power_touch(hold); }
            } else if (btag_cb && id == MAINSCR_HDR_BAND) {
                if (callbacks.on_cb_region_touch) { callbacks.on_cb_region_touch(hold); }
            } else if (id >= 0) {
                if (callbacks.on_hdr_touch) { callbacks.on_hdr_touch(id, hold); }
            } else if (callbacks.on_vfo_touch) {
                callbacks.on_vfo_touch(hold);
            }
        } else if (callbacks.on_freq_touch) {
            /* big digits: MHz/kHz -> band selector, last 3 digits -> round to kHz;
             * small step label (upper half right of the big digits) -> tuning step */
            int zone = MAINSCR_FZ_MHZ_KHZ;
            if (x >= step_lbl_x - 4 && y < Y_VFO + 36) {
                zone = MAINSCR_FZ_STEP;
            } else if (x >= freq_split_x) {
                zone = MAINSCR_FZ_LAST3;
            }
            callbacks.on_freq_touch(zone, hold);
        }
        return true;
    }

    /* Zone 3: Spectrum / BandPlan / Waterfall (y = 78..199) */
    if (cur_state.decoder_active && y >= Y_STRIP && y < Y_STRIP + H_STRIP) {
        if (callbacks.on_decoder_touch) { callbacks.on_decoder_touch(hold); }
        return true;
    }
    if (y < Y_ENC) {
        uint32_t center = effective_center_freq(&cur_state);
        uint32_t span   = effective_span_hz(&cur_state);
        int col = x - X_SPEC;
        if (col < 0) { col = 0; }
        if (col >= W_SPEC) { col = W_SPEC - 1; }
        int64_t f = (int64_t)center - (int64_t)(span / 2u) +
                    ((int64_t)col * (int64_t)span) / (int64_t)W_SPEC;
        if (f < 0) { f = 0; }
        if (callbacks.on_spectrum_touch) {
            callbacks.on_spectrum_touch(x, y, (uint32_t)f, hold);
        }
        return true;
    }

    /* Zone 4: Encoder bar (y = 200..219): same as pressing M1/M2/M3 */
    if (y < Y_SOFTKEY) {
        int cell = -1;
        for (int i = 0; i < MAINSCR_ENC_COUNT; i++) {
            int cx0 = 2 + (i * W_SPEC) / MAINSCR_ENC_COUNT;
            int cx1 = 2 + ((i + 1) * W_SPEC) / MAINSCR_ENC_COUNT - (i + 1 < MAINSCR_ENC_COUNT ? 2 : 0);
            if (x >= cx0 && x < cx1) {
                cell = i;
                break;
            }
        }
        if (cell >= 0) {
            if (callbacks.on_enc_touch) { callbacks.on_enc_touch(cell, hold); }
            return true;
        }
        return false;
    }

    /* Zone 5: F1..F5 Softkey bar (y = 220..239) */
    for (int i = 0; i < MAINSCR_SOFTKEY_COUNT; i++) {
        int kx = 1 + i * (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (x >= kx && x < kx + WIDGET_SOFTKEY_W) {
            fire_softkey(i, hold);
            return true;
        }
    }
    return false;
}

const Screen MainScreen = {
    .name      = "Main",
    .enter     = main_enter,
    .exit      = main_exit,
    .draw_full = main_draw_full,
    .update    = main_update,
    .on_key    = main_on_key,
    .on_enc    = main_on_enc
};

/* ---------------------------------------------------------------- public API */

void MainScreen_InitDefaults(MainScreenState* st)
{
    if (!st) { return; }
    memset(st, 0, sizeof *st);

    st->freq_hz         = 14074000u;
    st->spec_span_hz    = 48000u;
    st->rx_filter_lo_hz = 300;
    st->rx_filter_hi_hz = 2700;
    st->po_max_mw       = 10000u;

    static const struct { const char* t; uint8_t st; uint8_t id; } dp[6] = {
        { "USB", WPILL_ACCENT, MAINSCR_PILL_MODE }, { "2.4k", WPILL_ON, MAINSCR_PILL_FILTER },
        { "AGC-M", WPILL_ON, MAINSCR_PILL_AGC }, { "NR", WPILL_OFF, MAINSCR_PILL_NR },
        { "NB", WPILL_OFF, MAINSCR_PILL_NB }, { "APPS", WPILL_ACCENT, MAINSCR_PILL_APPS } };
    for (int i = 0; i < 6; i++) {
        snprintf(st->pill_txt[i], sizeof st->pill_txt[i], "%s", dp[i].t);
        st->pill_state[i] = dp[i].st;
        st->pill_id[i]    = dp[i].id;
    }
    st->npills   = 6;
    snprintf(st->power_str, sizeof st->power_str, "5W");
    snprintf(st->band_name, sizeof st->band_name, "20m");
    st->tuning_step_hz = 1000u;

    snprintf(st->clock_str, sizeof st->clock_str, "--:--:--Z");
    snprintf(st->volts_str, sizeof st->volts_str, "13.8V");
    st->volts_state = WPILL_OFF;

    snprintf(st->s_text, sizeof st->s_text, "S0");

    snprintf(st->enc_labels[0], sizeof st->enc_labels[0], "AF");
    snprintf(st->enc_values[0], sizeof st->enc_values[0], "12");
    snprintf(st->enc_labels[1], sizeof st->enc_labels[1], "RF");
    snprintf(st->enc_values[1], sizeof st->enc_values[1], "80");
    snprintf(st->enc_labels[2], sizeof st->enc_labels[2], "RIT");
    snprintf(st->enc_values[2], sizeof st->enc_values[2], "0");
    st->enc_active = 0;

    snprintf(st->softkeys[0], sizeof st->softkeys[0], "MENU");
    snprintf(st->softkeys[1], sizeof st->softkeys[1], "SPLIT");
    snprintf(st->softkeys[2], sizeof st->softkeys[2], "VFO A/B");
    snprintf(st->softkeys[3], sizeof st->softkeys[3], "TUNE");
    snprintf(st->softkeys[4], sizeof st->softkeys[4], "MODO+");
}

MainScreenState* MainScreen_State(void)
{
    return &cur_state;
}

void MainScreen_SetCallbacks(const MainScreenCallbacks* cb)
{
    if (cb) {
        callbacks = *cb;
    } else {
        memset(&callbacks, 0, sizeof callbacks);
    }
}

void MainScreen_SetPanel(uint8_t panel)
{
    const Layout* n = &k_lay[panel < MAINSCR_PANEL_COUNT ? panel : 0u];
    Osd_SetY(n->y_spec);
    if (n != L) { L = n; dirty_all = true; }
}

const char* MainScreen_PanelName(uint8_t panel) { return k_lay[panel < MAINSCR_PANEL_COUNT ? panel : 0u].name; }

void MainScreen_Invalidate(void)
{
    dirty_all = true;
}

void MainScreen_SetPill(int slot, uint8_t id, const char* text, uint8_t state)
{
    if (slot < 0 || slot >= MAINSCR_MAX_PILLS) { return; }
    snprintf(cur_state.pill_txt[slot], sizeof cur_state.pill_txt[slot], "%s", text ? text : "");
    cur_state.pill_state[slot] = state;
    cur_state.pill_id[slot]    = id;
}

void MainScreen_OpenBandSel(const struct BandSelItem* items, int n, int current_id)
{
    BandSel_Open(items, n, current_id);
    if (active) { BandSel_Draw(); }
}
