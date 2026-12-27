/* EA2OY fork - P6 unit tests & simulator PNG renders (CTY, Geo, QSO sequencer, ScreenFtx + touch). GPLv3. */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "screen.h"
#include "log_util.h"
#include "ftx_cty.h"
#include "ftx_geo.h"
#include "ftx_qso.h"
#include "station_id.h"
#include "screen_ftx.h"
#include "ftx_ops.h"

enum {
    TEST_F3 = 9,
    TEST_F1 = 10,
    TEST_F2 = 11,
    TEST_F4 = 12,
    TEST_F5 = 14
};
enum { TEST_ENC3 = 2, TEST_ENCFREQ = 3 };

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static char outdir[512] = ".";

static void save_ppm(const char* name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    CHECK(Sim_WritePPM(p) == 0);
}

/* ---------------------------------------------------------------- CTY tests */

static void check_cty(const char* call, const char* exp_code, const char* exp_name)
{
    char code[16];
    char name[48];
    bool ok_c = Ftx_LookupCountry(call, code, sizeof code);
    bool ok_n = Ftx_LookupCountryName(call, name, sizeof name);
    CHECK(ok_c == (exp_code != NULL));
    CHECK(ok_n == (exp_name != NULL));
    if (exp_code) {
        if (strcmp(code, exp_code) != 0) {
            printf("  CTY code mismatch for %s: got '%s', expected '%s'\n", call, code, exp_code);
            fails++;
        }
    } else {
        CHECK(code[0] == '\0');
    }
    if (exp_name) {
        if (strcmp(name, exp_name) != 0) {
            printf("  CTY name mismatch for %s: got '%s', expected '%s'\n", call, name, exp_name);
            fails++;
        }
    } else {
        CHECK(name[0] == '\0');
    }
}

static void test_cty(void)
{
    CHECK(Ftx_CountryCount() == 340u);

    check_cty("EA2OY",       "EA",   "Spain");
    check_cty("EA6FO",       "EA6",  "Balearic Islands");
    check_cty("EA8XYZ",      "EA8",  "Canary Islands");
    check_cty("EA9ABC",      "EA9",  "Ceuta & Melilla");
    check_cty("DL1ABC",      "DL",   "Fed. Rep. of Germany");
    check_cty("W1AW",        "K",    "United States");
    check_cty("K1ABC",       "K",    "United States");
    check_cty("N0CALL",      "K",    "United States");
    check_cty("G3XYZ",       "G",    "England");
    check_cty("M0ABC",       "G",    "England");
    check_cty("F5XYZ",       "F",    "France");
    check_cty("TM6M",        "F",    "France");
    check_cty("I2ABC",       "I",    "Italy");
    check_cty("JA1XYZ",      "JA",   "Japan");
    check_cty("7K1ABC",      "JA",   "Japan");
    check_cty("VK2XYZ",      "VK",   "Australia");
    check_cty("ZL1ABC",      "ZL",   "New Zealand");
    check_cty("PY2ABC",      "PY",   "Brazil");
    check_cty("UA1ABC",      "UA",   "European Russia");
    check_cty("UA9ABC",      "UA9",  "Asiatic Russia");
    check_cty("UA9XYZ",      "UA",   "European Russia"); /* UA9X = Komi (EU Russia) in cty.dat */
    check_cty("VE3XYZ",      "VE",   "Canada");
    check_cty("OH2ABC",      "OH",   "Finland");
    check_cty("ZS6ABC",      "ZS",   "South Africa");
    check_cty("KH6XYZ",      "KH6",  "Hawaii");

    /* Portable / stroke / hashed / whitespace */
    check_cty("EA8/DL1ABC",   "EA8",  "Canary Islands");
    check_cty("DL1ABC/EA8",   "EA8",  "Canary Islands");
    check_cty("G3XYZ/P",      "G",    "England");
    check_cty("EA2OY/M",      "EA",   "Spain");
    check_cty("F5XYZ/MM",     "F",    "France");
    check_cty("EA8/DL1ABC/P", "EA8",  "Canary Islands");
    check_cty("<EA3XYZ>",     "EA",   "Spain");
    check_cty("  dl1abc ",    "DL",   "Fed. Rep. of Germany");
    check_cty("<...>",        NULL,   NULL);
    check_cty("",             NULL,   NULL);
    check_cty(NULL,           NULL,   NULL);

    /* Prefixless DXCC exact overrides */
    check_cty("4U1UN",        "4U1U", "United Nations HQ");
    check_cty("3D2CCC",       "3D2/c","Conway Reef");
    check_cty("VK0EK",        "VK0H", "Heard Island");
    check_cty("SV2RSG/A",     "SV/a", "Mount Athos");
    check_cty("BS7H",         "BS7",  "Scarborough Reef");

    /* Tiny output buffer clamping */
    char tiny[2];
    CHECK(Ftx_LookupCountry("EA8XYZ", tiny, sizeof tiny));
    CHECK(strcmp(tiny, "E") == 0);
}

/* ---------------------------------------------------------------- Geo tests */

static void test_geo(void)
{
    float lat = 0.0f, lon = 0.0f;
    CHECK(Ftx_GridToLatLon("IN83", &lat, &lon));
    CHECK(fabsf(lat - 43.5f) < 0.01f);
    CHECK(fabsf(lon - (-3.0f)) < 0.01f);

    CHECK(Ftx_GridToLatLon("in83ab", &lat, &lon));
    CHECK(lat > 43.0f && lat < 44.0f);
    CHECK(lon > -4.0f && lon < -2.0f);

    CHECK(Ftx_GridToLatLon("FN31pr", &lat, &lon));
    CHECK(fabsf(lat - 41.73f) < 0.05f);
    CHECK(fabsf(lon - (-72.71f)) < 0.05f);

    CHECK(!Ftx_GridToLatLon(NULL, &lat, &lon));
    CHECK(!Ftx_GridToLatLon("", &lat, &lon));
    CHECK(!Ftx_GridToLatLon("IN8", &lat, &lon));
    CHECK(!Ftx_GridToLatLon("ZZ99", &lat, &lon));
    CHECK(!Ftx_GridToLatLon("IN83zz", &lat, &lon));
    CHECK(!Ftx_GridToLatLon("1234", &lat, &lon));

    uint32_t km = 0;
    uint16_t brg = 0;
    CHECK(Ftx_GridDistanceBearing("IN83", "IN83", &km, &brg));
    CHECK(km == 0u && brg == 0u);

    /* IN83 (43.5N, 3W) -> JN11 (41.5N, 3E): ~542 km, ~112 deg */
    CHECK(Ftx_GridDistanceBearing("IN83", "JN11", &km, &brg));
    CHECK(km >= 520u && km <= 565u);
    CHECK(brg >= 105u && brg <= 125u);

    /* IN83 -> JO31 (DL): ~1150 km, ~45 deg */
    CHECK(Ftx_GridDistanceBearing("IN83", "JO31", &km, &brg));
    CHECK(km >= 1050u && km <= 1250u);
    CHECK(brg >= 35u && brg <= 60u);

    /* IN83 -> FN31 (W1): ~5500 km, ~295 deg */
    CHECK(Ftx_GridDistanceBearing("IN83", "FN31", &km, &brg));
    CHECK(km >= 5300u && km <= 5750u);
    CHECK(brg >= 280u && brg <= 310u);

    /* IN83 -> PM95 (JA): ~10400 km, ~35 deg */
    CHECK(Ftx_GridDistanceBearing("IN83", "PM95", &km, &brg));
    CHECK(km >= 10000u && km <= 10900u);
    CHECK(brg >= 25u && brg <= 50u);
}

/* ---------------------------------------------------------------- QSO sequencer tests */

typedef struct {
    char     last_tx_msg[FTX_MSG_LEN];
    uint16_t last_tx_hz;
    uint8_t  last_tx_parity;
    int      queue_calls;
    int      cancel_calls;
    QsoRec   logged[16];
    int      log_count;
    bool     log_fail_tx_busy;
    uint64_t now_ms;
    uint8_t  time_src;
} MockRadio;

static bool mock_queue_tx(const char* msg, uint16_t audio_hz, uint8_t parity, void* ctx)
{
    MockRadio* m = (MockRadio*)ctx;
    snprintf(m->last_tx_msg, sizeof m->last_tx_msg, "%s", msg);
    m->last_tx_hz = audio_hz;
    m->last_tx_parity = parity;
    m->queue_calls++;
    return true;
}

static void mock_cancel_tx(void* ctx)
{
    MockRadio* m = (MockRadio*)ctx;
    m->cancel_calls++;
}

static bool mock_log_qso(const QsoRec* rec, void* ctx)
{
    MockRadio* m = (MockRadio*)ctx;
    if (m->log_fail_tx_busy) {
        return false;
    }
    if (m->log_count < 16) {
        m->logged[m->log_count++] = *rec;
    }
    return true;
}

static uint64_t mock_now_ms(void* ctx) { return ((MockRadio*)ctx)->now_ms; }
static uint8_t  mock_time_src(void* ctx) { return ((MockRadio*)ctx)->time_src; }

static ftx_qso_hooks_t make_mock_hooks(MockRadio* m)
{
    ftx_qso_hooks_t h = {
        .queue_tx  = mock_queue_tx,
        .cancel_tx = mock_cancel_tx,
        .log_qso   = mock_log_qso,
        .now_ms    = mock_now_ms,
        .time_src  = mock_time_src,
        .ctx       = m
    };
    return h;
}

static ftx_qso_cfg_t make_cfg(ftx_qso_auto_t mode)
{
    ftx_qso_cfg_t c;
    memset(&c, 0, sizeof c);
    snprintf(c.my_call, sizeof c.my_call, "EA2OY");
    snprintf(c.my_grid, sizeof c.my_grid, "IN83");
    c.proto = FTX_FT8;
    c.dial_freq_hz = 14074000u;
    c.tx_audio_hz = 1500u;
    c.cq_parity = 0u;
    c.auto_mode = mode;
    c.dup_check = true;
    c.max_retries = 3u;
    return c;
}

static void test_qso_parser(void)
{
    ftx_parsed_msg_t p;

    CHECK(FtxQso_ParseMsg("CQ EA3XYZ JN11", "EA2OY", &p));
    CHECK(p.kind == FTX_MSG_CQ && strcmp(p.from_call, "EA3XYZ") == 0);
    CHECK(strcmp(p.grid, "JN11") == 0 && p.extra_kind == FTX_EX_GRID && !p.is_for_me);

    CHECK(FtxQso_ParseMsg("CQ DX JA1XYZ PM95", "EA2OY", &p));
    CHECK(p.kind == FTX_MSG_CQ && strcmp(p.from_call, "JA1XYZ") == 0);
    CHECK(strcmp(p.grid, "PM95") == 0);

    CHECK(FtxQso_ParseMsg("CQ POTA K1ABC", "EA2OY", &p));
    CHECK(p.kind == FTX_MSG_CQ && strcmp(p.from_call, "K1ABC") == 0 && p.grid[0] == '\0');

    CHECK(FtxQso_ParseMsg("EA2OY DL1ABC JO31", "EA2OY", &p));
    CHECK(p.kind == FTX_MSG_DIRECTED && p.is_for_me);
    CHECK(strcmp(p.from_call, "DL1ABC") == 0 && strcmp(p.grid, "JO31") == 0 && p.extra_kind == FTX_EX_GRID);

    CHECK(FtxQso_ParseMsg("EA2OY DL1ABC -05", "EA2OY", &p));
    CHECK(p.is_for_me && p.extra_kind == FTX_EX_REPORT && p.snr == -5);

    CHECK(FtxQso_ParseMsg("EA2OY DL1ABC R+07", "EA2OY", &p));
    CHECK(p.is_for_me && p.extra_kind == FTX_EX_R_REPORT && p.snr == 7);

    /* Ensure RR73 is NEVER parsed as a Maidenhead grid */
    CHECK(FtxQso_ParseMsg("<EA2OY> PJ4/KA1ABC RR73", "EA2OY", &p));
    CHECK(p.is_for_me && p.is_hashed && strcmp(p.from_call, "PJ4/KA1ABC") == 0);
    CHECK(p.extra_kind == FTX_EX_RR73 && p.grid[0] == '\0');

    CHECK(FtxQso_ParseMsg("<...> EA3XYZ -10", "EA2OY", &p));
    CHECK(p.unknown_hash && !p.is_for_me);
}

static void test_qso_manual_flow(void)
{
    MockRadio mr;
    memset(&mr, 0, sizeof mr);
    mr.now_ms = 800000000000ULL;
    mr.time_src = (uint8_t)TSRC_FT8;

    ftx_qso_t q;
    ftx_qso_cfg_t cfg = make_cfg(FTX_AUTO_MANUAL);
    ftx_qso_hooks_t hk = make_mock_hooks(&mr);
    FtxQso_Init(&q, &cfg, &hk);

    /* Reply to CQ EA3XYZ JN11 at slot 0 (even) -> we TX on parity 1 (odd) */
    ftx_decode_t cq = { .slot_utc_s = 0u, .snr = -12, .dt_10ms = 20, .freq_hz = 1520, .text = "CQ EA3XYZ JN11" };
    CHECK(FtxQso_ReplyTo(&q, &cq));
    CHECK(q.state == FTX_QSO_REPLY && q.tx_parity == 1u);
    CHECK(strcmp(mr.last_tx_msg, "EA3XYZ EA2OY IN83") == 0);
    FtxQso_OnTxSent(&q, 15u);

    /* Receive report from EA3XYZ on slot 30 (even) -> MANUAL prepares R-12, does NOT auto-queue */
    int prev_q = mr.queue_calls;
    ftx_decode_t rpt = { .slot_utc_s = 30u, .snr = -8, .text = "EA2OY EA3XYZ -08" };
    FtxQso_OnSlotDecodes(&q, 30u, &rpt, 1);
    CHECK(q.state == FTX_QSO_R_REPORT);
    CHECK(q.manual_ready && !q.tx_armed);
    CHECK(mr.queue_calls == prev_q);
    CHECK(strcmp(q.tx_msg, "EA3XYZ EA2OY R-12") == 0);

    /* User manually triggers next TX */
    CHECK(FtxQso_SendNext(&q));
    CHECK(mr.queue_calls == prev_q + 1);
    CHECK(strcmp(mr.last_tx_msg, "EA3XYZ EA2OY R-12") == 0);
    FtxQso_OnTxSent(&q, 45u);

    /* Receive RR73 -> prepares 73, waits for user */
    ftx_decode_t rr73 = { .slot_utc_s = 60u, .snr = -9, .text = "EA2OY EA3XYZ RR73" };
    FtxQso_OnSlotDecodes(&q, 60u, &rr73, 1);
    CHECK(q.state == FTX_QSO_73 && q.manual_ready);
    CHECK(mr.log_count == 0);

    CHECK(FtxQso_SendNext(&q));
    FtxQso_OnTxSent(&q, 75u);
    CHECK(q.state == FTX_QSO_IDLE);
    CHECK(mr.log_count == 1);
    CHECK(memcmp(mr.logged[0].call, "EA3XYZ\0\0\0\0\0\0", 12) == 0);
    CHECK(memcmp(mr.logged[0].grid, "JN11", 4) == 0);
    CHECK(mr.logged[0].rst_sent == -12 && mr.logged[0].rst_rcvd == -8);
    CHECK(mr.logged[0].band == QB_20M && mr.logged[0].mode == QM_FT8);
    CHECK(mr.logged[0].time_src == (uint8_t)TSRC_FT8);
}

static void test_qso_semi_and_auto(void)
{
    MockRadio mr;
    memset(&mr, 0, sizeof mr);
    mr.now_ms = 800000000000ULL;
    mr.time_src = (uint8_t)TSRC_FT8;

    /* 1. SEMI mode: CQ -> priority picks stronger caller -> completes -> stops */
    ftx_qso_t q;
    ftx_qso_cfg_t cfg = make_cfg(FTX_AUTO_SEMI);
    ftx_qso_hooks_t hk = make_mock_hooks(&mr);
    FtxQso_Init(&q, &cfg, &hk);

    FtxQso_StartCq(&q);
    CHECK(q.state == FTX_QSO_CQ && strcmp(mr.last_tx_msg, "CQ EA2OY IN83") == 0);
    FtxQso_OnTxSent(&q, 0u);

    ftx_decode_t callers[3] = {
        { .slot_utc_s = 15u, .snr = -15, .text = "EA2OY K1ABC FN31" },
        { .slot_utc_s = 15u, .snr = -5,  .text = "EA2OY DL1ABC JO31" },
        { .slot_utc_s = 15u, .snr = +2,  .text = "CQ F5XYZ JN18" }
    };
    FtxQso_OnSlotDecodes(&q, 15u, callers, 3);
    CHECK(q.state == FTX_QSO_REPORT);
    CHECK(strcmp(q.dx_call, "DL1ABC") == 0);
    CHECK(strcmp(mr.last_tx_msg, "DL1ABC EA2OY -05") == 0);
    FtxQso_OnTxSent(&q, 30u);

    ftx_decode_t rrpt = { .slot_utc_s = 45u, .snr = -4, .text = "EA2OY DL1ABC R-10" };
    FtxQso_OnSlotDecodes(&q, 45u, &rrpt, 1);
    CHECK(q.state == FTX_QSO_RR73);
    CHECK(strcmp(mr.last_tx_msg, "DL1ABC EA2OY RR73") == 0);
    FtxQso_OnTxSent(&q, 60u);

    CHECK(q.state == FTX_QSO_IDLE);
    CHECK(mr.cancel_calls >= 1);
    CHECK(mr.log_count == 1);
    CHECK(FtxQso_IsDuplicate(&q, "DL1ABC", QB_20M, QM_FT8));
    CHECK(!FtxQso_IsDuplicate(&q, "DL1ABC", QB_40M, QM_FT8));
    CHECK(!FtxQso_IsDuplicate(&q, "DL1ABC", QB_20M, QM_FT4));

    /* the list filled from the log: the newest FTX_QSO_DUP_MAX survive, the oldest are forgotten */
    {
        ftx_qso_t w;
        FtxQso_Init(&w, &cfg, &hk);
        char c[12];
        for (int i = 0; i < FTX_QSO_DUP_MAX + 10; i++) {
            snprintf(c, sizeof(c), "K%dA%c%c", i % 10, 'A' + (i / 10) % 26, 'A' + (i / 260));
            FtxQso_MarkWorked(&w, c, QB_20M, QM_FT8);
            FtxQso_MarkWorked(&w, c, QB_20M, QM_FT8);
        }
        CHECK(w.dup_count == FTX_QSO_DUP_MAX);
        CHECK(FtxQso_IsDuplicate(&w, c, QB_20M, QM_FT8));
        CHECK(!FtxQso_IsDuplicate(&w, "K0AAA", QB_20M, QM_FT8));
        CHECK(FtxQso_IsDuplicate(&w, "K0ABA", QB_20M, QM_FT8));
        FtxQso_MarkWorked(&w, "", QB_20M, QM_FT8);
        CHECK(!FtxQso_IsDuplicate(&w, "", QB_20M, QM_FT8));
    }

    /* 2. AUTO mode: CQ -> 2 callers -> completes 1st -> immediately works 2nd -> resumes CQ */
    mr.log_count = 0;
    cfg.auto_mode = FTX_AUTO_FULL;
    FtxQso_Init(&q, &cfg, &hk);
    FtxQso_StartCq(&q);

    ftx_decode_t two_callers[2] = {
        { .slot_utc_s = 15u, .snr = -12, .text = "EA2OY JA1XYZ PM95" },
        { .slot_utc_s = 15u, .snr = -4,  .text = "EA2OY G3XYZ IO91" }
    };
    FtxQso_OnSlotDecodes(&q, 15u, two_callers, 2);
    CHECK(q.state == FTX_QSO_REPORT && strcmp(q.dx_call, "G3XYZ") == 0);
    FtxQso_OnTxSent(&q, 30u);

    ftx_decode_t g3_r = { .slot_utc_s = 45u, .snr = -3, .text = "EA2OY G3XYZ R-07" };
    FtxQso_OnSlotDecodes(&q, 45u, &g3_r, 1);
    CHECK(q.state == FTX_QSO_RR73);
    FtxQso_OnTxSent(&q, 60u);
    CHECK(mr.log_count == 1);

    /* Immediately switches to queued JA1XYZ! */
    CHECK(q.state == FTX_QSO_REPORT && strcmp(q.dx_call, "JA1XYZ") == 0);
    CHECK(strcmp(mr.last_tx_msg, "JA1XYZ EA2OY -12") == 0);
    FtxQso_OnTxSent(&q, 90u);

    ftx_decode_t ja_r = { .slot_utc_s = 105u, .snr = -11, .text = "EA2OY JA1XYZ R-14" };
    FtxQso_OnSlotDecodes(&q, 105u, &ja_r, 1);
    CHECK(q.state == FTX_QSO_RR73);
    FtxQso_OnTxSent(&q, 120u);
    CHECK(mr.log_count == 2);

    /* Caller queue empty -> resumes CQ! */
    CHECK(q.state == FTX_QSO_CQ && strcmp(mr.last_tx_msg, "CQ EA2OY IN83") == 0);

    /* Duplicate check: G3XYZ calling again is ignored */
    ftx_decode_t dup_g3 = { .slot_utc_s = 135u, .snr = +5, .text = "EA2OY G3XYZ IO91" };
    FtxQso_OnSlotDecodes(&q, 135u, &dup_g3, 1);
    CHECK(q.state == FTX_QSO_CQ);

    /* Retry timeout: new station stops replying after 3 attempts -> returns to CQ in AUTO */
    ftx_decode_t new_dx = { .slot_utc_s = 135u, .snr = -8, .text = "EA2OY PY2ABC GG66" };
    FtxQso_OnSlotDecodes(&q, 135u, &new_dx, 1);
    CHECK(q.state == FTX_QSO_REPORT && strcmp(q.dx_call, "PY2ABC") == 0);
    for (int r = 0; r < 3; r++) {
        FtxQso_OnTxSent(&q, 150u + (uint32_t)r * 30u);
        FtxQso_OnSlotDecodes(&q, 165u + (uint32_t)r * 30u, NULL, 0);
    }
    CHECK(q.state == FTX_QSO_CQ);
}

static void test_qso_time_guard_and_tx_retry(void)
{
    MockRadio mr;
    memset(&mr, 0, sizeof mr);
    mr.now_ms = 800000000000ULL;
    mr.time_src = (uint8_t)TSRC_EEPROM_EST;

    ftx_qso_t q;
    ftx_qso_cfg_t cfg = make_cfg(FTX_AUTO_SEMI);
    ftx_qso_hooks_t hk = make_mock_hooks(&mr);
    FtxQso_Init(&q, &cfg, &hk);

    FtxQso_StartCq(&q);
    ftx_decode_t c1 = { .slot_utc_s = 15u, .snr = -6, .text = "EA2OY OH2ABC KP20" };
    FtxQso_OnSlotDecodes(&q, 15u, &c1, 1);
    FtxQso_OnTxSent(&q, 30u);
    ftx_decode_t c2 = { .slot_utc_s = 45u, .snr = -6, .text = "EA2OY OH2ABC R-08" };
    FtxQso_OnSlotDecodes(&q, 45u, &c2, 1);
    FtxQso_OnTxSent(&q, 60u);

    /* Guard §3: must NOT log while TSRC_EEPROM_EST! */
    CHECK(q.qso_completed_count == 1u);
    CHECK(q.qso_log_blocked_count == 1u);
    CHECK(q.last_log_blocked_time);
    CHECK(q.has_pending_log);
    CHECK(mr.log_count == 0);

    /* Still blocked on Tick */
    FtxQso_Tick(&q);
    CHECK(mr.log_count == 0);

    /* Now user confirms time, but EEPROM reports TX busy */
    mr.time_src = (uint8_t)TSRC_MANUAL;
    mr.log_fail_tx_busy = true;
    FtxQso_Tick(&q);
    CHECK(mr.log_count == 0 && q.has_pending_log);

    /* Back in RX: pending record logs cleanly */
    mr.log_fail_tx_busy = false;
    FtxQso_Tick(&q);
    CHECK(mr.log_count == 1);
    CHECK(!q.has_pending_log && !q.last_log_blocked_time);
    CHECK(mr.logged[0].time_src == (uint8_t)TSRC_MANUAL);
}

/* ---------------------------------------------------------------- ScreenFtx UI + Touch + PNG */

static int cb_exit_count, cb_ft_menu_count, cb_tx_hz_count, cb_mode_count;

static void on_ui_exit(void) { cb_exit_count++; }
static int cb_quick_count, cb_stop_count;
static void on_ui_ft_menu(bool sync) { if (sync) { cb_ft_menu_count++; } else { cb_quick_count++; } }
static void on_ui_stop(void) { cb_stop_count++; }
static void on_ui_tx_hz(uint16_t hz) { (void)hz; cb_tx_hz_count++; }
static void on_ui_mode(ftx_proto_t p) { (void)p; cb_mode_count++; }

static void populate_sample_decodes(MockRadio* mr, bool include_callers)
{
    static const ftx_decode_t base_decs[] = {
        { 52320u, -12,  20, 1520u, "CQ EA3XYZ JN11",        0 },
        { 52320u,  -8, -10,  710u, "K1ABC W9XYZ EN52",      0 },
        { 52320u, -16,  30, 2140u, "CQ JA1XYZ PM95",        0 },
        { 52320u,  -3,   0, 1180u, "F5XYZ G3ABC IO91",      0 },
        { 52320u, -14, -20, 1890u, "CQ PY2ABC GG66",        0 },
        { 52320u,  -9,  10, 1340u, "OH2ABC SM5XYZ JO89",    0 },
        { 52320u, -11,   0,  960u, "CQ VK2XYZ QF56",        0 },
        { 52320u,  -6,  10, 1650u, "VE3XYZ K2DEF FN20",     0 },
        { 52320u, -18,  40, 2320u, "CQ ZS6ABC KG43",        0 },
        { 52320u,  -4, -10, 1410u, "F5XYZ EA8XYZ -07",      0 },
        { 52335u,  -5, -10,  850u, "EA2OY DL1ABC JO31",     0 },
        { 52335u, -10,  10, 1740u, "EA2OY W1AW FN31",       0 },
        { 52335u,  -7,   0, 1090u, "CQ HB9XYZ JN47",        0 },
        { 52335u, -13,  20, 2010u, "I2ABC OZ1DEF JO55",     0 }
    };
    (void)mr;
    ScreenFtx_ClearDecodes();
    ScreenFtx_FeedDecodes(52320u, base_decs, 10);
    if (include_callers) {
        ScreenFtx_FeedDecodes(52335u, base_decs + 10, 4);
    }
}

static int s_need_call;
static void on_ui_need_call(void) { s_need_call++; }

/* Factory state: no callsign. Nothing may be queued by any path; the UI must ask for it. */
static void test_no_callsign_never_transmits(void)
{
    MockRadio mr;
    memset(&mr, 0, sizeof mr);
    mr.now_ms = 800000000000ULL;
    mr.time_src = (uint8_t)TSRC_FT8;

    ftx_qso_cfg_t cfg = make_cfg(FTX_AUTO_FULL);
    cfg.my_call[0] = '\0';
    cfg.my_grid[0] = '\0';
    ftx_qso_hooks_t hk = make_mock_hooks(&mr);
    FtxScreenCallbacks cbs;
    memset(&cbs, 0, sizeof cbs);
    cbs.on_need_call = on_ui_need_call;
    ScreenFtx_Init(&cfg, &hk);
    ScreenFtx_SetCallbacks(&cbs);
    Gfx_SetTheme(GFX_THEME_DARK);
    Screen_Switch(&FtxScreen);

    s_need_call = 0;
    CHECK(Screen_OnTouch(30, 230, false));                 /* short: only the menu */
    CHECK(s_need_call == 0);
    CHECK(Screen_OnTouch(30, 230, true));                  /* held: CQ */
    CHECK(s_need_call == 1 && ScreenFtx_Qso()->state == FTX_QSO_IDLE);

    ftx_decode_t d[2] = {
        { .slot_utc_s = 0u, .snr = -5, .freq_hz = 1500u, .text = "CQ EA3XYZ JN11" },
        { .slot_utc_s = 0u, .snr = -7, .freq_hz = 1700u, .text = "K1ABC DL1ABC -05" } };
    ScreenFtx_FeedDecodes(0u, d, 2);
    CHECK(!FtxQso_ReplyTo(ScreenFtx_Qso(), &d[0]));
    FtxQso_StartCq(ScreenFtx_Qso());
    Screen_Update();
    save_ppm("p6_ft8_no_call");
    CHECK(mr.last_tx_msg[0] == '\0' && !ScreenFtx_Qso()->tx_armed);

    /* Callsign set, still no locator: a CQ without grid is a valid message */
    snprintf(ScreenFtx_Qso()->cfg.my_call, sizeof ScreenFtx_Qso()->cfg.my_call, "DL1ABC");
    CHECK(Screen_OnTouch(30, 230, true));
    CHECK(s_need_call == 1 && strcmp(mr.last_tx_msg, "CQ DL1ABC") == 0);
}

/* F1: menu when idle, CQ when held, PARAR in one press whatever is going on */
static void test_f1_menu_cq_stop(void)
{
    MockRadio mr;
    memset(&mr, 0, sizeof mr);
    ftx_qso_cfg_t cfg = make_cfg(FTX_AUTO_FULL);
    ftx_qso_hooks_t hk = make_mock_hooks(&mr);
    FtxScreenCallbacks cbs;
    memset(&cbs, 0, sizeof cbs);
    cbs.on_ft_menu = on_ui_ft_menu;
    cbs.on_stop = on_ui_stop;
    ScreenFtx_Init(&cfg, &hk);
    ScreenFtx_SetCallbacks(&cbs);
    FtxScreenState* st = ScreenFtx_State();
    st->tx_active = false;
    st->tx_queued = false;
    Screen_Switch(&FtxScreen);
    ftx_qso_t* q = ScreenFtx_Qso();
    const ftx_decode_t cq = { .slot_utc_s = 0u, .snr = -5, .freq_hz = 1500u, .text = "CQ EA3XYZ JN11" };

    cb_ft_menu_count = cb_quick_count = cb_stop_count = 0;
    CHECK(Screen_OnKey(TEST_F1, false) && Screen_OnTouch(30, 230, false));
    CHECK(cb_quick_count == 2 && q->state == FTX_QSO_IDLE && mr.last_tx_msg[0] == '\0' && cb_stop_count == 0);
    Screen_Update();
    save_ppm("p6_ft8_f1_menu");

    for (int hold = 0; hold < 2; hold++) {
        CHECK(Screen_OnKey(TEST_F1, true) && q->state == FTX_QSO_CQ);                      /* CQ */
        Screen_Update();
        if (!hold) { save_ppm("p6_ft8_f1_stop"); }
        CHECK(Screen_OnKey(TEST_F1, hold != 0) && q->state == FTX_QSO_IDLE && !q->tx_armed);
        CHECK(FtxQso_ReplyTo(q, &cq) && q->state != FTX_QSO_IDLE);                         /* a contact */
        CHECK(Screen_OnKey(TEST_F1, hold != 0) && q->state == FTX_QSO_IDLE && !q->tx_armed);
        FtxQso_SetAutoAnswer(q, true);                                                     /* armed to answer CQs */
        CHECK(Screen_OnKey(TEST_F1, hold != 0) && !q->cfg.auto_answer && q->state == FTX_QSO_IDLE);
        st->tx_active = true;                                                              /* last message on the air */
        CHECK(Screen_OnKey(TEST_F1, hold != 0) && q->state == FTX_QSO_IDLE);
        st->tx_active = false;
    }
    CHECK(cb_stop_count == 8 && cb_quick_count == 2 && cb_ft_menu_count == 0);
    cb_ft_menu_count = 0;
}

static void test_station_id(void)
{
    CHECK(Station_CallValid("EA2OY") && Station_CallValid("K1A") && Station_CallValid("EA8/DL1ABC") && Station_CallValid("EA2OY/P"));
    CHECK(!Station_CallValid("") && !Station_CallValid(NULL) && !Station_CallValid("EA") && !Station_CallValid("ABCDE"));
    CHECK(!Station_CallValid("12345") && !Station_CallValid("EA 2OY") && !Station_CallValid("/EA2OY") && !Station_CallValid("EA2OY/"));
    CHECK(!Station_CallValid("ea2oy") && !Station_CallValid("EA2OYABCDEF"));
    CHECK(Station_GridValid("IN83") && Station_GridValid("IN83lh") && Station_GridValid("JO31AA"));
    CHECK(!Station_GridValid("") && !Station_GridValid(NULL) && !Station_GridValid("IN8") && !Station_GridValid("IN83l"));
    CHECK(!Station_GridValid("SN83") && !Station_GridValid("IN83yz") && !Station_GridValid("IN83lhx"));

    char a[12] = "K1ABC  ";
    Station_TrimField(a, 10);
    CHECK(strcmp(a, "K1ABC") == 0);
    char b[12] = { 'K', '1', 0, 'A', ' ', 0 };             /* a box left empty in the middle is not a short callsign */
    Station_TrimField(b, 10);
    CHECK(strcmp(b, "K1 A") == 0 && !Station_CallValid(b));
    char c[12] = "          ";
    Station_TrimField(c, 10);
    CHECK(c[0] == '\0');
}

static void test_screen_ftx_and_render(void)
{
    MockRadio mr;
    memset(&mr, 0, sizeof mr);
    mr.now_ms = ((2026ULL - 2000ULL) * 365ULL) * 86400000ULL + (14u * 3600u + 32u * 60u + 7u) * 1000ULL;
    mr.time_src = (uint8_t)TSRC_FT8;

    ftx_qso_cfg_t cfg = make_cfg(FTX_AUTO_SEMI);
    ftx_qso_hooks_t hk = make_mock_hooks(&mr);
    FtxScreenCallbacks cbs = {
        .on_exit            = on_ui_exit,
        .on_ft_menu         = on_ui_ft_menu,
        .on_tx_freq_changed = on_ui_tx_hz,
        .on_mode_changed    = on_ui_mode,
        .on_hw_key          = NULL,
        .on_hw_enc          = NULL
    };

    ScreenFtx_Init(&cfg, &hk);
    ScreenFtx_SetCallbacks(&cbs);

    FtxScreenState* st = ScreenFtx_State();
    st->proto = FTX_FT8;
    st->freq_hz = 14074000u;
    st->mode_label = "USB";
    st->s_val = 45u;
    st->s_dbm = -85;
    st->slot_progress = 62u;
    st->utc_ms = mr.now_ms;
    st->time_src = (uint8_t)TSRC_FT8;
    st->time_unc_ms = 120u;

    Gfx_SetTheme(GFX_THEME_DARK);
    Screen_Switch(&FtxScreen);
    CHECK(Screen_Current() == &FtxScreen);

    populate_sample_decodes(&mr, true);
    /* Mark F5XYZ/G3ABC duplicate so dimmed row is visible in render */
    FtxQso_MarkWorked(ScreenFtx_Qso(), "HB9XYZ", QB_20M, QM_FT8);
    ScreenFtx_FeedDecodes(52335u, NULL, 0);

    /* Start CQ then answer DL1ABC so TX bar shows active reply */
    FtxQso_StartCq(ScreenFtx_Qso());
    ftx_decode_t cq_ea3 = { .slot_utc_s = 52320u, .snr = -12, .freq_hz = 1520u, .text = "CQ EA3XYZ JN11" };
    FtxQso_ReplyTo(ScreenFtx_Qso(), &cq_ea3);

    /* Scroll slightly to show both callers and CQs */
    Screen_OnEnc(TEST_ENCFREQ, -1);
    Screen_Update();
    save_ppm("p6_ft8_dark");

    /* Differential redraw test: 1-second UTC tick must touch only the clock field */
    Sim_ResetStats();
    st->utc_ms += 1000ULL;
    Screen_Update();
    unsigned long clk_px = Sim_PixelsWritten();
    CHECK(clk_px > 0 && clk_px < 1500ul);

    /* Differential redraw test: selection move without scroll redraws only 2 rows */
    Sim_ResetStats();
    Screen_OnEnc(TEST_ENCFREQ, -1);
    Screen_Update();
    unsigned long sel_px = Sim_PixelsWritten();
    CHECK(sel_px > 0 && sel_px < 16000ul);

    /* ENC3 adjusts TX audio frequency in 10 Hz steps */
    uint16_t old_hz = ScreenFtx_Qso()->cfg.tx_audio_hz;
    Screen_OnEnc(TEST_ENC3, 3);
    CHECK(ScreenFtx_Qso()->cfg.tx_audio_hz == old_hz + 30u);
    CHECK(cb_tx_hz_count == 1);

    /* Touch: tap row 0 -> selects top visible row; tap row 0 again -> replies to it */
    CHECK(Screen_OnTouch(120, 25, false));
    CHECK(Screen_OnTouch(120, 25, false));
    CHECK(ScreenFtx_Qso()->state == FTX_QSO_REPLY);

    /* Touch: F3 AUTO cycles SEMI -> AUTO -> MANUAL -> SEMI */
    ftx_qso_auto_t am0 = ScreenFtx_Qso()->cfg.auto_mode;
    CHECK(Screen_OnTouch(140, 230, false));
    CHECK(ScreenFtx_Qso()->cfg.auto_mode == (ftx_qso_auto_t)(((int)am0 + 1) % 3));

    /* Touch: F4 SOLO CQ toggles filter */
    bool cqo = ScreenFtx_Qso()->cfg.cq_only;
    CHECK(Screen_OnTouch(210, 230, false));
    CHECK(ScreenFtx_Qso()->cfg.cq_only == !cqo);

    /* Render 2: TX active + AUTO + SOLO CQ */
    st->tx_active = true;
    st->slot_progress = 38u;
    ScreenFtx_Invalidate();
    Screen_Update();
    save_ppm("p6_ft8_tx_auto");

    /* clock touch -> SYNC */
    CHECK(Screen_OnTouch(220, 8, false));
    CHECK(cb_ft_menu_count == 1);

    /* Touch F5 SALIR -> exits */
    CHECK(Screen_OnTouch(290, 230, false));
    CHECK(cb_exit_count == 1);
    CHECK(ScreenFtx_Qso()->state == FTX_QSO_IDLE);

    /* Render 3: 40m FT4 High Contrast with TSRC_EEPROM_EST warning */
    FtxQso_ToggleCqOnly(ScreenFtx_Qso());
    st->proto = FTX_FT4;
    st->freq_hz = 7047500u;
    st->tx_active = false;
    st->s_val = 60u;
    st->s_dbm = -73;
    st->slot_progress = 80u;
    st->time_src = (uint8_t)TSRC_EEPROM_EST;
    st->time_unc_ms = 65535u;
    ScreenFtx_Qso()->last_log_blocked_time = true;
    Gfx_SetTheme(GFX_THEME_HIGH_CONTRAST);
    ScreenFtx_Invalidate();
    Screen_Update();
    save_ppm("p6_ft4_high_contrast");

    /* Render 4: Night Red theme */
    st->proto = FTX_FT8;
    st->freq_hz = 14074000u;
    st->time_src = (uint8_t)TSRC_RWM;
    st->time_unc_ms = 40u;
    ScreenFtx_Qso()->last_log_blocked_time = false;
    FtxQso_StartCq(ScreenFtx_Qso());
    Gfx_SetTheme(GFX_THEME_NIGHT_RED);
    ScreenFtx_Invalidate();
    Screen_Update();
    save_ppm("p6_ft8_night_red");

    /* Render 5: new countries, watched station, automatic answer. F4: everything -> CQ -> CQ not worked -> everything */
    Gfx_SetTheme(GFX_THEME_DARK);
    FtxQso_Abort(ScreenFtx_Qso());
    FtxCty_Clear();
    FtxCty_Worked("EA1ABC", QB_20M);
    FtxCty_Worked("DL1AAA", QB_20M);
    FtxCty_Worked("W1AAA", QB_20M);
    FtxCty_Worked("G3AAA", QB_40M);
    FtxCty_Worked("HB9AAA", QB_40M);
    FtxCty_Worked("F5AAA", QB_40M);
    FtxCty_SetReady(true);
    CHECK(FtxWatch_Toggle("VK2"));
    st->auto_spot = true;
    if (ScreenFtx_Qso()->cfg.cq_only) { FtxQso_ToggleCqOnly(ScreenFtx_Qso()); }
    populate_sample_decodes(&mr, true);
    char c[16];
    CHECK(ScreenFtx_SelectedCall(c) && !strcmp(c, "OZ1DEF"));
    FtxQso_SetAutoAnswer(ScreenFtx_Qso(), true);
    Screen_Update();
    save_ppm("p6_ft8_new_countries");
    CHECK(Screen_OnTouch(210, 230, false) && ScreenFtx_Qso()->cfg.cq_only);
    Screen_Update();
    save_ppm("p6_ft8_only_cq");
    CHECK(Screen_OnTouch(210, 230, false) && ScreenFtx_Qso()->cfg.cq_only);
    Screen_Update();
    save_ppm("p6_ft8_only_new");
    CHECK(Screen_OnTouch(210, 230, false) && !ScreenFtx_Qso()->cfg.cq_only);
}

int main(int argc, char** argv)
{
    if (argc > 1) {
        snprintf(outdir, sizeof outdir, "%s", argv[1]);
    }
    test_cty();
    test_geo();
    test_qso_parser();
    test_qso_manual_flow();
    test_qso_semi_and_auto();
    test_qso_time_guard_and_tx_retry();
    test_f1_menu_cq_stop();
    test_station_id();
    test_no_callsign_never_transmits();
    test_screen_ftx_and_render();

    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
