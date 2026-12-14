/* EA2OY fork - UI v2 icon format (4 bpp alpha, drawn with a fg colour over a flat bg). GPLv3. */
#ifndef GFX_ICON_H
#define GFX_ICON_H
#include <stdint.h>
#include "gfx.h"

/* Row-major, each row padded to a whole byte ((w+1)/2 bytes), high nibble = left pixel. */
struct GfxIcon {
    uint8_t w, h;
    const uint8_t* data;
};

#endif
