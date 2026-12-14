/* EA2OY fork - FENIX splash simulator demo: animation frames, final screen, problem panel. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "lcd_sim.h"
#include "gfx.h"
#include "splash.h"

static char outdir[512] = ".";
static int skip_after = -1, skip_calls;

static void save(const char* name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    if (Sim_WritePPM(p)) { fprintf(stderr, "cannot write %s\n", p); }
}

static void backlight(void) { /* nothing in the simulator */ }

static bool skip_hook(void) { return skip_after >= 0 && ++skip_calls > skip_after; }

static SplashInfo make_info(int anim_ms)
{
    SplashInfo i;
    memset(&i, 0, sizeof i);
    i.uhsdr_version = "3.0.1";
    i.fw_version = "Beta 2";
    i.hw_line = "mcHF v0.6 | Si570 | 24LC1025";
    i.anim_ms = (uint16_t)anim_ms;
    i.backlight_on = backlight;
    return i;
}

int main(int argc, char** argv)
{
    if (argc > 1) { snprintf(outdir, sizeof outdir, "%s", argv[1]); }
    SplashInfo info = make_info(0);

    /* animation frames over the static layout */
    Sim_Clear(0);
    Splash_Begin(&info);
    static const int ts[] = { 0, 24, 48, 72, 96, 120, 144, 168, 192, 216, 240, 256 };
    for (unsigned i = 0; i < sizeof ts / sizeof ts[0]; i++) {
        char n[64];
        Gfx_Fill(0, 136, 320, 104, 0x0842);
        Splash_RenderFrame(ts[i]);
        snprintf(n, sizeof n, "splash_f%03d", ts[i]);
        save(n);
    }

    /* real run (fixed-step animation) incl. pixel/frame statistics */
    info = make_info(1200);
    Sim_Clear(0);
    Sim_ResetStats();
    Splash_Begin(&info);
    printf("Splash_Begin: %lu pixels written (animation + static)\n", Sim_PixelsWritten());
    save("splash_begin_done");
    Splash_SetProgress(42, "Audio codec");
    save("splash_progress");
    Splash_SetProgress(100, "Display");
    Splash_End(0);
    save("splash_final");

    /* skip test: skip hook fires on the 3rd call -> animation must abort early */
    info = make_info(1200);
    info.skip = skip_hook;
    skip_after = 2; skip_calls = 0;
    Sim_ResetStats();
    Splash_Begin(&info);
    printf("skipped run: %lu pixels written\n", Sim_PixelsWritten());
    Splash_End(0);
    skip_after = -1;

    /* two warnings */
    info = make_info(0);
    Sim_Clear(0);
    Splash_Begin(&info);
    Splash_SetProgress(70, "Audio codec");
    Splash_LogProblem("Local Oscillator NOT Detected!");
    Splash_LogProblem("PA Bias is 0, TX not possible");
    save("splash_warn2");
    Splash_LogProblem("Config EEPROM: not supported (type 4)");
    Splash_Notice("Firmware change detected!\nPlease review settings!");
    Splash_End(0);
    save("splash_warn4");

    /* notice only */
    Sim_Clear(0);
    Splash_Begin(&info);
    Splash_Notice("Firmware change detected - review settings");
    Splash_End(0);
    save("splash_notice");

    /* 24 px icon on the flat background */
    Sim_Clear(0x0842);
    Splash_DrawIcon24(8, 8, 0x0842);
    Splash_DrawIcon24(40, 8, 0x2104);
    save("splash_icon24");
    return 0;
}
