/* EA2OY fork - PC simulator of the hy28 LCD primitives used by the UI v2 gfx layer. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "lcd_sim.h"
#include "gfx_lcd.h"

static uint16_t fb[SIM_W * SIM_H];
static int win_x, win_y, win_w, win_h, win_pos;
static unsigned long pixels;

void Sim_Clear(uint16_t c) { for (int i = 0; i < SIM_W * SIM_H; i++) { fb[i] = c; } }
const uint16_t* Sim_Framebuffer(void) { return fb; }
unsigned long Sim_PixelsWritten(void) { return pixels; }
void Sim_ResetStats(void) { pixels = 0; }

void UiLcdHy28_DrawFullRect(unsigned short x, unsigned short y, unsigned short height,
                            unsigned short width, unsigned short color)
{
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            if (x + i < SIM_W && y + j < SIM_H) { fb[(y + j) * SIM_W + x + i] = color; }
        }
    }
    pixels += (unsigned long)height * width;
}

void UiLcdHy28_BulkPixel_OpenWrite(unsigned short x, unsigned short width,
                                   unsigned short y, unsigned short height)
{
    win_x = x; win_y = y; win_w = width; win_h = height; win_pos = 0;
}

void UiLcdHy28_BulkPixel_PutBuffer(uint16_t* buf, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++, win_pos++) {
        int px = win_x + win_pos % win_w, py = win_y + win_pos / win_w;
        if (win_pos / win_w < win_h && px < SIM_W && py < SIM_H) { fb[py * SIM_W + px] = buf[i]; }
        else { fprintf(stderr, "sim: write outside window/screen\n"); }
    }
    pixels += len;
}

void UiLcdHy28_BulkPixel_BufferFlush(void) {}

void UiLcdHy28_BulkPixel_CloseWrite(void)
{
    if (win_pos != win_w * win_h) { fprintf(stderr, "sim: window not filled (%d of %d)\n", win_pos, win_w * win_h); }
}

void GfxLcd_FillRect(int x, int y, int w, int h, uint16_t color)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SIM_W ? SIM_W : x + w, y1 = y + h > SIM_H ? SIM_H : y + h;
    if (x1 <= x0 || y1 <= y0) { return; }
    UiLcdHy28_DrawFullRect((unsigned short)x0, (unsigned short)y0,
                           (unsigned short)(y1 - y0), (unsigned short)(x1 - x0), color);
}

void GfxLcd_BlitRect(int x, int y, int w, int h, const uint16_t* pixels)
{
    if (w <= 0 || h <= 0 || !pixels) { return; }
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SIM_W ? SIM_W : x + w, y1 = y + h > SIM_H ? SIM_H : y + h;
    if (x1 <= x0 || y1 <= y0) { return; }
    UiLcdHy28_BulkPixel_OpenWrite((unsigned short)x0, (unsigned short)(x1 - x0),
                                  (unsigned short)y0, (unsigned short)(y1 - y0));
    for (int row = y0; row < y1; row++) {
        UiLcdHy28_BulkPixel_PutBuffer((uint16_t*)(uintptr_t)(pixels + (row - y) * w + (x0 - x)),
                                      (uint32_t)(x1 - x0));
    }
    UiLcdHy28_BulkPixel_CloseWrite();
}

int Sim_WritePPM(const char* path)
{
    FILE* f = fopen(path, "wb");
    if (!f) { return -1; }
    fprintf(f, "P6\n%d %d\n255\n", SIM_W, SIM_H);
    for (int i = 0; i < SIM_W * SIM_H; i++) {
        uint16_t p = fb[i];
        int r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
        unsigned char rgb[3] = { (unsigned char)((r << 3) | (r >> 2)), (unsigned char)((g << 2) | (g >> 4)),
                                 (unsigned char)((b << 3) | (b >> 2)) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    return 0;
}
