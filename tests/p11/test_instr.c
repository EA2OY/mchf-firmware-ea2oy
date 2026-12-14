/* EA2OY P11 host test of the hardware independent instrumentation core. */
#include <stdio.h>
#include <string.h>
#include "../../mchf-eclipse/drivers/instr/instr_core.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define CHECK_STR(a, b) do { if (strcmp((a), (b))) { printf("FAIL %s:%d: '%s' != '%s'\n", __FILE__, __LINE__, (a), (b)); fails++; } } while (0)

#define CPS 168000000u

static void test_scan(void)
{
    static uint32_t mem[1000];
    InstrScan_t s;
    InstrScan_Paint(mem, 1000);
    InstrScan_Init(&s, mem, 1000);
    /* nothing touched */
    for (int i = 0; i < 100; i++) { InstrScan_Step(&s, 0, 64); }
    CHECK(s.hwm == 1000);
    /* stack grows down from the top: touch words 900..999 */
    for (int i = 900; i < 1000; i++) { mem[i] = 0x12345678u; }
    int moved = 0;
    for (int i = 0; i < 100; i++) { moved += InstrScan_Step(&s, 0, 64); }
    CHECK(moved == 1);
    CHECK(s.hwm == 900);
    /* deeper, with a hole of pattern-valued words inside the frame */
    for (int i = 700; i < 800; i++) { mem[i] = 7; }
    mem[750] = INSTR_STACK_PATTERN;
    for (int i = 0; i < 100; i++) { InstrScan_Step(&s, 0, 64); }
    CHECK(s.hwm == 700);
    /* heap grew into the painted region: first=300 hides garbage at 0..299 */
    for (int i = 0; i < 300; i++) { mem[i] = 0xFFFFFFFFu; }
    for (int i = 0; i < 100; i++) { InstrScan_Step(&s, 300, 64); }
    CHECK(s.hwm == 700);
    /* budget is respected */
    InstrScan_Init(&s, mem, 1000);
    InstrScan_Step(&s, 300, 10);
    CHECK(s.cursor == 310);
    /* first beyond hwm never crashes */
    InstrScan_Init(&s, mem, 1000);
    s.hwm = 50;
    CHECK(InstrScan_Step(&s, 400, 64) == 0);
    /* full descent to the very bottom */
    InstrScan_Paint(mem, 1000);
    for (int i = 0; i < 1000; i++) { mem[i] = 1; }
    InstrScan_Init(&s, mem, 1000);
    for (int i = 0; i < 100; i++) { InstrScan_Step(&s, 0, 64); }
    CHECK(s.hwm == 0);
}

static void test_cpu(void)
{
    InstrCpu_t c;
    memset(&c, 0, sizeof c);
    uint32_t t = 0xFFF00000u;           /* start near counter wrap on purpose */
    Instr_Core_Start(&c, CPS, t);
    /* loop iteration every 84000 cycles (0.5 ms); audio ISR 38% of time, PendSV 12% own */
    for (int it = 0; it < 2100; it++)
    {
        /* per iteration (84000 cyc): isr 31920, psv 10080 own, plus one ISR inside PendSV (3000) */
        Instr_Core_IsrEnter(&c, t + 100);   Instr_Core_IsrExit(&c, t + 100 + 31920);
        Instr_Core_PsvEnter(&c, t + 40000);
        Instr_Core_IsrEnter(&c, t + 41000); Instr_Core_IsrExit(&c, t + 41000 + 0); /* zero-length */
        Instr_Core_PsvExit(&c, t + 40000 + 10080);
        t += 84000u;
        if (it == 500) { t += 168000u; }   /* one slow iteration: 252000 cyc = 1500 us */
        Instr_Core_LoopTick(&c, t);
    }
    CHECK(c.windows >= 1);
    CHECK(c.isr_pm >= 375 && c.isr_pm <= 385);
    CHECK(c.psv_pm >= 118 && c.psv_pm <= 122);
    CHECK(c.loops_s >= 1980 && c.loops_s <= 2000);
    CHECK(c.loop_peak_cyc == 252000u);
    InstrMark_t m[INSTR_MARKS]; memset(m, 0, sizeof m);
    InstrMem_t mem = { 1234, 61234, 4120, 52000 };
    char b[48];
    Instr_Core_FormatLine(&c, m, &mem, 4, b, sizeof b);
    CHECK_STR(b, "ISR 38% PSV 12%");
    Instr_Core_FormatLine(&c, m, &mem, 5, b, sizeof b);
    CHECK(strncmp(b, "Loop 19", 7) == 0 || strncmp(b, "Loop 20", 7) == 0);
    CHECK(strstr(b, "/s max 1500us") != NULL);
    Instr_Core_FormatLine(&c, m, &mem, 6, b, sizeof b);
    CHECK_STR(b, "Loop peak 1500us");
}

static void test_psv_preempted(void)
{
    InstrCpu_t c; memset(&c, 0, sizeof c);
    Instr_Core_Start(&c, CPS, 0);
    Instr_Core_PsvEnter(&c, 1000);
    Instr_Core_IsrEnter(&c, 2000); Instr_Core_IsrExit(&c, 5000);   /* 3000 stolen */
    Instr_Core_PsvExit(&c, 9000);
    CHECK(c.psv_total == 5000u);
    CHECK(c.isr_total == 3000u);
}

static void test_marks(void)
{
    InstrMark_t m[INSTR_MARKS]; memset(m, 0, sizeof m);
    InstrCpu_t c; memset(&c, 0, sizeof c); c.cps = CPS;
    InstrMem_t mem = {0};
    char b[48];
    m[2].name = "Spectrum";
    Instr_Core_MarkBegin(m, 2, 1000); Instr_Core_MarkEnd(m, 2, 1000 + 16800);   /* 100 us */
    Instr_Core_MarkBegin(m, 2, 5000); Instr_Core_MarkEnd(m, 2, 5000 + 50400);   /* 300 us */
    Instr_Core_MarkBegin(m, 9, 0); Instr_Core_MarkEnd(m, 9, 5);                 /* ignored */
    Instr_Core_MarkBegin(m, -1, 0); Instr_Core_MarkEnd(m, -1, 5);
    CHECK(Instr_Core_FormatLine(&c, m, &mem, 7 + 2, b, sizeof b) > 0);
    CHECK_STR(b, "Spectrum avg 200us max 300us");
    CHECK(Instr_Core_FormatLine(&c, m, &mem, 7 + 3, b, sizeof b) == 0);
    CHECK_STR(b, "");
    CHECK(Instr_Core_FormatLine(&c, m, &mem, 99, b, sizeof b) == 0);
}

static void test_format(void)
{
    InstrCpu_t c; memset(&c, 0, sizeof c); c.cps = CPS;
    InstrMark_t m[INSTR_MARKS]; memset(m, 0, sizeof m);
    InstrMem_t mem = { 100, 61234, 4120, 52000 };
    char b[48];
    Instr_Core_FormatLine(&c, m, &mem, 0, b, sizeof b); CHECK_STR(b, "Heap free 61234");
    Instr_Core_FormatLine(&c, m, &mem, 1, b, sizeof b); CHECK_STR(b, "Heap used 100");
    Instr_Core_FormatLine(&c, m, &mem, 2, b, sizeof b); CHECK_STR(b, "Stack max 4120");
    Instr_Core_FormatLine(&c, m, &mem, 3, b, sizeof b); CHECK_STR(b, "Gap min 52000");
    mem.heap_free = 0; Instr_Core_FormatLine(&c, m, &mem, 0, b, sizeof b); CHECK_STR(b, "Heap free 0");
    mem.heap_free = 4294967295u; Instr_Core_FormatLine(&c, m, &mem, 0, b, sizeof b); CHECK_STR(b, "Heap free 4294967295");
    /* truncation, always terminated */
    char s[8];
    int n = Instr_Core_FormatLine(&c, m, &mem, 0, s, sizeof s);
    CHECK(n == 7 && s[7] == 0);
    CHECK(Instr_Core_FormatLine(&c, m, &mem, 0, s, 1) == 0 && s[0] == 0);
    CHECK(Instr_Core_FormatLine(&c, m, &mem, 0, s, 0) == 0);
}

static void test_gap(void)
{
    InstrCpu_t c; memset(&c, 0, sizeof c);
    Instr_Core_NoteGap(&c, 5000); Instr_Core_NoteGap(&c, 3000); Instr_Core_NoteGap(&c, 4000);
    CHECK(c.gap_min == 3000);
}

int main(void)
{
    test_scan(); test_cpu(); test_psv_preempted(); test_marks(); test_format(); test_gap();
    printf(fails ? "FAILED (%d)\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
