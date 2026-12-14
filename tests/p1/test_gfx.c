/* EA2OY fork - P1 PC tests of the UI v2 gfx layer (uses sim/lcd_sim.c). GPLv3. */
#include <stdio.h>
#include <string.h>
#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_icon.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* count pixels that differ from c outside / inside a rect */
static int diff_outside(uint16_t c, int x, int y, int w, int h)
{
    const uint16_t* fb = Sim_Framebuffer();
    int n = 0;
    for (int j = 0; j < SIM_H; j++) {
        for (int i = 0; i < SIM_W; i++) {
            int in = i >= x && i < x + w && j >= y && j < y + h;
            if (!in && fb[j * SIM_W + i] != c) { n++; }
        }
    }
    return n;
}

int main(void)
{
    CHECK(Gfx_Blend16(0xFFFF, 0x0000, 0) == 0x0000);
    CHECK(Gfx_Blend16(0xFFFF, 0x0000, 15) == 0xFFFF);
    CHECK(Gfx_Blend16(0xF800, 0x0000, 8) != 0 && Gfx_Blend16(0xF800, 0x0000, 8) != 0xF800);
    CHECK(Gfx_TextWidth("", &Gfx_Font12) == 0);
    CHECK(Gfx_TextWidth("AB", &Gfx_Font12) == Gfx_TextWidth("A", &Gfx_Font12) + Gfx_TextWidth("B", &Gfx_Font12));
    CHECK(Gfx_TextWidth("0", &Gfx_FontVfo32) == Gfx_TextWidth("8", &Gfx_FontVfo32));   /* fixed pitch digits */

    /* text stays inside its (widened) field */
    Sim_Clear(0x0000);
    int w = Gfx_Text(100, 50, "Hello", &Gfx_Font16, 0xFFFF, 0x0000, GFX_ALIGN_LEFT);
    CHECK(w == Gfx_TextWidth("Hello", &Gfx_Font16));
    CHECK(diff_outside(0x0000, 99, 50, w + 2, Gfx_Font16.height) == 0);

    /* fixed field: exactly the field is repainted with bg */
    Sim_Clear(0x1234);
    Gfx_TextFixedField(20, 30, 80, "12", &Gfx_Font12, 0xFFFF, 0x0000, GFX_ALIGN_RIGHT);
    CHECK(diff_outside(0x1234, 20, 30, 80, Gfx_Font12.height) == 0);
    CHECK(Sim_Framebuffer()[30 * SIM_W + 20] == 0x0000);
    /* text wider than the field is clipped to it */
    Sim_Clear(0x1234);
    Gfx_TextFixedField(20, 30, 20, "MMMMMMMMMM", &Gfx_Font12, 0xFFFF, 0x0000, GFX_ALIGN_LEFT);
    CHECK(diff_outside(0x1234, 20, 30, 20, Gfx_Font12.height) == 0);

    /* clipping at all four screen edges must not touch memory out of range (sim reports) */
    Sim_Clear(0);
    Gfx_Text(-20, -5, "clip", &Gfx_Font16, 0xFFFF, 0, GFX_ALIGN_LEFT);
    Gfx_Text(330, 235, "clip", &Gfx_Font16, 0xFFFF, 0, GFX_ALIGN_RIGHT);
    Gfx_Text(319, 239, "clip", &Gfx_Font16, 0xFFFF, 0, GFX_ALIGN_LEFT);
    Gfx_Text(500, 500, "off", &Gfx_Font16, 0xFFFF, 0, GFX_ALIGN_LEFT);
    Gfx_Fill(-10, -10, 400, 400, 0x0001);
    Gfx_RRectAA(-3, -3, 30, 30, 8, 0xFFFF, 0);
    Gfx_Blit(310, 230, 40, 40, (const uint16_t*)Sim_Framebuffer());

    /* AA rrect: confined to its rect */
    Sim_Clear(0x0000);
    Gfx_RRectAA(40, 40, 50, 20, 6, 0xFFFF, 0x0000);
    CHECK(diff_outside(0x0000, 40, 40, 50, 20) == 0);
    CHECK(Sim_Framebuffer()[40 * SIM_W + 40] == 0x0000);          /* corner pixel is background */
    CHECK(Sim_Framebuffer()[50 * SIM_W + 60] == 0xFFFF);          /* interior */

    /* bar meter: incremental redraw touches fewer pixels than a full one */
    Gfx_SetTheme(GFX_THEME_DARK);
    WBarMeter m = { 10, 10, 100, 20, 100, 20, 15, 18, 0, 0, &Gfx_Font10, -1, -1 };
    Sim_Clear(0);
    Widget_BarMeter(&m, 30, 30);
    Sim_ResetStats();
    Widget_BarMeter(&m, 35, 40);
    CHECK(Sim_PixelsWritten() < 100u * 20u / 2u);
    CHECK(Sim_PixelsWritten() > 0);

    /* icon: 3x3, centre fully opaque, stays inside its rect */
    {
        static const uint8_t icd[] = { 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00 };   /* rows of (3+1)/2 = 2 bytes */
        static const GfxIcon ic = { 3, 3, icd };
        Sim_Clear(0x0000);
        Gfx_Icon(10, 10, &ic, 0xFFFF, 0x0000);
        CHECK(Sim_Framebuffer()[11 * SIM_W + 11] == 0xFFFF);
        CHECK(diff_outside(0x0000, 10, 10, 3, 3) == 0);
        Gfx_Icon(-1, -1, &ic, 0xFFFF, 0x0000);   /* clipped */
        Gfx_Icon(319, 239, &ic, 0xFFFF, 0x0000);
    }
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
