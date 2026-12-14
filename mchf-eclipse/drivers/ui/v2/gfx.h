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

/* ---- additions (P1) ---- */
#define GFX_SCR_W 320
#define GFX_SCR_H 240
void Gfx_HLine(int x, int y, int w, uint16_t c);
void Gfx_VLine(int x, int y, int h, uint16_t c);
/* Filled rounded rect (r <= 8) with anti-aliased corners blended against the surrounding colour bg. */
void Gfx_RRectAA(int x, int y, int w, int h, int r, uint16_t c, uint16_t bg);
/* Clears a w-px wide, font-height-tall field with bg and draws s inside it (align within the field,
 * text clipped to the field), in one LCD window: no flicker when a value changes. Returns text width. */
int  Gfx_TextFixedField(int x, int y, int w, const char* s, const GfxFont* f,
                        uint16_t fg, uint16_t bg, uint8_t align);
/* Blend fg over bg with 4-bit alpha (0..15), RGB565. */
uint16_t Gfx_Blend16(uint16_t fg, uint16_t bg, uint8_t a);
#endif
