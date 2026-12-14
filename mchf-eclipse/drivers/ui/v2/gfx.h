/* EA2OY fork - UI v2 graphics layer on top of UiLcdHy28_* (no framebuffer). GPLv3. */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include <stdbool.h>

typedef struct GfxFont GfxFont;   /* defined by gfx_font.h (P1) */
typedef struct GfxIcon GfxIcon;   /* defined by gfx_icon.h (P1) */
enum { GFX_ALIGN_LEFT = 0, GFX_ALIGN_CENTER = 1, GFX_ALIGN_RIGHT = 2 };

void Gfx_Fill(int x, int y, int w, int h, uint16_t c);
void Gfx_RRect(int x, int y, int w, int h, int r, uint16_t c);
/* Anti-aliased text blended against the flat background colour bg. Returns text width in px. */
int  Gfx_Text(int x, int y, const char* s, const GfxFont* f, uint16_t fg, uint16_t bg, uint8_t align);
int  Gfx_TextWidth(const char* s, const GfxFont* f);
void Gfx_Icon(int x, int y, const GfxIcon* ic, uint16_t fg, uint16_t bg);
void Gfx_Blit(int x, int y, int w, int h, const uint16_t* px);
#endif
