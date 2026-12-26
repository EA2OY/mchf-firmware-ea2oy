/* EA2OY P15: when a queued FT8 message goes out, and the memory of the radio. GPLv3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ftx.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static uint32_t s_us;
static uint32_t now_us(void) { return s_us += 40; }
static int s_slow;                      /* very slow processor: one unit of work every 21 ms */

static void feed(uint32_t ms, int noise, bool step)
{
    float b[8];
    for (uint32_t n = 0; n < ms * 12 / 8; n++) {
        for (int i = 0; i < 8; i++) { b[i] = noise ? (float)(rand() % 2001 - 1000) / 5000.0f : 0.0f; }
        Ftx_IsrRx12k(b, 8);
        if (step && !(n & (s_slow ? 31u : 7u))) { (void)Ftx_Step(s_slow ? 0u : 2500u); }
    }
}

int main(void)
{
    static uint64_t sram[40 * 1024 / 8], ccm[32768 / 8];
    static const ftx_proto_t pr[3] = { FTX_FT8, FTX_FT4, FTX_FT2 };
    static const uint32_t len[3] = { 15000, 7500, 3750 }, open[3] = { 1200, 700, 400 };
    Ftx_SetTimeSource(now_us);
    for (int fine = 0; fine < 2; fine++)
        for (int p = 0; p < 3; p++) {
            Ftx_SetFine(fine != 0);
            CHECK(Ftx_StartEx(pr[p], ccm, sizeof ccm, sram, sizeof sram));
            /* nothing known about the slots yet: it waits */
            CHECK(Ftx_QueueTx("CQ EA2OY IN93", 1500, 0) && !Ftx_TxDue());
            Ftx_SlotStart(0);
            CHECK(Ftx_TxDue());
            Ftx_TxCancel();
            /* the slot has just begun: at once; the other parity: not */
            feed(open[p], 0, true);
            CHECK(Ftx_QueueTx("CQ EA2OY IN93", 1500, 1) && !Ftx_TxDue());
            CHECK(Ftx_QueueTx("CQ EA2OY IN93", 1500, 0) && Ftx_TxDue());
            /* replaced while due: still due */
            CHECK(Ftx_QueueTx("K1ABC EA2OY RR73", 1500, 0) && Ftx_TxDue());
            CHECK(Ftx_TxStart(open[p]) && Ftx_TxActive());
            CHECK(!Ftx_QueueTx("CQ EA2OY IN93", 1500, 0));
            Ftx_TxKill();
            /* the slot has been used: the next one of this parity */
            CHECK(Ftx_QueueTx("CQ EA2OY IN93", 1500, 0) && !Ftx_TxDue());
            Ftx_SlotStart((len[p] + 999) / 1000);
            CHECK(!Ftx_TxDue());
            Ftx_SlotStart(2 * len[p] / 1000);
            CHECK(Ftx_TxDue());
            /* started too late: not lost */
            CHECK(!Ftx_TxStart(2500) && !Ftx_TxDue());
            Ftx_SlotStart((4 * len[p]) / 1000);
            CHECK(Ftx_TxDue());
            Ftx_Stop();

            /* pure noise: the longest decode. The next slot waits for it, but not for ever */
            CHECK(Ftx_StartEx(pr[p], ccm, sizeof ccm, sram, sizeof sram));
            Ftx_SetKnown("EA2OY", "K1ABC");
            Ftx_SlotStart(0);
            static const uint32_t cap[3] = { 13600, 6200, 3220 };
            feed(cap[p], 1, true);
            s_slow = 1;
            feed(len[p] - cap[p], 1, true);
            Ftx_SlotStart((len[p] + 999) / 1000);
            uint32_t ms = 0;
            while (Ftx_RxPending() && ms < 5000) { feed(40, 1, true); ms += 40; }
            ftx_stats_t st;
            Ftx_GetStats(&st);
            printf("proto %d fine %d: %u bytes, decode %u ms, ready %u ms into the next slot, cut %u, decoded %u\n",
                   p, fine, st.mem_used, st.decode_ms, ms, st.cut, st.decoded);
            s_slow = 0;
            CHECK(st.cut);
            CHECK(ms <= (p == 0 ? 1040u : p == 1 ? 640u : 540u));
            CHECK(st.slots_done == 1 && st.decoded == 0);
            Ftx_Stop();

            /* a slot in which we transmit is not decoded */
            CHECK(Ftx_StartEx(pr[p], ccm, sizeof ccm, sram, sizeof sram));
            Ftx_SlotStart(0);
            feed(300, 1, true);
            Ftx_SlotStart((len[p] + 999) / 1000);
            feed(100, 1, true);
            CHECK(!Ftx_RxPending());
            Ftx_GetStats(&st);
            CHECK(st.slots_done == 0 && st.first_block == 0);
            Ftx_Stop();
        }
    puts(fails ? "FAILED" : "ALL PASSED");
    return fails;
}
