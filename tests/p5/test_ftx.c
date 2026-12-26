/* Comprehensive unit, TX->RX roundtrip, and time-slicing tests for EA2OY P5 (FT8/FT4). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ftx.h"

static LARGE_INTEGER g_qpc_freq;

static uint32_t host_now_us(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint32_t)((now.QuadPart * 1000000LL) / g_qpc_freq.QuadPart);
}

static int g_fails = 0;
#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL (%s:%d): %s\n", __FILE__, __LINE__, #cond); \
        ++g_fails; \
    } \
} while (0)

/* Decimate 48 kHz int16 TX audio to 12 kHz float (-1..+1) using a simple 4-tap boxcar + 7-tap LPF. */
static int decimate_48k_to_12k(const int16_t* in48, int n48, float* out12)
{
    /* 15-tap windowed-sinc LPF at fc = 3000 Hz / 48000 Hz = 0.0625 */
    static const float h[15] = {
        -0.00856f, -0.01598f, -0.01105f, 0.02267f, 0.08882f, 0.16958f, 0.23359f,
        0.25886f,
        0.23359f, 0.16958f, 0.08882f, 0.02267f, -0.01105f, -0.01598f, -0.00856f
    };
    int n12 = n48 / 4;
    for (int i = 0; i < n12; ++i)
    {
        int center = i * 4;
        float acc = 0.0f;
        for (int k = -7; k <= 7; ++k)
        {
            int idx = center + k;
            float s = (idx >= 0 && idx < n48) ? ((float)in48[idx] / 32768.0f) : 0.0f;
            acc += s * h[k + 7];
        }
        out12[i] = acc;
    }
    return n12;
}

static void test_messages_and_hash(void)
{
    uint32_t wf_bytes = 0;
    uint32_t needed = Ftx_MemNeeded(FTX_FT8, &wf_bytes);
    printf("FT8 mem needed: %u bytes (waterfall: %u bytes)\n", needed, wf_bytes);
    CHECK(needed > 0 && needed <= 70000u);

    uint32_t ft4_wf = 0;
    uint32_t ft4_needed = Ftx_MemNeeded(FTX_FT4, &ft4_wf);
    printf("FT4 mem needed: %u bytes (waterfall: %u bytes)\n", ft4_needed, ft4_wf);
    CHECK(ft4_needed > 0 && ft4_needed <= 70000u);

    void* mem = malloc(needed);
    CHECK(mem != NULL);
    Ftx_Start(FTX_FT8, mem, needed);

    char rpt[4];
    Ftx_FormatReport(-5, rpt);   CHECK(strcmp(rpt, "-05") == 0);
    Ftx_FormatReport(12, rpt);   CHECK(strcmp(rpt, "+12") == 0);
    Ftx_FormatReport(0, rpt);    CHECK(strcmp(rpt, "+00") == 0);
    Ftx_FormatReport(-99, rpt);  CHECK(strcmp(rpt, "-30") == 0);
    Ftx_FormatReport(99, rpt);   CHECK(strcmp(rpt, "+32") == 0);

    char std[6][FTX_MSG_LEN];
    int cnt = Ftx_FormatStandardMsgs("ea2oy", "in83", "k1abc", -7, std);
    CHECK(cnt == 6);
    CHECK(strcmp(std[0], "CQ EA2OY IN83") == 0);
    CHECK(strcmp(std[1], "K1ABC EA2OY IN83") == 0);
    CHECK(strcmp(std[2], "K1ABC EA2OY -07") == 0);
    CHECK(strcmp(std[3], "K1ABC EA2OY R-07") == 0);
    CHECK(strcmp(std[4], "K1ABC EA2OY RR73") == 0);
    CHECK(strcmp(std[5], "K1ABC EA2OY 73") == 0);

    cnt = Ftx_FormatStandardMsgs("EA2OY", "IN83", NULL, 0, std);
    CHECK(cnt == 1);
    CHECK(strcmp(std[0], "CQ EA2OY IN83") == 0);
    CHECK(std[1][0] == '\0');

    char rrr[FTX_MSG_LEN];
    Ftx_FormatRrr("ea2oy", "k1abc", rrr);
    CHECK(strcmp(rrr, "K1ABC EA2OY RRR") == 0);

    /* Pack & unpack roundtrip */
    const char* msgs_in[] = {
        "CQ EA2OY IN83",
        "K1ABC EA2OY -07",
        "K1ABC EA2OY R+03",
        "K1ABC EA2OY RR73",
        "CQ DX EA2OY/P IN83",
        "EA2OY PJ4/K1ABC RR73"
    };
    const char* msgs_out[] = {
        "CQ EA2OY IN83",
        "K1ABC EA2OY -07",
        "K1ABC EA2OY R+03",
        "K1ABC EA2OY RR73",
        "CQ DX EA2OY/P IN83",
        "EA2OY <PJ4/K1ABC> RR73"
    };
    for (int i = 0; i < 6; ++i)
    {
        uint8_t payload[10];
        char out[FTX_MSG_LEN];
        CHECK(Ftx_PackMessage(msgs_in[i], payload));
        CHECK(Ftx_UnpackMessage(payload, out));
        if (strcmp(out, msgs_out[i]) != 0)
            printf("  mismatch[%d]: got '%s', expected '%s'\n", i, out, msgs_out[i]);
        CHECK(strcmp(out, msgs_out[i]) == 0);
    }

    /* Hash table test: pack nonstandard callsign (22-bit hash) and unpack via Ftx_HashAdd */
    Ftx_HashAdd("3Y0J/B");
    char hcall[12] = { 0 };
    /* Verify Ftx_HashLookup works by packing a message that triggers lookup or checking non-empty */
    uint8_t pl[10];
    char unpacked[FTX_MSG_LEN];
    CHECK(Ftx_PackMessage("3Y0J/B EA2OY -11", pl));
    CHECK(Ftx_UnpackMessage(pl, unpacked));
    printf("Hashed callsign unpack: '%s'\n", unpacked);
    CHECK(strcmp(unpacked, "<3Y0J/B> EA2OY -11") == 0);
    /* Extract 22-bit hash from standard message payload (bits 0..27 minus NTOKENS) */
    uint32_t n29a = ((uint32_t)pl[0] << 21) | ((uint32_t)pl[1] << 13) | ((uint32_t)pl[2] << 5) | ((uint32_t)pl[3] >> 3);
    uint32_t n28a = n29a >> 1;
    CHECK(n28a >= 2063592u);
    CHECK(Ftx_HashLookup(n28a - 2063592u, hcall));
    CHECK(strcmp(hcall, "3Y0J/B") == 0);

    Ftx_Stop();
    free(mem);
}

static void test_two_region_split(void)
{
    uint32_t wf_bytes = 0;
    uint32_t total = Ftx_MemNeeded(FTX_FT8, &wf_bytes);
    /* Put waterfall in mem1 (exact size + alignment margin), rest in mem2 */
    uint32_t b1 = wf_bytes + 64u;
    uint32_t b2 = (total - wf_bytes) + 256u;
    void* m1 = malloc(b1);
    void* m2 = malloc(b2);
    CHECK(Ftx_StartEx(FTX_FT8, m1, b1, m2, b2));
    ftx_stats_t st;
    Ftx_GetStats(&st);
    CHECK(st.state == FTX_ST_IDLE);
    CHECK(st.waterfall_bytes == wf_bytes);
    Ftx_Stop();
    free(m1);
    free(m2);
}

static void test_tx_rx_roundtrip(ftx_proto_t proto, const char* msg, uint16_t audio_hz, uint32_t budget_us)
{
    uint32_t needed = Ftx_MemNeeded(proto, NULL);
    void* mem = malloc(needed);
    CHECK(mem != NULL);
    Ftx_SetRxScale(32767.0f);
    Ftx_SetTimeSource(host_now_us);
    CHECK(Ftx_StartEx(proto, mem, needed, NULL, 0));

    /* Check frequency clamping */
    CHECK(Ftx_QueueTx(msg, 50, 0));
    CHECK(Ftx_TxFreq() == 200);
    Ftx_TxCancel();
    CHECK(!Ftx_TxDue());

    CHECK(Ftx_QueueTx(msg, 3000, 1));
    CHECK(Ftx_TxFreq() == 2500);
    Ftx_TxCancel();

    /* Queue on parity=1 (odd slot) */
    uint32_t slot_s = (proto == FTX_FT4) ? 7 : 15;
    CHECK(Ftx_QueueTx(msg, audio_hz, 1));
    CHECK(!Ftx_TxDue());

    /* Parity 0 slot must NOT trigger TX */
    Ftx_SlotStart(0);
    CHECK(!Ftx_TxDue());
    /* Parity 1 slot MUST trigger TX */
    Ftx_SlotStart(slot_s);
    CHECK(Ftx_TxDue());

    CHECK(Ftx_TxStart(0));
    CHECK(Ftx_TxActive());

    int slot_samples_48k = (proto == FTX_FT4) ? (48000 * 15 / 2) : (48000 * 15);
    int16_t* tx48 = (int16_t*)malloc(sizeof(int16_t) * (size_t)slot_samples_48k);
    int nonzero = 0;
    for (int i = 0; i < slot_samples_48k; ++i)
    {
        tx48[i] = Ftx_IsrTxSample48k();
        if (tx48[i] != 0)
            ++nonzero;
    }
    CHECK(!Ftx_TxActive());
    CHECK(nonzero > 100000);
    /* Verify initial 500 ms silence (24000 samples at 48 kHz) */
    int early_nz = 0;
    for (int i = 0; i < 23999; ++i)
        if (tx48[i] != 0) ++early_nz;
    CHECK(early_nz == 0);

    /* Decimate 48k -> 12k */
    int n12 = slot_samples_48k / 4;
    float* rx12 = (float*)malloc(sizeof(float) * (size_t)n12);
    decimate_48k_to_12k(tx48, slot_samples_48k, rx12);

    /* Feed into RX in 8-sample ISR chunks, stepping with small budget_us */
    Ftx_SlotStart(slot_s * 3u);
    int step_calls = 0;
    bool done = false;
    for (int pos = 0; pos < n12; pos += 8)
    {
        int chunk = (n12 - pos < 8) ? (n12 - pos) : 8;
        Ftx_IsrRx12k(rx12 + pos, chunk);
        if ((pos & 127) == 0 && !done)
        {
            if (Ftx_Step(budget_us))
                done = true;
            ++step_calls;
        }
    }
    while (!done && step_calls < 200000)
    {
        if (Ftx_Step(budget_us))
            done = true;
        ++step_calls;
    }
    CHECK(done);

    ftx_decode_t dec[10];
    int ndec = Ftx_Decodes(dec, 10);
    ftx_stats_t st;
    Ftx_GetStats(&st);
    printf("Roundtrip proto=%s msg='%s' hz=%u budget=%u us -> ndec=%d steps=%u max_step=%u us\n",
           proto == FTX_FT4 ? "FT4" : "FT8", msg, audio_hz, budget_us, ndec, st.steps, st.step_max_us);
    CHECK(ndec >= 1);
    bool matched = false;
    for (int i = 0; i < ndec; ++i)
    {
        printf("  decoded[%d]: freq=%u dt=%d snr=%d '%s'\n",
               i, dec[i].freq_hz, dec[i].dt_10ms, dec[i].snr, dec[i].text);
        if (strcmp(dec[i].text, msg) == 0)
        {
            matched = true;
            CHECK(abs((int)dec[i].freq_hz - (int)audio_hz) <= 10);
            CHECK(abs((int)dec[i].dt_10ms - 0) <= 20);
        }
    }
    CHECK(matched);

    /* Also test TxAbort 5 ms smooth ramp down */
    CHECK(Ftx_QueueTx(msg, audio_hz, 0));
    CHECK(Ftx_TxStart(500)); /* skip initial 500 ms delay */
    for (int i = 0; i < 5000; ++i) (void)Ftx_IsrTxSample48k();
    CHECK(Ftx_TxActive());
    Ftx_TxAbort();
    int ramp_samples = 0;
    int16_t prev = Ftx_IsrTxSample48k();
    int max_jump = 0;
    while (Ftx_TxActive() && ramp_samples < 1000)
    {
        int16_t cur = Ftx_IsrTxSample48k();
        int jump = abs((int)cur - (int)prev);
        if (jump > max_jump) max_jump = jump;
        prev = cur;
        ++ramp_samples;
    }
    CHECK(!Ftx_TxActive());
    CHECK(ramp_samples >= 230 && ramp_samples <= 250);
    CHECK(abs((int)prev) <= 16);
    printf("  TxAbort ramp_samples=%d end_val=%d max_step_jump=%d\n", ramp_samples, (int)prev, max_jump);

    free(tx48);
    free(rx12);
    Ftx_Stop();
    free(mem);
}

static void test_late_start_and_budget_zero(void)
{
    uint32_t needed = Ftx_MemNeeded(FTX_FT8, NULL);
    void* mem = malloc(needed);
    Ftx_SetTimeSource(host_now_us);
    Ftx_Start(FTX_FT8, mem, needed);

    /* Generate FT8 audio at 1400 Hz */
    CHECK(Ftx_QueueTx("CQ EA2OY IN83", 1400, 0));
    CHECK(Ftx_TxStart(0));
    int n48 = 48000 * 15;
    int16_t* tx48 = (int16_t*)malloc(sizeof(int16_t) * (size_t)n48);
    for (int i = 0; i < n48; ++i) tx48[i] = Ftx_IsrTxSample48k();
    int n12 = n48 / 4;
    float* rx12 = (float*)malloc(sizeof(float) * (size_t)n12);
    decimate_48k_to_12k(tx48, n48, rx12);

    /* Start slot, feed 1 second (12000 samples) BEFORE calling Ftx_Step(0) */
    /* Wait: ring buffer is 4096 samples, so simulate late Ftx_SlotStart? No, simulate late capture:
     * SlotStart at sample 0, feed 1920 samples (1 block) before first Ftx_Step? No, to test
     * late start (first_block > 0), slot_mark is at 0, isr_total advances while previous decode
     * was running; simulate by feeding 3000 samples (within 4096 ring) with SlotStart at 0,
     * wait - in begin_capture, elapsed = isr_total - slot_mark = 3000 -> first_block = 2! */
    Ftx_SlotStart(0);
    bool done = false;
    Ftx_IsrRx12k(rx12, 3000);
    for (int pos = 3000; pos < n12; pos += 8)
    {
        int chunk = (n12 - pos < 8) ? (n12 - pos) : 8;
        Ftx_IsrRx12k(rx12 + pos, chunk);
        if ((pos & 127) == 0)
            done |= Ftx_Step(500);
    }
    int guard = 0;
    while (!done && guard++ < 50000)
        done = Ftx_Step(0); /* budget_us == 0: 1 unit per call */
    CHECK(done);

    ftx_stats_t st;
    Ftx_GetStats(&st);
    ftx_decode_t dec[4];
    int ndec = Ftx_Decodes(dec, 4);
    printf("Late-start + budget=0 test: first_block=%u steps=%u ndec=%d\n", st.first_block, st.steps, ndec);
    CHECK(st.first_block == 2);
    CHECK(ndec == 1 && strcmp(dec[0].text, "CQ EA2OY IN83") == 0);

    free(tx48);
    free(rx12);
    Ftx_Stop();
    free(mem);
}

static void test_ft4_multi_signal_noise(void)
{
    static const char* const msgs[3] = {
        "CQ EA2OY IN83",
        "K1ABC W9XYZ -05",
        "DL1ABC EA2OY RR73"
    };
    static const uint16_t freqs[3] = { 700, 1300, 2000 };
    static const int shifts_12k[3] = { 0, 2400, 4800 }; /* 0s, +0.2s, +0.4s offset */

    uint32_t needed = Ftx_MemNeeded(FTX_FT4, NULL);
    void* mem = malloc(needed);
    Ftx_SetRxScale(32767.0f);
    Ftx_SetTimeSource(host_now_us);
    CHECK(Ftx_StartEx(FTX_FT4, mem, needed, NULL, 0));

    int n48 = 48000 * 15 / 2;
    int n12 = n48 / 4;
    int16_t* tx48 = (int16_t*)malloc(sizeof(int16_t) * (size_t)n48);
    float* tmp12 = (float*)malloc(sizeof(float) * (size_t)n12);
    float* mix12 = (float*)calloc((size_t)n12, sizeof(float));

    for (int m = 0; m < 3; ++m)
    {
        CHECK(Ftx_QueueTx(msgs[m], freqs[m], 0));
        CHECK(Ftx_TxStart(0));
        for (int i = 0; i < n48; ++i) tx48[i] = Ftx_IsrTxSample48k();
        decimate_48k_to_12k(tx48, n48, tmp12);
        int sh = shifts_12k[m];
        for (int i = 0; i + sh < n12; ++i)
            mix12[i + sh] += 0.25f * tmp12[i];
    }

    /* Add mild deterministic noise */
    srand(42);
    for (int i = 0; i < n12; ++i)
    {
        float r = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;
        mix12[i] += 0.04f * r;
    }

    Ftx_SlotStart(0);
    bool done = false;
    for (int pos = 0; pos < n12; pos += 8)
    {
        int chunk = (n12 - pos < 8) ? (n12 - pos) : 8;
        Ftx_IsrRx12k(mix12 + pos, chunk);
        if ((pos & 127) == 0 && !done)
            done = Ftx_Step(1000);
    }
    int guard = 0;
    while (!done && guard++ < 50000)
        done = Ftx_Step(1000);
    CHECK(done);

    ftx_decode_t dec[10];
    int ndec = Ftx_Decodes(dec, 10);
    printf("FT4 multi-signal noisy test: ndec=%d\n", ndec);
    CHECK(ndec == 3);
    for (int m = 0; m < 3; ++m)
    {
        bool found = false;
        for (int i = 0; i < ndec; ++i)
        {
            if (strcmp(dec[i].text, msgs[m]) == 0)
                found = true;
        }
        CHECK(found);
    }

    free(tx48);
    free(tmp12);
    free(mix12);
    Ftx_Stop();
    free(mem);
}

int main(void)
{
    QueryPerformanceFrequency(&g_qpc_freq);
    test_messages_and_hash();
    test_two_region_split();
    test_tx_rx_roundtrip(FTX_FT8, "CQ EA2OY IN83", 1250, 1000);
    test_tx_rx_roundtrip(FTX_FT8, "K1ABC EA2OY R-09", 2100, 500);
    test_tx_rx_roundtrip(FTX_FT4, "CQ EA2OY IN83", 1500, 1000);
    test_tx_rx_roundtrip(FTX_FT4, "DL1ABC EA2OY RR73", 850, 500);
    test_late_start_and_budget_zero();
    test_ft4_multi_signal_noise();

    printf("\n%s (%d failures)\n", g_fails ? "FTX TEST FAILED" : "FTX TEST PASSED", g_fails);
    return g_fails ? 1 : 0;
}
