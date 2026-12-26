/* EA2OY P15: FT8 sequencer: limit of unattended transmissions, repeated RR73, stray endings. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "ftx_qso.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static char last[64];
static int  logs, busy;
static bool h_queue(const char* m, uint16_t hz, uint8_t p, void* c) { (void)hz; (void)p; (void)c; if (busy) { return false; } snprintf(last, sizeof last, "%s", m); return true; }
static void h_cancel(void* c) { (void)c; last[0] = 0; }
static bool h_log(const QsoRec* r, void* c) { (void)r; (void)c; logs++; return true; }
static uint64_t h_now(void* c) { (void)c; return 1765700000000ull; }
static uint8_t h_src(void* c) { (void)c; return TSRC_MANUAL; }

static ftx_qso_t q;
#define T0 1765699980u        /* an even slot */

static void start(ftx_qso_auto_t mode, bool dup, uint8_t limit)
{
    ftx_qso_cfg_t c;
    const ftx_qso_hooks_t h = { h_queue, h_cancel, h_log, h_now, h_src, 0 };
    memset(&c, 0, sizeof c);
    strcpy(c.my_call, "EA2OY");
    strcpy(c.my_grid, "IN93");
    c.dial_freq_hz = 14074000;
    c.tx_audio_hz = 1500;
    c.auto_mode = mode;
    c.dup_check = dup;
    c.tx_limit = limit;
    last[0] = 0;
    logs = 0;
    FtxQso_Init(&q, &c, &h);
    FtxQso_StartCq(&q);
}

static void hear(int round, const char* m)          /* the odd slot of round n */
{
    ftx_decode_t d;
    memset(&d, 0, sizeof d);
    d.snr = -10;
    d.slot_utc_s = T0 + 30u * (uint32_t)round + 15u;
    if (m) { strcpy(d.text, m); }
    FtxQso_OnSlotDecodes(&q, d.slot_utc_s, &d, m ? 1 : 0);
}

static void sent(int round)                          /* our even slot; MANUAL: the operator presses the key */
{
    if (q.manual_ready) { CHECK(FtxQso_SendNext(&q)); }
    FtxQso_OnTxSent(&q, T0 + 30u * (uint32_t)round);
}

static int run_cq(int touch_at)
{
    int n = 0;
    for (int i = 0; i < 1000 && last[0]; i++) {
        if (i == touch_at) { FtxQso_Touched(&q); }
        sent(i);
        n++;
        hear(i, NULL);
    }
    return n;
}

static void contact(bool dup, ftx_qso_auto_t mode)
{
    start(mode, dup, 0);
    sent(0);
    hear(0, "EA2OY K1ABC FN42");
    sent(1);
    hear(1, "EA2OY K1ABC R-12");
    CHECK(q.state == FTX_QSO_RR73);
    sent(2);
    CHECK(logs == 1);
}

int main(void)
{
    static const ftx_qso_auto_t modes[3] = { FTX_AUTO_MANUAL, FTX_AUTO_SEMI, FTX_AUTO_FULL };
    static const char* const ends[3] = { "EA2OY K1ABC 73", "EA2OY K1ABC RR73", "EA2OY K1ABC RRR" };

    /* limit: both modes that send by themselves */
    for (int m = 1; m < 3; m++) {
        start(modes[m], true, 0);
        CHECK(run_cq(-1) == 20);
        CHECK(q.state == FTX_QSO_IDLE && !q.tx_armed && q.limit_hit);
        start(modes[m], true, 0);
        CHECK(run_cq(15) == 35);
        start(modes[m], true, 40);
        CHECK(run_cq(-1) == 40);
        start(modes[m], true, FTX_QSO_NO_TX_LIMIT);
        CHECK(run_cq(-1) == 1000);
    }
    FtxQso_StartCq(&q);
    CHECK(!q.limit_hit && last[0]);

    /* the limit reached with the RR73 that ends a contact: logged, and the next CQ is not armed */
    start(FTX_AUTO_FULL, true, 3);
    sent(0); hear(0, "EA2OY K1ABC FN42"); sent(1); hear(1, "EA2OY K1ABC R-12"); sent(2);
    CHECK(logs == 1 && q.state == FTX_QSO_IDLE && !q.tx_armed && !last[0]);
    hear(2, "EA2OY K1ABC R-12");
    CHECK(q.state == FTX_QSO_IDLE && !last[0]);

    for (int m = 0; m < 3; m++)
        for (int dup = 0; dup < 2; dup++) {
            contact(dup != 0, modes[m]);
            for (int k = 0; k < 2; k++) {                       /* he did not get it, twice */
                hear(2 + k, "EA2OY K1ABC R-12");
                CHECK(q.state == FTX_QSO_RR73 && !strcmp(q.tx_msg, "K1ABC EA2OY RR73"));
                CHECK((modes[m] == FTX_AUTO_MANUAL) == q.manual_ready);
                sent(3 + k);
            }
            hear(4, "EA2OY K1ABC R-12");                        /* the third time: enough */
            CHECK(q.state == (modes[m] == FTX_AUTO_FULL ? FTX_QSO_CQ : FTX_QSO_IDLE));
            CHECK(logs == 1);

            contact(dup != 0, modes[m]);                        /* the operator stops: nothing by itself */
            FtxQso_Abort(&q);
            hear(2, "EA2OY K1ABC R-12");
            CHECK(q.state == FTX_QSO_IDLE && !last[0]);

            contact(dup != 0, modes[m]);                        /* another band: not the same contact */
            q.cfg.dial_freq_hz = 7074000;
            FtxQso_Abort(&q);
            hear(2, "EA2OY K1ABC R-12");
            CHECK(!last[0]);
        }

    /* decoded while the previous message is on the air: the RR73 is sent afterwards, not taken as sent */
    for (int m = 0; m < 3; m++) {
        start(modes[m], true, 0);
        sent(0); hear(0, "EA2OY K1ABC FN42");
        if (q.manual_ready) { CHECK(FtxQso_SendNext(&q)); }
        busy = 1;
        hear(1, "EA2OY K1ABC R-12");
        busy = 0;
        FtxQso_OnTxSent(&q, T0 + 60u);                          /* the report that was on the air */
        CHECK(q.state == FTX_QSO_RR73 && logs == 0);
        CHECK(modes[m] == FTX_AUTO_MANUAL ? q.manual_ready : (q.tx_armed && !strcmp(last, "K1ABC EA2OY RR73")));
        sent(4);
        CHECK(logs == 1);
    }

    /* a new contact in progress has priority */
    contact(true, FTX_AUTO_FULL);
    hear(2, "EA2OY G3XYZ IO91");
    CHECK(q.state == FTX_QSO_REPORT && !strcmp(q.dx_call, "G3XYZ"));
    hear(3, "EA2OY K1ABC R-12");
    CHECK(!strcmp(q.dx_call, "G3XYZ"));

    /* endings never open a contact, neither directly nor through the queue */
    for (int e = 0; e < 3; e++) {
        start(FTX_AUTO_FULL, true, 0);
        hear(0, ends[e]);
        CHECK(q.state == FTX_QSO_CQ && q.caller_count == 0);
    }
    /* a call without a locator does */
    start(FTX_AUTO_FULL, true, 0);
    hear(0, "EA2OY <PJ4/K1ABC>");
    CHECK(q.state == FTX_QSO_REPORT);

    puts(fails ? "FAILED" : "ALL PASSED");
    return fails;
}
