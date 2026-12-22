/* EA2OY fork - UI v2 band selector (touch grid). GPLv3. */
#include "band_sel.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include <string.h>

#define COLS   6
#define ROWS   4               /* EA2OY: 4 rows (18 bands + close cell) */
#define CELL_W 50
#define CELL_H 28              /* EA2OY: was 34; 4 rows must fit the modal area (y 79..200) */
#define GAP    3
#define GX     3
#define GY     79              /* EA2OY: was 84; rows now 79..200 */

static BandSelItem s_items[BANDSEL_MAX_ITEMS];
static int         s_n;
static int         s_cur = -1;
static bool        s_open;

static void cell_rect(int i, int* x, int* y)
{
    *x = GX + (i % COLS) * (CELL_W + GAP);
    *y = GY + (i / COLS) * (CELL_H + GAP);
}

void BandSel_Open(const BandSelItem* items, int n, int current_id)
{
    if (n > BANDSEL_MAX_ITEMS) { n = BANDSEL_MAX_ITEMS; }
    if (n < 0) { n = 0; }
    if (n > 0) { memcpy(s_items, items, (size_t)n * sizeof s_items[0]); }
    s_n = n;
    s_cur = current_id;
    s_open = true;
}

void BandSel_Close(void)
{
    s_open = false;
}

bool BandSel_IsOpen(void)
{
    return s_open;
}

static void draw_cell(int i, bool close_cell)
{
    const GfxTheme* t = Gfx_Theme();
    int x, y;
    cell_rect(i, &x, &y);
    uint16_t bg, fg;
    const char* txt;
    if (close_cell) {
        bg = t->pill_off; fg = t->warn; txt = "X";
    } else {
        const BandSelItem* it = &s_items[i];
        txt = it->name;
        if (!it->enabled) { bg = t->panel; fg = t->panel_alt; }
        else if ((int)it->id == s_cur) { bg = t->accent; fg = t->on_accent; }
        else { bg = t->pill_off; fg = t->text; }
    }
    Gfx_RRectAA(x, y, CELL_W, CELL_H, 4, bg, t->bg);
    Gfx_Text(x + CELL_W / 2, y + (CELL_H - Gfx_Font12.height) / 2, txt, &Gfx_Font12, fg, bg, GFX_ALIGN_CENTER);
}

void BandSel_Draw(void)
{
    if (!s_open) { return; }
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 79, GFX_SCR_W, 121, t->bg);   /* whole scope + bandplan + waterfall area */
    for (int i = 0; i < s_n; i++) { draw_cell(i, false); }
    if (s_n < COLS * ROWS) { draw_cell(s_n, true); }   /* close cell (grid full: none) */
}

int BandSel_OnTouch(int x, int y)
{
    if (!s_open) { return BANDSEL_NONE; }
    for (int i = 0; i <= s_n && i < COLS * ROWS; i++) {
        int cx, cy;
        cell_rect(i, &cx, &cy);
        if (x >= cx && x < cx + CELL_W && y >= cy && y < cy + CELL_H) {
            if (i == s_n) { s_open = false; return BANDSEL_CLOSED; }
            if (!s_items[i].enabled) { return BANDSEL_NONE; }
            s_open = false;
            return s_items[i].id;
        }
    }
    if (y < GY - 3 || y >= GY + ROWS * (CELL_H + GAP)) {
        /* outside the grid area: do not swallow touches meant for other zones */
        s_open = false;
        return BANDSEL_CLOSED;
    }
    return BANDSEL_NONE;
}
