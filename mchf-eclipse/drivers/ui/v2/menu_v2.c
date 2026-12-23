/* EA2OY fork - UI v2 full-screen Menu renderer & navigator over UHSDR MenuDescriptor model. GPLv3. */
#ifndef GFX_SIM
#include "gfx_lcd.h"   /* core headers BEFORE any <stdbool.h> user: bool layout, see uhsdr_types.h */
#endif
#include "menu_v2.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "widgets.h"

#include <stdio.h>
#include <string.h>

#ifndef GFX_SIM
#include "gfx_lcd.h"
#include "uhsdr_keypad.h"
#include "ui_rotary.h"
_Static_assert((int)UIV2_KEY_F1 == (int)BUTTON_F1_PRESSED, "F1 key ID mismatch");
_Static_assert((int)UIV2_KEY_F2 == (int)BUTTON_F2_PRESSED, "F2 key ID mismatch");
_Static_assert((int)UIV2_KEY_F3 == (int)BUTTON_F3_PRESSED, "F3 key ID mismatch");
_Static_assert((int)UIV2_KEY_F4 == (int)BUTTON_F4_PRESSED, "F4 key ID mismatch");
_Static_assert((int)UIV2_KEY_F5 == (int)BUTTON_F5_PRESSED, "F5 key ID mismatch");
_Static_assert((int)UIV2_ENC1 == (int)ENC1, "ENC1 ID mismatch");
_Static_assert((int)UIV2_ENC2 == (int)ENC2, "ENC2 ID mismatch");
_Static_assert((int)UIV2_ENC3 == (int)ENC3, "ENC3 ID mismatch");
_Static_assert((int)UIV2_ENCFREQ == (int)ENCFREQ, "ENCFREQ ID mismatch");
#endif

/* UHSDR RGB565 colour constants (from ui_lcd_hy28.h) */
#define UHSDR_CLR_WHITE   0xFFFFu
#define UHSDR_CLR_BLACK   0x0000u
#define UHSDR_CLR_GREY    0xBDF5u
#define UHSDR_CLR_BLUE    0x529Fu
#define UHSDR_CLR_BLUE2   0x051Fu
#define UHSDR_CLR_RED     0xF9C7u
#define UHSDR_CLR_RED_RAW 0xF800u
#define UHSDR_CLR_RED2    0xFC10u
#define UHSDR_CLR_RED3    0xFE18u
#define UHSDR_CLR_MAGENTA 0xF99Fu
#define UHSDR_CLR_GREEN   0x07E0u
#define UHSDR_CLR_CYAN    0x7FFFu
#define UHSDR_CLR_YELLOW  0xFFE4u
#define UHSDR_CLR_YEL_RAW 0xFFE0u
#define UHSDR_CLR_ORANGE  0xFD44u
#define UHSDR_CLR_CREAM   0xEF3Au
#define UHSDR_CLR_GREY1   0x8410u
#define UHSDR_CLR_GREY2   0xC618u
#define UHSDR_CLR_GREY3   0xA555u
#define UHSDR_CLR_GREY4   0x4208u
#define UHSDR_CLR_GREY5   0x630Cu
#define UHSDR_CLR_GREY6   0x7BEFu

#define ROW_TEXT_X        6
#define ROW_LABEL_W       204
#define ROW_GAP_W         4
#define ROW_VAL_X         (ROW_TEXT_X + ROW_LABEL_W + ROW_GAP_W) /* 214 */
#define ROW_VAL_W         94
#define ROW_RIGHT_PAD     7
#define ROW_CONTENT_W     315 /* x = 0..314; x = 315..319 reserved for scroll bar */
#define SCROLL_X          316
#define SCROLL_W          4

#define HEADER_CRUMB_MAX_W 250
#define MOD_BITSET_BYTES   32  /* covers item IDs 0..255 */

typedef struct {
    uint16_t group_id;
    int16_t  selected;
    int16_t  first;
    char     title[28];
} MenuNavFrame;

typedef struct {
    bool     valid;
    uint8_t  kind;
    bool     selected;
    bool     modified;
    uint8_t  clr;
    char     label[40];
    char     val[28];
} RowCache;

static struct {
    MenuV2Backend backend;
    bool          initialized;
    bool          active;
    bool          need_full;

    /* Navigation stack */
    MenuNavFrame  stack[MENUV2_MAX_DEPTH];
    int           depth;          /* 0 = at root */
    uint16_t      cur_group;
    char          cur_title[28];

    /* Visible entries inside current group (raw indices into backend) */
    uint16_t      vis_raw[MENUV2_MAX_GROUP_ENTRIES];
    int           vis_count;
    int           selected;       /* index in 0..vis_count-1 */
    int           first;          /* top visible row index */

    /* Per-session modified item tracking (item number 0..255) */
    uint8_t       mod_bits[MOD_BITSET_BYTES];

    /* Transient footer message */
    bool          has_footer_override;
    char          footer_override[64];
    MenuV2Color_t footer_override_clr;

    /* Draw caches for differential updates */
    char          drawn_crumb[64];
    char          drawn_counter[24];
    char          drawn_footer[64];
    uint8_t       drawn_footer_clr;
    int16_t       drawn_scroll_first;
    int16_t       drawn_scroll_count;
    uint8_t       drawn_sk[WIDGET_SOFTKEY_COUNT];
    RowCache      drawn_rows[MENUV2_VISIBLE_ROWS];
} s_menu;

/* ---------- string & colour utilities ---------- */

static void copy_str(char* dst, int cap, const char* src)
{
    if (cap <= 0) { return; }
    if (!src) { dst[0] = '\0'; return; }
    int i = 0;
    while (src[i] != '\0' && i < cap - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void copy_trimmed(char* dst, int cap, const char* src)
{
    if (cap <= 0) { return; }
    if (!src) { dst[0] = '\0'; return; }
    while (*src == ' ') { src++; }
    copy_str(dst, cap, src);
    int len = (int)strlen(dst);
    while (len > 0 && dst[len - 1] == ' ') {
        dst[--len] = '\0';
    }
}

MenuV2Color_t MenuV2_MapUhsdrColor(uint32_t uhsdr_clr)
{
    switch (uhsdr_clr) {
    case UHSDR_CLR_GREEN:
        return MENUV2_CLR_OK;
    case UHSDR_CLR_RED:
    case UHSDR_CLR_RED_RAW:
    case UHSDR_CLR_RED2:
    case UHSDR_CLR_RED3:
        return MENUV2_CLR_ALERT;
    case UHSDR_CLR_ORANGE:
    case UHSDR_CLR_YELLOW:
    case UHSDR_CLR_YEL_RAW:
        return MENUV2_CLR_WARN;
    case UHSDR_CLR_BLUE:
    case UHSDR_CLR_BLUE2:
    case UHSDR_CLR_CYAN:
    case UHSDR_CLR_MAGENTA:
        return MENUV2_CLR_ACCENT;
    case UHSDR_CLR_GREY:
    case UHSDR_CLR_GREY1:
    case UHSDR_CLR_GREY2:
    case UHSDR_CLR_GREY3:
    case UHSDR_CLR_GREY4:
    case UHSDR_CLR_GREY5:
    case UHSDR_CLR_GREY6:
    case UHSDR_CLR_BLACK:
        return MENUV2_CLR_DIM;
    case UHSDR_CLR_WHITE:
    case UHSDR_CLR_CREAM:
        return MENUV2_CLR_NORMAL;
    default:
        return MENUV2_CLR_ACCENT;
    }
}

static uint16_t theme_color_for_tag(MenuV2Color_t tag, const GfxTheme* t)
{
    switch (tag) {
    case MENUV2_CLR_ACCENT: return t->accent;
    case MENUV2_CLR_OK:     return t->ok;
    case MENUV2_CLR_WARN:   return t->warn;
    case MENUV2_CLR_ALERT:  return t->alert;
    case MENUV2_CLR_DIM:    return t->text_dim;
    default:                return t->text;
    }
}

static bool is_item_modified(uint16_t number)
{
    if (number >= MOD_BITSET_BYTES * 8) { return false; }
    return (s_menu.mod_bits[number >> 3] & (uint8_t)(1u << (number & 7))) != 0;
}

static void set_item_modified(uint16_t number, bool mod)
{
    if (number >= MOD_BITSET_BYTES * 8) { return; }
    if (mod) {
        s_menu.mod_bits[number >> 3] |= (uint8_t)(1u << (number & 7));
    } else {
        s_menu.mod_bits[number >> 3] &= (uint8_t)~(1u << (number & 7));
    }
}

/* ---------- backend navigation helpers ---------- */

static bool read_entry_at_vis(int vis_idx, MenuV2Entry* out)
{
    if (!s_menu.backend.get_entry || vis_idx < 0 || vis_idx >= s_menu.vis_count) {
        return false;
    }
    return s_menu.backend.get_entry(s_menu.backend.ctx, s_menu.cur_group,
                                     (int)s_menu.vis_raw[vis_idx], out);
}

static bool is_selectable_kind(uint16_t kind)
{
    return kind == MENUV2_KIND_ITEM || kind == MENUV2_KIND_GROUP ||
           kind == MENUV2_KIND_INFO || kind == MENUV2_KIND_TEXT;
}

static void rebuild_visible_list(void)
{
    s_menu.vis_count = 0;
    if (!s_menu.backend.get_entry) { return; }

    MenuV2Entry e;
    for (int raw = 0; raw < 512 && s_menu.vis_count < MENUV2_MAX_GROUP_ENTRIES; raw++) {
        memset(&e, 0, sizeof(e));
        if (!s_menu.backend.get_entry(s_menu.backend.ctx, s_menu.cur_group, raw, &e)) {
            break;
        }
        if (e.kind == MENUV2_KIND_STOP) { break; }
        if (!e.enabled) { continue; }
        s_menu.vis_raw[s_menu.vis_count++] = (uint16_t)raw;
    }

    if (s_menu.vis_count == 0) {
        s_menu.selected = 0;
        s_menu.first = 0;
        return;
    }
    if (s_menu.selected >= s_menu.vis_count) { s_menu.selected = s_menu.vis_count - 1; }
    if (s_menu.selected < 0) { s_menu.selected = 0; }
    /* Ensure selected points to a selectable entry if possible */
    for (int step = 0; step < s_menu.vis_count; step++) {
        MenuV2Entry cur;
        int idx = (s_menu.selected + step) % s_menu.vis_count;
        if (read_entry_at_vis(idx, &cur) && is_selectable_kind(cur.kind)) {
            s_menu.selected = idx;
            break;
        }
    }
    if (s_menu.selected < s_menu.first) { s_menu.first = s_menu.selected; }
    if (s_menu.selected >= s_menu.first + MENUV2_VISIBLE_ROWS) {
        s_menu.first = s_menu.selected - MENUV2_VISIBLE_ROWS + 1;
    }
    if (s_menu.first > s_menu.vis_count - MENUV2_VISIBLE_ROWS) {
        s_menu.first = s_menu.vis_count - MENUV2_VISIBLE_ROWS;
    }
    if (s_menu.first < 0) { s_menu.first = 0; }
}

static void build_breadcrumb(char* out, int cap)
{
    const char* root = (s_menu.backend.root_title && s_menu.backend.root_title[0])
                       ? s_menu.backend.root_title : "MENU";
    if (s_menu.depth <= 0) {
        copy_str(out, cap, root);
        return;
    }

    /* Try full path first, then drop oldest segments with ".. > " if wider than HEADER_CRUMB_MAX_W */
    for (int start = 0; start <= s_menu.depth; start++) {
        out[0] = '\0';
        int pos = 0;
        if (start == 0) {
            pos += snprintf(out + pos, (size_t)(cap - pos), "%s", root);
        } else {
            pos += snprintf(out + pos, (size_t)(cap - pos), "..");
        }
        for (int i = start + 1; i < s_menu.depth && pos < cap - 1; i++) {
            pos += snprintf(out + pos, (size_t)(cap - pos), " > %s", s_menu.stack[i].title);
        }
        if (pos < cap - 1) {
            snprintf(out + pos, (size_t)(cap - pos), " > %s", s_menu.cur_title);
        }
        if (Gfx_TextWidth(out, &Gfx_Font12) <= HEADER_CRUMB_MAX_W) {
            return;
        }
    }
    copy_str(out, cap, s_menu.cur_title);
}

static void evaluate_entry_display(const MenuV2Entry* e, MenuV2Mode_t mode, int vrow, int var,
                                   char* val_out, int val_cap, MenuV2Color_t* clr_out, bool* mod_out)
{
    val_out[0] = '\0';
    *clr_out = MENUV2_CLR_NORMAL;
    *mod_out = false;

    if (e->kind == MENUV2_KIND_GROUP) {
        copy_str(val_out, val_cap, ">");
        *clr_out = MENUV2_CLR_ACCENT;
        return;
    }
    if (e->kind == MENUV2_KIND_INFO) {
        uint32_t clr = UHSDR_CLR_WHITE;
        const char* s = s_menu.backend.eval_info
                        ? s_menu.backend.eval_info(s_menu.backend.ctx, e->number, &clr)
                        : "n/a";
        copy_trimmed(val_out, val_cap, s ? s : "");
        *clr_out = MenuV2_MapUhsdrColor(clr);
        return;
    }
    if (e->kind == MENUV2_KIND_ITEM && s_menu.backend.eval_item) {
        char options[36];
        const char* txt_ptr = NULL;
        uint32_t clr = UHSDR_CLR_WHITE;
        options[0] = '\0';
        s_menu.backend.eval_item(s_menu.backend.ctx, e->number, mode, vrow, var,
                                 options, (int)sizeof(options), &txt_ptr, &clr);
        const char* src = txt_ptr ? txt_ptr : options;
        copy_trimmed(val_out, val_cap, src);
        *clr_out = MenuV2_MapUhsdrColor(clr);
        *mod_out = is_item_modified(e->number);
        return;
    }
}

/* ---------- drawing primitives (differential) ---------- */

static void draw_header(bool force)
{
    const GfxTheme* t = Gfx_Theme();
    char crumb[64];
    char counter[24];
    build_breadcrumb(crumb, (int)sizeof(crumb));
    if (s_menu.vis_count > 0) {
        snprintf(counter, sizeof(counter), "%u/%u",
                 (unsigned)(s_menu.selected + 1) & 0xFFFu,
                 (unsigned)s_menu.vis_count & 0xFFFu);
    } else {
        copy_str(counter, (int)sizeof(counter), "0/0");
    }

    if (force) {
        Gfx_Fill(0, MENUV2_HEADER_Y, GFX_SCR_W, MENUV2_HEADER_H - 1, t->panel);
        Gfx_HLine(0, MENUV2_HEADER_Y + MENUV2_HEADER_H - 1, GFX_SCR_W, t->accent);
    }
    if (force || strcmp(crumb, s_menu.drawn_crumb) != 0) {
        int ty = MENUV2_HEADER_Y + (MENUV2_HEADER_H - 1 - Gfx_Font12.height) / 2;
        Gfx_TextFixedField(6, ty, HEADER_CRUMB_MAX_W + 4, crumb, &Gfx_Font12,
                           t->accent, t->panel, GFX_ALIGN_LEFT);
        copy_str(s_menu.drawn_crumb, (int)sizeof(s_menu.drawn_crumb), crumb);
    }
    if (force || strcmp(counter, s_menu.drawn_counter) != 0) {
        int ty = MENUV2_HEADER_Y + (MENUV2_HEADER_H - 1 - Gfx_Font10.height) / 2;
        Gfx_TextFixedField(262, ty, 52, counter, &Gfx_Font10,
                           t->text_dim, t->panel, GFX_ALIGN_RIGHT);
        copy_str(s_menu.drawn_counter, (int)sizeof(s_menu.drawn_counter), counter);
    }
}

static void paint_row_value_field(int vrow, uint16_t row_bg, bool selected, bool modified,
                                  MenuV2Color_t clr_tag, const char* val)
{
    const GfxTheme* t = Gfx_Theme();
    int y = MENUV2_LIST_Y + vrow * MENUV2_ROW_H;
    int ty = y + (MENUV2_ROW_H - Gfx_Font12.height) / 2;

    if (selected && (clr_tag == MENUV2_CLR_ALERT || clr_tag == MENUV2_CLR_WARN)) {
        /* Keep transient status/warning visible as a high-contrast pill inside the selected row */
        uint16_t pbg = (clr_tag == MENUV2_CLR_ALERT) ? t->alert : t->warn;
        uint16_t pfg = (clr_tag == MENUV2_CLR_ALERT) ? t->pill_text : t->on_accent;
        int pw = Widget_PillWidth(val, &Gfx_Font12);
        if (pw > ROW_VAL_W) { pw = ROW_VAL_W; }
        int px = ROW_VAL_X + ROW_VAL_W - pw;
        Gfx_Fill(ROW_VAL_X, y, ROW_VAL_W + ROW_RIGHT_PAD, MENUV2_ROW_H, row_bg);
        if (pw > 0 && val[0]) {
            Widget_Pill(px, y + 2, MENUV2_ROW_H - 4, val, &Gfx_Font12, pfg, pbg, row_bg);
        }
        return;
    }

    uint16_t vfg;
    if (selected) {
        vfg = t->on_accent;
    } else if (clr_tag == MENUV2_CLR_NORMAL) {
        vfg = modified ? t->ok : t->accent;
    } else {
        vfg = theme_color_for_tag(clr_tag, t);
    }
    Gfx_TextFixedField(ROW_VAL_X, ty, ROW_VAL_W, val, &Gfx_Font12, vfg, row_bg, GFX_ALIGN_RIGHT);
}

static void draw_row_if_changed(int vrow, const RowCache* next, bool force)
{
    RowCache* prev = &s_menu.drawn_rows[vrow];
    if (!force && prev->valid == next->valid &&
        prev->kind == next->kind &&
        prev->selected == next->selected &&
        prev->modified == next->modified &&
        prev->clr == next->clr &&
        strcmp(prev->label, next->label) == 0 &&
        strcmp(prev->val, next->val) == 0) {
        return;
    }

    const GfxTheme* t = Gfx_Theme();
    int y = MENUV2_LIST_Y + vrow * MENUV2_ROW_H;
    int ty = y + (MENUV2_ROW_H - Gfx_Font12.height) / 2;

    if (!next->valid || next->kind == MENUV2_KIND_BLANK) {
        Gfx_Fill(0, y, ROW_CONTENT_W, MENUV2_ROW_H, t->bg);
        *prev = *next;
        return;
    }

    if (next->kind == MENUV2_KIND_SEP) {
        Gfx_Fill(0, y, ROW_CONTENT_W, MENUV2_ROW_H, t->bg);
        Gfx_HLine(6, y + MENUV2_ROW_H / 2, ROW_CONTENT_W - 12, t->panel);
        if (next->label[0]) {
            Gfx_Text(ROW_CONTENT_W / 2, ty, next->label, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_CENTER);
        }
        *prev = *next;
        return;
    }

    int idx = s_menu.first + vrow;
    uint16_t bg = next->selected ? t->accent : ((idx & 1) ? t->panel_alt : t->panel);
    uint16_t lfg = next->selected ? t->on_accent : (next->kind == MENUV2_KIND_TEXT ? t->text_dim : t->text);

    /* Top/bottom row padding + left/gap/right margins */
    Gfx_Fill(0, y, ROW_CONTENT_W, ty - y, bg);
    int below = y + MENUV2_ROW_H - (ty + Gfx_Font12.height);
    if (below > 0) { Gfx_Fill(0, ty + Gfx_Font12.height, ROW_CONTENT_W, below, bg); }
    Gfx_Fill(0, ty, ROW_TEXT_X, Gfx_Font12.height, bg);

    if (next->kind == MENUV2_KIND_TEXT) {
        Gfx_TextFixedField(ROW_TEXT_X, ty, ROW_CONTENT_W - ROW_TEXT_X - ROW_RIGHT_PAD,
                           next->label, &Gfx_Font12, lfg, bg, GFX_ALIGN_LEFT);
        Gfx_Fill(ROW_CONTENT_W - ROW_RIGHT_PAD, ty, ROW_RIGHT_PAD, Gfx_Font12.height, bg);
    } else {
        Gfx_TextFixedField(ROW_TEXT_X, ty, ROW_LABEL_W, next->label, &Gfx_Font12, lfg, bg, GFX_ALIGN_LEFT);
        Gfx_Fill(ROW_TEXT_X + ROW_LABEL_W, ty, ROW_GAP_W, Gfx_Font12.height, bg);
        Gfx_Fill(ROW_VAL_X + ROW_VAL_W, ty, ROW_RIGHT_PAD, Gfx_Font12.height, bg);
        paint_row_value_field(vrow, bg, next->selected, next->modified,
                              (MenuV2Color_t)next->clr, next->val);
    }

    /* Modified item left accent bar */
    if (next->modified && next->kind == MENUV2_KIND_ITEM) {
        Gfx_Fill(1, y + 3, 2, MENUV2_ROW_H - 6, next->selected ? t->on_accent : t->ok);
    }

    *prev = *next;
}

static void draw_scrollbar(bool force)
{
    if (!force && s_menu.drawn_scroll_first == s_menu.first &&
        s_menu.drawn_scroll_count == s_menu.vis_count) {
        return;
    }
    const GfxTheme* t = Gfx_Theme();
    int th = MENUV2_VISIBLE_ROWS * MENUV2_ROW_H;
    Gfx_Fill(ROW_CONTENT_W, MENUV2_LIST_Y, 1, th, t->bg);
    Gfx_Fill(SCROLL_X, MENUV2_LIST_Y, SCROLL_W, th, t->panel_alt);
    if (s_menu.vis_count > MENUV2_VISIBLE_ROWS) {
        int len = th * MENUV2_VISIBLE_ROWS / s_menu.vis_count;
        if (len < 8) { len = 8; }
        int denom = s_menu.vis_count - MENUV2_VISIBLE_ROWS;
        int pos = (denom > 0) ? ((th - len) * s_menu.first) / denom : 0;
        Gfx_Fill(SCROLL_X, MENUV2_LIST_Y + pos, SCROLL_W, len, t->text_dim);
    }
    s_menu.drawn_scroll_first = (int16_t)s_menu.first;
    s_menu.drawn_scroll_count = (int16_t)s_menu.vis_count;
}

static void draw_footer(const MenuV2Entry* sel_entry, bool has_sel, bool force)
{
    const GfxTheme* t = Gfx_Theme();
    char msg[64];
    MenuV2Color_t clr = MENUV2_CLR_DIM;

    if (s_menu.has_footer_override) {
        copy_str(msg, (int)sizeof(msg), s_menu.footer_override);
        clr = s_menu.footer_override_clr;
    } else if (has_sel && sel_entry->help && sel_entry->help[0]) {
        copy_str(msg, (int)sizeof(msg), sel_entry->help);
    } else if (has_sel && sel_entry->kind == MENUV2_KIND_GROUP) {
        copy_str(msg, (int)sizeof(msg), "ENC3+ / Tocar: Abrir   F1: Atras");
    } else if (has_sel && sel_entry->kind == MENUV2_KIND_INFO) {
        copy_str(msg, (int)sizeof(msg), "Info del sistema (solo lectura)");
    } else {
        copy_str(msg, (int)sizeof(msg), "ENC2: Elegir  ENC3: Editar  F4: Def.");
    }

    if (force) {
        Gfx_Fill(0, MENUV2_FOOTER_Y, GFX_SCR_W, MENUV2_FOOTER_H, t->bg);
        Gfx_HLine(0, MENUV2_FOOTER_Y, GFX_SCR_W, t->panel);
    }
    if (force || strcmp(msg, s_menu.drawn_footer) != 0 || clr != (MenuV2Color_t)s_menu.drawn_footer_clr) {
        int ty = MENUV2_FOOTER_Y + (MENUV2_FOOTER_H - Gfx_Font10.height) / 2 + 1;
        uint16_t fg = theme_color_for_tag(clr, t);
        Gfx_TextFixedField(6, ty, GFX_SCR_W - 12, msg, &Gfx_Font10, fg, t->bg, GFX_ALIGN_LEFT);
        copy_str(s_menu.drawn_footer, (int)sizeof(s_menu.drawn_footer), msg);
        s_menu.drawn_footer_clr = (uint8_t)clr;
    }
}

static void draw_softkeys(const MenuV2Entry* sel_entry, bool has_sel, bool force)
{
    static const char* const labels[WIDGET_SOFTKEY_COUNT] = {
        "ATRAS", "ANT.", "SIG.", "DEF.", "SALIR"
    };
    uint8_t st[WIDGET_SOFTKEY_COUNT];
    st[0] = (s_menu.depth > 0) ? WKEY_NORMAL : WKEY_DISABLED;
    st[1] = (s_menu.first > 0 || s_menu.vis_count > MENUV2_VISIBLE_ROWS) ? WKEY_NORMAL : WKEY_DISABLED;
    st[2] = (s_menu.first + MENUV2_VISIBLE_ROWS < s_menu.vis_count || s_menu.vis_count > MENUV2_VISIBLE_ROWS)
            ? WKEY_NORMAL : WKEY_DISABLED;
    st[3] = (has_sel && sel_entry->kind == MENUV2_KIND_ITEM) ? WKEY_NORMAL : WKEY_DISABLED;
    st[4] = WKEY_NORMAL;

    if (force) {
        const GfxTheme* t = Gfx_Theme();
        Gfx_Fill(0, MENUV2_SOFTKEY_Y, GFX_SCR_W, MENUV2_SOFTKEY_H, t->bg);
    }
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) {
        if (force || st[i] != s_menu.drawn_sk[i]) {
            Widget_SoftKey(i, labels[i], st[i], &Gfx_Font12);
            s_menu.drawn_sk[i] = st[i];
        }
    }
}

static void render_differential(bool force)
{
    if (!s_menu.initialized) { return; }
    if (force) {
        const GfxTheme* t = Gfx_Theme();
        Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    }

    draw_header(force);

    MenuV2Entry sel_entry;
    bool has_sel = read_entry_at_vis(s_menu.selected, &sel_entry);

    for (int r = 0; r < MENUV2_VISIBLE_ROWS; r++) {
        RowCache next;
        memset(&next, 0, sizeof(next));
        int idx = s_menu.first + r;
        MenuV2Entry e;
        if (idx < s_menu.vis_count && read_entry_at_vis(idx, &e)) {
            next.valid = true;
            next.kind = (uint8_t)e.kind;
            next.selected = (idx == s_menu.selected);
            copy_str(next.label, (int)sizeof(next.label), e.label ? e.label : "");
            MenuV2Color_t c = MENUV2_CLR_NORMAL;
            bool mod = false;
            evaluate_entry_display(&e, MENUV2_MODE_RENDER, r, 0,
                                   next.val, (int)sizeof(next.val), &c, &mod);
            next.clr = (uint8_t)c;
            next.modified = mod;
        }
        draw_row_if_changed(r, &next, force);
    }

    draw_scrollbar(force);
    draw_footer(&sel_entry, has_sel, force);
    draw_softkeys(&sel_entry, has_sel, force);
    s_menu.need_full = false;
}

/* ---------- navigation & editing actions ---------- */

static void ensure_selected_visible(void)
{
    if (s_menu.selected < s_menu.first) {
        s_menu.first = s_menu.selected;
    } else if (s_menu.selected >= s_menu.first + MENUV2_VISIBLE_ROWS) {
        s_menu.first = s_menu.selected - MENUV2_VISIBLE_ROWS + 1;
    }
    if (s_menu.first > s_menu.vis_count - MENUV2_VISIBLE_ROWS) {
        s_menu.first = s_menu.vis_count - MENUV2_VISIBLE_ROWS;
    }
    if (s_menu.first < 0) { s_menu.first = 0; }
}

static void move_selection(int delta)
{
    if (s_menu.vis_count <= 0 || delta == 0) { return; }
    s_menu.has_footer_override = false;

    int step = (delta > 0) ? 1 : -1;
    int count = (delta > 0) ? delta : -delta;
    int idx = s_menu.selected;

    for (int k = 0; k < count; k++) {
        for (int tries = 0; tries < s_menu.vis_count; tries++) {
            idx = (idx + step + s_menu.vis_count) % s_menu.vis_count;
            MenuV2Entry e;
            if (read_entry_at_vis(idx, &e) && is_selectable_kind(e.kind)) {
                break;
            }
        }
    }
    s_menu.selected = idx;
    ensure_selected_visible();
    if (s_menu.active) { render_differential(s_menu.need_full); }
}

static void enter_subgroup(const MenuV2Entry* grp)
{
    if (!grp || grp->kind != MENUV2_KIND_GROUP || s_menu.depth >= MENUV2_MAX_DEPTH - 1) {
        return;
    }
    s_menu.has_footer_override = false;
    MenuNavFrame* f = &s_menu.stack[s_menu.depth++];
    f->group_id = s_menu.cur_group;
    f->selected = (int16_t)s_menu.selected;
    f->first    = (int16_t)s_menu.first;
    copy_str(f->title, (int)sizeof(f->title), s_menu.cur_title);

    s_menu.cur_group = grp->number;
    copy_str(s_menu.cur_title, (int)sizeof(s_menu.cur_title),
             (grp->label && grp->label[0]) ? grp->label : "Group");
    s_menu.selected = 0;
    s_menu.first = 0;
    rebuild_visible_list();
    if (s_menu.active) { render_differential(s_menu.need_full); }
}

static bool pop_group(void)
{
    if (s_menu.depth <= 0) { return false; }
    s_menu.has_footer_override = false;
    const MenuNavFrame* f = &s_menu.stack[--s_menu.depth];
    s_menu.cur_group = f->group_id;
    s_menu.selected  = f->selected;
    s_menu.first     = f->first;
    copy_str(s_menu.cur_title, (int)sizeof(s_menu.cur_title), f->title);
    rebuild_visible_list();
    if (s_menu.active) { render_differential(s_menu.need_full); }
    return true;
}

static void edit_selected(MenuV2Mode_t mode, int var)
{
    MenuV2Entry e;
    if (!read_entry_at_vis(s_menu.selected, &e)) { return; }

    if (e.kind == MENUV2_KIND_GROUP) {
        if ((mode == MENUV2_MODE_CHANGE && var > 0) || mode == MENUV2_MODE_SETDEFAULT) {
            enter_subgroup(&e);
        } else if (mode == MENUV2_MODE_CHANGE && var < 0) {
            pop_group();
        }
        return;
    }
    if (e.kind != MENUV2_KIND_ITEM || !s_menu.backend.eval_item) { return; }

    int vrow = s_menu.selected - s_menu.first;
    if (vrow < 0 || vrow >= MENUV2_VISIBLE_ROWS) { vrow = 0; }

    char before[28];
    copy_str(before, (int)sizeof(before), s_menu.drawn_rows[vrow].val);

    char after[28];
    MenuV2Color_t clr = MENUV2_CLR_NORMAL;
    bool mod = false;
    evaluate_entry_display(&e, mode, vrow, var, after, (int)sizeof(after), &clr, &mod);

    if (mode == MENUV2_MODE_SETDEFAULT) {
        set_item_modified(e.number, false);
        MenuV2_SetFooterStatus("Valor por defecto", MENUV2_CLR_OK);
    } else if (mode == MENUV2_MODE_CHANGE && strcmp(before, after) != 0) {
        set_item_modified(e.number, true);
        s_menu.has_footer_override = false;
    }

    /* Rebuild visible list in case changing an item toggled another item's enabled pointer */
    int old_cnt = s_menu.vis_count;
    rebuild_visible_list();
    (void)old_cnt;
    if (s_menu.active) {
        /* Force update of this row with freshly evaluated string/colour */
        RowCache next;
        memset(&next, 0, sizeof(next));
        next.valid = true;
        next.kind = (uint8_t)e.kind;
        next.selected = true;
        next.modified = is_item_modified(e.number);
        next.clr = (uint8_t)clr;
        copy_str(next.label, (int)sizeof(next.label), e.label ? e.label : "");
        copy_str(next.val, (int)sizeof(next.val), after);
        draw_row_if_changed(vrow, &next, false);
        render_differential(s_menu.need_full);
    }
}

static void page_scroll(int dir)
{
    if (s_menu.vis_count <= 0) { return; }
    s_menu.has_footer_override = false;
    if (dir < 0) {
        if (s_menu.first > 0) {
            s_menu.first -= MENUV2_VISIBLE_ROWS;
            if (s_menu.first < 0) { s_menu.first = 0; }
            s_menu.selected = s_menu.first;
        } else {
            s_menu.selected = 0;
        }
    } else {
        if (s_menu.first + MENUV2_VISIBLE_ROWS < s_menu.vis_count) {
            s_menu.first += MENUV2_VISIBLE_ROWS;
            if (s_menu.first > s_menu.vis_count - MENUV2_VISIBLE_ROWS) {
                s_menu.first = s_menu.vis_count - MENUV2_VISIBLE_ROWS;
            }
            s_menu.selected = s_menu.first;
        } else {
            s_menu.selected = s_menu.vis_count - 1;
        }
    }
    ensure_selected_visible();
    if (s_menu.active) { render_differential(s_menu.need_full); }
}

static void trigger_exit(void)
{
    s_menu.active = false;
    if (s_menu.backend.on_exit) {
        s_menu.backend.on_exit(s_menu.backend.ctx);
    }
}

/* ---------- public API ---------- */

void MenuV2_Init(const MenuV2Backend* backend)
{
    memset(&s_menu, 0, sizeof(s_menu));
    if (backend) {
        s_menu.backend = *backend;
    }
    s_menu.initialized = true;
    s_menu.need_full = true;
    s_menu.drawn_scroll_first = -1;
    s_menu.drawn_scroll_count = -1;
    const char* root = (s_menu.backend.root_title && s_menu.backend.root_title[0])
                       ? s_menu.backend.root_title : "MENU";
    copy_str(s_menu.cur_title, (int)sizeof(s_menu.cur_title), root);
    rebuild_visible_list();
}

void MenuV2_OpenGroup(uint16_t group_id, const char* title)
{
    if (!s_menu.initialized) { return; }
    s_menu.depth = 0;
    s_menu.cur_group = group_id;
    s_menu.selected = 0;
    s_menu.first = 0;
    s_menu.has_footer_override = false;
    copy_str(s_menu.cur_title, (int)sizeof(s_menu.cur_title),
             (title && title[0]) ? title :
             ((s_menu.backend.root_title && s_menu.backend.root_title[0]) ? s_menu.backend.root_title : "Menu"));
    rebuild_visible_list();
    MenuV2_Invalidate();
    if (s_menu.active) { render_differential(true); }
}

void MenuV2_Invalidate(void)
{
    s_menu.need_full = true;
    s_menu.drawn_crumb[0] = '\0';
    s_menu.drawn_counter[0] = '\0';
    s_menu.drawn_footer[0] = '\0';
    s_menu.drawn_scroll_first = -1;
    s_menu.drawn_scroll_count = -1;
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) { s_menu.drawn_sk[i] = 0xFFu; }
    for (int r = 0; r < MENUV2_VISIBLE_ROWS; r++) { s_menu.drawn_rows[r].valid = false; }
}

void MenuV2_DrawFull(void)
{
    s_menu.active = true;
    MenuV2_Invalidate();
    rebuild_visible_list();
    render_differential(true);
}

void MenuV2_Update(void)
{
    if (!s_menu.active) { return; }
    render_differential(s_menu.need_full);
}

bool MenuV2_IsActive(void) { return s_menu.active; }

bool MenuV2_OnKey(uint8_t key, bool hold)
{
    if (!s_menu.initialized) { return false; }

    switch (key) {
    case UIV2_KEY_F1: /* BACK (long press exits) */
        if (hold || !pop_group()) {
            trigger_exit();
        }
        return true;

    case UIV2_KEY_F2: /* PREV (long press jumps to top) */
        if (hold) {
            s_menu.selected = 0;
            s_menu.first = 0;
            s_menu.has_footer_override = false;
            if (s_menu.active) { render_differential(s_menu.need_full); }
        } else {
            page_scroll(-1);
        }
        return true;

    case UIV2_KEY_F3: /* NEXT (long press jumps to bottom) */
        if (hold) {
            if (s_menu.vis_count > 0) {
                s_menu.selected = s_menu.vis_count - 1;
                ensure_selected_visible();
            }
            s_menu.has_footer_override = false;
            if (s_menu.active) { render_differential(s_menu.need_full); }
        } else {
            page_scroll(+1);
        }
        return true;

    case UIV2_KEY_F4: /* DEFAULT (or enter group) */
        if (!hold) {
            edit_selected(MENUV2_MODE_SETDEFAULT, 0);
        }
        return true;

    case UIV2_KEY_F5: /* EXIT */
        trigger_exit();
        return true;

    default:
        return false;
    }
}

void MenuV2_OnEncoder(uint8_t enc, int delta)
{
    if (!s_menu.initialized || delta == 0) { return; }
    if (enc == UIV2_ENC2) {
        move_selection(delta);
    } else if (enc == UIV2_ENC3) {
        edit_selected(MENUV2_MODE_CHANGE, delta);
    }
}

bool MenuV2_OnTouch(int x, int y, bool hold)
{
    if (!s_menu.initialized) { return false; }
    if (x < 0 || x >= GFX_SCR_W || y < 0 || y >= GFX_SCR_H) { return false; }

    /* Header back tap */
    if (y < MENUV2_HEADER_Y + MENUV2_HEADER_H) {
        if (x < 120 && s_menu.depth > 0) {
            pop_group();
            return true;
        }
        return false;
    }

    /* Softkey bar F1..F5 */
    if (y >= MENUV2_SOFTKEY_Y && y < MENUV2_SOFTKEY_Y + MENUV2_SOFTKEY_H) {
        static const uint8_t sk_keys[WIDGET_SOFTKEY_COUNT] = {
            UIV2_KEY_F1, UIV2_KEY_F2, UIV2_KEY_F3, UIV2_KEY_F4, UIV2_KEY_F5
        };
        int sk = x / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (sk >= WIDGET_SOFTKEY_COUNT) { sk = WIDGET_SOFTKEY_COUNT - 1; }
        return MenuV2_OnKey(sk_keys[sk], hold);
    }

    /* Row hit-test */
    if (y >= MENUV2_LIST_Y && y < MENUV2_LIST_Y + MENUV2_VISIBLE_ROWS * MENUV2_ROW_H) {
        int vrow = (y - MENUV2_LIST_Y) / MENUV2_ROW_H;
        int idx = s_menu.first + vrow;
        if (idx < 0 || idx >= s_menu.vis_count) { return false; }
        MenuV2Entry e;
        if (!read_entry_at_vis(idx, &e) || !is_selectable_kind(e.kind)) { return false; }

        s_menu.has_footer_override = false;
        if (idx != s_menu.selected) {
            s_menu.selected = idx;
            if (s_menu.active) { render_differential(s_menu.need_full); }
            return true;
        }
        /* Already selected: tap group opens it; tap item value column steps +1; long press resets default */
        if (e.kind == MENUV2_KIND_GROUP) {
            enter_subgroup(&e);
            return true;
        }
        if (e.kind == MENUV2_KIND_ITEM) {
            if (hold) {
                edit_selected(MENUV2_MODE_SETDEFAULT, 0);
            } else if (x >= ROW_VAL_X) {
                edit_selected(MENUV2_MODE_CHANGE, +1);
            }
            return true;
        }
    }

    return false;
}

void MenuV2_SetRowStatus(int vrow, const char* value, uint32_t uhsdr_clr)
{
    if (!s_menu.active || vrow < 0 || vrow >= MENUV2_VISIBLE_ROWS) { return; }
    const GfxTheme* t = Gfx_Theme();
    RowCache* rc = &s_menu.drawn_rows[vrow];
    int idx = s_menu.first + vrow;
    uint16_t bg = rc->selected ? t->accent : ((idx & 1) ? t->panel_alt : t->panel);
    MenuV2Color_t tag = MenuV2_MapUhsdrColor(uhsdr_clr);

    copy_trimmed(rc->val, (int)sizeof(rc->val), value ? value : "");
    rc->clr = (uint8_t)tag;
    paint_row_value_field(vrow, bg, rc->selected, rc->modified, tag, rc->val);
}

void MenuV2_SetFooterStatus(const char* text, MenuV2Color_t clr_tag)
{
    s_menu.has_footer_override = (text != NULL && text[0] != '\0');
    copy_str(s_menu.footer_override, (int)sizeof(s_menu.footer_override), text ? text : "");
    s_menu.footer_override_clr = clr_tag;
    if (s_menu.active) {
        MenuV2Entry sel_entry;
        bool has_sel = read_entry_at_vis(s_menu.selected, &sel_entry);
        draw_footer(&sel_entry, has_sel, false);
    }
}

/* ---------- inspection helpers ---------- */

int MenuV2_VisibleCount(void)  { return s_menu.vis_count; }
int MenuV2_SelectedIndex(void) { return s_menu.selected; }
int MenuV2_FirstIndex(void)    { return s_menu.first; }
int MenuV2_Depth(void)         { return s_menu.depth; }
uint16_t MenuV2_CurrentGroup(void) { return s_menu.cur_group; }
const char* MenuV2_Breadcrumb(void) { return s_menu.drawn_crumb; }

bool MenuV2_GetRowCached(int vrow, char* label_out, int label_cap,
                         char* val_out, int val_cap, uint8_t* clr_out)
{
    if (vrow < 0 || vrow >= MENUV2_VISIBLE_ROWS || !s_menu.drawn_rows[vrow].valid) {
        return false;
    }
    if (label_out) { copy_str(label_out, label_cap, s_menu.drawn_rows[vrow].label); }
    if (val_out)   { copy_str(val_out, val_cap, s_menu.drawn_rows[vrow].val); }
    if (clr_out)   { *clr_out = s_menu.drawn_rows[vrow].clr; }
    return true;
}

/* ---------- Screen v2 descriptor ---------- */

static void screen_enter(void)     { MenuV2_DrawFull(); }
static void screen_exit(void)      { s_menu.active = false; }
static void screen_draw_full(void) { MenuV2_DrawFull(); }
static void screen_update(void)    { MenuV2_Update(); }

const Screen MenuV2_Screen = {
    "Menu",
    screen_enter,
    screen_exit,
    screen_draw_full,
    screen_update,
    MenuV2_OnKey,
    MenuV2_OnEncoder
};
