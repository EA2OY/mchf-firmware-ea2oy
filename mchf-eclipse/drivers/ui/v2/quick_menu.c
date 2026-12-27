/* EA2OY fork - UI v2 mode-sensitive Quick Menu (long-press overlay/screen, 8 options). GPLv3. */
#include "quick_menu.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "widgets.h"

#include <stdio.h>
#include <string.h>

#define QM_HEADER_Y     0
#define QM_HEADER_H     20
#define QM_GRID_X0      6
#define QM_GRID_Y0      22
#define QM_TILE_W       152
#define QM_TILE_H       42
#define QM_TILE_GAP_X   4
#define QM_TILE_GAP_Y   3
#define QM_TILE_RADIUS  5
#define QM_COLS         2
#define QM_ROWS         4
#define QM_FOOTER_Y     200
#define QM_FOOTER_H     20
#define QM_SOFTKEY_Y    220
#define QM_SOFTKEY_H    20

static const char* const s_mode_names[QM_MODE_COUNT] = {
    "SSB", "CW", "FT8/FT4", "SSTV", "DIGI", "FT8 2/2"
};

static const QuickMenuItemDef s_profiles[QM_MODE_COUNT][QUICKMENU_MAX_ITEMS] = {
    [QM_MODE_SSB] = {
        { QM_OPT_NR,        "Reduc. ruido", "Reductor NR del DSP; el mando 3 lo ajusta" },
        { QM_OPT_NB,        "Antirruido NB",   "Quita chasquidos: nivel del supresor NB" },
        { QM_OPT_AGC,       "AGC",        "Velocidad del AGC, o apagado" },
        { QM_OPT_FILTER,    "Filtro RX",       "Ancho del filtro de recepcion" },
        { QM_OPT_POWER,     "Potencia TX",        "0.5 W, 1 W, 2 W, 5 W o MAXIMA" },
        { QM_OPT_ATT_PRE,   "Aten. / Previo",    "Atenuador de antena o preamplificador" },
        { QM_OPT_THEME,     "Colores",        "Oscuro, alto contraste o rojo nocturno" },
        { QM_OPT_TIME_SYNC, "Poner en hora",   "Abre la pantalla para poner la hora UTC" },
    },
    [QM_MODE_CW] = {
        { QM_OPT_CW_WPM,      "Velocidad CW",   "Velocidad del manipulador, en PPM" },
        { QM_OPT_FILTER,      "Filtro CW",     "Ancho del filtro de telegrafia" },
        { QM_OPT_NR,          "Reduc. ruido", "Reductor NR del DSP; el mando 3 lo ajusta" },
        { QM_OPT_CW_DECODER,  "Descifrar CW",    "Texto de la telegrafia bajo la cascada" },
        { QM_OPT_CW_SIDETONE, "Tono CW",      "Tono que se oye al manipular, en Hz" },
        { QM_OPT_POWER,       "Potencia TX",      "0.5 W, 1 W, 2 W, 5 W o MAXIMA" },
        { QM_OPT_THEME,       "Colores",      "Oscuro, alto contraste o rojo nocturno" },
        { QM_OPT_CW_BEACON,   "Baliza CW",     "Abre la pantalla de baliza CW / QRSS" },
    },
    [QM_MODE_FTX] = {
        { QM_OPT_FTX_PROTO,  "Protocolo",       "FT8 (15 s), FT4 (7.5 s) o FT2 (3.75 s)" },
        { QM_OPT_FTX_AUTO,   "Secuencia",      "Manual, semiautomatica o automatica" },
        { QM_OPT_FTX_CQ_TO,  "CQ para",    "A quien llama el CQ: todos, DX, POTA, SOTA..." },
        { QM_OPT_FTX_PARITY, "Turno de TX",        "Turno par o impar para el CQ" },
        { QM_OPT_FTX_SPOT,   "Hueco libre", "AUTO: busca sitio libre en cada contacto nuevo" },
        { QM_OPT_FTX_ANSWER, "Responder CQ",     "TRANSMITE solo: contesta a estaciones nuevas" },
        { QM_OPT_FTX_WATCH,  "Vigilar",  "CAMB.: la elegida   -/+: escribir una o un prefijo" },
        { QM_OPT_FTX_PAGE,   "Mas opciones",   "Descifrado, Hound, potencia, filtro, AGC, hora" },
    },
    [QM_MODE_SSTV] = {
        { QM_OPT_SSTV_MODE, "Modo SSTV",       "Automatico, o fijo: Robot36, M1, S1, PD" },
        { QM_OPT_SSTV_SAVE, "Guardar foto",        "Guarda las imagenes en el pendrive" },
        { QM_OPT_FILTER,    "Filtro RX",       "Ancho del filtro: 2.7k o 3.2k" },
        { QM_OPT_AGC,       "AGC",        "Velocidad del AGC, o apagado" },
        { QM_OPT_NR,        "Reduc. ruido",   "Reductor NR del DSP" },
        { QM_OPT_POWER,     "Potencia TX",        "Potencia de salida" },
        { QM_OPT_THEME,     "Colores",        "Oscuro, alto contraste o rojo nocturno" },
        { QM_OPT_TIME_SYNC, "Poner en hora",   "Abre la pantalla para poner la hora UTC" },
    },
    [QM_MODE_FTX2] = {
        { QM_OPT_FTX_FINE,   "Descifrado",   "FINA lee senales mas debiles; se ve lo que tarda" },
        { QM_OPT_FTX_HOUND,  "Modo Hound",     "Para llamar a una expedicion que opera como Fox" },
        { QM_OPT_POWER,      "Potencia TX",       "Potencia de salida" },
        { QM_OPT_FILTER,     "Filtro RX",      "Ancho del filtro de recepcion" },
        { QM_OPT_AGC,        "AGC",       "Velocidad del AGC, o apagado" },
        { QM_OPT_THEME,      "Colores",       "Oscuro, alto contraste o rojo nocturno" },
        { QM_OPT_TIME_SYNC,  "Poner en hora",  "Abre la pantalla para poner la hora UTC" },
        { QM_OPT_FTX_PAGE,   "Volver",           "Primera pagina de opciones de FT8" },
    },
    [QM_MODE_DIGI] = {
        { QM_OPT_DIGI_MODE, "Modo digital",       "RTTY, PSK o NAVTEX" },
        { QM_OPT_DIGI_AFC,  "AFC",  "Sigue sola la frecuencia de la senal" },
        { QM_OPT_NR,        "Reduc. ruido",   "Reductor NR del DSP" },
        { QM_OPT_FILTER,    "Filtro RX",       "Ancho del filtro de recepcion" },
        { QM_OPT_POWER,     "Potencia TX",        "Potencia de salida" },
        { QM_OPT_ATT_PRE,   "Aten. / Previo",    "Atenuador de antena o preamplificador" },
        { QM_OPT_THEME,     "Colores",        "Oscuro, alto contraste o rojo nocturno" },
        { QM_OPT_TIME_SYNC, "Poner en hora",   "Abre la pantalla para poner la hora UTC" },
    },
};

typedef struct {
    bool    valid;
    bool    selected;
    uint8_t clr;
    char    label[20];
    char    val[24];
} TileCache;

static struct {
    QuickMenuBackend backend;
    bool             initialized;
    bool             active;
    bool             need_full;
    QuickMenuMode_t  mode;
    int              selected;
    int              drawn_theme;
    QuickMenuMode_t  drawn_mode;
    char             drawn_counter[16];
    char             drawn_footer[64];
    TileCache        drawn_tiles[QUICKMENU_MAX_ITEMS];
} s_qm;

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

static uint16_t color_for_tag(MenuV2Color_t tag, const GfxTheme* t)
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

static QuickMenuMode_t active_mode(void)
{
    if (s_qm.backend.get_mode) {
        QuickMenuMode_t m = s_qm.backend.get_mode(s_qm.backend.ctx);
        if ((unsigned)m < (unsigned)QM_MODE_COUNT) { return m; }
    }
    return s_qm.mode;
}

static void tile_rect(int idx, int* x, int* y)
{
    int col = idx % QM_COLS;
    int row = idx / QM_COLS;
    *x = QM_GRID_X0 + col * (QM_TILE_W + QM_TILE_GAP_X);
    *y = QM_GRID_Y0 + row * (QM_TILE_H + QM_TILE_GAP_Y);
}

static void draw_header(QuickMenuMode_t mode, bool force)
{
    const GfxTheme* t = Gfx_Theme();
    char cnt[16];
    snprintf(cnt, sizeof(cnt), "%d/%d", s_qm.selected + 1, QUICKMENU_MAX_ITEMS);

    if (force || s_qm.drawn_mode != mode) {
        Gfx_Fill(0, QM_HEADER_Y, GFX_SCR_W, QM_HEADER_H - 1, t->panel);
        Gfx_HLine(0, QM_HEADER_Y + QM_HEADER_H - 1, GFX_SCR_W, t->accent);
        int x = 4;
        x += Widget_PillState(x, 2, QM_HEADER_H - 4, "RAPIDO", &Gfx_Font10, WPILL_ACCENT, t->panel);
        x += 4;
        Widget_PillState(x, 2, QM_HEADER_H - 4, s_mode_names[mode], &Gfx_Font10, WPILL_ON, t->panel);
        s_qm.drawn_mode = mode;
        s_qm.drawn_counter[0] = '\0';
    }
    if (force || strcmp(cnt, s_qm.drawn_counter) != 0) {
        int ty = QM_HEADER_Y + (QM_HEADER_H - 1 - Gfx_Font10.height) / 2;
        Gfx_TextFixedField(262, ty, 52, cnt, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_RIGHT);
        copy_str(s_qm.drawn_counter, (int)sizeof(s_qm.drawn_counter), cnt);
    }
}

static void eval_tile(QuickMenuMode_t mode, int idx, TileCache* out)
{
    const QuickMenuItemDef* def = &s_profiles[mode][idx];
    memset(out, 0, sizeof(*out));
    out->valid = true;
    out->selected = (idx == s_qm.selected);
    copy_str(out->label, (int)sizeof(out->label), def->label);

    MenuV2Color_t clr = MENUV2_CLR_NORMAL;
    if (s_qm.backend.get_value) {
        s_qm.backend.get_value(s_qm.backend.ctx, mode, def->id,
                               out->val, (int)sizeof(out->val), &clr);
    } else {
        copy_str(out->val, (int)sizeof(out->val), "--");
        clr = MENUV2_CLR_DIM;
    }
    out->clr = (uint8_t)clr;
}

static void draw_tile_if_changed(int idx, const TileCache* next, bool force)
{
    TileCache* prev = &s_qm.drawn_tiles[idx];
    if (!force && prev->valid == next->valid &&
        prev->selected == next->selected &&
        prev->clr == next->clr &&
        strcmp(prev->label, next->label) == 0 &&
        strcmp(prev->val, next->val) == 0) {
        return;
    }

    const GfxTheme* t = Gfx_Theme();
    int x, y;
    tile_rect(idx, &x, &y);
    uint16_t bg  = next->selected ? t->accent : t->panel;
    uint16_t lfg = next->selected ? t->on_accent : t->text_dim;
    uint16_t vfg = next->selected ? t->on_accent : color_for_tag((MenuV2Color_t)next->clr, t);

    Gfx_RRectAA(x, y, QM_TILE_W, QM_TILE_H, QM_TILE_RADIUS, bg, t->bg);
    Gfx_TextFixedField(x + 8, y + 5, QM_TILE_W - 16, next->label, &Gfx_Font10, lfg, bg, GFX_ALIGN_LEFT);
    Gfx_TextFixedField(x + 8, y + 21, QM_TILE_W - 16, next->val, &Gfx_Font12, vfg, bg, GFX_ALIGN_LEFT);

    *prev = *next;
}

static void draw_footer(QuickMenuMode_t mode, bool force)
{
    const GfxTheme* t = Gfx_Theme();
    const char* help = s_profiles[mode][s_qm.selected].help;
    if (!help) { help = ""; }
    if (force) {
        Gfx_Fill(0, QM_FOOTER_Y, GFX_SCR_W, QM_FOOTER_H, t->bg);
        Gfx_HLine(0, QM_FOOTER_Y, GFX_SCR_W, t->panel);
    }
    if (force || strcmp(help, s_qm.drawn_footer) != 0) {
        int ty = QM_FOOTER_Y + (QM_FOOTER_H - Gfx_Font10.height) / 2 + 1;
        Gfx_TextFixedField(6, ty, GFX_SCR_W - 12, help, &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);
        copy_str(s_qm.drawn_footer, (int)sizeof(s_qm.drawn_footer), help);
    }
}

static void draw_softkeys(void)
{
    static const char* const labels[WIDGET_SOFTKEY_COUNT] = {
        "CAMB.", "-", "+", "MENU", "SALIR"
    };
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, QM_SOFTKEY_Y, GFX_SCR_W, QM_SOFTKEY_H, t->bg);
    Widget_SoftKeys(labels, 0, &Gfx_Font12);
}

static void render_differential(bool force)
{
    if (!s_qm.initialized) { return; }
    QuickMenuMode_t mode = active_mode();
    if (s_qm.drawn_theme != Gfx_GetTheme() || s_qm.drawn_mode != mode) {
        force = true;
    }
    if (force) {
        const GfxTheme* t = Gfx_Theme();
        Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
        s_qm.drawn_theme = Gfx_GetTheme();
    }
    draw_header(mode, force);
    for (int i = 0; i < QUICKMENU_MAX_ITEMS; i++) {
        TileCache next;
        eval_tile(mode, i, &next);
        draw_tile_if_changed(i, &next, force);
    }
    draw_footer(mode, force);
    if (force) {
        draw_softkeys();
    }
    s_qm.need_full = false;
}

static void adjust_selected(int delta)
{
    QuickMenuMode_t mode = active_mode();
    int theme_before = Gfx_GetTheme();
    if (s_qm.backend.adjust) {
        s_qm.backend.adjust(s_qm.backend.ctx, mode, s_profiles[mode][s_qm.selected].id, delta);
    }
    if (s_qm.active) {
        if (Gfx_GetTheme() != theme_before) {
            QuickMenu_DrawFull();
        } else {
            render_differential(s_qm.need_full);
        }
    }
}

/* ---------- public API ---------- */

void QuickMenu_Init(const QuickMenuBackend* backend)
{
    memset(&s_qm, 0, sizeof(s_qm));
    if (backend) {
        s_qm.backend = *backend;
    }
    s_qm.initialized = true;
    s_qm.need_full = true;
    s_qm.mode = QM_MODE_SSB;
    s_qm.drawn_theme = -1;
    s_qm.drawn_mode = QM_MODE_COUNT;
}

void QuickMenu_SetMode(QuickMenuMode_t mode)
{
    if ((unsigned)mode >= (unsigned)QM_MODE_COUNT) { return; }
    s_qm.mode = mode;
    if (s_qm.active) {
        QuickMenu_Invalidate();
        render_differential(true);
    }
}

QuickMenuMode_t QuickMenu_GetMode(void)
{
    return active_mode();
}

void QuickMenu_Invalidate(void)
{
    s_qm.need_full = true;
    s_qm.drawn_theme = -1;
    s_qm.drawn_mode = QM_MODE_COUNT;
    s_qm.drawn_counter[0] = '\0';
    s_qm.drawn_footer[0] = '\0';
    for (int i = 0; i < QUICKMENU_MAX_ITEMS; i++) {
        s_qm.drawn_tiles[i].valid = false;
    }
}

void QuickMenu_DrawFull(void)
{
    s_qm.active = true;
    QuickMenu_Invalidate();
    render_differential(true);
}

void QuickMenu_Update(void)
{
    if (!s_qm.active) { return; }
    render_differential(s_qm.need_full);
}

bool QuickMenu_IsActive(void) { return s_qm.active; }

bool QuickMenu_OnKey(uint8_t key, bool hold)
{
    if (!s_qm.initialized) { return false; }
    switch (key) {
    case UIV2_KEY_F1: /* TOGGLE */
        if (!hold) { adjust_selected(0); }
        return true;
    case UIV2_KEY_F2: /* - */
        adjust_selected(-1);
        return true;
    case UIV2_KEY_F3: /* + */
        adjust_selected(+1);
        return true;
    case UIV2_KEY_F4: /* FULL MENU */
        s_qm.active = false;
        if (s_qm.backend.on_open_menu) {
            s_qm.backend.on_open_menu(s_qm.backend.ctx);
        }
        return true;
    case UIV2_KEY_F5: /* CLOSE */
        s_qm.active = false;
        if (s_qm.backend.on_close) {
            s_qm.backend.on_close(s_qm.backend.ctx);
        }
        return true;
    default:
        return false;
    }
}

void QuickMenu_OnEncoder(uint8_t enc, int delta)
{
    if (!s_qm.initialized || delta == 0) { return; }
    if (enc == UIV2_ENC2) {
        int next = (s_qm.selected + delta) % QUICKMENU_MAX_ITEMS;
        if (next < 0) { next += QUICKMENU_MAX_ITEMS; }
        s_qm.selected = next;
        if (s_qm.active) { render_differential(s_qm.need_full); }
    } else if (enc == UIV2_ENC3) {
        adjust_selected(delta);
    }
}

bool QuickMenu_OnTouch(int x, int y, bool hold)
{
    if (!s_qm.initialized) { return false; }
    if (x < 0 || x >= GFX_SCR_W || y < 0 || y >= GFX_SCR_H) { return false; }

    /* Header right tap closes */
    if (y < QM_HEADER_Y + QM_HEADER_H) {
        if (x >= 250) {
            return QuickMenu_OnKey(UIV2_KEY_F5, hold);
        }
        return false;
    }

    /* Softkey bar */
    if (y >= QM_SOFTKEY_Y && y < QM_SOFTKEY_Y + QM_SOFTKEY_H) {
        static const uint8_t sk_keys[WIDGET_SOFTKEY_COUNT] = {
            UIV2_KEY_F1, UIV2_KEY_F2, UIV2_KEY_F3, UIV2_KEY_F4, UIV2_KEY_F5
        };
        int sk = x / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (sk >= WIDGET_SOFTKEY_COUNT) { sk = WIDGET_SOFTKEY_COUNT - 1; }
        return QuickMenu_OnKey(sk_keys[sk], hold);
    }

    /* 2x4 tile hit-test */
    for (int i = 0; i < QUICKMENU_MAX_ITEMS; i++) {
        int tx, ty;
        tile_rect(i, &tx, &ty);
        if (x >= tx && x < tx + QM_TILE_W && y >= ty && y < ty + QM_TILE_H) {
            if (i != s_qm.selected) {
                s_qm.selected = i;
                if (s_qm.active) { render_differential(s_qm.need_full); }
                if (hold) { adjust_selected(0); }
            } else {
                adjust_selected(0);
            }
            return true;
        }
    }

    return false;
}

int QuickMenu_GetProfileItems(QuickMenuMode_t mode, const QuickMenuItemDef** out_items)
{
    if ((unsigned)mode >= (unsigned)QM_MODE_COUNT) { return 0; }
    if (out_items) { *out_items = s_profiles[mode]; }
    return QUICKMENU_MAX_ITEMS;
}

int QuickMenu_SelectedIndex(void) { return s_qm.selected; }

void QuickMenu_FocusFirst(void) { s_qm.selected = 0; }

void QuickMenu_FocusOption(uint16_t opt_id)
{
    QuickMenuMode_t mode = active_mode();
    for (int i = 0; i < QUICKMENU_MAX_ITEMS; i++) {
        if (s_profiles[mode][i].id == opt_id) {
            s_qm.selected = i;
            return;
        }
    }
}

bool QuickMenu_GetTileCached(int index, char* label_out, int label_cap,
                             char* val_out, int val_cap, uint8_t* clr_out)
{
    if (index < 0 || index >= QUICKMENU_MAX_ITEMS || !s_qm.drawn_tiles[index].valid) {
        return false;
    }
    if (label_out) { copy_str(label_out, label_cap, s_qm.drawn_tiles[index].label); }
    if (val_out)   { copy_str(val_out, val_cap, s_qm.drawn_tiles[index].val); }
    if (clr_out)   { *clr_out = s_qm.drawn_tiles[index].clr; }
    return true;
}

static void qm_enter(void)     { QuickMenu_DrawFull(); }
static void qm_exit(void)      { s_qm.active = false; }
static void qm_draw_full(void) { QuickMenu_DrawFull(); }
static void qm_update(void)    { QuickMenu_Update(); }

const Screen QuickMenu_Screen = {
    "QuickMenu",
    qm_enter,
    qm_exit,
    qm_draw_full,
    qm_update,
    QuickMenu_OnKey,
    QuickMenu_OnEncoder
};
