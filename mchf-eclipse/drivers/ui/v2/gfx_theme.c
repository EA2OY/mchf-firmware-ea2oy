/* EA2OY fork - UI v2 semantic colour themes. GPLv3. */
#include "gfx_theme.h"

static const GfxTheme themes[GFX_THEME_COUNT] = {
    [GFX_THEME_DARK] = {
        .bg = GFX_RGB(8, 10, 14),
        .panel = GFX_RGB(32, 36, 44),
        .panel_alt = GFX_RGB(20, 23, 29),
        .text = GFX_RGB(240, 244, 248),
        .text_dim = GFX_RGB(130, 140, 152),
        .accent = GFX_RGB(0, 190, 220),
        .on_accent = GFX_RGB(0, 0, 0),
        .ok = GFX_RGB(40, 200, 90),
        .warn = GFX_RGB(255, 176, 0),
        .alert = GFX_RGB(230, 50, 40),
        .tx = GFX_RGB(255, 60, 40),
        .pill_off = GFX_RGB(40, 45, 54),
        .pill_on = GFX_RGB(0, 120, 150),
        .pill_text = GFX_RGB(255, 255, 255),
    },
    [GFX_THEME_HIGH_CONTRAST] = {
        .bg = GFX_RGB(0, 0, 0),
        .panel = GFX_RGB(48, 48, 48),
        .panel_alt = GFX_RGB(24, 24, 24),
        .text = GFX_RGB(255, 255, 255),
        .text_dim = GFX_RGB(176, 176, 176),
        .accent = GFX_RGB(255, 255, 0),
        .on_accent = GFX_RGB(0, 0, 0),
        .ok = GFX_RGB(0, 255, 0),
        .warn = GFX_RGB(255, 160, 0),
        .alert = GFX_RGB(255, 0, 0),
        .tx = GFX_RGB(255, 0, 0),
        .pill_off = GFX_RGB(64, 64, 64),
        .pill_on = GFX_RGB(0, 80, 255),
        .pill_text = GFX_RGB(255, 255, 255),
    },
    [GFX_THEME_NIGHT_RED] = {
        .bg = GFX_RGB(0, 0, 0),
        .panel = GFX_RGB(48, 6, 6),
        .panel_alt = GFX_RGB(24, 3, 3),
        .text = GFX_RGB(255, 70, 60),
        .text_dim = GFX_RGB(140, 36, 32),
        .accent = GFX_RGB(200, 20, 20),
        .on_accent = GFX_RGB(0, 0, 0),
        /* still dark-adapted (no green, no blue), but each one distinct: dark amber, amber, full red, light amber */
        .ok = GFX_RGB(170, 80, 0),
        .warn = GFX_RGB(240, 130, 0),
        .alert = GFX_RGB(255, 0, 0),
        .tx = GFX_RGB(255, 180, 60),
        .pill_off = GFX_RGB(40, 6, 6),
        .pill_on = GFX_RGB(130, 16, 16),
        .pill_text = GFX_RGB(255, 110, 100),
    },
};

static uint8_t cur_theme;

void Gfx_SetTheme(int theme)
{
    cur_theme = (theme >= 0 && theme < GFX_THEME_COUNT) ? (uint8_t)theme : GFX_THEME_DARK;
}

int Gfx_GetTheme(void) { return cur_theme; }

const GfxTheme* Gfx_Theme(void) { return &themes[cur_theme]; }
