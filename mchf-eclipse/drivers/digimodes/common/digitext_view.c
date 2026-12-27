/* EA2OY fork - Digital text screen view (CW, NAVTEX, PSK, RTTY). GPLv3. Original code.
 *
 * 320x240 layout:
 *   y=0..21   : Header bar (mode badge, WPM/baud, SNR, LOCK/HOLD state)
 *   y=22..53  : Tuning indicator bar (+/-60 Hz) + CW envelope strip
 *   y=54..217 : 8 scrolling lines of decoded text (32-line history buffer)
 *   y=220..239: F1..F5
 * Only what changed is drawn: a line of text, a field of the header, the mark of the tuning bar.
 */
#include "digitext_view.h"
#include "digitext.h"
#include "psk_afc.h"
#include "../cw2/cw2.h"
#include "../navtex/navtex.h"
#include "../navtex/navtex_msg.h"
#include "../../ui/v2/gfx_fonts_gen.h"
#include "../../ui/v2/widgets.h"
#include "../../../hardware/uhsdr_keypad.h"
#include <stdio.h>
#include <string.h>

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
#define DTV_ENV_SAMPLES  64

static const char* const mode_names[DTV_MODE_COUNT] = {
    "CW", "NAVTEX", "PSK31", "PSK63", "PSK125", "RTTY", "DSC"
};

static struct {
    dtv_mode_t         mode;
    const GfxFont*     font_sm;
    const GfxFont*     font_md;
    void               (*on_exit)(void);
    void               (*on_action)(dtv_action_t a, int value);
    uint16_t           cw_target_hz;
    uint16_t           hidden_kinds;           /* NAVTEX */
    uint8_t            nv_band;
    uint32_t           now_min;
    uint32_t           shift_hz;               /* RTTY */

    /* Text line ring buffer */
    char               lines[DTV_HIST_LINES][DTV_LINE_CAP];
    uint8_t            colour[DTV_HIST_LINES]; /* NVM_* */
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

    /* what is on the screen */
    bool               dirty_all, dirty_hdr, dirty_tune, dirty_text, dirty_keys;
    bool               kinds_page;             /* NAVTEX: which warnings to show */
    uint8_t            kinds_sel;
    dtv_mode_t         drawn_mode;
    int                drawn_spd10, drawn_snr, drawn_tune_hz, drawn_mark;
    bool               drawn_lock;
    uint16_t           drawn_cnt[3];
    uint32_t           drawn_line[DTV_VIS_LINES];      /* checksum of each line, 0 = empty */
    int                drawn_back;
    uint8_t            drawn_env[DTV_ENV_SAMPLES];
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
    if (V.scroll_back > 0 && V.scroll_back < V.count - DTV_VIS_LINES) { V.scroll_back++; }   /* reading above: the text stays still */
    const int s = newest_slot();
    V.lines[s][0] = '\0';
    V.colour[s] = NVM_NORMAL;
    V.cur_col = 0;
    V.dirty_text = true;
}

static void append_char(char c, uint8_t colour)
{
    if (c == '\r') { return; }
    if (c == '\n')
    {
        if (V.cur_col > 0) { push_newline(); }          /* no empty lines: there are only eight */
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
    V.colour[s] = colour;
    V.lines[s][V.cur_col] = '\0';
    V.dirty_text = true;
}

void DigiTextView_Init(dtv_mode_t mode)
{
    const GfxFont* fsm = V.font_sm;
    const GfxFont* fmd = V.font_md;
    void (*cb)(void) = V.on_exit;
    void (*act)(dtv_action_t, int) = V.on_action;
    const uint16_t tgt = V.cw_target_hz, hid = V.hidden_kinds;

    if (V.hold) { DigiTextView_SetHold(false); }       /* the decoders must not stay frozen */
    memset(&V, 0, sizeof(V));
    V.mode = (mode < DTV_MODE_COUNT) ? mode : DTV_MODE_CW;
    V.font_sm = fsm;
    V.font_md = fmd;
    V.on_exit = cb;
    V.on_action = act;
    V.cw_target_hz = tgt ? tgt : 700u;
    V.hidden_kinds = hid;
    V.count = 1;
    V.dirty_all = true;
    NavtexMsg_Reset();
    NavtexMsg_SetHidden(hid);
    DigiTextView_SyncFromDecoders();
}

void DigiTextView_SetMode(dtv_mode_t mode)
{
    if (mode >= DTV_MODE_COUNT) { return; }
    if (V.mode != mode)
    {
        V.mode = mode;
        V.dirty_all = true;
    }
}

dtv_mode_t DigiTextView_Mode(void) { return V.mode; }

void DigiTextView_SetFonts(const GfxFont* font_sm, const GfxFont* font_md)
{
    V.font_sm = font_sm;
    V.font_md = font_md;
    V.dirty_all = true;
}

void DigiTextView_SetExitCallback(void (*on_exit)(void))
{
    V.on_exit = on_exit;
}

void DigiTextView_SetActionCallback(void (*on_action)(dtv_action_t a, int value)) { V.on_action = on_action; }
void DigiTextView_SetCwTarget(uint16_t hz) { V.cw_target_hz = hz; }
void DigiTextView_SetNavtex(uint8_t band, uint32_t now_min) { V.nv_band = band; V.now_min = now_min; }

void DigiTextView_SetHiddenKinds(uint16_t mask)
{
    V.hidden_kinds = mask;
    NavtexMsg_SetHidden(mask);
}

void DigiTextView_SetRtty(float baud, uint32_t shift_hz)
{
    if (V.shift_hz != shift_hz) { V.shift_hz = shift_hz; V.dirty_tune = true; }
    DigiTextView_SetMetrics(baud, 0, 0.0f, false);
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
    if (tuning_hz != V.drawn_tune_hz)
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
        const int off = Cw2_IsLocked() ? (int)(thz - (float)V.cw_target_hz + (thz >= (float)V.cw_target_hz ? 0.5f : -0.5f)) : 0;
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
        V.drawn_mode = DTV_MODE_COUNT;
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
    V.dirty_keys = true;
}

static int scroll_max(void) { return V.count > DTV_VIS_LINES ? V.count - DTV_VIS_LINES : 0; }

void DigiTextView_Scroll(int delta_lines)
{
    const int max_back = scroll_max();
    int nb = V.scroll_back + delta_lines;
    if (nb < 0) { nb = 0; }
    if (nb > max_back) { nb = max_back; }
    if (nb != V.scroll_back)
    {
        V.scroll_back = nb;
        V.dirty_text = true;
        V.dirty_keys = true;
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
            if (V.mode == DTV_MODE_NAVTEX) { NavtexMsg_Put(buf[i], V.nv_band, V.now_min, append_char); }
            else                           { append_char(buf[i], NVM_NORMAL); }
        }
    }
}

/* slot of visible line r, or -1 */
static int visible_slot(int r)
{
    const int vis = (V.count < DTV_VIS_LINES) ? V.count : DTV_VIS_LINES;
    if (r >= vis) { return -1; }
    const int back = (V.scroll_back > scroll_max()) ? scroll_max() : V.scroll_back;
    return (V.head + (V.count - vis) - back + r) % DTV_HIST_LINES;
}

int DigiTextView_GetVisibleLines(char out[DTV_VIS_LINES][DTV_LINE_CAP])
{
    if (V.count <= 0) { return 0; }
    const int vis = (V.count < DTV_VIS_LINES) ? V.count : DTV_VIS_LINES;

    for (int r = 0; r < vis; r++)
    {
        memcpy(out[r], V.lines[visible_slot(r)], DTV_LINE_CAP);
    }
    for (int r = vis; r < DTV_VIS_LINES; r++)
    {
        out[r][0] = '\0';
    }
    return vis;
}

/* ------------------------------------------------------------------ rendering */
static bool has_speed_key(void) { return V.mode == DTV_MODE_RTTY || (V.mode >= DTV_MODE_PSK31 && V.mode <= DTV_MODE_PSK125); }
static bool can_center(void)    { return V.locked && V.tuning_hz != 0 && V.mode != DTV_MODE_RTTY; }

static void draw_header(bool full)
{
    const GfxTheme* t = Gfx_Theme();
    if (full) {
        Gfx_Fill(0, DTV_HDR_Y, DTV_SCR_W, DTV_HDR_H, t->panel);
        Gfx_Fill(0, DTV_HDR_Y + DTV_HDR_H, DTV_SCR_W, DTV_TUNE_Y - DTV_HDR_H, t->bg);
        /* a label only where a touch does something: next speed, or the kinds of warning */
        if (has_speed_key() || V.mode == DTV_MODE_NAVTEX) {
            (void)Widget_PillState(3, 3, 16, mode_names[V.mode], V.font_sm, WPILL_ACCENT, t->panel);
        } else {
            Gfx_Text(6, 5, mode_names[V.mode], V.font_sm, t->accent, t->panel, GFX_ALIGN_LEFT);
        }
    }

    char b[24];
    if (V.mode == DTV_MODE_NAVTEX) {
        NavtexMsg_Counts(&V.drawn_cnt[0], &V.drawn_cnt[1], &V.drawn_cnt[2]);
        snprintf(b, sizeof(b), "%u avisos", (unsigned)V.drawn_cnt[0]);
    } else if (V.mode == DTV_MODE_CW) {
        snprintf(b, sizeof(b), "%d PPM", (int)(V.speed + 0.5f));
    } else {
        const int bd10 = (int)(V.speed * 10.0f + 0.5f);
        if ((bd10 % 10) == 0) { snprintf(b, sizeof(b), "%d Bd", bd10 / 10); }
        else                  { snprintf(b, sizeof(b), "%d.%d Bd", bd10 / 10, bd10 % 10); }
    }
    if (has_speed_key()) {
        const int w = Widget_PillState(66, 3, 16, b, V.font_sm, WPILL_ON, t->panel);
        Gfx_Fill(66 + w, 3, 68 - w, 16, t->panel);
    } else {
        Gfx_TextFixedField(66, 5, 68, b, V.font_sm, t->text, t->panel, GFX_ALIGN_LEFT);
    }

    const int snr_i = (int)(V.snr_db + (V.snr_db >= 0.0f ? 0.5f : -0.5f));
    if (V.mode == DTV_MODE_DSC)       { snprintf(b, sizeof(b), "CAL. %d%%", snr_i); }   /* how clean the bits are */
    else if (V.mode == DTV_MODE_RTTY) { b[0] = '\0'; }
    else                              { snprintf(b, sizeof(b), "SNR %d dB", snr_i); }
    Gfx_TextFixedField(138, 5, 90, b, V.font_sm, t->text_dim, t->panel, GFX_ALIGN_LEFT);

    if (full || V.locked != V.drawn_lock) {
        const char* s = V.hold ? "PAUSA" : V.mode == DTV_MODE_RTTY ? "EN MARCHA" : V.locked ? "SENAL" : "ESPERA";
        const uint8_t st = V.hold ? WPILL_WARN : (V.locked || V.mode == DTV_MODE_RTTY) ? WPILL_OK : WPILL_OFF;
        const int w = Widget_PillWidth(s, V.font_sm);
        Gfx_Fill(232, 3, DTV_SCR_W - 3 - w - 232, 16, t->panel);
        (void)Widget_PillState(DTV_SCR_W - 3 - w, 3, 16, s, V.font_sm, st, t->panel);
    }
    V.drawn_mode = V.mode;
    V.drawn_spd10 = (int)(V.speed * 10.0f + 0.5f);
    V.drawn_snr = snr_i;
    V.drawn_lock = V.locked;
    V.dirty_hdr = false;
}

#define BAR_X 8
#define BAR_Y (DTV_TUNE_Y + 8)
#define BAR_H 14
#define ENV_X 216
#define ENV_Y (DTV_TUNE_Y + 3)
#define ENV_W 98
#define ENV_H 24

static void draw_tuning(bool full)
{
    const GfxTheme* t = Gfx_Theme();
    char b[40];
    if (full) { Gfx_Fill(0, DTV_TUNE_Y, DTV_SCR_W, DTV_TUNE_H, t->panel_alt); }
    V.drawn_tune_hz = V.tuning_hz;
    V.dirty_tune = false;
    if (V.mode == DTV_MODE_RTTY) {
        snprintf(b, sizeof(b), "SEPARACION %lu Hz", (unsigned long)V.shift_hz);
        Gfx_TextFixedField(8, DTV_TUNE_Y + 9, 200, b, V.font_sm, t->text, t->panel_alt, GFX_ALIGN_LEFT);
        if (full) { (void)Widget_PillState(262, DTV_TUNE_Y + 7, 16, "CAMBIA", V.font_sm, WPILL_ON, t->panel_alt); }
        return;
    }
    const int w = (V.mode == DTV_MODE_CW) ? 140 : 220, mid = BAR_X + w / 2;
    int off = V.tuning_hz;
    if (off > 60)  { off = 60; }
    if (off < -60) { off = -60; }
    const int px = mid + (off * (w / 2 - 4)) / 60 - 3;
    if (full) { Gfx_Fill(BAR_X, BAR_Y, w, BAR_H, t->bg); }
    else if (px != V.drawn_mark) { Gfx_Fill(V.drawn_mark, BAR_Y + 2, 6, BAR_H - 4, t->bg); }
    Gfx_Fill(mid, BAR_Y, 2, BAR_H, t->text_dim);
    Gfx_Fill(px, BAR_Y + 2, 6, BAR_H - 4, !V.locked ? t->text_dim : (off >= -8 && off <= 8) ? t->ok : t->warn);
    V.drawn_mark = px;
    if (V.mode == DTV_MODE_CW) { snprintf(b, sizeof(b), "%d Hz", (int)V.cw_target_hz + V.tuning_hz); }
    else                       { snprintf(b, sizeof(b), "%+d Hz", V.tuning_hz); }
    Gfx_TextFixedField(BAR_X + w + 6, DTV_TUNE_Y + 9, V.mode == DTV_MODE_CW ? 56 : 80, b, V.font_sm, t->text, t->panel_alt, GFX_ALIGN_LEFT);
}

/* CW: the last dots and dashes, by rows (24 LCD windows) and only when they moved */
static void draw_envelope(bool full)
{
    uint8_t env[DTV_ENV_SAMPLES];
    if (V.mode != DTV_MODE_CW) { return; }
    (void)Cw2_GetEnvelope(env, DTV_ENV_SAMPLES);
    if (!full && memcmp(env, V.drawn_env, sizeof(env)) == 0) { return; }
    memcpy(V.drawn_env, env, sizeof(env));
    const GfxTheme* t = Gfx_Theme();
    for (int r = 0; r < ENV_H; r++) {
        uint16_t row[ENV_W];
        for (int c = 0; c < ENV_W; c++) {
            const int i = (c - 2) * DTV_ENV_SAMPLES / 94;
            const int h = (c >= 2 && i < DTV_ENV_SAMPLES) ? env[i] * (ENV_H - 2) / 255 : 0;
            row[c] = (ENV_H - 1 - r) <= h && h > 0 && r < ENV_H - 1 ? t->ok : t->bg;
        }
        Gfx_Blit(ENV_X, ENV_Y + r, ENV_W, 1, row);
    }
}

static uint32_t line_sum(int slot)
{
    if (slot < 0 || V.lines[slot][0] == '\0') { return 0u; }
    uint32_t h = 2166136261u ^ V.colour[slot];
    for (const char* p = V.lines[slot]; *p; p++) { h = (h ^ (uint8_t)*p) * 16777619u; }
    return h | 1u;
}

static void draw_text_area(bool full)
{
    const GfxTheme* t = Gfx_Theme();
    const uint16_t colours[4] = { t->text, t->text_dim, t->warn, t->alert };
    if (full) { Gfx_Fill(0, DTV_TUNE_Y + DTV_TUNE_H, DTV_SCR_W, DTV_KEY_Y - DTV_TUNE_Y - DTV_TUNE_H, t->bg); }
    for (int r = 0; r < DTV_VIS_LINES; r++) {
        const int slot = visible_slot(r);
        const uint32_t sum = line_sum(slot);
        if (!full && sum == V.drawn_line[r] && !(r == 0 && V.scroll_back != V.drawn_back)) { continue; }
        V.drawn_line[r] = sum;
        Gfx_TextFixedField(6, DTV_TEXT_Y + 2 + r * DTV_ROW_H, DTV_SCR_W - 8, slot >= 0 ? V.lines[slot] : "", V.font_md,
                           colours[slot >= 0 ? V.colour[slot] & 3u : 0u], t->bg, GFX_ALIGN_LEFT);
    }
    if (V.scroll_back > 0 && (full || V.scroll_back != V.drawn_back)) {        /* lines below that are not seen */
        char b[12];
        snprintf(b, sizeof(b), "-%d", V.scroll_back);
        Gfx_TextFixedField(DTV_SCR_W - 30, DTV_TEXT_Y + 2, 28, b, V.font_sm, t->warn, t->bg, GFX_ALIGN_RIGHT);
    }
    V.drawn_back = V.scroll_back;
    V.dirty_text = false;
}

/* --- NAVTEX: which kinds of warning are shown --- */
#define KIND_X(i) (4 + ((i) / 7) * 158)
#define KIND_Y(i) (30 + ((i) % 7) * 26)
#define KIND_W    154
#define KIND_H    23

static void draw_kind(int i)
{
    const GfxTheme* t = Gfx_Theme();
    const bool on = NavtexMsg_KindAlways(i) || !((V.hidden_kinds >> i) & 1u), sel = i == V.kinds_sel;
    const uint16_t bg = on ? t->pill_on : t->pill_off, fg = on ? t->pill_text : t->text_dim;
    char b[8];
    Gfx_RRectAA(KIND_X(i), KIND_Y(i), KIND_W, KIND_H, 4, sel ? t->accent : bg, t->bg);
    if (sel) { Gfx_RRectAA(KIND_X(i) + 2, KIND_Y(i) + 2, KIND_W - 4, KIND_H - 4, 3, bg, t->accent); }
    snprintf(b, sizeof(b), "%c", NavtexMsg_KindLetter(i));
    Gfx_Text(KIND_X(i) + 7, KIND_Y(i) + 6, b, V.font_sm, on ? t->pill_text : t->text_dim, bg, GFX_ALIGN_LEFT);
    Gfx_Text(KIND_X(i) + 21, KIND_Y(i) + 6, NavtexMsg_KindName(i), V.font_sm, fg, bg, GFX_ALIGN_LEFT);
    Gfx_Text(KIND_X(i) + KIND_W - 6, KIND_Y(i) + 6, NavtexMsg_KindAlways(i) ? "SIEMPRE" : on ? "SI" : "NO", V.font_sm, fg, bg, GFX_ALIGN_RIGHT);
}

static void draw_kinds(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, DTV_SCR_W, DTV_HDR_H, t->panel);
    Gfx_Fill(0, DTV_HDR_H, DTV_SCR_W, DTV_KEY_Y - DTV_HDR_H, t->bg);
    Gfx_Text(6, 5, "AVISOS A MOSTRAR", V.font_md, t->accent, t->panel, GFX_ALIGN_LEFT);
    for (int i = 0; i < NVM_KINDS; i++) { draw_kind(i); }
}

static void toggle_kind(int i)
{
    const int old = V.kinds_sel;
    V.kinds_sel = (uint8_t)i;
    if (!NavtexMsg_KindAlways(i)) {
        DigiTextView_SetHiddenKinds((uint16_t)(V.hidden_kinds ^ (1u << i)));
        if (V.on_action) { V.on_action(DTV_ACT_KINDS, V.hidden_kinds); }
    }
    if (old != i) { draw_kind(old); }
    draw_kind(i);
}

static void draw_softkeys(void)
{
    if (V.kinds_page) {
        Widget_SoftKey(0, "TODOS", WKEY_NORMAL, V.font_md);
        Widget_SoftKey(1, "OLVIDAR", WKEY_NORMAL, V.font_md);
        Widget_SoftKey(2, "SI / NO", WKEY_NORMAL, V.font_md);
        Widget_SoftKey(3, "", WKEY_DISABLED, V.font_md);
        Widget_SoftKey(4, "VOLVER", WKEY_NORMAL, V.font_md);
    } else {
        Widget_SoftKey(0, "PAUSA", V.hold ? WKEY_ACTIVE : WKEY_NORMAL, V.font_md);
        Widget_SoftKey(1, V.mode == DTV_MODE_NAVTEX ? "AVISOS" : "BORRAR", WKEY_NORMAL, V.font_md);
        Widget_SoftKey(2, "SUBIR", V.scroll_back < scroll_max() ? WKEY_NORMAL : WKEY_DISABLED, V.font_md);
        Widget_SoftKey(3, "BAJAR", V.scroll_back > 0 ? WKEY_NORMAL : WKEY_DISABLED, V.font_md);
        Widget_SoftKey(4, "SALIR", WKEY_NORMAL, V.font_md);
    }
    V.dirty_keys = false;
}

static void show_kinds(bool on)
{
    V.kinds_page = on;
    V.dirty_all = true;
}

static bool dtv_on_key(uint8_t key, bool hold);

static bool dtv_on_touch(int x, int y, bool hold)
{
    if (y >= DTV_KEY_Y && y < DTV_SCR_H) {
        static const uint8_t sk_keys[5] = {
            BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
        };
        const int sk = x / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return sk >= 0 && sk < 5 && dtv_on_key(sk_keys[sk], hold);
    }
    if (V.kinds_page) {
        for (int i = 0; i < NVM_KINDS; i++) {
            if (x >= KIND_X(i) && x < KIND_X(i) + KIND_W && y >= KIND_Y(i) && y < KIND_Y(i) + KIND_H) { toggle_kind(i); return true; }
        }
        return false;
    }
    if (y < DTV_TUNE_Y) {
        if (x >= 228) { DigiTextView_SetHold(!V.hold); return true; }
        if (x < 138 && V.mode == DTV_MODE_NAVTEX) { show_kinds(true); return true; }
        if (x < 138 && has_speed_key() && V.on_action) { V.on_action(x < 66 ? DTV_ACT_MODE : DTV_ACT_SPEED, 0); return true; }
        return false;
    }
    if (y < DTV_TEXT_Y) {
        if (!V.on_action) { return false; }
        if (V.mode == DTV_MODE_RTTY) { V.on_action(DTV_ACT_SHIFT, 0); return true; }
        if (can_center()) { V.on_action(DTV_ACT_CENTER, V.tuning_hz); return true; }
        return false;
    }
    DigiTextView_Scroll(y < DTV_TEXT_Y + DTV_TEXT_H / 2 ? 2 : -2);
    return true;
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
    V.kinds_page = false;
    DigiTextView_SetHold(false);
}

static void dtv_draw_full(void)
{
    if (V.kinds_page) {
        draw_kinds();
    } else {
        draw_header(true);
        draw_tuning(true);
        draw_envelope(true);
        draw_text_area(true);
    }
    Gfx_Fill(0, DTV_KEY_Y, DTV_SCR_W, DTV_SCR_H - DTV_KEY_Y, Gfx_Theme()->bg);
    draw_softkeys();
    V.dirty_all = false;
}

static void dtv_update(void)
{
    const int max0 = scroll_max();
    DigiTextView_PollText();
    DigiTextView_SyncFromDecoders();
    if (max0 != scroll_max()) { V.dirty_keys = true; }

    if (V.dirty_all) { dtv_draw_full(); return; }
    if (V.kinds_page) { if (V.dirty_keys) { draw_softkeys(); } return; }
    if (V.mode == DTV_MODE_NAVTEX) {
        uint16_t c[3];
        NavtexMsg_Counts(&c[0], &c[1], &c[2]);
        if (c[0] != V.drawn_cnt[0]) { V.dirty_hdr = true; }
    }
    if (V.dirty_hdr)  { draw_header(V.mode != V.drawn_mode); }
    if (V.dirty_tune) { draw_tuning(false); }
    draw_envelope(false);
    if (V.dirty_text) { draw_text_area(false); }
    if (V.dirty_keys) { draw_softkeys(); }
}

static bool dtv_on_key(uint8_t key, bool hold)
{
    if (V.kinds_page) {
        switch (key) {
        case BUTTON_F1_PRESSED:
            DigiTextView_SetHiddenKinds(0u);
            if (V.on_action) { V.on_action(DTV_ACT_KINDS, 0); }
            V.dirty_all = true;
            return true;
        case BUTTON_F2_PRESSED:                      /* show again the warnings already received */
            NavtexMsg_Forget();
            show_kinds(false);
            return true;
        case BUTTON_F3_PRESSED: toggle_kind(V.kinds_sel); return true;
        case BUTTON_F4_PRESSED: return true;
        case BUTTON_F5_PRESSED: show_kinds(false); return true;
        default: return false;
        }
    }
    switch (key)
    {
    case BUTTON_F1_PRESSED:
        DigiTextView_SetHold(!V.hold);
        return true;
    case BUTTON_F2_PRESSED:
        if (V.mode == DTV_MODE_NAVTEX && !hold) { show_kinds(true); }
        else                                    { DigiTextView_Clear(); }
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

/* the dial tunes the radio (UiV2_OnEnc); the other two knobs move the text, or the mark */
static void dtv_on_enc(uint8_t enc, int delta)
{
    if (delta == 0 || (enc != 1u && enc != 2u)) { return; }
    if (V.kinds_page) {
        const int old = V.kinds_sel;
        V.kinds_sel = (uint8_t)((old + (delta > 0 ? 1 : NVM_KINDS - 1)) % NVM_KINDS);
        draw_kind(old);
        draw_kind(V.kinds_sel);
        return;
    }
    DigiTextView_Scroll(-delta);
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
