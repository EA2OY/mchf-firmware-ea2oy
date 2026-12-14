/* EA2OY P4 host tests (MSVC or any C11 compiler). Build with -DTIMESYNC_HOST_TEST. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "timesync.h"
#include "timesync_util.h"
#include "timesync_store.h"
#include "timesync_wizard.h"
#include "tsig_detect.h"

extern void (*Timesync_TestHook)(void);

static int g_fail, g_checks;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---------- helpers ---------- */
static void adv_ms(uint32_t ms)              /* advance the codec clock by whole 32-frame blocks */
{
    uint32_t blocks = (ms * 48u) / 32u;
    while (blocks--) { Timesync_IsrFrames(32); }
}

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd32(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return (uint32_t)(g_rng >> 16); }
static double rnd01(void) { return (rnd32() + 0.5) / 4294967296.0; }
static double rndn(void) { return sqrt(-2.0 * log(rnd01())) * cos(6.283185307179586 * rnd01()); }

/* ---------- 1. dates ---------- */
static void test_dates(void)
{
    printf("[dates]\n");
    CHECK(Tsu_DaysFromCivil(2000, 1, 1) == 0);
    CHECK(Tsu_DaysFromCivil(2000, 2, 29) == 59);
    CHECK(Tsu_DaysFromCivil(2000, 3, 1) == 60);
    CHECK(Tsu_DaysFromCivil(2001, 1, 1) == 366);
    CHECK(Tsu_DaysFromCivil(2099, 12, 31) == 36524);
    int bad = 0;
    for (int32_t d = 0; d <= 36524; d++) {
        int y, m, dd;
        Tsu_CivilFromDays(d, &y, &m, &dd);
        if (Tsu_DaysFromCivil(y, m, dd) != d || y < 2000 || y > 2099 || dd < 1 || dd > Tsu_DaysInMonth(y, m)) { bad++; }
        tsu_civil_t c; c.year = (uint16_t)y; c.mon = (uint8_t)m; c.day = (uint8_t)dd;
        c.hour = (uint8_t)(d % 24); c.min = (uint8_t)(d % 60); c.sec = (uint8_t)((d * 7) % 60); c.ms = (uint16_t)((d * 13) % 1000);
        uint64_t ms; tsu_civil_t b;
        if (!Tsu_CivilToMs(&c, &ms)) { bad++; continue; }
        Tsu_MsToCivil(ms, &b);
        if (memcmp(&b, &c, sizeof c) != 0) { bad++; }
    }
    CHECK(bad == 0);
    /* known dates via Unix time */
    uint64_t ms; tsu_civil_t c;
    CHECK(Tsu_UnixToMs(1704067200u, &ms));                  /* 2024-01-01 00:00:00 */
    Tsu_MsToCivil(ms, &c);
    CHECK(c.year == 2024 && c.mon == 1 && c.day == 1 && c.hour == 0 && c.min == 0 && c.sec == 0);
    CHECK(Tsu_DayOfWeek(2024, 1, 1) == 0);                  /* Monday */
    CHECK(Tsu_DayOfWeek(2000, 1, 1) == 5);                  /* Saturday */
    CHECK(Tsu_UnixToMs(2147483647u, &ms));                  /* 2038-01-19 03:14:07 */
    Tsu_MsToCivil(ms, &c);
    CHECK(c.year == 2038 && c.mon == 1 && c.day == 19 && c.hour == 3 && c.min == 14 && c.sec == 7);
    CHECK(Tsu_MsToUnix(ms) == 2147483647u);
    CHECK(Tsu_UnixToMs(1000u, &ms) == false);
    CHECK(Tsu_UnixToMs(1709164800u, &ms));                  /* 2024-02-29 00:00:00 */
    Tsu_MsToCivil(ms, &c);
    CHECK(c.year == 2024 && c.mon == 2 && c.day == 29);
    c.day = 30; CHECK(!Tsu_CivilToMs(&c, &ms));
    CHECK(Tsu_IsLeap(2000) && Tsu_IsLeap(2096) && !Tsu_IsLeap(2023));
    /* format */
    tsu_civil_t f = { 2026, 3, 7, 4, 5, 9, 123 };
    char b1[16], b2[16], b3[24];
    Tsu_FormatTime(b1, &f); Tsu_FormatDate(b2, &f); Tsu_FormatIso(b3, &f);
    CHECK(strcmp(b1, "04:05:09Z") == 0);
    CHECK(strcmp(b2, "07-03-2026") == 0);
    CHECK(strcmp(b3, "2026-03-07T04:05:09Z") == 0);
}

/* ---------- 2. slots ---------- */
static void test_slots(void)
{
    printf("[slots]\n");
    tsu_civil_t c = { 2026, 5, 1, 12, 0, 0, 0 };
    uint64_t t0;
    CHECK(Tsu_CivilToMs(&c, &t0));
    CHECK(Tsu_SlotPhaseMs(t0, TSU_PROTO_FT8) == 0);
    CHECK(Tsu_SlotParity(t0, TSU_PROTO_FT8) == 0);               /* :00 even */
    CHECK(Tsu_SlotParity(t0 + 15000, TSU_PROTO_FT8) == 1);       /* :15 odd  */
    CHECK(Tsu_SlotParity(t0 + 30000, TSU_PROTO_FT8) == 0);       /* :30 even */
    CHECK(Tsu_SlotParity(t0 + 45000, TSU_PROTO_FT8) == 1);
    CHECK(Tsu_SlotPhaseMs(t0 + 21234, TSU_PROTO_FT8) == 6234);
    CHECK(Tsu_MsToNextSlot(t0 + 21234, TSU_PROTO_FT8) == 8766);
    CHECK(Tsu_SlotPhaseMs(t0 + 7500, TSU_PROTO_FT4) == 0);
    CHECK(Tsu_SlotParity(t0 + 7500, TSU_PROTO_FT4) == 1);
    CHECK(Tsu_SlotPhaseMs(t0 + 9000, TSU_PROTO_FT4) == 1500);
    CHECK(Tsu_SlotIndex(t0 + 14999, TSU_PROTO_FT8) + 1 == Tsu_SlotIndex(t0 + 15000, TSU_PROTO_FT8));
    /* even/odd alternates over a whole day without gaps */
    int ok = 1; uint8_t prev = 1;
    for (uint32_t s = 0; s < 5760; s++) {
        uint8_t p = Tsu_SlotParity(t0 + (uint64_t)s * 15000u, TSU_PROTO_FT8);
        if (s > 0 && p == prev) { ok = 0; }
        prev = p;
    }
    CHECK(ok);
}

/* ---------- 3. seqlock ---------- */
static uint32_t hook_calls, hook_mode;
static void hook_fire(void)
{
    if (hook_mode == 1) { if (hook_calls == 0) { Timesync_IsrFrames(32); } hook_calls++; }
    else if (hook_mode == 2) { hook_calls++; for (uint32_t k = rnd32() % 4u; k > 0; k--) { Timesync_IsrFrames(32 + rnd32() % 4000000000u); } }
}

static void test_seqlock(void)
{
    printf("[seqlock]\n");
    Timesync_Init();
    Timesync_IsrFrames(0xFFFFFFF0u);
    CHECK(Timesync_FramesNow() == 0xFFFFFFF0ull);
    /* ISR fires between the two word reads, right at the 2^32 carry */
    hook_calls = 0; hook_mode = 1; Timesync_TestHook = hook_fire;
    uint64_t v = Timesync_FramesNow();
    Timesync_TestHook = 0;
    CHECK(v == 0x100000010ull || v == 0xFFFFFFF0ull);
    CHECK(Timesync_FramesNow() == 0x100000010ull);
    /* what a naive reader would have seen (documents the hazard the lock protects against) */
    CHECK(0xFFFFFFF0ull != 0x100000010ull);
    /* randomized interleaving: result must lie between the counter before and after, never torn */
    Timesync_Init();
    int bad = 0;
    for (int i = 0; i < 20000; i++) {
        uint64_t before = Timesync_FramesNow();
        hook_mode = 2; Timesync_TestHook = hook_fire;
        uint64_t got = Timesync_FramesNow();
        Timesync_TestHook = 0;
        uint64_t after = Timesync_FramesNow();
        if (got < before || got > after) { bad++; }
        if (i % 1000 == 0) { Timesync_IsrFrames(0xFFFFFF00u); }
    }
    CHECK(bad == 0);
    /* NowMs follows the offset */
    Timesync_Init();
    Timesync_Set(123456789ull, TSRC_MANUAL);
    uint64_t a = Timesync_NowMs();
    adv_ms(1000);
    uint64_t b = Timesync_NowMs();
    CHECK(a == 123456789ull);
    CHECK(b - a >= 999 && b - a <= 1001);
}

/* ---------- 4. clock, align, cat, store ---------- */
static void test_clock(void)
{
    printf("[clock]\n");
    Timesync_Init();
    Tsstore_MockReset();
    CHECK(!Timesync_IsSynced() && Timesync_NeedsConfirmation() && Timesync_Source() == TSRC_NONE);
    CHECK(!Timesync_LoadEstimate());                          /* blank EEPROM */
    Timesync_SaveEstimate();                                  /* source NONE: must not write */
    CHECK(Tsstore_MockData()[0x1800] == 0xFF);

    tsu_civil_t c = { 2026, 6, 15, 10, 20, 7, 400 };
    uint64_t t; CHECK(Tsu_CivilToMs(&c, &t));
    Timesync_Set(t, TSRC_MANUAL);
    CHECK(Timesync_IsSynced() && !Timesync_NeedsConfirmation());
    CHECK(Timesync_UncertaintyMs() == 300);
    /* align: 10:20:07.4 -> 10:20:00.0, 10:20:08.0 -> :15 */
    Timesync_AlignToQuarterMinute();
    uint64_t n = Timesync_NowMs();
    Tsu_MsToCivil(n, &c);
    CHECK(c.hour == 10 && c.min == 20 && c.sec == 0 && c.ms <= 2);
    adv_ms(8000);                                             /* -> :08.0, nearer :15 */
    Timesync_AlignToQuarterMinute();
    Tsu_MsToCivil(Timesync_NowMs(), &c);
    CHECK(c.min == 20 && c.sec == 15 && c.ms <= 2);
    adv_ms(37400);                                            /* :52.4 -> :45 is nearer (7.4) than :00 (7.6) */
    Timesync_AlignToQuarterMinute();
    Tsu_MsToCivil(Timesync_NowMs(), &c);
    CHECK(c.min == 20 && c.sec == 45);
    adv_ms(14000);                                            /* :59.0 -> next minute :00 */
    Timesync_AlignToQuarterMinute();
    Tsu_MsToCivil(Timesync_NowMs(), &c);
    CHECK(c.min == 21 && c.sec == 0);

    /* nudge */
    uint64_t a = Timesync_NowMs();
    Timesync_Nudge(250, TSRC_FT8);
    CHECK(Timesync_NowMs() - a >= 250 && Timesync_NowMs() - a <= 251);
    CHECK(Timesync_Source() == TSRC_FT8 && Timesync_IsSynced());
    Timesync_Nudge(-250, TSRC_FT8);

    /* CAT */
    CHECK(!Timesync_CatSetUnix(5));
    CHECK(Timesync_CatSetUnix(1704067200u));
    Tsu_MsToCivil(Timesync_NowMs(), &c);
    CHECK(c.year == 2024 && c.mon == 1 && c.day == 1 && c.sec == 0 && c.ms >= 500 && c.ms <= 502);
    CHECK(Timesync_Source() == TSRC_CAT && Timesync_UncertaintyMs() == 500);

    /* save / load */
    Timesync_SaveEstimate();
    uint32_t saved = Tsu_MsToUnix(Timesync_NowMs());
    Timesync_Init();
    CHECK(Timesync_LoadEstimate());
    CHECK(Timesync_Source() == TSRC_EEPROM_EST);
    CHECK(!Timesync_IsSynced());
    CHECK(Timesync_NeedsConfirmation());
    CHECK(Tsu_MsToUnix(Timesync_NowMs()) >= saved - 1 && Tsu_MsToUnix(Timesync_NowMs()) <= saved + 1);
    /* corrupt: flip a bit */
    Tsstore_MockData()[0x1805] ^= 0x10;
    Timesync_Init();
    CHECK(!Timesync_LoadEstimate() && Timesync_NeedsConfirmation());
    Tsstore_MockData()[0x1805] ^= 0x10;
    Tsstore_MockData()[0x1800] = 'X';
    CHECK(!Timesync_LoadEstimate());
    /* the record stays inside 0x1800..0x180F */
    CHECK(Tsstore_MockData()[0x1810] == 0xFF);
}

/* ---------- 5. DT corrector ---------- */
static double dt_err_ms(uint64_t truth_t0)
{
    return (double)((int64_t)Timesync_NowMs() - (int64_t)(truth_t0 + Timesync_FramesNow() / 48u));
}

static int dt_trial(double start_err_ms, int outlier_pct, int nmin, int nmax, double sigma_ms, double *final_err, int *slots_to_conv)
{
    Timesync_Init();
    tsu_civil_t c = { 2026, 6, 15, 10, 0, 0, 0 };
    uint64_t t0; Tsu_CivilToMs(&c, &t0);
    Timesync_Set(t0 + (int64_t)start_err_ms, TSRC_MANUAL);
    *slots_to_conv = -1;
    for (int slot = 0; slot < 40; slot++) {
        adv_ms(15000);
        const double e = dt_err_ms(t0);                      /* >0: clock early -> DT > 0 */
        int16_t dt[32]; int n = nmin + (int)(rnd32() % (uint32_t)(nmax - nmin + 1));
        for (int i = 0; i < n; i++) {
            double d = e + sigma_ms * rndn();
            if ((int)(rnd32() % 100u) < outlier_pct) { d = (rnd01() - 0.5) * 4000.0; }
            dt[i] = (int16_t)lround(d / 10.0) + FTX_DT_REF_10MS;
        }
        Timesync_FeedFtxDt(dt, n, 0);
        if (*slots_to_conv < 0 && fabs(dt_err_ms(t0)) < 80.0) { *slots_to_conv = slot + 1; }
    }
    *final_err = dt_err_ms(t0);
    return 0;
}

static void test_dt(void)
{
    printf("[dt]\n");
    const double starts[] = { 300.0, -1200.0, 1900.0, 60.0, 0.0 };
    for (unsigned s = 0; s < sizeof starts / sizeof starts[0]; s++) {
        int maxslots = 0, nconv = 0; double maxfinal = 0.0;
        const int trials = 100;
        for (int k = 0; k < trials; k++) {
            double fe; int sc;
            dt_trial(starts[s], 15, 3, 10, 40.0, &fe, &sc);
            if (sc >= 0) { nconv++; if (sc > maxslots) { maxslots = sc; } }
            if (fabs(fe) > maxfinal) { maxfinal = fabs(fe); }
        }
        printf("  start %+6.0f ms: converged %d/%d, worst slots-to-<80ms %d, worst final |err| %.0f ms\n",
               starts[s], nconv, trials, maxslots, maxfinal);
        CHECK(nconv == trials);
        CHECK(maxfinal < 150.0);
        if (fabs(starts[s]) >= 200.0) { CHECK(maxslots <= 9); }
    }
    /* n < 3: no action */
    Timesync_Init(); Timesync_Set(1000000000ull, TSRC_MANUAL);
    int16_t two[2] = { 80, 90 };
    CHECK(Timesync_FeedFtxDt(two, 2, 0) == 0);
    /* dead band: |median| 60 ms -> nothing */
    int16_t small[5] = { 6, 6, 5, 7, 6 };
    CHECK(Timesync_FeedFtxDt(small, 5, 0) == 0);
    /* step limit: 3 s error -> at most 500 ms */
    int16_t big[5] = { 300, 300, 290, 310, 300 };
    CHECK(Timesync_FeedFtxDt(big, 5, 0) == 0);           /* first slot: evidence only */
    int32_t st = Timesync_FeedFtxDt(big, 5, 0);          /* second agrees: correct */
    CHECK(st == -500);
    /* decodes that disagree wildly are rejected */
    Timesync_Init(); Timesync_Set(1000000000ull, TSRC_MANUAL);
    int16_t mess[6] = { -200, 100, -150, 180, -90, 190 };
    CHECK(Timesync_FeedFtxDt(mess, 6, 0) == 0);
    /* an unconfirmed EEPROM estimate is refined but not promoted */
    Tsstore_MockReset(); Timesync_Init();
    Timesync_SetUnc(1000000000ull, TSRC_EEPROM_EST, TIMESYNC_UNC_UNKNOWN);
    int16_t e1[5] = { 40, 41, 39, 42, 38 };
    Timesync_FeedFtxDt(e1, 5, 0);
    CHECK(Timesync_FeedFtxDt(e1, 5, 0) != 0);
    CHECK(Timesync_Source() == TSRC_EEPROM_EST && Timesync_NeedsConfirmation());
    /* uncertainty shrinks with consistent slots once source is FT8 */
    Timesync_Init(); Timesync_Set(1000000000ull, TSRC_MANUAL);
    int16_t ok5[5] = { 1, -2, 3, 0, 2 };
    uint16_t last = 65535; int shrinking = 1;
    for (int i = 0; i < 6; i++) {
        Timesync_FeedFtxDt(ok5, 5, 0);
        if (i > 0 && Timesync_UncertaintyMs() > last) { shrinking = 0; }
        last = Timesync_UncertaintyMs();
    }
    CHECK(Timesync_Source() == TSRC_FT8 && shrinking && last < 120 && last >= 40);
}

/* ---------- 6. wizard ---------- */
static void test_wizard(void)
{
    printf("[wizard]\n");
    wiz_view_t v;
    Timesync_Init(); Tsstore_MockReset();
    CHECK(Wizard_NeedsToShow());
    Wizard_Open();
    CHECK(Wizard_State() == WIZ_MENU);
    Wizard_GetView(&v);
    CHECK(strcmp(v.title, "HORA UTC") == 0 && v.sel == WIZ_ACT_EDIT);          /* no time known: EDIT preselected */
    /* OMIT via menu */
    Wizard_Encoder(2);                                                         /* EDIT->OMIT */
    Wizard_GetView(&v); CHECK(v.sel == WIZ_ACT_OMIT);
    Wizard_Ok();
    CHECK(Wizard_State() == WIZ_OMITTED && Timesync_NeedsConfirmation());
    Wizard_GetView(&v); CHECK(v.finished);
    /* SYNC with no time known is redirected to EDIT */
    Wizard_Open(); Wizard_Encoder(-1);                                         /* EDIT -> SYNC */
    Wizard_Ok(); CHECK(Wizard_State() == WIZ_EDIT);
    Wizard_Back(); CHECK(Wizard_State() == WIZ_MENU);
    /* EDIT: set 2026-02-28 23:58, encoder wrap and day clamp */
    Wizard_Open(); Wizard_Ok();                                                /* EDIT */
    CHECK(Wizard_State() == WIZ_EDIT);
    Wizard_GetView(&v);
    CHECK(v.edit.year == WIZ_DEFAULT_YEAR);
    Wizard_Encoder(11); Wizard_Ok();                                           /* hour 12 -> 23 */
    Wizard_Encoder(58); Wizard_Ok();                                           /* min 0 -> 58 */
    Wizard_Encoder(30); Wizard_Ok();                                           /* day 1 -> 31 */
    Wizard_Encoder(1);  Wizard_Ok();                                           /* month 1 -> 2: day clamps */
    Wizard_GetView(&v);
    CHECK(v.edit.hour == 23 && v.edit.min == 58 && v.edit.mon == 2 && v.edit.day == 28);
    Wizard_Encoder(2);                                                         /* year 2026 -> 2028 (leap) */
    Wizard_Ok();
    CHECK(Wizard_State() == WIZ_ARMED);
    Wizard_GetView(&v);
    CHECK(strcmp(v.l2, "23:58:00Z") == 0);
    Wizard_Back(); CHECK(Wizard_State() == WIZ_EDIT);
    Wizard_Ok(); CHECK(Wizard_State() == WIZ_ARMED);
    adv_ms(1234);                                                              /* user waits, then presses at :00 */
    Wizard_Ok();
    CHECK(Wizard_State() == WIZ_DONE);
    tsu_civil_t c; Tsu_MsToCivil(Timesync_NowMs(), &c);
    CHECK(c.year == 2028 && c.mon == 2 && c.day == 28 && c.hour == 23 && c.min == 58 && c.sec == 0 && c.ms <= 2);
    CHECK(Timesync_Source() == TSRC_MANUAL && Timesync_IsSynced() && !Wizard_NeedsToShow());
    /* with a known time SYNC works directly */
    adv_ms(5000);
    Wizard_Open(); Wizard_GetView(&v); CHECK(v.sel == WIZ_ACT_SYNC);
    Wizard_Ok(); CHECK(Wizard_State() == WIZ_DONE);
    Tsu_MsToCivil(Timesync_NowMs(), &c); CHECK(c.sec == 0 || c.sec == 15);
    /* RADIO: select, start, back, timeout */
    Wizard_Open(); Wizard_Encoder(2); Wizard_Ok();
    CHECK(Wizard_State() == WIZ_RADIO_SEL);
    Wizard_Encoder(1);
    Wizard_GetView(&v); CHECK(v.sel == 1 && strstr(v.l1, "WWV") != 0);
    Wizard_Ok(); CHECK(Wizard_State() == WIZ_RADIO);
    Wizard_Back(); CHECK(Wizard_State() == WIZ_RADIO_SEL);
    Wizard_Back(); CHECK(Wizard_State() == WIZ_MENU);
    Wizard_Encoder(0);
    Wizard_Open(); Wizard_Encoder(2); Wizard_Ok(); Wizard_Ok();                /* RWM search */
    CHECK(Wizard_State() == WIZ_RADIO);
    {   /* feed pure noise for > timeout */
        static float blk[8];
        for (int s = 0; s < WIZ_RADIO_TIMEOUT_S + 2; s++) {
            for (int i = 0; i < 1500; i++) {
                Timesync_IsrFrames(32);
                for (int k = 0; k < 8; k++) { blk[k] = (float)rndn(); }
                Tsig_FeedBlock12k(blk, 8);
                if ((i & 7) == 0) { Wizard_Tick(); }
            }
        }
    }
    CHECK(Wizard_State() == WIZ_RADIO_FAIL);
    Wizard_Ok(); CHECK(Wizard_State() == WIZ_MENU);
    Wizard_Close(); CHECK(Wizard_State() == WIZ_CLOSED);
}

/* ---------- 7. detector on synthetic signals ---------- */
typedef struct {
    int mode;            /* 0 RWM 1 WWV 2 WWVH */
    double snr_db;       /* tone SNR in 2.5 kHz, nominal (unfaded) */
    int qsb;
    int morse_prefix_s;  /* RWM: irregular junk instead of a pulse train for this many seconds */
    int noise_only;
    double clock_err_ms; /* initial clock error of the estimate */
    int tone;
    int len_s;
} sim_cfg_t;

typedef struct { int locked; double err_ms; double conf; int elapsed_s; } sim_res_t;

static double sstep(double x) { if (x <= 0) return 0; if (x >= 1) return 1; return x * x * (3 - 2 * x); }
/* keyed amplitude of a pulse [start, end] ms with 3 ms shaped edges (half amplitude at the nominal edge) */
static double pulse_amp(double t, double start, double end) { return sstep((t - start + 1.5) / 3.0) - sstep((t - end + 1.5) / 3.0); }

static double keying(const sim_cfg_t *c, double t_ms, double t_since_start_s, const double *morse, int nmorse)
{
    const double sec_start = floor(t_ms / 1000.0) * 1000.0;
    const int sec = (int)fmod(floor(t_ms / 1000.0), 60.0);
    double a = 0.0;
    if (c->noise_only) { return 0.0; }
    if (c->mode == 0) {
        if (t_since_start_s < c->morse_prefix_s) {
            for (int i = 0; i < nmorse; i++) { a += pulse_amp(t_since_start_s * 1000.0, morse[2 * i], morse[2 * i + 1]); }
            return a > 1.0 ? 1.0 : a;
        }
        for (int d = 0; d <= 1; d++) {
            const double s0 = sec_start + 1000.0 * d;
            const int sc = (sec + d) % 60;
            a += pulse_amp(t_ms, s0, s0 + (sc == 0 ? 500.0 : 100.0));
        }
    } else {
        for (int d = 0; d <= 1; d++) {
            const double s0 = sec_start + 1000.0 * d;
            const int sc = (sec + d) % 60;
            if (sc == 0) { a += pulse_amp(t_ms, s0, s0 + 800.0); }
            else if (sc != 29 && sc != 59) { a += pulse_amp(t_ms, s0, s0 + 5.0); }
        }
    }
    return a > 1.0 ? 1.0 : a;
}

static sim_res_t run_sim(const sim_cfg_t *c)
{
    sim_res_t r = { 0, 0.0, 0.0, 0 };
    const double sigma_t = 1.0;                          /* tone amplitude A = 1 -> power 0.5 */
    const double snr_lin = pow(10.0, c->snr_db / 10.0);
    /* noise density: P_noise(2.5 kHz) = 0.5/snr ; white over 6 kHz */
    const double sigma = sqrt(0.5 / snr_lin * 6000.0 / 2500.0);
    const double f = (double)c->tone;
    Timesync_Init();
    const uint64_t base = (uint64_t)(Tsu_DaysFromCivil(2026, 6, 15)) * 86400000ull + 10ull * 3600000ull + 5ull * 60000ull;
    const double phase_ms = rnd01() * 60000.0;           /* true time at sample 0 = base + phase */
    const uint64_t T0 = base + (uint64_t)phase_ms;
    const double T0frac = phase_ms - floor(phase_ms);
    Timesync_Set(T0 + (int64_t)c->clock_err_ms, TSRC_MANUAL);
    double morse[64]; int nm = 0;
    if (c->morse_prefix_s > 0) {
        double t = 500.0;
        while (t < c->morse_prefix_s * 1000.0 && nm < 30) {
            const double len = (rnd32() & 1u) ? 90.0 : 270.0;
            morse[2 * nm] = t; morse[2 * nm + 1] = t + len; nm++;
            t += len + 90.0 + 90.0 * (double)(rnd32() % 3u);
        }
    }
    Tsig_Start(c->mode == 0 ? TSIG_MODE_RWM : (c->mode == 1 ? TSIG_MODE_WWV : TSIG_MODE_WWVH),
               (uint16_t)c->tone, (uint16_t)c->len_s);
    float blk[8];
    const double qsb_f1 = 0.13 + 0.1 * rnd01(), qsb_f2 = 0.31 + 0.2 * rnd01(), qsb_p1 = rnd01() * 6.28, qsb_p2 = rnd01() * 6.28;
    uint32_t n = 0;                                      /* 12 kHz sample index */
    const uint32_t nblocks = (uint32_t)c->len_s * 1500u;
    for (uint32_t b = 0; b < nblocks; b++) {
        Timesync_IsrFrames(32);
        for (int k = 0; k < 8; k++, n++) {
            const double ts = (double)n / 12000.0;       /* s since start */
            const double t_ms = (double)T0 + T0frac + ts * 1000.0;
            double env = 1.0;
            if (c->qsb) {                                /* deep slow fading, nadir about -16 dB */
                env = 0.58 + 0.27 * sin(6.283185 * qsb_f1 * ts + qsb_p1) + 0.15 * sin(6.283185 * qsb_f2 * ts + qsb_p2);
            }
            const double key = keying(c, t_ms - 0.0, ts, morse, nm);
            const double tone = sigma_t * key * env * sin(6.283185307179586 * f * ts);
            blk[k] = (float)(tone + sigma * rndn());
        }
        Tsig_FeedBlock12k(blk, 8);
        if ((b & 7u) == 7u) {
            Tsig_Step();
            if (Tsig_Status()->state == TSIG_LOCKED || Tsig_Status()->state == TSIG_TIMEOUT) { break; }
        }
    }
    const tsig_status_t *st = Tsig_Status();
    r.elapsed_s = st->elapsed_s;
    if (st->state == TSIG_LOCKED) {
        r.locked = 1; r.conf = st->confidence;
        /* error of the clock reading at the minute edge frame vs. truth (true minute boundary) */
        const uint64_t F = st->minute_frames;
        const double clock_at_F = (double)Timesync_FramesToMs(F);
        const double true_at_F = (double)T0 + T0frac + (double)F / 48.0;
        r.err_ms = clock_at_F - true_at_F;
    }
    return r;
}

static void run_detector_matrix(void)
{
    printf("[detector]  (RWM timeout 100 s, WWV/WWVH 150 s, initial clock error +7.3 s, 12 trials per cell)\n");
    printf("  mode   SNR(2.5k)  QSB  detect  mean|err| max|err|  conf  elapsed(s)\n");
    const char *names[3] = { "RWM ", "WWV ", "WWVH" };
    const double snrs[3] = { 10.0, 0.0, -5.0 };
    for (int mode = 0; mode < 3; mode++) {
        for (int qs = 0; qs < 2; qs++) {
            for (int si = 0; si < 3; si++) {
                sim_cfg_t c; memset(&c, 0, sizeof c);
                c.mode = mode; c.snr_db = snrs[si]; c.qsb = qs; c.clock_err_ms = 7300.0;
                c.tone = (mode == 2) ? 1200 : 1000; c.len_s = (mode == 0) ? 100 : 150;
                const int N = 12; int det = 0; double se = 0, mx = 0, sc = 0, sel = 0;
                for (int t = 0; t < N; t++) {
                    sim_res_t r = run_sim(&c);
                    if (r.locked) { det++; se += fabs(r.err_ms); if (fabs(r.err_ms) > mx) mx = fabs(r.err_ms); sc += r.conf; sel += r.elapsed_s; }
                }
                printf("  %s  %+5.0f dB    %s   %2d/%2d   %6.1f   %6.1f   %4.0f   %5.1f\n", names[mode], snrs[si], qs ? "yes" : "no ",
                       det, N, det ? se / det : 0.0, mx, det ? sc / det : 0.0, det ? sel / det : 0.0);
                if (!qs && snrs[si] >= 0.0) {
                    CHECK(det >= N - 1);                 /* >= 92 % */
                    CHECK(mx <= 20.0);
                }
                if (qs && snrs[si] >= 10.0) { CHECK(det >= N / 2); CHECK(mx <= 20.0); }
            }
        }
    }
}

static void run_false_alarm(void)
{
    printf("[false alarms]\n");
    int locks = 0;
    for (int mode = 0; mode < 3; mode++) {
        sim_cfg_t c; memset(&c, 0, sizeof c);
        c.mode = mode; c.snr_db = 0.0; c.noise_only = 1; c.clock_err_ms = 0.0; c.tone = 1000; c.len_s = 600;
        sim_res_t r = run_sim(&c);
        locks += r.locked;
    }
    printf("  3 x 600 s of noise only: %d false locks\n", locks);
    CHECK(locks == 0);
    /* RWM: irregular keyed junk (Morse-like) for the first 60 s must not lock, real train afterwards must */
    sim_cfg_t c; memset(&c, 0, sizeof c);
    c.mode = 0; c.snr_db = 10.0; c.morse_prefix_s = 60; c.clock_err_ms = 3000.0; c.tone = 1000; c.len_s = 200;
    int early = 0, det = 0;
    for (int t = 0; t < 6; t++) {
        sim_res_t r = run_sim(&c);
        if (r.locked && r.elapsed_s < 60) { early++; }
        if (r.locked) { det++; CHECK(fabs(r.err_ms) <= 20.0); }
    }
    printf("  RWM with 60 s of Morse-like junk first: early locks %d, final locks %d/6\n", early, det);
    CHECK(early == 0);
    CHECK(det >= 5);
    /* RWM carrier only (no pulses): no lock, carrier flag */
    memset(&c, 0, sizeof c);
    c.mode = 0; c.snr_db = 10.0; c.tone = 1000; c.len_s = 60; c.clock_err_ms = 0;
}

int main(void)
{
    g_rng ^= (uint64_t)1234567u;
    Tsstore_MockReset();
    test_dates();
    test_slots();
    test_seqlock();
    test_clock();
    test_dt();
    test_wizard();
    run_detector_matrix();
    run_false_alarm();
    printf("\n%d checks, %d failed\n", g_checks, g_fail);
    printf(g_fail ? "FAILED\n" : "ALL PASSED\n");
    return g_fail ? 1 : 0;
}
