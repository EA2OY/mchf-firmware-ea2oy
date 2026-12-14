/* EA2OY fork - STM32F4 HY28 LCD bulk pixel bridge for UI v2. GPLv3. */
#ifndef GFX_SIM

#include "gfx_lcd.h"
#include <stddef.h>

#define UIV2_LCD_W 320
#define UIV2_LCD_H 240
#define FILL_CHUNK_PX 64

static int clamp_rect(int x, int y, int w, int h, int* cx0, int* cy0, int* cw, int* ch)
{
    if (w <= 0 || h <= 0) {
        return 0;
    }
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > UIV2_LCD_W) ? UIV2_LCD_W : (x + w);
    int y1 = (y + h > UIV2_LCD_H) ? UIV2_LCD_H : (y + h);
    if (x1 <= x0 || y1 <= y0) {
        return 0;
    }
    *cx0 = x0;
    *cy0 = y0;
    *cw  = x1 - x0;
    *ch  = y1 - y0;
    return 1;
}

void GfxLcd_FillRect(int x, int y, int w, int h, uint16_t color)
{
    int x0, y0, cw, ch;
    if (!clamp_rect(x, y, w, h, &x0, &y0, &cw, &ch)) {
        return;
    }

    uint16_t chunk[FILL_CHUNK_PX];
    uint32_t total = (uint32_t)cw * (uint32_t)ch;
    uint32_t nfill = (total < FILL_CHUNK_PX) ? total : FILL_CHUNK_PX;
    for (uint32_t i = 0; i < nfill; i++) {
        chunk[i] = color;
    }

    UiLcdHy28_BulkPixel_OpenWrite((unsigned short)x0, (unsigned short)cw,
                                  (unsigned short)y0, (unsigned short)ch);
    while (total > 0u) {
        uint32_t n = (total < FILL_CHUNK_PX) ? total : FILL_CHUNK_PX;
        UiLcdHy28_BulkPixel_PutBuffer(chunk, n);
        total -= n;
    }
    UiLcdHy28_BulkPixel_CloseWrite();
}

void GfxLcd_BlitRect(int x, int y, int w, int h, const uint16_t* pixels)
{
    int x0, y0, cw, ch;
    if (pixels == NULL || !clamp_rect(x, y, w, h, &x0, &y0, &cw, &ch)) {
        return;
    }

    UiLcdHy28_BulkPixel_OpenWrite((unsigned short)x0, (unsigned short)cw,
                                  (unsigned short)y0, (unsigned short)ch);
    if (x0 == x && cw == w) {
        const uint16_t* src = pixels + (y0 - y) * w;
        UiLcdHy28_BulkPixel_PutBuffer((uint16_t*)(uintptr_t)src, (uint32_t)cw * (uint32_t)ch);
    } else {
        for (int row = 0; row < ch; row++) {
            const uint16_t* src = pixels + ((y0 + row) - y) * w + (x0 - x);
            UiLcdHy28_BulkPixel_PutBuffer((uint16_t*)(uintptr_t)src, (uint32_t)cw);
        }
    }
    UiLcdHy28_BulkPixel_CloseWrite();
}

#endif /* GFX_SIM */
