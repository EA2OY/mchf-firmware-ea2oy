/* EA2OY fork - Digital text screen view (CW, NAVTEX, PSK, RTTY). GPLv3. Original code.
 *
 * 320x240 layout:
 *   y=0..21   : Header bar (mode badge, WPM/baud, SNR, LOCK/HOLD state)
 *   y=22..53  : Tuning indicator bar (+/-60 Hz) + CW envelope strip
 *   y=54..217 : 8 scrolling lines of decoded text (32-line history buffer)
 *   y=220..239: F1..F5 softkey bar (HOLD, CLR, UP, DN, EXIT)
 */
#include "digitext_view.h"
#include "digitext.h"
#include "psk_afc.h"
#include "../cw2/cw2.h"
#include "../navtex/navtex.h"
#include "../../ui/v2/gfx_fonts_gen.h"
#include "../../ui/v2/widgets.h"
#include "../../../hardware/uhsdr_keypad.h"
#include <stdio.h>
#include <string.h>

#define DTV_RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

#define DTV_SCR_W       320
#define DTV_SCR_H       240
#define DTV_HDR_Y       0
#define DTV_HDR_H       22
#define DTV_TUNE_Y      23
#define DTV_TUNE_H      30
#define DTV_TEXT_Y      55
#define DTV_TEXT_H      162
#define DTV_ROW_H       20
#define DTV_KEY_Y       220
#define DTV_KEY_H       20
#define DTV_KEY_W       62
#define DTV_KEY_GAP     2

#define DTV_CW_TARGET_HZ 700
#define DTV_ENV_SAMPLES  64

static const DigiTextView_Theme default_theme = {
    DTV_RGB(12, 16, 22),   /* bg */
    DTV_RGB(24, 30, 40),   /* panel */
    DTV_RGB(38, 46, 60),   /* panel_alt */
    DTV_RGB(235, 240, 245),/* text */
    DTV_RGB(140, 155, 170),/* text_dim */
    DTV_RGB(40, 140, 235), /* accent */
    DTV_RGB(255, 255, 255),/* on_accent */
    DTV_RGB(40, 195, 95),  /* ok */
    DTV_RGB(235, 175, 45), /* warn */
    DTV_RGB(225, 65, 65)   /* alert */
};

static const char* const mode_names[DTV_MODE_COUNT] = {
    "CW", "NAVTEX", "PSK31", "PSK63", "PSK125", "RTTY", "DSC"
};

static struct {
    dtv_mode_t         mode;
    const GfxFont*     font_sm;
    const GfxFont*     font_md;
    DigiTextView_Theme th;
    void               (*on_exit)(void);

    /* Text line ring buffer */
    char               lines[DTV_HIST_LINES][DTV_LINE_CAP];
    int                head;       /* index of oldest line when count == DTV_HIST_LINES */
    int                count;      /* number of lines currently stored (1..DTV_HIST_LINES) */
    int                cur_col;    /* column cursor in newest line */
    int                scroll_back;/* 0 = bottom (live) */

    /* Decoder metrics */
    float              speed;
    int                tuning_hz;
    float              snr_db;
    bool               locked;
    bool               hold;
    bool               active;

    /* Drawn cache for incremental update() */
    bool               dirty_all;
    bool               dirty_hdr;
    bool               dirty_tune;
    bool               dirty_text;
    bool               dirty_keys;

    dtv_mode_t         drawn_mode;
    int                drawn_spd10;
    int                drawn_snr;
    bool               drawn_lock;
    bool               drawn_hold;
    int                drawn_tune_hz;
} V;

static int newest_slot(void)
{
    return (V.head + V.count - 1) % DTV_HIST_LINES;
}

static void push_newline(void)
{
    if (V.count < DTV_HIST_LINES)
    {
        V.count++;
    }
    else
    {
        V.head = (V.head + 1) % DTV_HIST_LINES;
    }
    const int s = newest_slot();
    V.lines[s][0] = '\0';
    V.cur_col = 0;
    V.dirty_text = true;
}

static void append_char(char c)
{
    if (c == '\r') { return; }
    if (c == '\n')
    {
        push_newline();
        return;
    }
    if ((unsigned char)c < 0x20u || (unsigned char)c > 0x7Eu) { return; }

    if (V.cur_col >= DTV_LINE_COLS)
    {
        /* Word-wrap at last space if near end of line */
        const int s = newest_slot();
        int split = -1;
        for (int i = V.cur_col - 1; i > DTV_LINE_COLS - 10 && i > 0; i--)
        {
            if (V.lines[s][i] == ' ') { split = i; break; }
        }
        if (split > 0)
        {
            char carry[12];
            const int clen = V.cur_col - (split + 1);
            if (clen > 0 && clen < (int)sizeof(carry))
            {
                memcpy(carry, &V.lines[s][split + 1], (size_t)clen);
                V.lines[s][split] = '\0';
                push_newline();
                const int ns = newest_slot();
                memcpy(V.lines[ns], carry, (size_t)clen);
                V.lines[ns][clen] = '\0';
                V.cur_col = clen;
            }
            else
            {
                V.lines[s][split] = '\0';
                push_newline();
            }
        }
        else
        {
            push_newline();
        }
    }

    const int s = newest_slot();
    V.lines[s][V.cur_col++] = c;
    V.lines[s][V.cur_col] = '\0';
    V.dirty_text = true;
}

void DigiTextView_Init(dtv_mode_t mode)
{
    const GfxFont* fsm = V.font_sm;
    const GfxFont* fmd = V.font_md;
    const DigiTextView_Theme th = (V.th.text != 0) ? V.th : default_theme;
    void (*cb)(void) = V.on_exit;

    memset(&V, 0, sizeof(V));
    V.mode = (mode < DTV_MODE_COUNT) ? mode : DTV_MODE_CW;
    V.font_sm = fsm;
    V.font_md = fmd;
    V.th = th;
    V.on_exit = cb;
    V.count = 1;
    V.dirty_all = true;
    DigiTextView_SyncFromDecoders();
}

void DigiTextView_SetMode(dtv_mode_t mode)
{
    if (mode >= DTV_MODE_COUNT) { return; }
    if (V.mode != mode)
    {
        V.mode = mode;
        V.dirty_hdr = true;
        V.dirty_tune = true;
    }
}

dtv_mode_t DigiTextView_Mode(void) { return V.mode; }

void DigiTextView_SetFonts(const GfxFont* font_sm, const GfxFont* font_md)
{
    V.font_sm = font_sm;
    V.font_md = font_md;
    V.dirty_all = true;
}

void DigiTextView_SetTheme(const DigiTextView_Theme* theme)
{
    if (!theme) { return; }
    V.th = *theme;
    V.dirty_all = true;
}

void DigiTextView_SetExitCallback(void (*on_exit)(void))
{
    V.on_exit = on_exit;
}

void DigiTextView_SetMetrics(float speed, int tuning_hz, float snr_db, bool locked)
{
    V.speed = speed;
    V.tuning_hz = tuning_hz;
    V.snr_db = snr_db;
    V.locked = locked;

    const int spd10 = (int)(speed * 10.0f + 0.5f);
    const int snr_i = (int)(snr_db + (snr_db >= 0.0f ? 0.5f : -0.5f));
    if (spd10 != V.drawn_spd10 || snr_i != V.drawn_snr || locked != V.drawn_lock || V.mode != V.drawn_mode)
    {
        V.dirty_hdr = true;
    }
    if (tuning_hz != V.drawn_tune_hz || V.mode == DTV_MODE_CW)
    {
        V.dirty_tune = true;
    }
}

void DigiTextView_SyncFromDecoders(void)
{
    switch (V.mode)
    {
    case DTV_MODE_CW:
    {
        const float thz = Cw2_ToneHz();
        const int off = Cw2_IsLocked() ? (int)(thz - (float)DTV_CW_TARGET_HZ + (thz >= (float)DTV_CW_TARGET_HZ ? 0.5f : -0.5f)) : 0;
        DigiTextView_SetMetrics(Cw2_Wpm(), off, Cw2_Snr(), Cw2_IsLocked());
        break;
    }
    case DTV_MODE_NAVTEX:
        DigiTextView_SetMetrics(100.0f, Navtex_TuningOffsetHz(), Navtex_Snr(), Navtex_IsLocked());
        break;
    case DTV_MODE_PSK31:
    case DTV_MODE_PSK63:
    case DTV_MODE_PSK125:
        DigiTextView_SetMetrics(PskAfc_Baud(), PskAfc_TuningOffsetHz(), PskAfc_Snr(), PskAfc_IsLocked());
        break;
    case DTV_MODE_RTTY:
    default:
        break;
    }
}

void DigiTextView_SetHold(bool hold)
{
    if (V.hold != hold)
    {
        V.hold = hold;
        V.dirty_hdr = true;
        V.dirty_keys = true;
        Cw2_Hold(hold);
        Navtex_Hold(hold);
        PskAfc_Hold(hold);
        if (!hold) { V.scroll_back = 0; V.dirty_text = true; }
    }
}

bool DigiTextView_IsHold(void) { return V.hold; }

void DigiTextView_Clear(void)
{
    DigiText_Clear();
    memset(V.lines, 0, sizeof(V.lines));
    V.head = 0;
    V.count = 1;
    V.cur_col = 0;
    V.scroll_back = 0;
    V.dirty_text = true;
}

void DigiTextView_Scroll(int delta_lines)
{
    const int max_back = (V.count > DTV_VIS_LINES) ? (V.count - DTV_VIS_LINES) : 0;
    int nb = V.scroll_back + delta_lines;
    if (nb < 0) { nb = 0; }
    if (nb > max_back) { nb = max_back; }
    if (nb != V.scroll_back)
    {
        V.scroll_back = nb;
        V.dirty_text = true;
    }
}

void DigiTextView_PollText(void)
{
    if (V.hold) { return; }
    char buf[64];
    for (;;)
    {
        const int n = DigiText_Get(buf, (int)sizeof(buf));
        if (n <= 0) { break; }
        for (int i = 0; i < n; i++)
        {
            append_char(buf[i]);
        }
    }
}

int DigiTextView_GetVisibleLines(char out[DTV_VIS_LINES][DTV_LINE_CAP])
{
    if (V.count <= 0) { return 0; }
    const int vis = (V.count < DTV_VIS_LINES) ? V.count : DTV_VIS_LINES;
    const int max_back = (V.count > DTV_VIS_LINES) ? (V.count - DTV_VIS_LINES) : 0;
    const int back = (V.scroll_back > max_back) ? max_back : V.scroll_back;
    const int start_offset = (V.count - vis) - back;

    for (int r = 0; r < vis; r++)
    {
        const int idx = (V.head + start_offset + r) % DTV_HIST_LINES;
        memcpy(out[r], V.lines[idx], DTV_LINE_CAP);
    }
    for (int r = vis; r < DTV_VIS_LINES; r++)
    {
        out[r][0] = '\0';
    }
    return vis;
}

/* ------------------------------------------------------------------ rendering */
static void draw_header(void)
{
    const DigiTextView_Theme* th = &V.th;
    Gfx_Fill(0, DTV_HDR_Y, DTV_SCR_W, DTV_HDR_H, th->panel);

    /* Mode badge */
    Gfx_RRect(3, 2, 54, 18, 4, th->accent);
    Gfx_Text(30, 5, mode_names[V.mode], V.font_sm, th->on_accent, th->accent, GFX_ALIGN_CENTER);

    /* Speed (WPM or Baud, integer formatted to avoid float varargs) */
    char spd_str[20];
    if (V.mode == DTV_MODE_CW)
    {
        const int wpm = (int)(V.speed + 0.5f);
        snprintf(spd_str, sizeof(spd_str), "%d WPM", wpm);
    }
    else
    {
        const int bd10 = (int)(V.speed * 10.0f + 0.5f);
        if ((bd10 % 10) == 0) { snprintf(spd_str, sizeof(spd_str), "%d Bd", bd10 / 10); }
        else { snprintf(spd_str, sizeof(spd_str), "%d.%d Bd", bd10 / 10, bd10 % 10); }
    }
    Gfx_Text(64, 5, spd_str, V.font_sm, th->text, th->panel, GFX_ALIGN_LEFT);

    /* SNR */
    char snr_str[16];
    const int snr_i = (int)(V.snr_db + (V.snr_db >= 0.0f ? 0.5f : -0.5f));
    if (V.mode == DTV_MODE_DSC) { snprintf(snr_str, sizeof(snr_str), "CAL. %d%%", snr_i); }   /* how clean the bits are */
    else                        { snprintf(snr_str, sizeof(snr_str), "SNR %d dB", snr_i); }
    Gfx_Text(138, 5, snr_str, V.font_sm, th->text_dim, th->panel, GFX_ALIGN_LEFT);

    /* Lock / Hold pills on the right */
    if (V.hold)
    {
        Gfx_RRect(218, 2, 46, 18, 4, th->warn);
        Gfx_Text(241, 5, "HOLD", V.font_sm, th->bg, th->warn, GFX_ALIGN_CENTER);
    }

    const uint16_t lk_col = V.locked ? th->ok : th->panel_alt;
    const uint16_t lk_fg  = V.locked ? th->bg : th->text_dim;
    const char* lk_txt    = V.locked ? "LOCK" : "WAIT";
    Gfx_RRect(268, 2, 49, 18, 4, lk_col);
    Gfx_Text(292, 5, lk_txt, V.font_sm, lk_fg, lk_col, GFX_ALIGN_CENTER);

    V.drawn_mode = V.mode;
    V.drawn_spd10 = (int)(V.speed * 10.0f + 0.5f);
    V.drawn_snr = snr_i;
    V.drawn_lock = V.locked;
    V.drawn_hold = V.hold;
    V.dirty_hdr = false;
}

static void draw_tuning(void)
{
    const DigiTextView_Theme* th = &V.th;
    Gfx_Fill(0, DTV_TUNE_Y, DTV_SCR_W, DTV_TUNE_H, th->panel_alt);

    /* Left side: horizontal tuning bar (-60 .. +60 Hz) */
    const int bar_x = 8;
    const int bar_y = DTV_TUNE_Y + 8;
    const int bar_w = (V.mode == DTV_MODE_CW) ? 140 : 220;
    const int bar_h = 14;
    Gfx_Fill(bar_x, bar_y, bar_w, bar_h, th->bg);

    const int mid_x = bar_x + bar_w / 2;
    Gfx_Fill(mid_x, bar_y, 2, bar_h, th->text_dim);

    int off = V.tuning_hz;
    if (off > 60)  { off = 60; }
    if (off < -60) { off = -60; }
    const int px = mid_x + (off * (bar_w / 2 - 4)) / 60;
    const uint16_t ind_col = (off >= -8 && off <= 8) ? th->ok : th->warn;
    Gfx_Fill(px - 3, bar_y + 2, 6, bar_h - 4, ind_col);

    char tstr[20];
    if (V.mode == DTV_MODE_CW)
    {
        const int tone = Cw2_IsLocked() ? (int)(Cw2_ToneHz() + 0.5f) : DTV_CW_TARGET_HZ;
        snprintf(tstr, sizeof(tstr), "%d Hz", tone);
        Gfx_Text(bar_x + bar_w + 6, DTV_TUNE_Y + 9, tstr, V.font_sm, th->text, th->panel_alt, GFX_ALIGN_LEFT);

        /* Mini CW envelope sparkline on the right */
        uint8_t env[DTV_ENV_SAMPLES];
        Cw2_GetEnvelope(env, DTV_ENV_SAMPLES);
        const int wx = 216;
        const int wy = DTV_TUNE_Y + 3;
        const int wh = 24;
        Gfx_Fill(wx, wy, 98, wh, th->bg);
        for (int i = 0; i < DTV_ENV_SAMPLES; i++)
        {
            const int h = (env[i] * (wh - 2)) / 255;
            if (h > 0)
            {
                Gfx_Fill(wx + 2 + (i * 94) / DTV_ENV_SAMPLES, wy + wh - 1 - h, 1, h, th->ok);
            }
        }
    }
    else
    {
        snprintf(tstr, sizeof(tstr), "%+d Hz", V.tuning_hz);
        Gfx_Text(bar_x + bar_w + 10, DTV_TUNE_Y + 9, tstr, V.font_sm, th->text, th->panel_alt, GFX_ALIGN_LEFT);
    }

    V.drawn_tune_hz = V.tuning_hz;
    V.dirty_tune = false;
}

static void draw_text_area(void)
{
    const DigiTextView_Theme* th = &V.th;
    Gfx_Fill(0, DTV_TEXT_Y, DTV_SCR_W, DTV_TEXT_H, th->bg);

    char vis_lines[DTV_VIS_LINES][DTV_LINE_CAP];
    const int n = DigiTextView_GetVisibleLines(vis_lines);
    for (int r = 0; r < n; r++)
    {
        if (vis_lines[r][0] != '\0')
        {
            Gfx_Text(6, DTV_TEXT_Y + 2 + r * DTV_ROW_H, vis_lines[r], V.font_md ? V.font_md : V.font_sm,
                     th->text, th->bg, GFX_ALIGN_LEFT);
        }
    }

    /* Scrollback indicator thumb on right edge if scrolled up */
    if (V.scroll_back > 0)
    {
        char sbuf[12];
        snprintf(sbuf, sizeof(sbuf), "^%d", V.scroll_back);
        Gfx_Text(DTV_SCR_W - 4, DTV_TEXT_Y + 2, sbuf, V.font_sm, th->warn, th->bg, GFX_ALIGN_RIGHT);
    }

    V.dirty_text = false;
}

static void draw_softkeys(void)
{
    static const char* const labels[5] = { "HOLD", "BORRAR", "SUBIR", "BAJAR", "SALIR" };
    const DigiTextView_Theme* th = &V.th;
    Gfx_Fill(0, DTV_KEY_Y - 2, DTV_SCR_W, DTV_KEY_H + 2, th->bg);

    for (int i = 0; i < 5; i++)
    {
        const int x = 2 + i * (DTV_KEY_W + DTV_KEY_GAP);
        const bool active = (i == 0 && V.hold);
        const uint16_t kbg = active ? th->warn : th->panel;
        const uint16_t kfg = active ? th->bg : th->text;
        Gfx_RRect(x, DTV_KEY_Y, DTV_KEY_W, DTV_KEY_H - 1, 3, kbg);
        Gfx_Text(x + DTV_KEY_W / 2, DTV_KEY_Y + 4, labels[i], V.font_sm, kfg, kbg, GFX_ALIGN_CENTER);
    }

    V.dirty_keys = false;
}

static bool dtv_on_key(uint8_t key, bool hold);

static bool dtv_on_touch(int x, int y, bool hold)
{
    (void)hold;
    if (y >= DTV_KEY_Y && y < DTV_SCR_H)
    {
        static const uint8_t sk_keys[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        int sk = x / (DTV_KEY_W + DTV_KEY_GAP);
        if (sk >= 0 && sk < 5)
        {
            return dtv_on_key(sk_keys[sk], false);
        }
    }
    if (y >= DTV_TEXT_Y && y < DTV_KEY_Y)
    {
        int mid = DTV_TEXT_Y + DTV_TEXT_H / 2;
        DigiTextView_Scroll(y < mid ? 2 : -2);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ Screen callbacks */
static void dtv_enter(void)
{
    if (V.count == 0) { DigiTextView_Init(V.mode); }
    if (!V.font_sm) { V.font_sm = &Gfx_Font10; }
    if (!V.font_md) { V.font_md = &Gfx_Font12; }
    Screen_SetTouchHandler(&DigiTextView_Screen, dtv_on_touch);
    DigiTextView_SyncFromDecoders();
    V.active = true;
    V.dirty_all = true;
}

static void dtv_exit(void)
{
    V.active = false;
}

static void dtv_draw_full(void)
{
    Gfx_Fill(0, 0, DTV_SCR_W, DTV_SCR_H, V.th.bg);
    draw_header();
    draw_tuning();
    draw_text_area();
    draw_softkeys();
    V.dirty_all = false;
}

static void dtv_update(void)
{
    DigiTextView_PollText();
    DigiTextView_SyncFromDecoders();

    if (V.dirty_all) { dtv_draw_full(); return; }
    if (V.dirty_hdr)  { draw_header(); }
    if (V.dirty_tune) { draw_tuning(); }
    if (V.dirty_text) { draw_text_area(); }
    if (V.dirty_keys) { draw_softkeys(); }
}

static bool dtv_on_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key)
    {
    case BUTTON_F1_PRESSED:
        DigiTextView_SetHold(!V.hold);
        return true;
    case BUTTON_F2_PRESSED:
        DigiTextView_Clear();
        return true;
    case BUTTON_F3_PRESSED:
        DigiTextView_Scroll(2);
        return true;
    case BUTTON_F4_PRESSED:
        DigiTextView_Scroll(-2);
        return true;
    case BUTTON_F5_PRESSED:
        if (V.on_exit) { V.on_exit(); }
        return true;
    default:
        return false;
    }
}

static void dtv_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    /* ENC3 (2) scrolls text history */
    if (enc == 2u)
    {
        DigiTextView_Scroll(-delta);
    }
}

const Screen DigiTextView_Screen = {
    "DigiText",
    dtv_enter,
    dtv_exit,
    dtv_draw_full,
    dtv_update,
    dtv_on_key,
    dtv_on_enc
};
