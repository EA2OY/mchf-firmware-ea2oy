/* EA2OY fork - P2 unit tests & simulator PNG renders (screen manager, IARU R1 bandplan, main screen, touch). GPLv3. */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "screen.h"
#include "bandplan_iaru_r1.h"
#include "screen_main.h"

enum {
    TEST_F3 = 9,
    TEST_F1 = 10,
    TEST_F2 = 11,
    TEST_F4 = 12,
    TEST_F5 = 14
};

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static char outdir[512] = ".";

static void save_ppm(const char* name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    CHECK(Sim_WritePPM(p) == 0);
}

/* ---------------------------------------------------------------- screen manager tests */

static int log_a_enter, log_a_exit, log_a_draw, log_a_upd, log_a_key, log_a_enc, log_a_touch;
static int log_b_enter, log_b_exit, log_b_draw;

static void a_enter(void) { log_a_enter++; }
static void a_exit(void)  { log_a_exit++; }
static void a_draw(void)  { log_a_draw++; }
static void a_upd(void)   { log_a_upd++; }
static bool a_key(uint8_t k, bool h)   { log_a_key += (k + (h ? 100 : 0)); return true; }
static void a_enc(uint8_t e, int d)    { log_a_enc += (e + d * 10); }
static bool a_touch(int x, int y, bool h) { log_a_touch += x + y + (h ? 1000 : 0); return true; }

static void b_enter(void) { log_b_enter++; }
static void b_exit(void)  { log_b_exit++; }
static void b_draw(void)  { log_b_draw++; }

static const Screen test_scr_a = {
    .name      = "TestA",
    .enter     = a_enter,
    .exit      = a_exit,
    .draw_full = a_draw,
    .update    = a_upd,
    .on_key    = a_key,
    .on_enc    = a_enc
};

/* Positional initializer (like digitext_view.c) */
static const Screen test_scr_b = {
    "TestB", b_enter, b_exit, b_draw, NULL, NULL, NULL
};

static void test_screen_manager(void)
{
    CHECK(Screen_Current() == NULL);
    CHECK(Screen_OnKey(TEST_F1, false) == false);
    CHECK(Screen_OnTouch(10, 10, false) == false);
    Screen_Update();
    Screen_OnEnc(0, 1);

    Screen_SetTouchHandler(&test_scr_a, a_touch);
    Screen_Switch(&test_scr_a);
    CHECK(Screen_Current() == &test_scr_a);
    CHECK(log_a_enter == 1 && log_a_draw == 1 && log_a_exit == 0);

    /* Switching to the same screen is a no-op */
    Screen_Switch(&test_scr_a);
    CHECK(log_a_enter == 1 && log_a_draw == 1 && log_a_exit == 0);

    Screen_Update();
    CHECK(log_a_upd == 1);
    CHECK(Screen_OnKey(TEST_F2, true) == true);
    CHECK(log_a_key == TEST_F2 + 100);
    Screen_OnEnc(2, -3);
    CHECK(log_a_enc == 2 - 30);
    CHECK(Screen_OnTouch(50, 60, true) == true);
    CHECK(log_a_touch == 50 + 60 + 1000);

    /* Switch to B (NULL on_touch) */
    Screen_Switch(&test_scr_b);
    CHECK(Screen_Current() == &test_scr_b);
    CHECK(log_a_exit == 1 && log_b_enter == 1 && log_b_draw == 1);
    CHECK(Screen_OnTouch(10, 10, false) == false);
    CHECK(Screen_OnKey(TEST_F1, false) == false);

    Screen_Switch(NULL);
    CHECK(log_b_exit == 1);
    CHECK(Screen_Current() == NULL);
}

/* ---------------------------------------------------------------- IARU R1 bandplan tests */

static void test_bandplan(void)
{
    CHECK(BandPlan_BandCount() == 10);
    int nseg = BandPlan_SegmentCount();
    CHECK(nseg > 30);

    /* Table invariants: strictly ascending, non-overlapping, every segment inside a band */
    uint32_t prev_end = 0;
    for (int i = 0; i < nseg; i++) {
        const BandPlanSegment* s = BandPlan_GetSegment(i);
        CHECK(s != NULL);
        CHECK(s->min_hz < s->max_hz);
        CHECK(s->min_hz >= prev_end);
        CHECK(BandPlan_FindBand(s->min_hz) != NULL);
        prev_end = s->max_hz;
    }

    /* 160m */
    CHECK(BandPlan_ModeAt(1809999u) == BP_MODE_OUT_OF_BAND);
    CHECK(!BandPlan_InBand(1809999u));
    CHECK(!BandPlan_IsTxAllowed(1809999u));
    CHECK(BandPlan_ModeAt(1810000u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(1838000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(1840000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(1843000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(2000000u) == BP_MODE_PHONE);
    CHECK(BandPlan_IsTxAllowed(2000000u));
    CHECK(BandPlan_ModeAt(2000001u) == BP_MODE_OUT_OF_BAND);

    /* 80m */
    CHECK(BandPlan_ModeAt(3500000u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(3573000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(3615000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(3650000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(3800000u) == BP_MODE_PHONE);

    /* 60m */
    CHECK(BandPlan_ModeAt(5351500u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(5354000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(5366200u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(5366500u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(5366501u) == BP_MODE_OUT_OF_BAND);

    /* 40m */
    CHECK(BandPlan_ModeAt(6999999u) == BP_MODE_OUT_OF_BAND);
    CHECK(BandPlan_ModeAt(7000000u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(7040000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(7055000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(7074000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(7200000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(7200001u) == BP_MODE_OUT_OF_BAND);

    /* 30m (CW + Digi only, no phone) */
    CHECK(BandPlan_ModeAt(10100000u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(10136000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(10150000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(10150001u) == BP_MODE_OUT_OF_BAND);

    /* 20m + IBP Beacon */
    CHECK(BandPlan_ModeAt(14025000u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(14074000u) == BP_MODE_DIGI);
    CHECK(BandPlan_IsTxAllowed(14074000u));
    CHECK(BandPlan_ModeAt(14100000u) == BP_MODE_BEACON);
    CHECK(BandPlan_InBand(14100000u));
    CHECK(!BandPlan_IsTxAllowed(14100000u));
    CHECK(BandPlan_ModeAt(14101000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(14200000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(14350000u) == BP_MODE_PHONE);

    /* 17m, 15m, 12m IBP Beacons */
    CHECK(BandPlan_ModeAt(18110000u) == BP_MODE_BEACON && !BandPlan_IsTxAllowed(18110000u));
    CHECK(BandPlan_ModeAt(21150000u) == BP_MODE_BEACON && !BandPlan_IsTxAllowed(21150000u));
    CHECK(BandPlan_ModeAt(24930000u) == BP_MODE_BEACON && !BandPlan_IsTxAllowed(24930000u));

    /* 10m + Guard channel */
    CHECK(BandPlan_ModeAt(28030000u) == BP_MODE_CW);
    CHECK(BandPlan_ModeAt(28074000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(28200000u) == BP_MODE_BEACON && !BandPlan_IsTxAllowed(28200000u));
    CHECK(BandPlan_ModeAt(28500000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(29250000u) == BP_MODE_DIGI);
    CHECK(BandPlan_ModeAt(29515000u) == BP_MODE_GUARD && !BandPlan_IsTxAllowed(29515000u));
    CHECK(BandPlan_ModeAt(29600000u) == BP_MODE_PHONE && BandPlan_IsTxAllowed(29600000u));
    CHECK(BandPlan_ModeAt(29700000u) == BP_MODE_PHONE);
    CHECK(BandPlan_ModeAt(29700001u) == BP_MODE_OUT_OF_BAND);
}

/* ---------------------------------------------------------------- MainScreen callback & touch tests */

static int cb_softkey_idx = -1, cb_softkey_cnt;
static bool cb_softkey_hold;
static int cb_pill_idx = -1, cb_clock_cnt, cb_vfo_cnt, cb_meter_cnt, cb_enc_idx = -1;
static int cb_spec_cnt;
static uint32_t cb_spec_freq;

static void on_sk(int i, bool h) { cb_softkey_idx = i; cb_softkey_hold = h; cb_softkey_cnt++; }
static void on_pill(int i, bool h) { (void)h; cb_pill_idx = i; }
static void on_clk(bool h) { (void)h; cb_clock_cnt++; }
static void on_vfo(bool h) { (void)h; cb_vfo_cnt++; }
static void on_mtr(bool h) { (void)h; cb_meter_cnt++; }
static void on_spec(int x, int y, uint32_t f, bool h) { (void)x; (void)y; (void)h; cb_spec_cnt++; cb_spec_freq = f; }
static void on_enc_t(int i, bool h) { (void)h; cb_enc_idx = i; }

static uint8_t sim_spec[MAINSCR_SPEC_W];
static uint8_t sim_wfall[MAINSCR_WFALL_H * MAINSCR_SPEC_W];

static void fill_sim_rf(uint32_t seed)
{
    for (int r = 0; r < MAINSCR_WFALL_H; r++) {
        for (int c = 0; c < MAINSCR_SPEC_W; c++) {
            float x = (float)c;
            float base = 18.0f + 8.0f * sinf(x * 0.05f + (float)r * 0.1f);
            float p1 = 160.0f * expf(-((x - 158.0f) * (x - 158.0f)) / 42.0f);
            float p2 = 110.0f * expf(-((x - 95.0f)  * (x - 95.0f))  / 18.0f);
            float p3 = 95.0f  * expf(-((x - 210.0f) * (x - 210.0f)) / 24.0f);
            float p4 = 75.0f  * expf(-((x - 268.0f) * (x - 268.0f)) / 14.0f);
            float jit = (float)(((c * 37 + r * 17 + (int)seed) % 19) - 9);
            float v = base + p1 + p2 + p3 + p4 + jit;
            if (v < 0.0f)   { v = 0.0f; }
            if (v > 255.0f) { v = 255.0f; }
            if (r == 0) {
                sim_spec[c] = (uint8_t)v;
            }
            sim_wfall[r * MAINSCR_SPEC_W + c] = (uint8_t)((v * 63.0f) / 255.0f);
        }
    }
}

static void test_main_screen_behavior(void)
{
    MainScreenState* st = MainScreen_State();
    MainScreen_InitDefaults(st);
    fill_sim_rf(1u);

    st->freq_hz        = 14074000u;
    st->spec_center_hz = 14084000u;
    st->spec_span_hz   = 48000u;
    st->spectrum_bins  = sim_spec;
    st->spectrum_seq   = 1u;
    st->waterfall_ring = sim_wfall;
    st->wfall_rows     = MAINSCR_WFALL_H;
    st->wfall_head     = 0u;
    st->waterfall_seq  = 1u;
    st->s_val          = 58u;
    st->s_peak         = 70u;
    snprintf(st->s_text, sizeof st->s_text, "S9+8");
    snprintf(st->clock_str, sizeof st->clock_str, "14:32:07Z");

    MainScreenCallbacks cb = {
        .on_softkey        = on_sk,
        .on_pill_touch     = on_pill,
        .on_clock_touch    = on_clk,
        .on_vfo_touch      = on_vfo,
        .on_meter_touch    = on_mtr,
        .on_spectrum_touch = on_spec,
        .on_enc_touch      = on_enc_t
    };
    MainScreen_SetCallbacks(&cb);

    Gfx_SetTheme(GFX_THEME_DARK);
    Screen_Switch(&MainScreen);
    CHECK(Screen_Current() == &MainScreen);

    /* Differential update checks */
    Sim_ResetStats();
    Screen_Update();
    CHECK(Sim_PixelsWritten() == 0u);

    /* Clock tick must push only the clock field */
    snprintf(st->clock_str, sizeof st->clock_str, "14:32:08Z");
    Sim_ResetStats();
    Screen_Update();
    CHECK(Sim_PixelsWritten() > 0u && Sim_PixelsWritten() < 1500u);

    /* S-meter small delta */
    st->s_val = 62u;
    Sim_ResetStats();
    Screen_Update();
    CHECK(Sim_PixelsWritten() > 0u && Sim_PixelsWritten() < 2500u);

    /* Frequency change only redraws VFO + spectrum/bandplan, far less than full screen */
    st->freq_hz = 14074500u;
    Sim_ResetStats();
    Screen_Update();
    CHECK(Sim_PixelsWritten() > 0u && Sim_PixelsWritten() < 35000u);

    /* Touch hit-testing: F1..F5 softkeys */
    cb_softkey_cnt = 0;
    for (int i = 0; i < 5; i++) {
        int tx = 1 + i * 64 + 30;
        CHECK(Screen_OnTouch(tx, 230, i == 0));
        CHECK(cb_softkey_idx == i);
        CHECK(cb_softkey_hold == (i == 0));
    }
    CHECK(cb_softkey_cnt == 5);

    /* Disabled softkey F4 must not fire */
    st->softkey_disabled_mask = 1u << 3;
    CHECK(Screen_OnTouch(1 + 3 * 64 + 30, 230, false));
    CHECK(cb_softkey_cnt == 5);
    st->softkey_disabled_mask = 0u;

    /* Physical F1..F5 keys */
    cb_softkey_idx = -1;
    CHECK(Screen_OnKey(TEST_F1, false) && cb_softkey_idx == 0);
    CHECK(Screen_OnKey(TEST_F2, false) && cb_softkey_idx == 1);
    CHECK(Screen_OnKey(TEST_F3, false) && cb_softkey_idx == 2);
    CHECK(Screen_OnKey(TEST_F4, false) && cb_softkey_idx == 3);
    CHECK(Screen_OnKey(TEST_F5, true)  && cb_softkey_idx == 4 && cb_softkey_hold == true);

    /* Encoder bar touch */
    CHECK(Screen_OnTouch(50, 210, false)  && cb_enc_idx == 0 && st->enc_active == 0);
    CHECK(Screen_OnTouch(160, 210, false) && cb_enc_idx == 1 && st->enc_active == 1);
    CHECK(Screen_OnTouch(270, 210, false) && cb_enc_idx == 2 && st->enc_active == 2);

    /* Status bar pills & clock touch */
    cb_pill_idx = -1;
    CHECK(Screen_OnTouch(15, 8, false) && cb_pill_idx == 0);
    CHECK(Screen_OnTouch(48, 8, false) && cb_pill_idx == 1);
    CHECK(Screen_OnTouch(240, 8, false) && cb_clock_cnt == 1);

    /* VFO, meter, spectrum touch */
    CHECK(Screen_OnTouch(100, 50, false) && cb_vfo_cnt == 1);
    CHECK(Screen_OnTouch(260, 50, false) && cb_meter_cnt == 1);
    CHECK(Screen_OnTouch(2 + MAINSCR_SPEC_W / 2, 110, false) && cb_spec_cnt == 1);
    CHECK(cb_spec_freq == st->spec_center_hz);
    CHECK(Screen_OnTouch(2, 110, false) && cb_spec_cnt == 2);
    CHECK(cb_spec_freq == st->spec_center_hz - st->spec_span_hz / 2u);

    /* Out of screen bounds */
    CHECK(Screen_OnTouch(-1, 10, false) == false);
    CHECK(Screen_OnTouch(320, 10, false) == false);
    CHECK(Screen_OnTouch(10, 240, false) == false);
}

static void render_gallery(void)
{
    MainScreenState* st = MainScreen_State();

    /* 1. Dark theme: 20m showing CW, Digi, IBP Beacon, and SSB segments in one 48k span */
    MainScreen_InitDefaults(st);
    fill_sim_rf(11u);
    st->freq_hz             = 14074000u;
    st->vfo_b_freq_hz       = 14105000u;
    st->spec_center_hz      = 14090000u;
    st->spec_span_hz        = 60000u;
    st->rx_filter_lo_hz     = 300;
    st->rx_filter_hi_hz     = 2700;
    st->spectrum_bins       = sim_spec;
    st->spectrum_seq        = 10u;
    st->waterfall_ring      = sim_wfall;
    st->wfall_rows          = MAINSCR_WFALL_H;
    st->wfall_head          = 0u;
    st->waterfall_seq       = 10u;
    st->pills[3].state      = WPILL_OK; /* NR active */
    st->s_val               = 58u;
    st->s_peak              = 72u;
    snprintf(st->s_text, sizeof st->s_text, "S9+8  -65dBm");
    snprintf(st->clock_str, sizeof st->clock_str, "14:32:07Z");
    Gfx_SetTheme(GFX_THEME_DARK);
    MainScreen_Invalidate();
    Screen_Switch(&MainScreen);
    Screen_Update();
    save_ppm("p2_main_dark");

    /* 2. Night-Red theme: 40m SSB + Split */
    MainScreen_InitDefaults(st);
    fill_sim_rf(22u);
    st->freq_hz             = 7085000u;
    st->vfo_b_freq_hz       = 7165000u;
    st->tx_freq_hz          = 7165000u;
    st->split               = true;
    st->spec_center_hz      = 7090000u;
    st->spec_span_hz        = 48000u;
    st->rx_filter_lo_hz     = -2700;
    st->rx_filter_hi_hz     = -300;
    st->pills[0]            = (WPill){ "LSB",  WPILL_ACCENT };
    st->pills[1]            = (WPill){ "2.4k", WPILL_ON };
    st->pills[2]            = (WPill){ "AGC-F",WPILL_ON };
    st->pills[3]            = (WPill){ "NR",   WPILL_OK };
    st->pills[4]            = (WPill){ "PRE",  WPILL_ON };
    st->softkey_active_mask = 1u << 1; /* SPLIT highlighted */
    st->spectrum_bins       = sim_spec;
    st->spectrum_seq        = 20u;
    st->waterfall_ring      = sim_wfall;
    st->wfall_rows          = MAINSCR_WFALL_H;
    st->wfall_head          = 0u;
    st->waterfall_seq       = 20u;
    st->s_val               = 64u;
    st->s_peak              = 78u;
    snprintf(st->s_text, sizeof st->s_text, "S9+14");
    snprintf(st->clock_str, sizeof st->clock_str, "23:18:42Z");
    Gfx_SetTheme(GFX_THEME_NIGHT_RED);
    MainScreen_Invalidate();
    Screen_Update();
    save_ppm("p2_main_night_red");

    /* 3. High-Contrast theme: 20m CW */
    MainScreen_InitDefaults(st);
    fill_sim_rf(33u);
    st->freq_hz             = 14025000u;
    st->spec_center_hz      = 14025000u;
    st->spec_span_hz        = 24000u;
    st->rx_filter_lo_hz     = -250;
    st->rx_filter_hi_hz     = 250;
    st->pills[0]            = (WPill){ "CW",   WPILL_ACCENT };
    st->pills[1]            = (WPill){ "500Hz",WPILL_ON };
    st->pills[2]            = (WPill){ "AGC-S",WPILL_ON };
    st->pills[3]            = (WPill){ "NB",   WPILL_OFF };
    st->npills              = 4;
    st->spectrum_bins       = sim_spec;
    st->spectrum_seq        = 30u;
    st->waterfall_ring      = sim_wfall;
    st->wfall_rows          = MAINSCR_WFALL_H;
    st->wfall_head          = 0u;
    st->waterfall_seq       = 30u;
    st->s_val               = 48u;
    st->s_peak              = 55u;
    snprintf(st->s_text, sizeof st->s_text, "S8.5");
    snprintf(st->clock_str, sizeof st->clock_str, "11:05:19Z");
    Gfx_SetTheme(GFX_THEME_HIGH_CONTRAST);
    MainScreen_Invalidate();
    Screen_Update();
    save_ppm("p2_main_high_contrast");

    /* 4. TX mode with Po + SWR + ALC */
    MainScreen_InitDefaults(st);
    fill_sim_rf(44u);
    st->freq_hz             = 14230000u;
    st->spec_center_hz      = 14230000u;
    st->spec_span_hz        = 48000u;
    st->tx_active           = true;
    st->po_mw               = 5400u;
    st->po_max_mw           = 10000u;
    st->swr_x100            = 215u; /* 2.1 -> amber warn */
    st->alc_pct             = 65u;
    st->spectrum_bins       = sim_spec;
    st->spectrum_seq        = 40u;
    st->waterfall_ring      = sim_wfall;
    st->wfall_rows          = MAINSCR_WFALL_H;
    st->wfall_head          = 0u;
    st->waterfall_seq       = 40u;
    snprintf(st->clock_str, sizeof st->clock_str, "14:33:10Z");
    snprintf(st->volts_str, sizeof st->volts_str, "12.1V");
    st->volts_state         = WPILL_WARN;
    Gfx_SetTheme(GFX_THEME_DARK);
    MainScreen_Invalidate();
    Screen_Update();
    save_ppm("p2_main_tx_swr");

    /* 5. Out-of-band TX warning at 40m upper edge (7.210 MHz) */
    MainScreen_InitDefaults(st);
    fill_sim_rf(55u);
    st->freq_hz             = 7210000u;
    st->spec_center_hz      = 7200000u;
    st->spec_span_hz        = 48000u;
    st->pills[0]            = (WPill){ "LSB",  WPILL_ACCENT };
    st->spectrum_bins       = sim_spec;
    st->spectrum_seq        = 50u;
    st->waterfall_ring      = sim_wfall;
    st->wfall_rows          = MAINSCR_WFALL_H;
    st->wfall_head          = 0u;
    st->waterfall_seq       = 50u;
    st->s_val               = 40u;
    st->s_peak              = 45u;
    snprintf(st->s_text, sizeof st->s_text, "S7");
    snprintf(st->clock_str, sizeof st->clock_str, "14:34:00Z");
    Gfx_SetTheme(GFX_THEME_DARK);
    MainScreen_Invalidate();
    Screen_Update();
    save_ppm("p2_main_oob_warning");
}

int main(int argc, char** argv)
{
    if (argc > 1) {
        snprintf(outdir, sizeof outdir, "%s", argv[1]);
    }
    test_screen_manager();
    test_bandplan();
    test_main_screen_behavior();
    render_gallery();

    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
