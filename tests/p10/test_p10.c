/* EA2OY fork - P10 unit tests & simulator PNG renders (WSPR-2, CW/QRSS, Elecraft T1, Tools Screens). GPLv3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "wspr.h"
#include "beacon.h"
#include "elecraft_t1.h"
#include "tools_screens.h"
#include "timesync_util.h"
#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "screen.h"

enum {
    TEST_F3 = 9,
    TEST_F1 = 10,
    TEST_F2 = 11,
    TEST_F4 = 12,
    TEST_F5 = 14
};
enum { TEST_ENC1 = 0, TEST_ENC2 = 1, TEST_ENC3 = 2, TEST_ENCFREQ = 3 };

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static char outdir[512] = ".";

static void save_ppm(const char* name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    CHECK(Sim_WritePPM(p) == 0);
}

/* ---------------------------------------------------------------- 1. WSPR-2 encoder & TX */

static void test_wspr_encoder(void)
{
    /* Known K1JT / WSJT-X WSPRcode test vector: "K1ABC FN42 37" */
    uint8_t packed[7] = {0};
    CHECK(Wspr_PackMessage("K1ABC", "FN42", 37, packed));
    const uint8_t exp_packed[7] = { 0xF7, 0x0C, 0x23, 0x8B, 0x0D, 0x19, 0x40 };
    CHECK(memcmp(packed, exp_packed, 7) == 0);

    uint8_t syms[WSPR_SYMBOL_COUNT] = {0};
    CHECK(Wspr_Encode("K1ABC", "FN42", 37, syms));
    const uint8_t exp_syms[WSPR_SYMBOL_COUNT] = {
        3,3,0,0,2,0,0,0,1,0,2,0,1,3,1,2,2,2,1,0,0,3,2,3,1,3,3,2,2,0,
        2,0,0,0,3,2,0,1,2,3,2,2,0,0,2,2,3,2,1,1,0,2,3,3,2,1,0,2,2,1,
        3,2,1,2,2,2,0,3,3,0,3,0,3,0,1,2,1,0,2,1,2,0,3,2,1,3,2,0,0,3,
        3,2,3,0,3,2,2,0,3,0,2,0,2,0,1,0,2,3,0,2,1,1,1,2,3,3,0,2,3,1,
        2,1,2,2,2,1,3,3,2,0,0,0,0,0,1,2,3,0,0,3,3,2,2,2,2,0,2,2,3,3,
        2,3,2,3,3,0,0,2,1,3,2,2
    };
    CHECK(memcmp(syms, exp_syms, WSPR_SYMBOL_COUNT) == 0);

    /* Other callsign formats (2-letter prefix, digit-prefix, lowercase, 6-char grid). */
    uint8_t s2[WSPR_SYMBOL_COUNT];
    CHECK(Wspr_Encode("EA2OY", "IN83lh", 23, s2));
    CHECK(Wspr_Encode("g4kla", "io90", 30, s2));
    CHECK(Wspr_Encode("2E0XYZ", "IO91", 20, s2));
    CHECK(Wspr_Encode("W1AW", "FN31", 37, s2));
    for (int i = 0; i < WSPR_SYMBOL_COUNT; i++) {
        CHECK(s2[i] <= 3u);
    }

    /* Invalid inputs rejected. */
    CHECK(!Wspr_Encode("BAD", "IN83", 20, s2));
    CHECK(!Wspr_Encode("EA2OY", "ZZ83", 20, s2));
    CHECK(!Wspr_Encode("EA2OY", "IN8A", 20, s2));
    CHECK(Wspr_SnapDbm(35) == 37);
    CHECK(Wspr_SnapDbm(22) == 23);
    CHECK(Wspr_SnapDbm(-5) == 0);
    CHECK(Wspr_SnapDbm(80) == 60);
}

static double measure_tone_hz(const int16_t* buf, int n)
{
    /* Count positive-going zero crossings to measure frequency accurately over 32768 samples. */
    int first_zc = -1, last_zc = -1, zc = 0;
    for (int i = 1; i < n; i++) {
        if (buf[i - 1] <= 0 && buf[i] > 0) {
            if (first_zc < 0) { first_zc = i; }
            last_zc = i;
            zc++;
        }
    }
    if (zc <= 1 || last_zc <= first_zc) { return 0.0; }
    return (double)(zc - 1) * 48000.0 / (double)(last_zc - first_zc);
}

static void test_wspr_tx_and_sched(void)
{
    Wspr_TxInit();
    Wspr_TxSetLevel(16000);
    CHECK(Wspr_TxStart("K1ABC", "FN42", 37, 1500u, 0u));
    CHECK(Wspr_TxActive());

    /* Inspect first 4 symbols (tones 3, 3, 0, 0) for frequency & phase continuity. */
    static int16_t sym_buf[WSPR_SYMBOL_SAMPLES];
    double f_tones[4];
    int16_t prev_tail = 0;
    for (int s = 0; s < 4; s++) {
        for (uint32_t i = 0u; i < WSPR_SYMBOL_SAMPLES; i++) {
            sym_buf[i] = Wspr_IsrTxSample48k();
        }
        if (s > 0) {
            /* Continuous phase: adjacent sample step must be smooth (< 3500 counts at 1500 Hz). */
            int diff = (int)sym_buf[0] - (int)prev_tail;
            if (diff < 0) { diff = -diff; }
            CHECK(diff < 3500);
        }
        prev_tail = sym_buf[WSPR_SYMBOL_SAMPLES - 1u];
        f_tones[s] = measure_tone_hz(sym_buf, (int)WSPR_SYMBOL_SAMPLES);
    }
    /* Symbol 0,1 = tone 3 (~1502.2 Hz); symbol 2,3 = tone 0 (~1497.8 Hz); spacing = 3 * 1.46484 = 4.395 Hz. */
    double delta_f = f_tones[0] - f_tones[2];
    CHECK(fabs(delta_f - 3.0 * (12000.0 / 8192.0)) < 0.2);

    /* Abort ramps down cleanly to zero within 240 samples + margin. */
    Wspr_TxAbort();
    for (int i = 0; i < 300; i++) {
        (void)Wspr_IsrTxSample48k();
    }
    CHECK(!Wspr_TxActive());
    CHECK(Wspr_IsrTxSample48k() == 0);

    /* Even-minute band-hopping scheduler test. */
    WsprSched sc;
    Wspr_SchedInit(&sc, "EA2OY", "IN83");
    CHECK(Wspr_SchedAddHop(&sc, Wspr_StandardDialFreq(WSPR_BAND_40M), 1500u, 23, 100u));
    CHECK(Wspr_SchedAddHop(&sc, Wspr_StandardDialFreq(WSPR_BAND_20M), 1500u, 23, 50u));
    Wspr_SchedEnable(&sc, true);

    uint32_t dial = 0u;
    uint16_t aud = 0u;
    int8_t   dbm = 0;
    /* Slot 0 at t = 0: tune to 40m */
    CHECK(Wspr_SchedTick(&sc, 0ULL, &dial, &aud, &dbm) == WSPR_SCHED_TUNE_BAND);
    CHECK(dial == 7038600u);
    /* t = 1000 ms: TX starts on 40m (100% duty) */
    CHECK(Wspr_SchedTick(&sc, 1000ULL, &dial, &aud, &dbm) == WSPR_SCHED_START_TX);
    CHECK(Wspr_TxActive());
    Wspr_TxAbort();
    for (int i = 0; i < 300; i++) { (void)Wspr_IsrTxSample48k(); }
    CHECK(Wspr_SchedTick(&sc, 5000ULL, &dial, &aud, &dbm) == WSPR_SCHED_STOP_TX);

    /* Slot 1 at t = 120000 ms: hops to 20m */
    CHECK(Wspr_SchedTick(&sc, 120000ULL, &dial, &aud, &dbm) == WSPR_SCHED_TUNE_BAND);
    CHECK(dial == 14095600u);
}

/* ---------------------------------------------------------------- 2. CW / QRSS / FSKCW Beacon */

static void test_beacon(void)
{
    CHECK(strcmp(Beacon_MorsePattern('A'), ".-") == 0);
    CHECK(strcmp(Beacon_MorsePattern('z'), "--..") == 0);
    CHECK(strcmp(Beacon_MorsePattern('/'), "-..-.") == 0);
    CHECK(strcmp(Beacon_MorsePattern('9'), "----.") == 0);
    CHECK(Beacon_MorsePattern('#') == NULL);

    /* "E T" at 12 WPM -> unit = 100 ms.
     * Sequence: E (100 ON), word space (700 OFF), T (300 ON), end pause (700 OFF). */
    BeaconCfg cfg;
    Beacon_InitDefaults(&cfg);
    cfg.mode = BEACON_MODE_CW;
    strcpy(cfg.text, "E T");
    cfg.wpm = 12u;
    CHECK(Beacon_MessageUnits(&cfg) == 18u);
    CHECK(Beacon_Start(&cfg));
    CHECK(Beacon_UnitMs() == 100u);

    CHECK(Beacon_IsKeyDown());
    Beacon_TickMs(50u);  CHECK(Beacon_IsKeyDown());
    Beacon_TickMs(50u);  CHECK(!Beacon_IsKeyDown()); /* at 100 ms: word gap */
    Beacon_TickMs(650u); CHECK(!Beacon_IsKeyDown()); /* at 750 ms: still gap */
    Beacon_TickMs(50u);  CHECK(Beacon_IsKeyDown());  /* at 800 ms: T dah starts */
    Beacon_TickMs(250u); CHECK(Beacon_IsKeyDown());  /* at 1050 ms: T dah */
    Beacon_TickMs(50u);  CHECK(!Beacon_IsKeyDown()); /* at 1100 ms: end pause */
    Beacon_TickMs(700u); CHECK(Beacon_IsKeyDown());  /* at 1800 ms: repeats E! */
    Beacon_Stop();

    /* QRSS3 test: dot = 3000 ms, "A" = 3s mark, 3s space, 9s mark. */
    Beacon_InitDefaults(&cfg);
    cfg.mode = BEACON_MODE_QRSS;
    strcpy(cfg.text, "A");
    cfg.qrss_dot_ms = 3000u;
    CHECK(Beacon_Start(&cfg));
    CHECK(Beacon_IsKeyDown());
    Beacon_TickMs(2900u); CHECK(Beacon_IsKeyDown());
    Beacon_TickMs(100u);  CHECK(!Beacon_IsKeyDown());
    Beacon_TickMs(3000u); CHECK(Beacon_IsKeyDown());
    Beacon_TickMs(8900u); CHECK(Beacon_IsKeyDown());
    Beacon_TickMs(100u);  CHECK(!Beacon_IsKeyDown());
    Beacon_Stop();

    /* FSKCW test: continuous carrier, shifts up 5 Hz on mark. */
    Beacon_InitDefaults(&cfg);
    cfg.mode = BEACON_MODE_FSKCW;
    strcpy(cfg.text, "A");
    cfg.qrss_dot_ms  = 1000u;
    cfg.fsk_shift_hz = 5.0f;
    cfg.audio_hz     = 700u;
    CHECK(Beacon_Start(&cfg));
    CHECK(Beacon_IsCarrierOn());
    CHECK(fabsf(Beacon_CurrentFreqHz() - 705.0f) < 0.01f);
    for (int i = 0; i < 48000; i++) {
        (void)Beacon_IsrTxSample48k();
    }
    /* At t = 1000 ms, inside 1-unit intra-char space: carrier STILL ON, freq = 700 Hz! */
    CHECK(Beacon_IsCarrierOn());
    CHECK(!Beacon_IsKeyDown());
    CHECK(fabsf(Beacon_CurrentFreqHz() - 700.0f) < 0.01f);
    int nonzero = 0;
    for (int i = 0; i < 480; i++) {
        if (Beacon_IsrTxSample48k() != 0) { nonzero++; }
    }
    CHECK(nonzero > 400);
    Beacon_Stop();
}

/* ---------------------------------------------------------------- 3. Elecraft T1 + 1W Limiter */

/* Manual rev B protocol: DATA idles low, the T1 raises it 50 ms (request); 10 ms after the end the rig sends
 * 4 bits MSB first (high 4 ms = 1 / 1.5 ms = 0, then 1.5 ms low). The driver answers inside the edge ISR and
 * busy-waits on the cycle counter, so every read of the mock counter moves the time on by 1 us. */
typedef struct { uint32_t t_us; bool drive, level; } T1Edge;

static struct {
    uint32_t now_us;
    bool     drive, level, ext_high, tune;
    T1Edge   edges[64];
    int      nedges;
} mock_t1;

static void t1_edge(void)
{
    if (mock_t1.nedges < 64) {
        mock_t1.edges[mock_t1.nedges++] = (T1Edge){ mock_t1.now_us, mock_t1.drive, mock_t1.level };
    }
}
static void mh_data_drive(bool d) { if (mock_t1.drive != d) { mock_t1.drive = d; t1_edge(); } }
static void mh_data_write(bool h) { if (mock_t1.level != h) { mock_t1.level = h; t1_edge(); } }
static bool mh_data_read(void)    { return mock_t1.drive ? mock_t1.level : mock_t1.ext_high; }
static void mh_tune_write(bool a) { mock_t1.tune = a; }
static uint32_t mh_cycles(void)   { return mock_t1.now_us++; }

static bool near15(uint32_t v, uint32_t nom) { return v * 100u >= nom * 85u && v * 100u <= nom * 115u; }

/* The T1 sends a high pulse of width_us; returns what the driver's edge handler returned at its end. */
static bool t1_request(T1_Ctrl* t1, uint32_t width_us)
{
    mock_t1.ext_high = true;
    CHECK(!T1_DataEdgeIsr(t1));
    mock_t1.now_us += width_us;
    mock_t1.ext_high = false;
    mock_t1.nedges = 0;
    return T1_DataEdgeIsr(t1);
}

static bool decode_t1_edges(uint32_t req_end_us, uint8_t* band)
{
    int i = 0;
    while (i < mock_t1.nedges && !(mock_t1.edges[i].drive && mock_t1.edges[i].level)) { i++; }
    if (i >= mock_t1.nedges || !near15(mock_t1.edges[i].t_us - req_end_us, 10000u)) { return false; }
    uint8_t v = 0u;
    for (int bit = 3; bit >= 0; bit--, i += 2) {
        if (i + 2 >= mock_t1.nedges) { return false; }
        const uint32_t hi = mock_t1.edges[i + 1].t_us - mock_t1.edges[i].t_us;
        const uint32_t lo = mock_t1.edges[i + 2].t_us - mock_t1.edges[i + 1].t_us;
        if (!mock_t1.edges[i].level || mock_t1.edges[i + 1].level) { return false; }
        if (near15(hi, 4000u))       { v |= (uint8_t)(1u << bit); }
        else if (!near15(hi, 1500u)) { return false; }
        if (bit > 0 ? !near15(lo, 1500u) : lo < 1275u) { return false; }   /* the last low may last */
    }
    *band = v;
    return true;
}

static void test_elecraft_t1(void)
{
    CHECK(T1_BandFromFreqHz(1836600u)  == T1_BAND_160M);
    CHECK(T1_BandFromFreqHz(7074000u)  == T1_BAND_40M);
    CHECK(T1_BandFromFreqHz(14074000u) == T1_BAND_20M);
    CHECK(T1_BandFromFreqHz(50313000u) == T1_BAND_6M);
    CHECK(T1_BandFromFreqHz(144174000u)== T1_BAND_NONE);

    const T1_Hal hal = { .data_drive = mh_data_drive, .data_write = mh_data_write, .data_read = mh_data_read,
                         .tune_write = mh_tune_write, .cycles = mh_cycles, .cyc_per_us = 1u };
    T1_Ctrl t1;

    /* Test 1: every band ID is answered in time and decodes back. */
    for (uint8_t band = T1_BAND_NONE; band <= T1_BAND_BYPASS; band++) {
        memset(&mock_t1, 0, sizeof mock_t1);
        T1_Init(&t1, &hal);
        T1_SetBand(&t1, band);
        mock_t1.now_us = 1000u;
        CHECK(t1_request(&t1, 50000u));
        const uint32_t req_end = t1.fall_cyc;
        CHECK(t1.requests_seen == 1u && t1.frames_sent == 1u && t1.last_sent == band);
        CHECK(!mock_t1.drive);            /* listening again */
        uint8_t got = 0xFFu;
        CHECK(decode_t1_edges(req_end, &got));
        CHECK(got == band);
    }

    /* Test 1b: a one-shot band answers once; pulses of the wrong width are not answered. */
    T1_SetBand(&t1, T1_BAND_20M);
    T1_SetOneShotBand(&t1, T1_BAND_BYPASS);
    CHECK(t1_request(&t1, 50000u) && t1.last_sent == T1_BAND_BYPASS);
    CHECK(t1_request(&t1, 50000u) && t1.last_sent == T1_BAND_20M);
    CHECK(!t1_request(&t1, 3000u) && !t1_request(&t1, 200000u));
    CHECK(t1.bad_pulses == 2u && t1.frames_sent == 3u);

    /* Test 2: TUNE is held for the requested time, then released by the main loop. */
    T1_TriggerTune(&t1, T1_TUNE_PULSE_MS);
    CHECK(mock_t1.tune && T1_TuneActive(&t1));
    mock_t1.now_us += (T1_TUNE_PULSE_MS - 1u) * 1000u;
    T1_Poll(&t1);
    CHECK(mock_t1.tune);
    mock_t1.now_us += 2000u;
    T1_Poll(&t1);
    CHECK(!mock_t1.tune && !T1_TuneActive(&t1));

    /* Test 3: Closed-loop 1 W auto-limiter with unstable-gain PA & relay SWR transient. */
    T1_LimiterCfg lcfg;
    T1_LimiterInitDefaults(&lcfg);
    T1_Limiter lim;
    T1_LimiterStart(&lim, &lcfg);

    float pa_gain_w_per_drive = 3.0f; /* 100% drive = 3 W */
    float swr = 3.5f;
    float max_seen_fwd = 0.0f;
    for (int step = 0; step < 80; step++) {
        /* At t = 400 ms (step 20), PA gain jumps 4x (unstable band gain = 12 W/drive)! */
        if (step == 20) { pa_gain_w_per_drive = 12.0f; }
        /* At t = 600..740 ms (steps 30..36, 140 ms), T1 relay switching spikes SWR to 14.0! */
        if (step >= 30 && step <= 36) { swr = 14.0f; }
        else if (step > 36)           { swr = 1.25f; }

        float fwd = lim.drive * pa_gain_w_per_drive;
        if (fwd > max_seen_fwd) { max_seen_fwd = fwd; }
        (void)T1_LimiterStep(&lim, fwd, swr, 20u);
        CHECK(T1_LimiterIsActive(&lim));
    }
    /* After gain jump & transient, power must settle near 1.0 W (<= 1.15 W) and have throttled. */
    CHECK(lim.throttle_count >= 1u);
    CHECK(lim.last_fwd_w >= 0.80f && lim.last_fwd_w <= 1.15f);

    /* Test 4: Sustained open/fault antenna (SWR = 18.0 for > 400 ms) MUST abort cleanly. */
    T1_LimiterStart(&lim, &lcfg);
    for (int step = 0; step < 100; step++) {
        float fwd = lim.drive * 6.0f;
        T1_LimiterStep(&lim, fwd, 18.0f, 20u);
        if (!T1_LimiterIsActive(&lim)) { break; }
    }
    CHECK(lim.state == T1_LIM_ABORT_SWR);
    CHECK(lim.drive == 0.0f);

    /* Test 5: Timeout abort. */
    lcfg.timeout_ms = 500u;
    T1_LimiterStart(&lim, &lcfg);
    for (int step = 0; step < 40; step++) {
        T1_LimiterStep(&lim, lim.drive * 0.5f, 1.2f, 20u);
        if (!T1_LimiterIsActive(&lim)) { break; }
    }
    CHECK(lim.state == T1_LIM_ABORT_TIMEOUT);
    CHECK(lim.drive == 0.0f);
}

/* ---------------------------------------------------------------- 4. Solar & Battery */

static uint64_t make_utc_ms(int yr, int mon, int day, int hr, int min, int sec)
{
    tsu_civil_t c = { (uint16_t)yr, (uint8_t)mon, (uint8_t)day, (uint8_t)hr, (uint8_t)min, (uint8_t)sec, 0u };
    uint64_t ms = 0ULL;
    CHECK(Tsu_CivilToMs(&c, &ms));
    return ms;
}

static void test_solar_and_battery(void)
{
    ToolsSolarInfo sol;

    /* Madrid IN80dj: Winter Solstice 2026-12-21 -> SR ~07:34Z, SS ~16:51Z */
    CHECK(Tools_CalcSolar("IN80dj", make_utc_ms(2026, 12, 21, 12, 0, 0), &sol));
    CHECK(sol.valid && sol.daylight && !sol.grayline);
    CHECK(fabsf(sol.sunrise_utc_min - (7.0f * 60.0f + 33.0f)) < 5.0f);
    CHECK(fabsf(sol.sunset_utc_min  - (16.0f * 60.0f + 51.0f)) < 5.0f);

    /* Bilbao IN83lh: Summer Solstice 2026-06-21 -> SR ~04:31Z, SS ~19:56Z */
    CHECK(Tools_CalcSolar("IN83lh", make_utc_ms(2026, 6, 21, 12, 0, 0), &sol));
    CHECK(sol.valid && sol.daylight && !sol.grayline);
    CHECK(fabsf(sol.sunrise_utc_min - (4.0f * 60.0f + 31.0f)) < 5.0f);
    CHECK(fabsf(sol.sunset_utc_min  - (19.0f * 60.0f + 56.0f)) < 5.0f);

    /* Bilbao IN83 at sunset 2026-12-14 16:40Z -> gray-line! */
    CHECK(Tools_CalcSolar("IN83", make_utc_ms(2026, 12, 14, 16, 40, 0), &sol));
    CHECK(sol.valid && sol.grayline);

    /* Bilbao IN83 at midnight 00:00Z -> night, not gray-line. */
    CHECK(Tools_CalcSolar("IN83", make_utc_ms(2026, 12, 14, 0, 0, 0), &sol));
    CHECK(sol.valid && !sol.daylight && !sol.grayline);

    /* Polar night at Svalbard JQ78 (78 deg N) in December. */
    CHECK(Tools_CalcSolar("JQ78", make_utc_ms(2026, 12, 21, 12, 0, 0), &sol));
    CHECK(sol.valid && sol.polar_night);

    /* Battery alarm threshold + hysteresis. */
    Tools_BatterySetAlarmMv(11000u);
    Tools_BatteryUpdate(12600u);
    CHECK(!Tools_BatteryAlarmActive());
    Tools_BatteryUpdate(10950u);
    CHECK(Tools_BatteryAlarmActive());
    Tools_BatteryUpdate(11100u); /* within +200 mV hysteresis -> still alarmed */
    CHECK(Tools_BatteryAlarmActive());
    Tools_BatteryUpdate(11250u); /* cleared */
    CHECK(!Tools_BatteryAlarmActive());
}

/* ---------------------------------------------------------------- 5. Screens & PNG Simulator */

static float mock_swr_at_freq(uint32_t freq_hz)
{
    /* Realistic resonant 20m dipole: min SWR 1.18 at 14.175 MHz, ~3.4 at edges. */
    float df_khz = ((float)freq_hz - 14175000.0f) * 0.001f;
    return 1.18f + 0.000075f * df_khz * df_khz;
}

static uint32_t sim_freq_hz = 14175000u;
static float    sim_drive = 0.0f;
static bool     sim_tx = false;
static int      sim_t1_tune_calls = 0;
static int      sim_exit_calls = 0;

static void sim_set_freq(uint32_t f) { sim_freq_hz = f; }
static void sim_set_tx(bool tx, float drv) { sim_tx = tx; sim_drive = drv; }
static bool sim_read_coupler(float* fwd, float* swr)
{
    *fwd = sim_tx ? (sim_drive * 5.0f) : 0.0f;
    *swr = mock_swr_at_freq(sim_freq_hz);
    return true;
}
static void sim_on_t1_tune(uint32_t f, uint8_t bid) { (void)f; (void)bid; sim_t1_tune_calls++; }
static void sim_on_exit(void) { sim_exit_calls++; }

static void test_screens_and_renders(void)
{
    Gfx_SetTheme(GFX_THEME_DARK);

    /* ---- 1. SWR Analyzer ---- */
    ToolsSwrCallbacks scb = { sim_set_freq, sim_set_tx, sim_read_coupler, sim_on_t1_tune, sim_on_exit };
    Tools_SwrSetCallbacks(&scb);
    Tools_SwrConfigureBand(14000000u, 14350000u, 14175000u);

    Screen_Switch(&SwrAnalyzerScreen);
    /* Run full 1 W soft-limited sweep through state machine! */
    CHECK(Screen_OnTouch(20, 230, false)); /* Touch F1 (SWEEP) */
    for (int step = 0; step < 500; step++) {
        Tools_SwrStep(20u);
        if (Tools_SwrState()->mode == TOOLS_SWR_DONE) { break; }
    }
    CHECK(Tools_SwrState()->mode == TOOLS_SWR_DONE);
    CHECK(!sim_tx);
    CHECK(Tools_SwrState()->min_swr_x100 >= 115u && Tools_SwrState()->min_swr_x100 <= 122u);

    /* Move cursor slightly off min via touch on graph, then render! */
    CHECK(Screen_OnTouch(110, 100, false));
    Screen_Update();
    save_ppm("swr_analyzer");
    /* wire: minimum at 14.0, wanted at 14.2: 508.9 - 501.8 = 7 cm shorter each arm; and a dipole for 7.1 instead of 3.65 */
    CHECK(Tools_SwrWireCm(14000000u, 14200000u) == -7);
    CHECK(Tools_SwrWireCm(3800000u, 3650000u) == 77);
    CHECK(Tools_SwrWireCm(0u, 3650000u) == 0);
    Screen_OnEnc(2u, 12);
    Screen_Update();
    save_ppm("swr_wire");
    /* SPAN: the old curve must not mix with the new frequencies */
    CHECK(Screen_OnKey(TEST_F2, false));
    CHECK(Tools_SwrState()->mode == TOOLS_SWR_IDLE && Tools_SwrState()->min_swr_x100 == 0u && Tools_SwrState()->swr_x100[5] == 0u);
    Screen_Update();
    save_ppm("swr_span");
    /* minimum outside what was swept; the whole band again */
    CHECK(Screen_OnKey(TEST_F2, false)); CHECK(Screen_OnKey(TEST_F2, false)); CHECK(Screen_OnKey(TEST_F2, false));
    {
        uint16_t p[TOOLS_SWR_MAX_POINTS];
        const uint8_t n = Tools_SwrState()->npoints;
        for (uint8_t i = 0; i < n; i++) { p[i] = (uint16_t)(150u + 5u * i); }
        Tools_SwrSetPoints(p, n);
        Screen_OnEnc(2u, -100); Screen_Update(); save_ppm("swr_edge0");
        Screen_OnEnc(2u, 100);  Screen_Update(); save_ppm("swr_edge1");
        CHECK(Tools_SwrState()->mode == TOOLS_SWR_DONE);
    }

    /* Trigger T1 TUNE via F3 softkey and render live T1 tune state. */
    CHECK(Screen_OnKey(TEST_F3, false));
    CHECK(sim_t1_tune_calls == 1);
    for (int k = 0; k < 10; k++) { Tools_SwrStep(20u); }
    Screen_Update();
    save_ppm("swr_t1_tune");
    CHECK(Screen_OnKey(TEST_F4, false)); /* STOP */
    CHECK(!sim_tx);

    /* ---- 2. FT8 Prop Scanner ---- */
    ToolsPropCallbacks pcb = { sim_set_freq, NULL, sim_on_exit };
    Tools_PropSetCallbacks(&pcb);
    Tools_PropScanClear();
    uint64_t t_now = make_utc_ms(2026, 12, 14, 14, 32, 10);
    Tools_PropScanFeedDecodes(1,  4,  -12, make_utc_ms(2026, 12, 14, 14, 22, 0)); /* 80m */
    Tools_PropScanFeedDecodes(3, 18,   +4, make_utc_ms(2026, 12, 14, 14, 28, 0)); /* 40m */
    Tools_PropScanFeedDecodes(4,  9,   -3, make_utc_ms(2026, 12, 14, 14, 29, 0)); /* 30m */
    Tools_PropScanFeedDecodes(5, 27,  +11, make_utc_ms(2026, 12, 14, 14, 31, 0)); /* 20m */
    Tools_PropScanFeedDecodes(6,  6,   -8, make_utc_ms(2026, 12, 14, 14, 26, 0)); /* 17m */
    Tools_PropScanFeedDecodes(7, 11,   +2, make_utc_ms(2026, 12, 14, 14, 30, 0)); /* 15m */
    Tools_PropScanFeedDecodes(9,  2,  -17, make_utc_ms(2026, 12, 14, 14, 24, 0)); /* 10m */

    Screen_Switch(&PropScannerScreen);
    Tools_PropScanStart();
    Tools_PropScanStep(t_now);
    CHECK(Screen_OnTouch(100, 38 + 5 * 16 + 4, false)); /* select 20m row via touch */
    CHECK(Tools_PropState()->selected_band == 5u);
    Screen_OnEnc(TEST_ENC2, -2); /* move selection to 40m row */
    CHECK(Tools_PropState()->selected_band == 3u);
    Screen_Update();
    save_ppm("prop_scanner");
    Tools_PropScanPause();

    /* ---- 3. Sun & Battery ---- */
    uint8_t sym_empty[WSPR_SYMBOL_COUNT];
    ToolsSunBatCallbacks sbcb = { NULL, sim_on_exit };
    Tools_SunBatSetCallbacks(&sbcb);
    Tools_SetUtcMs(make_utc_ms(2026, 12, 14, 16, 36, 0));
    CHECK(Tools_SunBatState()->locator[0] == '\0');        /* no locator from the factory */
    Screen_Switch(&SunBatteryScreen);
    Screen_Update();
    save_ppm("sun_no_locator");
    Tools_SetLocator("IN83lh");
    Tools_SetLocator("");
    CHECK(Tools_SunBatState()->locator[0] == '\0');        /* and it can be cleared */
    CHECK(!Wspr_Encode("EA2OY", "", 23, sym_empty) && !Wspr_Encode("", "IN83", 23, sym_empty));
    Tools_SetLocator("IN83lh");
    Tools_SetUtcMs(make_utc_ms(2026, 12, 14, 16, 36, 0)); /* gray-line in Bilbao */
    Tools_BatterySetAlarmMv(11000u);
    Tools_BatteryUpdate(12640u);
    Tools_BatteryResetMin();

    Screen_Switch(&SunBatteryScreen);
    Screen_Update();
    save_ppm("sun_battery");

    /* Low battery alarm view at midday Madrid IN80dj. */
    Tools_SetLocator("IN80dj");
    Tools_SetUtcMs(make_utc_ms(2026, 12, 14, 12, 15, 0));
    Tools_BatteryUpdate(10650u);
    CHECK(Tools_BatteryAlarmActive());
    Screen_Update();
    save_ppm("sun_battery_alarm");

    /* Exit softkey check. */
    int prev_exit = sim_exit_calls;
    CHECK(Screen_OnKey(TEST_F5, false));
    CHECK(sim_exit_calls == prev_exit + 1);
    Screen_Switch(NULL);
}

int main(int argc, char** argv)
{
    if (argc > 1 && argv[1][0]) {
        strncpy(outdir, argv[1], sizeof(outdir) - 1u);
    }

    test_wspr_encoder();
    test_wspr_tx_and_sched();
    test_beacon();
    test_elecraft_t1();
    test_solar_and_battery();
    test_screens_and_renders();

    if (fails == 0) {
        printf("P10 TESTS PASSED (0 failures)\n");
    } else {
        printf("P10 TESTS FAILED (%d failures)\n", fails);
    }
    return fails ? 1 : 0;
}
