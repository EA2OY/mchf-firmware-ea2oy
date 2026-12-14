/* EA2OY fork - UI v2 simulator demo: font specimen, mock main screen, themes. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"

static char outdir[512] = ".";

static void save(const char* name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    if (Sim_WritePPM(p)) { fprintf(stderr, "cannot write %s\n", p); }
}

static void specimen(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, 320, 240, t->bg);
    const GfxFont* fs[3] = { &Gfx_Font10, &Gfx_Font12, &Gfx_Font16 };
    const char* names[3] = { "10 px", "12 px", "16 px" };
    int y = 4;
    for (int i = 0; i < 3; i++) {
        char hdr[32];
        snprintf(hdr, sizeof hdr, "Gfx_Font%s", names[i]);
        Gfx_Text(4, y, hdr, fs[i], t->accent, t->bg, GFX_ALIGN_LEFT);
        y += fs[i]->height + 1;
        Gfx_Text(4, y, "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789", fs[i], t->text, t->bg, GFX_ALIGN_LEFT);
        y += fs[i]->height + 1;
        Gfx_Text(4, y, "abcdefghijklmnopqrstuvwxyz .,:;-+/%()#", fs[i], t->text, t->bg, GFX_ALIGN_LEFT);
        y += fs[i]->height + 1;
        Gfx_Text(4, y, "The quick brown fox: 14.074.000 Hz 13.8V", fs[i], t->text_dim, t->bg, GFX_ALIGN_LEFT);
        y += fs[i]->height + 6;
    }
    Gfx_Text(4, y, "Gfx_FontVfo32", &Gfx_Font10, t->accent, t->bg, GFX_ALIGN_LEFT);
    y += 12;
    Gfx_Text(4, y, "14.074.000", &Gfx_FontVfo32, t->text, t->bg, GFX_ALIGN_LEFT);
    Gfx_Text(4, y + 34, "-7.050:12", &Gfx_FontVfo32, t->warn, t->bg, GFX_ALIGN_LEFT);
    /* clipping tests: partially off-screen text */
    Gfx_Text(-10, 226, "clipped-left text", &Gfx_Font12, t->text, t->bg, GFX_ALIGN_LEFT);
    Gfx_Text(330, 226, "right-aligned clipped", &Gfx_Font12, t->text, t->bg, GFX_ALIGN_RIGHT);
}

static void main_screen(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, 320, 240, t->bg);

    static const WPill pills[] = {
        { "USB", WPILL_ACCENT }, { "FIL2 2.4k", WPILL_ON }, { "AGC-M", WPILL_ON },
        { "NR", WPILL_OK }, { "NB", WPILL_OFF },
    };
    Widget_StatusBar(pills, 5, "14:32:07Z", "13.8V", WPILL_OFF);

    /* VFO line */
    Gfx_Text(6, 24, "VFO-A", &Gfx_Font12, t->accent, t->bg, GFX_ALIGN_LEFT);
    Gfx_Text(62, 24, "RX", &Gfx_Font12, t->ok, t->bg, GFX_ALIGN_LEFT);
    int w = Gfx_Text(6, 38, "14.074.000", &Gfx_FontVfo32, t->text, t->bg, GFX_ALIGN_LEFT);
    /* small ".00" sub-digits, baseline-aligned with the big digits */
    Gfx_Text(6 + w + 2, 38 + Gfx_FontVfo32.baseline - Gfx_Font16.baseline, ".00", &Gfx_Font16,
             t->text_dim, t->bg, GFX_ALIGN_LEFT);

    /* S-meter, right side */
    static const WScaleMark marks[] = { {0, "1"}, {30, "5"}, {50, "9"}, {70, "+20"}, {90, "+40"} };
    static WBarMeter sm = { 226, 24, 90, 34, 100, 22, 15, 18, marks, 5, 0, -1, -1 };
    sm.font = &Gfx_Font10;
    sm.drawn_val = -1;
    Widget_BarMeter(&sm, 58, 72);
    Gfx_Text(226, 60, "S9+8", &Gfx_Font12, t->text, t->bg, GFX_ALIGN_LEFT);

    /* spectrum placeholder */
    Gfx_Fill(2, 78, 316, 104, t->panel_alt);
    for (int i = 1; i < 4; i++) { Gfx_HLine(2, 78 + i * 26, 316, t->panel); }
    for (int i = 1; i < 8; i++) { Gfx_VLine(2 + i * 39, 78, 104, t->panel); }
    Gfx_VLine(160, 78, 104, t->warn);
    Gfx_Text(160, 124, "SPECTRUM / WATERFALL", &Gfx_Font12, t->text_dim, t->panel_alt, GFX_ALIGN_CENTER);

    /* encoder values */
    static const char* const lab[3] = { "AF", "RF", "RIT" };
    static const char* const val[3] = { "12", "80", "0" };
    Widget_ValueBar(2, 188, 316, 20, 3, lab, val, 0, &Gfx_Font12);
    Gfx_Text(6, 208, "SQL off   ATT 0 dB   PRE off   STEP 100 Hz", &Gfx_Font10, t->text_dim, t->bg, GFX_ALIGN_LEFT);

    static const char* const keys[5] = { "MENU", "SPLIT", "VFO-A", "TUNE", "MODE" };
    Widget_SoftKeys(keys, 1u << 3, &Gfx_Font12);
}

static void menu_screen(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, 320, 240, t->bg);
    static const WPill pills[] = { { "MENU", WPILL_ACCENT }, { "Audio", WPILL_ON } };
    Widget_StatusBar(pills, 2, "14:32:07Z", "13.8V", WPILL_OFF);
    static const char* const items[] = { "AF Gain", "RF Gain", "Squelch", "Noise reduction", "Noise blanker",
        "AGC mode", "AGC decay", "Filter bandwidth", "Mic gain", "Compressor", "TX power", "CW speed",
        "CW sidetone", "Backlight" };
    static const char* const vals[] = { "12", "80", "off", "on", "off", "Medium", "3", "2.4k", "5", "2", "5 W",
        "18", "650 Hz", "7" };
    WListView lv = { 4, 22, 312, 18, 10, 90, &Gfx_Font12 };
    Widget_ListView(&lv, items, vals, 14, 2, 5);
    static const char* const keys[5] = { "BACK", "", "-", "+", "DEFAULT" };
    Widget_SoftKeys(keys, 0, &Gfx_Font12);
}

static void aa_test(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, 320, 240, t->bg);
    for (int r = 0; r <= 8; r++) {
        Gfx_RRectAA(10 + r * 34, 10, 30, 30, r, t->accent, t->bg);
        Gfx_RRect(10 + r * 34, 50, 30, 30, r, t->accent);
    }
    static const uint16_t blit[16 * 8] = { 0xF800, 0x07E0, 0x001F, 0xFFFF };
    Gfx_Blit(300, 100, 16, 8, blit);
    Gfx_Blit(-4, 100, 16, 8, blit);
}

int main(int argc, char** argv)
{
    if (argc > 1) { snprintf(outdir, sizeof outdir, "%s", argv[1]); }
    Gfx_SetTheme(GFX_THEME_DARK);
    Sim_Clear(0);
    specimen();               save("a_fonts_dark");
    Sim_ResetStats();
    main_screen();            save("b_main_dark");
    printf("main screen pushed %lu pixels (screen = %d)\n", Sim_PixelsWritten(), SIM_W * SIM_H);
    menu_screen();            save("d_menu_dark");
    aa_test();                save("e_shapes_dark");
    Gfx_SetTheme(GFX_THEME_NIGHT_RED);
    main_screen();            save("c_main_night_red");
    Gfx_SetTheme(GFX_THEME_HIGH_CONTRAST);
    main_screen();            save("f_main_high_contrast");
    return 0;
}
