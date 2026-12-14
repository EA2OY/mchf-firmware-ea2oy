/* EA2OY fork - UI v2 semantic colour themes. GPLv3. */
#ifndef GFX_THEME_H
#define GFX_THEME_H
#include <stdint.h>

#define GFX_RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

typedef struct GfxTheme {
    uint16_t bg;          /* screen background */
    uint16_t panel;       /* flat panel (status bar, soft keys, lists) */
    uint16_t panel_alt;   /* alternate/inactive panel (unlit meter segments, rows) */
    uint16_t text;
    uint16_t text_dim;
    uint16_t accent;      /* selection / highlights */
    uint16_t on_accent;   /* text on accent */
    uint16_t ok;          /* green */
    uint16_t warn;        /* amber */
    uint16_t alert;       /* red */
    uint16_t tx;          /* transmit indication */
    uint16_t pill_off;    /* pill background, feature off */
    uint16_t pill_on;     /* pill background, feature on */
    uint16_t pill_text;   /* pill text on pill_on / pill_off backgrounds */
} GfxTheme;

enum { GFX_THEME_DARK = 0, GFX_THEME_HIGH_CONTRAST = 1, GFX_THEME_NIGHT_RED = 2, GFX_THEME_COUNT };

void            Gfx_SetTheme(int theme);   /* out of range selects DARK */
int             Gfx_GetTheme(void);
const GfxTheme* Gfx_Theme(void);           /* never NULL */

#endif
