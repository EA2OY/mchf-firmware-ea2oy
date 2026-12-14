/* EA2OY fork - Beta 2 main-screen simulator: renders the REAL screen_main.c with mock state.
 * Build "before" (no -DB2_AFTER) or "after" (-DB2_AFTER) with sim/build_b2.sh. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "screen.h"
#include "screen_main.h"
#ifdef B2_AFTER
#include "osd.h"
#include "band_sel.h"
#endif

static char outdir[512] = ".";
static const char* prefix = "b2_before_";

static void save(const char* name)
{
    char p[700];
    snprintf(p, sizeof p, "%s/%s%s.ppm", outdir, prefix, name);
    if (Sim_WritePPM(p)) { fprintf(stderr, "cannot write %s\n", p); }
}

static uint8_t spec[256];
static uint8_t wf[56 * 256];

static void mock_signals(void)
{
    for (int i = 0; i < 256; i++) {
        int v = 20 + (i * 7 % 13);
        int d = i - 128;
        if (d < 0) { d = -d; }
        if (d < 10) { v += 120 - d * 10; }
        int d2 = i - 60; if (d2 < 0) { d2 = -d2; }
        if (d2 < 4) { v += 70 - d2 * 15; }
        spec[i] = (uint8_t)(v > 255 ? 255 : v);
    }
    for (int r = 0; r < 56; r++) {
        for (int i = 0; i < 256; i++) {
            int v = spec[i] / 5 + ((i * 3 + r * 5) % 7);
            wf[r * 256 + i] = (uint8_t)(v > 63 ? 63 : v);
        }
    }
}

static void base_state(MainScreenState* ms)
{
    MainScreen_InitDefaults(ms);
    ms->freq_hz = 14074000u;
    ms->vfo_b_freq_hz = 7074000u;
    ms->spec_center_hz = 14074000u;
    ms->spec_span_hz = 48000u;
    ms->rx_filter_lo_hz = 300;
    ms->rx_filter_hi_hz = 2700;
    ms->spectrum_bins = spec; ms->spec_len = 256; ms->spectrum_seq = 1;
    ms->waterfall_ring = wf; ms->wfall_w = 256; ms->wfall_stride = 256;
    ms->wfall_rows = 56; ms->wfall_head = 0; ms->waterfall_seq = 1;
    snprintf(ms->clock_str, sizeof ms->clock_str, "14:32:07Z");
    ms->s_val = 58; ms->s_peak = 62;
    snprintf(ms->s_text, sizeof ms->s_text, "S9+8");
}

static void draw(void)
{
    Screen_Switch(&MainScreen);
    MainScreen_Invalidate();
    Screen_Update();
}

#ifdef B2_AFTER
#include "b2_after_states.inc"
#else
int main(int argc, char** argv)
{
    if (argc > 1) { snprintf(outdir, sizeof outdir, "%s", argv[1]); }
    Gfx_SetTheme(GFX_THEME_DARK);
    mock_signals();
    MainScreenState* ms = MainScreen_State();
    base_state(ms);
    draw();
    save("rx");

    /* user turned AF/RF/RIT: native values changed, v2 shows only the encoder bar */
    snprintf(ms->enc_values[0], sizeof ms->enc_values[0], "25");
    Screen_Update();
    save("rx_af_changed");

    ms->tx_active = true; ms->po_mw = 4800; ms->swr_x100 = 130; ms->alc_pct = 40;
    Screen_Update();
    save("tx");
    return 0;
}
#endif
