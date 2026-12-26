/* EA2OY P15: directed CQ, answering CQs by itself, Hound, new countries, watched stations, free place. GPLv3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ftx_qso.h"
#include "ftx_ops.h"
#include "log_util.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static char last[64];
static uint16_t last_hz;
static int logs, queued;
static bool h_queue(const char* m, uint16_t hz, uint8_t p, void* c) { (void)p; (void)c; snprintf(last, sizeof last, "%s", m); last_hz = hz; queued++; return true; }
static void h_cancel(void* c) { (void)c; last[0] = 0; }
static bool h_log(const QsoRec* r, void* c) { (void)r; (void)c; logs++; return true; }
static uint64_t h_now(void* c) { (void)c; return 1765700000000ull; }
static uint8_t h_src(void* c) { (void)c; return TSRC_MANUAL; }
static int ready = 1;
static int h_rank(const char* call, void* c)
{
    (void)c;
    if (!ready) { return -1; }
    return FtxWatch_Is(call) ? 3 : (int)FtxCty_Status(call, QB_20M);
}
static uint16_t spot;
static uint16_t h_pick(uint8_t p, uint16_t mn, void* c) { (void)p; (void)c; return spot ? (spot < mn ? mn : spot) : 0; }

static ftx_qso_t q;
#define T0 1765699980u

static void init(const char* call, ftx_qso_auto_t mode)
{
    ftx_qso_cfg_t c;
    const ftx_qso_hooks_t h = { h_queue, h_cancel, h_log, h_now, h_src, 0, h_rank, h_pick };
    memset(&c, 0, sizeof c);
    strcpy(c.my_call, call);
    strcpy(c.my_grid, "IN93");
    c.dial_freq_hz = 14074000;
    c.tx_audio_hz = 1500;
    c.auto_mode = mode;
    c.dup_check = true;
    last[0] = 0;
    logs = queued = 0;
    spot = 0;
    FtxQso_Init(&q, &c, &h);
}

static void hear3(int round, const char* a, const char* b, const char* c)     /* snr -10, -5, 0; audio 700, 800, 900 */
{
    ftx_decode_t d[3];
    const char* t[3] = { a, b, c };
    int n = 0;
    memset(d, 0, sizeof d);
    for (int i = 0; i < 3; i++) {
        d[i].slot_utc_s = T0 + 30u * (uint32_t)round + 15u;
        if (t[i]) { d[n].snr = (int8_t)(-10 + 5 * i); d[n].freq_hz = (uint16_t)(700 + 100 * i); strcpy(d[n++].text, t[i]); }
    }
    FtxQso_OnSlotDecodes(&q, T0 + 30u * (uint32_t)round + 15u, d, n);
}
#define hear(r, m) hear3(r, m, 0, 0)
static void sent(int round) { FtxQso_OnTxSent(&q, T0 + 30u * (uint32_t)round); }

static void test_directed(void)
{
    init("EA2OY", FTX_AUTO_SEMI);
    strcpy(q.cfg.cq_to, "POTA");
    FtxQso_StartCq(&q);
    CHECK(!strcmp(last, "CQ POTA EA2OY IN93"));
    init("EA8/EA2OY", FTX_AUTO_SEMI);                       /* does not fit: without it */
    strcpy(q.cfg.cq_to, "DX");
    FtxQso_StartCq(&q);
    CHECK(!strncmp(last, "CQ EA8/EA2OY", 12));
    init("EA2OY/P", FTX_AUTO_SEMI);
    strcpy(q.cfg.cq_to, "DX");
    FtxQso_StartCq(&q);
    CHECK(!strcmp(last, "CQ DX EA2OY/P IN93"));
}

static void test_auto_answer(void)
{
    init("EA2OY", FTX_AUTO_SEMI);
    hear(0, "CQ K1ABC FN42");
    CHECK(!queued);                                          /* off: never */
    FtxQso_SetAutoAnswer(&q, true);
    CHECK(q.cfg.auto_mode == FTX_AUTO_FULL && !queued);      /* on: nothing until a CQ */
    FtxQso_MarkWorked(&q, "G3XYZ", QB_20M, QM_FT8);
    hear3(0, "CQ DX JA1ABC PM95", "K1ABC DL1ABC JO31", "CQ G3XYZ IO91");
    CHECK(!queued && q.state == FTX_QSO_IDLE);               /* directed, not a CQ, worked */
    spot = 1234;
    hear3(1, "CQ K1ABC FN42", "CQ DL1ABC JO31", "CQ EA2OY IN93");
    CHECK(!strcmp(last, "DL1ABC EA2OY IN93") && last_hz == 1234);       /* the strongest, in the free place */
    /* the whole contact, and it waits for another CQ: it does not call CQ */
    sent(2); hear(2, "EA2OY DL1ABC -07");
    CHECK(!strcmp(last, "DL1ABC EA2OY R-05"));
    sent(3); hear(3, "EA2OY DL1ABC RR73");
    CHECK(!strcmp(last, "DL1ABC EA2OY 73"));
    sent(4);
    CHECK(logs == 1 && q.state == FTX_QSO_IDLE && !last[0] && q.cfg.auto_answer);
    hear(4, "CQ DL1ABC JO31");
    CHECK(q.state == FTX_QSO_IDLE);
    /* no answer: it gives up, idle, and does not insist */
    hear(5, "CQ K1ABC FN42");
    CHECK(q.state == FTX_QSO_REPLY);
    int r = 6;
    for (; r < 20 && q.state != FTX_QSO_IDLE; r++) { sent(r); hear3(r, 0, 0, 0); }
    CHECK(q.state == FTX_QSO_IDLE && r < 14 && !last[0]);
    hear(20, "CQ K1ABC FN42");
    CHECK(q.state == FTX_QSO_IDLE);
    /* watched before new country before strong */
    FtxCty_Clear(); FtxCty_Worked("DL1AAA", QB_20M); FtxCty_Worked("G3AAA", QB_20M); FtxCty_SetReady(true);
    hear3(21, "CQ OE1ABC JN88", "CQ DL2ABC JO31", "CQ G4ABC IO91");
    CHECK(!strcmp(q.dx_call, "OE1ABC"));
    FtxQso_Abort(&q);
    CHECK(!q.cfg.auto_answer);                               /* stopped means stopped */
    hear(22, "CQ F5ABC JN18");
    CHECK(q.state == FTX_QSO_IDLE && !last[0]);
    CHECK(FtxWatch_Toggle("dl2"));
    FtxQso_SetAutoAnswer(&q, true);
    hear3(23, "CQ OE1ABC JN88", "CQ DL2ABC JO31", "CQ G4ABC IO91");
    CHECK(!strcmp(q.dx_call, "DL2ABC"));
    FtxQso_Abort(&q);
    FtxWatch_Clear();
    FtxCty_Clear();
    /* the log has not been read yet: nobody is called */
    ready = 0;
    FtxQso_SetAutoAnswer(&q, true);
    hear(24, "CQ F5ABC JN18");
    CHECK(q.state == FTX_QSO_IDLE);
    ready = 1;
    /* the limit: 20 transmissions with nobody there, and it is off for good */
    init("EA2OY", FTX_AUTO_SEMI);
    FtxQso_SetAutoAnswer(&q, true);
    int tx = 0;
    for (r = 0; r < 200; r++) {
        char m[32];
        snprintf(m, sizeof m, "CQ K1A%c%c FN42", 'A' + r % 26, 'A' + r / 26);
        if (q.tx_armed) { sent(r); tx++; }
        hear(r, m);
    }
    CHECK(tx == 20 && q.limit_hit && !q.cfg.auto_answer && q.state == FTX_QSO_IDLE);
    FtxQso_Touched(&q);
    hear(201, "CQ F5ABC JN18");
    CHECK(q.state == FTX_QSO_IDLE);
    /* no callsign */
    init("", FTX_AUTO_FULL);
    FtxQso_SetAutoAnswer(&q, true);
    hear(0, "CQ K1ABC FN42");
    CHECK(!q.cfg.auto_answer && !queued);
    /* a CQ of ours with it on: goes back to CQ */
    init("EA2OY", FTX_AUTO_FULL);
    FtxQso_SetAutoAnswer(&q, true);
    FtxQso_StartCq(&q);
    sent(0); hear(0, "EA2OY K1ABC FN42"); sent(1); hear(1, "EA2OY K1ABC R-12"); sent(2);
    CHECK(q.state == FTX_QSO_CQ && logs == 1);
}

static void test_hound(void)
{
    ftx_parsed_msg_t p;
    CHECK(FtxQso_ParseMsg("EA2OY RR73; W9XYZ <3Y0J> -12", "EA2OY", &p) && p.is_for_me && p.extra_kind == FTX_EX_RR73 && !strcmp(p.from_call, "3Y0J") && p.fox);
    CHECK(FtxQso_ParseMsg("W9XYZ RR73; EA2OY <3Y0J> -12", "EA2OY", &p) && p.is_for_me && p.extra_kind == FTX_EX_REPORT && p.snr == -12);
    CHECK(FtxQso_ParseMsg("W9XYZ RR73; K1ABC <3Y0J> +02", "EA2OY", &p) && !p.is_for_me && p.snr == 2 && !strcmp(p.to_call, "K1ABC"));
    CHECK(FtxQso_ParseMsg("W9XYZ RR73; K1ABC <3Y0J> +02", NULL, &p) && !p.is_for_me);

    static const char* const rep[3] = { "EA2OY 3Y0J -08", "W9XYZ RR73; EA2OY <3Y0J> -08", "W9XYZ RR73; EA2OY <...> -08" };
    static const char* const end[3] = { "EA2OY 3Y0J RR73", "EA2OY RR73; W9XYZ <3Y0J> -12", "EA2OY RR73; W9XYZ <...> -12" };
    for (int k = 0; k < 3; k++) {
        ftx_decode_t d;
        init("EA2OY", k ? FTX_AUTO_SEMI : FTX_AUTO_FULL);
        FtxQso_SetHound(&q, true);
        FtxQso_StartCq(&q);
        CHECK(!queued);
        memset(&d, 0, sizeof d);
        strcpy(d.text, "CQ 3Y0J EC23"); d.freq_hz = 350; d.snr = -9; d.slot_utc_s = T0 + 15;
        q.cfg.tx_audio_hz = 600;
        CHECK(FtxQso_ReplyTo(&q, &d) && !strcmp(last, "3Y0J EA2OY IN93") && last_hz >= 1000);
        for (int r = 0; r < 12; r++) { sent(r); hear(r, "W9XYZ 3Y0J -11"); }
        CHECK(q.state == FTX_QSO_REPLY && q.tx_armed);       /* keeps calling */
        FtxQso_Touched(&q);
        hear3(12, 0, rep[k], 0);
        CHECK(!strcmp(last, "3Y0J EA2OY R-09") && last_hz == 800);       /* where the fox is */
        sent(13);
        hear3(13, end[k], 0, "EA2OY K1ABC FN42");
        CHECK(logs == 1 && q.state == FTX_QSO_IDLE && !last[0]);         /* no 73, no CQ, nobody else */
    }
    /* never more than the limit */
    init("EA2OY", FTX_AUTO_SEMI);
    FtxQso_SetHound(&q, true);
    ftx_decode_t d;
    memset(&d, 0, sizeof d);
    strcpy(d.text, "CQ 3Y0J EC23"); d.slot_utc_s = T0 + 15;
    CHECK(FtxQso_ReplyTo(&q, &d));
    int tx = 0;
    for (int r = 0; r < 60; r++) { if (q.tx_armed) { sent(r); tx++; } hear3(r, 0, 0, 0); }
    CHECK(tx == 20 && q.limit_hit);
}

static void test_lists(void)
{
    FtxCty_Clear();
    CHECK(FtxCty_Status("3Y0J", QB_20M) == FTX_CTY_KNOWN);   /* not ready */
    FtxCty_SetReady(true);
    CHECK(FtxCty_Status("3Y0J", QB_20M) == FTX_CTY_KNOWN);   /* empty log: not everything is news */
    FtxCty_Worked("EA5ABC", QB_40M);
    FtxCty_Worked("JA1ABC", QB_OTHER);
    CHECK(FtxCty_Status("EA1XYZ", QB_40M) == FTX_CTY_KNOWN);
    CHECK(FtxCty_Status("EA1XYZ", QB_20M) == FTX_CTY_NEW_BAND);
    CHECK(FtxCty_Status("EA8XYZ", QB_40M) == FTX_CTY_NEW);
    CHECK(FtxCty_Status("JA5XYZ", QB_20M) == FTX_CTY_NEW_BAND);
    CHECK(FtxCty_Status("<EA8/K1ABC>", QB_40M) == FTX_CTY_NEW);
    CHECK(FtxCty_Status("<...>", QB_40M) == FTX_CTY_KNOWN);

    FtxWatch_Clear();
    CHECK(!FtxWatch_Toggle("") && !FtxWatch_Toggle("A") && !FtxWatch_Toggle("12") && !FtxWatch_Toggle("EA*") && !FtxWatch_Toggle("ABCDEFGHIJKL"));
    CHECK(FtxWatch_Toggle("EA8") && FtxWatch_Toggle("3Y") && FtxWatch_Toggle("k1abc") && FtxWatch_TakeDirty() && !FtxWatch_TakeDirty());
    CHECK(FtxWatch_Is("EA8XYZ") && FtxWatch_Is("3Y0J") && FtxWatch_Is("<K1ABC>") && !FtxWatch_Is("K1ABCD") && !FtxWatch_Is("EA7XYZ") && !FtxWatch_Is(""));
    CHECK(FtxWatch_Has("ea8") && !FtxWatch_Has("EA8XYZ"));
    CHECK(FtxWatch_Toggle("3Y") && FtxWatch_Count() == 2 && !FtxWatch_Is("3Y0J") && FtxWatch_Is("K1ABC"));
    for (int i = 0; i < 20; i++) { char t[8]; snprintf(t, sizeof t, "K2A%c", 'A' + i); CHECK(FtxWatch_Toggle(t) == (i < 14)); }
    FtxWatch_Clear();
}

static void test_spot(void)
{
    uint8_t n[FTX_SPOT_CELLS];
    FtxSpot_Clear();
    CHECK(FtxSpot_Find(0, 50, 1500, 0) == 1500 && !FtxSpot_Known(0));    /* nothing heard: where it was */
    CHECK(FtxSpot_Find(0, 50, 600, 1000) == 1000);
    srand(1);
    for (int i = 0; i < FTX_SPOT_CELLS; i++) { n[i] = (uint8_t)(100 + rand() % 3); }
    for (int i = 24; i < 36; i++) { n[i] = 140; }            /* 1200..1800 busy */
    FtxSpot_Heard(0, n);
    for (int w = 50; w <= 170; w += 60) {
        const int f = FtxSpot_Find(0, w, 1500, 0);
        CHECK(f >= FTX_SPOT_MIN && f + w <= FTX_SPOT_MAX && (f + w <= 1200 || f >= 1800));
    }
    CHECK(FtxSpot_Find(1, 50, 1500, 0) == 1500);             /* the other parity is another world */
    CHECK(FtxSpot_Find(0, 50, 1100, 0) == 1100);             /* free already: it stays */
    FtxSpot_Signal(0, 1090, 50);
    const int f = FtxSpot_Find(0, 50, 1100, 0);
    CHECK(f + 50 <= 1050 || f >= 1800);
}

int main(void)
{
    test_directed();
    test_auto_answer();
    test_hound();
    test_lists();
    test_spot();
    puts(fails ? "FAILED" : "ALL PASSED");
    return fails;
}
