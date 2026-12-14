/* EA2OY fork - UI v2 proportional anti-aliased font format (4 bpp alpha). GPLv3. */
#ifndef GFX_FONT_H
#define GFX_FONT_H
#include <stdint.h>
#include "gfx.h"

/* One glyph. Bitmap is w x font.height, 4 bpp alpha, row-major, each row padded to
 * a whole byte ((w+1)/2 bytes); the high nibble is the left pixel.
 * The bitmap is drawn at pen_x + xoff; the pen then advances by adv.
 * w == 0 means "nothing to draw" (space, or glyph not present when adv == 0). */
typedef struct GfxGlyph {
    uint16_t off;   /* byte offset into GfxFont.data */
    uint8_t  w;     /* bitmap width in px */
    uint8_t  adv;   /* pen advance in px */
    int8_t   xoff;  /* left bearing (may be negative) */
} GfxGlyph;

struct GfxFont {
    uint8_t height;            /* cell height in px (all glyph bitmaps have this many rows) */
    uint8_t baseline;          /* rows from the cell top to the baseline */
    uint8_t first, last;       /* character range covered by glyphs[] */
    const GfxGlyph* glyphs;    /* (last - first + 1) entries */
    const uint8_t*  data;      /* packed 4 bpp bitmaps */
};

#endif
