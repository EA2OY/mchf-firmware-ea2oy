/* EA2OY fork - LCD primitives used by the UI v2 gfx layer.
 * On the target this is the real hy28 driver; for the PC simulator (GFX_SIM) the same
 * prototypes are provided by sim/lcd_sim.c. GPLv3. */
#ifndef GFX_LCD_H
#define GFX_LCD_H
#include <stdint.h>
#ifdef GFX_SIM
void UiLcdHy28_DrawFullRect(unsigned short x, unsigned short y, unsigned short height,
                            unsigned short width, unsigned short color);
void UiLcdHy28_BulkPixel_OpenWrite(unsigned short x, unsigned short width,
                                   unsigned short y, unsigned short height);
void UiLcdHy28_BulkPixel_PutBuffer(uint16_t* pixel_buffer, uint32_t len);
void UiLcdHy28_BulkPixel_BufferFlush(void);
void UiLcdHy28_BulkPixel_CloseWrite(void);
#else
#include "uhsdr_board.h"
#include "ui_lcd_hy28.h"
#endif

/* Bulk pixel LCD bridge (implemented in gfx_lcd_mchf.c on target, lcd_sim.c in GFX_SIM) */
void GfxLcd_FillRect(int x, int y, int w, int h, uint16_t color);
void GfxLcd_BlitRect(int x, int y, int w, int h, const uint16_t* pixels);
#endif
