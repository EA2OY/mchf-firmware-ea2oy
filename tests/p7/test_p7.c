/* P7 host tests: QSO ring log, ADIF, CAT iterator, USB jobs (stdio fake FS). Build with -DQSOLOG_HOST_TEST. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "qso_log.h"
#include "log_storage.h"
#include "log_util.h"
#include "adif.h"
#include "log_cat.h"
#include "log_fs.h"
#include "log_usb.h"
#include "golden.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

static bool tx_flag;
static bool is_tx(void) { return tx_flag; }

static void mkrec(QsoRec* r, uint32_t id)
{
    memset(r, 0, sizeof *r);
    r->utc_s = id;
    r->freq_hz = 14074000u + id;
    snprintf(r->call, 12, "K%u", (unsigned)id % 100000u);
    r->rst_sent = (int8_t)(id % 40) - 20;
    r->rst_rcvd = (int8_t)(id % 30);
    r->mode = (uint8_t)(id % 3);
    r->band = 6;
    r->time_src = 3;
    r->flags = (uint8_t)(id & 0x3E);
}

/* reference model: ids of the records the ring must show, oldest first */
static uint32_t model[8000];
static int mlen;

static bool same(const QsoRec* a, const QsoRec* b)
{
    QsoRec x = *a, y = *b;
    x.crc = y.crc = 0; x.flags &= 0x7F; y.flags &= 0x7F;
    return memcmp(&x, &y, sizeof x) == 0;
}

static void verify_model(const char* what, uint32_t cap)
{
    QsoRec r, e;
    uint32_t reads0 = LogStor_HostTotalReads();
    CHECK(Log_Init());
    uint32_t reads = LogStor_HostTotalReads() - reads0;
    if (reads > 20) { printf("  %s: Log_Init used %u reads\n", what, (unsigned)reads); }
    CHECK(reads <= 20);
    CHECK(Log_Capacity() == cap);
    if (Log_Count() != mlen) { printf("  %s: count %u != model %d\n", what, Log_Count(), mlen); }
    CHECK(Log_Count() == mlen);
    for (int i = 0; i < mlen && i < (int)Log_Count(); i++)
    {
        if (i > 3 && i < mlen - 4 && (i % 97) != 0) { continue; }   /* spot check the middle, all the ends */
        mkrec(&e, model[i]);
        if (!Log_Get((uint16_t)i, &r) || !same(&r, &e)) { printf("  %s: record %d mismatch\n", what, i); CHECK(0); return; }
    }
}

static void model_push(uint32_t id, uint32_t cap)
{
    if (mlen == (int)cap) { memmove(model, model + 1, sizeof(uint32_t) * (size_t)(mlen - 1)); mlen--; }
    model[mlen++] = id;
}

static void ring_test(uint32_t chip, uint16_t page, uint32_t expect_cap, int appends)
{
    QsoRec r;
    printf("ring test chip=%uK page=%u appends=%d\n", (unsigned)(chip / 1024), page, appends);
    LogStor_HostReset(chip, page);
    mlen = 0;
    qsolog_is_tx = is_tx; tx_flag = false;
    CHECK(Log_Init());
    CHECK(Log_Capacity() == expect_cap);
    CHECK(Log_Count() == 0);
    uint32_t id = 1;
    for (int n = 0; n < appends; n++, id++)
    {
        mkrec(&r, id);
        CHECK(Log_Append(&r));
        model_push(id, expect_cap);
        int boundary = (n % 37 == 0) || ((uint32_t)n + 3 >= expect_cap && (uint32_t)n <= expect_cap + 3) ||
                       ((uint32_t)n + 3 >= 2 * expect_cap && (uint32_t)n <= 2 * expect_cap + 3);
        if (boundary) { verify_model("reinit", expect_cap); }
    }
    verify_model("final", expect_cap);
    QsoRec o;
    CHECK(Log_Get(0, &o) && o.utc_s == model[0]);
    CHECK(!Log_Get((uint16_t)Log_Count(), &o));
}

static void wear_test(void)
{
    QsoRec r;
    printf("wear test\n");
    LogStor_HostReset(128u * 1024u, 128);
    CHECK(Log_Init());
    uint32_t cap = Log_Capacity();
    for (uint32_t i = 0; i < 4000; i++) { mkrec(&r, i); CHECK(Log_Append(&r)); }
    uint32_t mx = LogStor_HostMaxPageWrites();
    printf("  total writes %u, max writes/page %u (laps=%.2f)\n", (unsigned)LogStor_HostTotalWrites(), (unsigned)mx, 4000.0 / cap);
    CHECK(LogStor_HostTotalWrites() == 4000);                 /* exactly one page write per append */
    CHECK(mx <= 8);                                           /* 4 slots/page x ceil(4000/3832)=2 laps */
    CHECK(LogStor_HostPageWrites(0x2000 / 128) == 0 && LogStor_HostPageWrites(0x2080 / 128) == 0);
}

static void tear_test(uint32_t chip, uint16_t page, int iters)
{
    QsoRec r;
    printf("power-loss test chip=%uK iters=%d\n", (unsigned)(chip / 1024), iters);
    LogStor_HostReset(chip, page);
    mlen = 0;
    CHECK(Log_Init());
    uint32_t cap = Log_Capacity();
    uint32_t id = 1;
    /* start near a lap boundary half of the time */
    for (int it = 0; it < iters; it++)
    {
        int burst = (int)(rnd() % 7) + ((it % 40 == 0) ? (int)(cap - 5) : 0);
        for (int k = 0; k < burst; k++, id++) { mkrec(&r, id); CHECK(Log_Append(&r)); model_push(id, cap); }
        mkrec(&r, id);
        LogStor_HostArmTear((int32_t)(rnd() % 32), (uint8_t)(1 + rnd() % 255));
        CHECK(!Log_Append(&r));
        CHECK(LogStor_HostDead());
        CHECK(Log_LastError() == LOGERR_IO);
        /* the torn write destroyed slot head: when full the oldest record is gone */
        if (mlen == (int)cap) { memmove(model, model + 1, sizeof(uint32_t) * (size_t)(mlen - 1)); mlen--; }
        LogStor_HostPowerOn();
        verify_model("after tear", cap);
        id++;
        if (it % 3 == 0)
        {   /* torn append must not be visible; the next append reuses the slot */
            mkrec(&r, id); CHECK(Log_Append(&r)); model_push(id, cap); id++;
            verify_model("after retry", cap);
        }
    }
}


static void tear_boundary_test(void)
{
    QsoRec r;
    printf("power-loss boundary test\n");
    const uint32_t cap = 3832;
    static const int fills[] = { 0, 1, 2, 3831, 3832, 3833, 3834, 7663, 7664, 7665 };
    for (unsigned k = 0; k < sizeof fills / sizeof fills[0]; k++)
    {
        for (int pos = 0; pos < 32; pos += 7)
        {
            LogStor_HostReset(128u * 1024u, 128);
            mlen = 0;
            CHECK(Log_Init());
            uint32_t id = 1;
            for (int n = 0; n < fills[k]; n++, id++) { mkrec(&r, id); CHECK(Log_Append(&r)); model_push(id, cap); }
            mkrec(&r, id);
            LogStor_HostArmTear(pos, 0x81);
            CHECK(!Log_Append(&r));
            if (mlen == (int)cap) { memmove(model, model + 1, sizeof(uint32_t) * (size_t)(mlen - 1)); mlen--; }
            LogStor_HostPowerOn();
            verify_model("boundary tear", cap);
            id++;
            mkrec(&r, id); CHECK(Log_Append(&r)); model_push(id, cap);
            verify_model("boundary retry", cap);
        }
    }
}

static void clear_test(void)
{
    QsoRec r;
    printf("clear test\n");
    LogStor_HostReset(128u * 1024u, 128);
    CHECK(Log_Init());
    for (uint32_t i = 1; i <= 100; i++) { mkrec(&r, i); Log_Append(&r); }
    CHECK(!Log_Clear(0));
    CHECK(Log_LastError() == LOGERR_TOKEN);
    CHECK(Log_Count() == 100);
    uint32_t w0 = LogStor_HostTotalWrites();
    CHECK(Log_Clear(LOG_CLEAR_TOKEN));
    CHECK(LogStor_HostTotalWrites() - w0 == 2);
    CHECK(Log_Count() == 0);
    CHECK(Log_Init() && Log_Count() == 0);
    mkrec(&r, 777); CHECK(Log_Append(&r));
    CHECK(Log_Init() && Log_Count() == 1);
    QsoRec o; CHECK(Log_Get(0, &o) && o.utc_s == 777);
    /* torn clear: header A torn -> log unchanged; header B torn -> cleared */
    LogStor_HostArmTear(5, 0x55);
    CHECK(!Log_Clear(LOG_CLEAR_TOKEN));
    LogStor_HostPowerOn();
    CHECK(Log_Init() && Log_Count() == 1);
    /* count writes of the second header: tear on the 2nd write */
    uint32_t base = LogStor_HostTotalWrites();
    (void)base;
    CHECK(Log_Clear(LOG_CLEAR_TOKEN));
    CHECK(Log_Init() && Log_Count() == 0);
}

static void tx_test(void)
{
    QsoRec r, o;
    printf("tx gating test\n");
    LogStor_HostReset(128u * 1024u, 128);
    CHECK(Log_Init());
    mkrec(&r, 1); CHECK(Log_Append(&r));
    tx_flag = true;
    uint32_t w = LogStor_HostTotalWrites(), rd = LogStor_HostTotalReads();
    CHECK(Log_AppendEx(&r) == LOGERR_TX);
    CHECK(!Log_Append(&r));
    CHECK(!Log_Get(0, &o) && Log_LastError() == LOGERR_TX);
    CHECK(!Log_Clear(LOG_CLEAR_TOKEN));
    CHECK(LogStor_HostTotalWrites() == w && LogStor_HostTotalReads() == rd);
    tx_flag = false;
    CHECK(Log_Get(0, &o));
    /* unsupported / tiny chips disable the log gracefully */
    LogStor_HostReset(8192, 32);
    CHECK(!Log_Init() && Log_Capacity() == 0 && Log_Count() == 0);
    CHECK(Log_AppendEx(&r) == LOGERR_NO_STORAGE);
}

static void util_test(void)
{
    char c[12], g[4];
    printf("util test\n");
    CHECK(Log_BandFromHz(14074000) == QB_20M && Log_BandFromHz(1840000) == QB_160M && Log_BandFromHz(3573000) == QB_80M);
    CHECK(Log_BandFromHz(5357000) == QB_60M && Log_BandFromHz(7074000) == QB_40M && Log_BandFromHz(10136000) == QB_30M);
    CHECK(Log_BandFromHz(18100000) == QB_17M && Log_BandFromHz(21074000) == QB_15M && Log_BandFromHz(24915000) == QB_12M);
    CHECK(Log_BandFromHz(28074000) == QB_10M && Log_BandFromHz(50313000) == QB_6M);
    CHECK(Log_BandFromHz(145000000) == QB_OTHER && Log_BandFromHz(0) == QB_OTHER && Log_BandName(QB_OTHER) == 0);
    CHECK(strcmp(Log_BandName(QB_20M), "20m") == 0 && strcmp(Log_ModeName(QM_FT4), "FT4") == 0);
    CHECK(Log_CallNormalize("  ea2oy ", c) && memcmp(c, "EA2OY\0\0\0\0\0\0\0", 12) == 0);
    CHECK(Log_CallNormalize("k1abc/p", c) && memcmp(c, "K1ABC/P", 7) == 0);
    CHECK(Log_CallNormalize("PA/EA2OY/P", c));
    CHECK(Log_CallNormalize("EA2OY/QRP/ABC", c) == false);       /* 13 chars */
    CHECK(!Log_CallNormalize("", c) && !Log_CallNormalize("AB", c) && !Log_CallNormalize("EAOY", c) && !Log_CallNormalize("123", c));
    CHECK(!Log_CallNormalize("EA2 OY", c) && !Log_CallNormalize("/EA2OY", c) && !Log_CallNormalize("EA2OY/", c) && !Log_CallNormalize("EA//2OY", c));
    CHECK(!Log_CallNormalize("EA2OY!", c) && !Log_CallNormalize(0, c));
    CHECK(Log_GridNormalize("in82", g) && memcmp(g, "IN82", 4) == 0);
    CHECK(Log_GridNormalize("IN82so", g) && memcmp(g, "IN82", 4) == 0);
    CHECK(!Log_GridNormalize("IN8", g) && !Log_GridNormalize("SS00", g) && !Log_GridNormalize("IN82zz", g) && !Log_GridNormalize("IN8A", g) && !Log_GridNormalize("IN82s", g));
    CHECK(Log_Crc16(0xFFFF, "123456789", 9) == 0x29B1);
    CHECK((Crc32_Update(0xFFFFFFFFu, "123456789", 9) ^ 0xFFFFFFFFu) == 0xCBF43926u);
}

static void gold_rec(QsoRec* r, int i)
{
    memset(r, 0, sizeof *r);
    r->utc_s = GOLD[i].utc; r->freq_hz = GOLD[i].freq;
    memcpy(r->call, GOLD[i].call, strlen(GOLD[i].call));
    memcpy(r->grid, GOLD[i].grid, strlen(GOLD[i].grid));
    r->rst_sent = (int8_t)GOLD[i].rs; r->rst_rcvd = (int8_t)GOLD[i].rr;
    r->mode = (uint8_t)GOLD[i].mode; r->band = (uint8_t)GOLD[i].band; r->time_src = (uint8_t)GOLD[i].src;
}

static char sink[4096];
static int sink_n;
static int sink_write(void* ctx, const char* b, int n) { (void)ctx; memcpy(sink + sink_n, b, (size_t)n); sink_n += n; sink[sink_n] = 0; return n; }

static void adif_test(void)
{
    QsoRec r;
    char b[ADIF_MAX_RECORD];
    printf("adif golden test\n");
    int n = Adif_FormatHeader(b, sizeof b);
    CHECK(n == (int)strlen(GOLD_HEAD) && strcmp(b, GOLD_HEAD) == 0);
    for (int i = 0; i < 3; i++)
    {
        gold_rec(&r, i);
        n = Adif_FormatRecord(&r, b, sizeof b);
        if (strcmp(b, GOLD[i].adif) != 0) { printf("  got : %s  want: %s", b, GOLD[i].adif); }
        CHECK(n == (int)strlen(GOLD[i].adif) && strcmp(b, GOLD[i].adif) == 0);
        CHECK(Adif_FormatRecord(&r, b, n) == -1);              /* too small */
    }
    sink_n = 0;
    CHECK(Adif_WriteHeader(sink_write, 0) > 0);
    for (int i = 0; i < 3; i++) { gold_rec(&r, i); CHECK(Adif_WriteRecord(&r, sink_write, 0) > 0); }
    CHECK(strstr(sink, "UTC unverified (src=EEPROM_EST)") != 0 && strstr(sink, "src=FT8") == 0);
    CHECK(Ea2oy_GetFatTime(GOLD_FATTIME_UTC) == GOLD_FATTIME);
    /* worst-case record fits */
    memset(&r, 'A', sizeof r); r.mode = QM_FREEDV; r.band = QB_20M; r.freq_hz = 4294967295u; r.time_src = 1; r.flags = 0;
    r.rst_sent = 127; r.rst_rcvd = -127;
    n = Adif_FormatRecord(&r, b, sizeof b);
    CHECK(n > 0 && n < ADIF_MAX_RECORD);
    printf("  longest record %d bytes (limit %d)\n", n, ADIF_MAX_RECORD);
    /* CW report gets the tone digit, NO_RST drops fields */
    gold_rec(&r, 0); r.mode = QM_CW; r.rst_sent = 59; r.rst_rcvd = 57;
    Adif_FormatRecord(&r, b, sizeof b);
    CHECK(strstr(b, "<RST_SENT:3>599") && strstr(b, "<MODE:2>CW"));
    r.flags = QSOF_NO_RST; Adif_FormatRecord(&r, b, sizeof b);
    CHECK(!strstr(b, "RST_"));
}

static void cat_test(void)
{
    QsoRec r;
    char want[8192], out[8192], chunk[300];
    printf("cat iterator test\n");
    LogStor_HostReset(128u * 1024u, 128);
    CHECK(Log_Init());
    for (int i = 0; i < 3; i++) { gold_rec(&r, i); CHECK(Log_Append(&r)); }
    strcpy(want, GOLD_HEAD);
    for (int i = 0; i < 3; i++) { strcat(want, GOLD[i].adif); }
    static const int sizes[] = { 1, 7, 64, 255 };
    for (int s = 0; s < 4; s++)
    {
        LogCatIter* it = (LogCatIter*)malloc(sizeof *it);
        int total = 0, n, paused = 0;
        LogCat_Start(it);
        for (;;)
        {
            if (s == 2 && total > 200 && paused == 0) { tx_flag = true; }
            n = LogCat_Next(it, chunk, sizes[s]);
            if (n == LOGCAT_PAUSED) { paused++; CHECK(Log_Busy()); tx_flag = false; continue; }
            if (n <= 0) { break; }
            CHECK(n <= sizes[s]);
            memcpy(out + total, chunk, (size_t)n); total += n;
        }
        out[total] = 0;
        CHECK(n == LOGCAT_DONE);
        CHECK(strcmp(out, want) == 0);
        if (s == 2) { CHECK(paused == 1); }
        free(it);
    }
}

/* ---------------------------------------------------------------- USB jobs */
static long fsize(const char* p)
{
    FILE* f = fopen(p, "rb"); long n;
    if (!f) { return -1; }
    fseek(f, 0, SEEK_END); n = ftell(f); fclose(f); return n;
}
static int run_job(int maxsteps)
{
    int n = 0;
    while (UsbJob_Status() == UJ_RUNNING && n < maxsteps) { UsbJob_Step(); n++; }
    return n;
}

static void usb_test(void)
{
    QsoRec r;
    static char buf[16384], want[16384];
    printf("usb job test\n");
    remove("out/LOG.ADI"); remove("out/LOG0001.ADI"); remove("out/CFGBAK.BIN"); remove("out/CFGBAK.TMP");
    LogFs_HostSetDir("out/");
    LogFs_HostSetPresent(false);
    UsbDrive_Poll();
    CHECK(!UsbDrive_IsReady());
    CHECK(!LogExport_Start() && UsbJob_Error() == UJE_NO_STICK);
    LogFs_HostSetPresent(true);
    UsbDrive_Poll();
    CHECK(UsbDrive_IsReady());

    LogStor_HostReset(128u * 1024u, 128);
    CHECK(Log_Init());
    strcpy(want, GOLD_HEAD);
    for (int i = 0; i < 3; i++) { gold_rec(&r, i); CHECK(Log_Append(&r)); strcat(want, GOLD[i].adif); }
    /* export: 2nd run takes LOG0001.ADI, TX pauses, removal aborts */
    CHECK(LogExport_Start());
    CHECK(!LogExport_Start());                                /* busy */
    run_job(100);
    CHECK(LogExport_Status() == UJ_DONE && strcmp(UsbJob_FileName(), "LOG.ADI") == 0 && UsbJob_Percent() == 100);
    FILE* f = fopen("out/LOG.ADI", "rb"); size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0; buf[n] = 0; if (f) { fclose(f); }
    CHECK(strcmp(buf, want) == 0);
    UsbJob_Reset();
    CHECK(Log_ExportAdif() && fsize("out/LOG0001.ADI") == (long)strlen(want));
    CHECK(UsbJob_Status() == UJ_IDLE);
    for (int i = 0; i < 300; i++) { mkrec(&r, (uint32_t)i); r.utc_s = 100000u + (uint32_t)i; Log_Append(&r); }
    CHECK(LogExport_Start());
    tx_flag = true;
    uint32_t rd = LogStor_HostTotalReads();
    int st = run_job(50);
    CHECK(st == 50 && UsbJob_Status() == UJ_RUNNING && LogStor_HostTotalReads() == rd);   /* paused, no EEPROM I/O */
    tx_flag = false;
    int steps = run_job(10000);
    CHECK(UsbJob_Status() == UJ_DONE);
    printf("  export of %u records took %d steps\n", Log_Count(), steps);
    UsbJob_Reset();
    CHECK(LogExport_Start()); run_job(3);
    LogFs_HostSetPresent(false); UsbDrive_Poll();
    CHECK(UsbJob_Status() == UJ_ERROR && UsbJob_Error() == UJE_NO_STICK);
    UsbJob_Reset();
    LogFs_HostSetPresent(true); UsbDrive_Poll();
    CHECK(UsbDrive_IsReady());

    /* config backup round trip */
    uint8_t* raw = LogStor_HostRaw();
    for (uint32_t i = 0; i < CFG_IMG_LEN; i++) { raw[i] = (uint8_t)rnd(); }
    static uint8_t orig[CFG_IMG_LEN];
    memcpy(orig, raw, CFG_IMG_LEN);
    CHECK(ConfigBackup_Start());
    steps = run_job(10000);
    printf("  backup took %d steps\n", steps);
    CHECK(steps > 100 && UsbJob_Status() == UJ_DONE);
    UsbJob_Reset();
    CHECK(fsize("out/CFGBAK.BIN") == (long)(CFG_IMG_HDR_LEN + CFG_IMG_LEN) && fsize("out/CFGBAK.TMP") < 0);
    f = fopen("out/CFGBAK.BIN", "rb");
    static uint8_t img[CFG_IMG_HDR_LEN + CFG_IMG_LEN];
    n = fread(img, 1, sizeof img, f); fclose(f);
    CHECK(n == sizeof img && memcmp(img, "EA2OYCFG", 8) == 0 && memcmp(img + CFG_IMG_HDR_LEN, orig, CFG_IMG_LEN) == 0);
    uint32_t c; CHECK(CfgImage_ParseHeader(img, &c) && c == (Crc32_Update(0xFFFFFFFFu, orig, CFG_IMG_LEN) ^ 0xFFFFFFFFu));

    /* restore after damaging the EEPROM */
    for (uint32_t i = 0; i < CFG_IMG_LEN; i += 61) { raw[i] ^= 0xA5; }
    uint32_t w0 = LogStor_HostTotalWrites();
    CHECK(ConfigRestore_Start());
    steps = run_job(10000);
    CHECK(UsbJob_Status() == UJ_DONE && ConfigRestore_RebootRequired());
    CHECK(memcmp(raw, orig, CFG_IMG_LEN) == 0);
    CHECK(LogStor_HostTotalWrites() - w0 <= CFG_IMG_LEN / 128);
    UsbJob_Reset();
    w0 = LogStor_HostTotalWrites();
    CHECK(ConfigRestore_Start()); run_job(10000);                         /* identical -> no writes */
    CHECK(UsbJob_Status() == UJ_DONE && LogStor_HostTotalWrites() == w0);
    UsbJob_Reset();

    /* corruption detection: nothing may be written */
    static const struct { long pos; uint8_t x; const char* what; } bad[] = {
        { 3, 0x01, "magic" }, { 8, 0x01, "version" }, { 12, 0x01, "length" }, { 16, 0x01, "stored crc" },
        { CFG_IMG_HDR_LEN, 0x80, "first payload byte" }, { CFG_IMG_HDR_LEN + 4000, 0x01, "mid payload" },
        { CFG_IMG_HDR_LEN + CFG_IMG_LEN - 1, 0x10, "last payload byte" } };
    for (unsigned k = 0; k < sizeof bad / sizeof bad[0] + 2; k++)
    {
        static uint8_t cp[sizeof img];
        size_t len = sizeof img;
        memcpy(cp, img, sizeof img);
        const char* what;
        if (k < sizeof bad / sizeof bad[0]) { cp[bad[k].pos] ^= bad[k].x; what = bad[k].what; }
        else if (k == sizeof bad / sizeof bad[0]) { len -= 5; what = "truncated"; }
        else { what = "trailing garbage"; }
        f = fopen("out/CFGBAK.BIN", "wb"); fwrite(cp, 1, len, f); if (k == sizeof bad / sizeof bad[0] + 1) { fputc(0, f); } fclose(f);
        raw[100] ^= 0xFF;                                                 /* make restore want to write */
        uint32_t w1 = LogStor_HostTotalWrites();
        CHECK(ConfigRestore_Start());
        run_job(10000);
        if (UsbJob_Status() != UJ_ERROR) { printf("  corruption not detected: %s\n", what); }
        CHECK(UsbJob_Status() == UJ_ERROR && UsbJob_Error() == UJE_BAD_IMAGE);
        CHECK(LogStor_HostTotalWrites() == w1);
        UsbJob_Reset();
        raw[100] ^= 0xFF;
    }
    remove("out/CFGBAK.BIN");
    CHECK(ConfigRestore_Start()); run_job(5);
    CHECK(UsbJob_Status() == UJ_ERROR && UsbJob_Error() == UJE_FILE);
    UsbJob_Reset();
    /* backup write failure keeps an old backup intact */
    f = fopen("out/CFGBAK.BIN", "wb"); fputs("OLD", f); fclose(f);
    LogFs_HostFailWritesAfter(2000);
    CHECK(!Config_BackupToUsb());
    LogFs_HostFailWritesAfter(-1);
    CHECK(fsize("out/CFGBAK.BIN") == 3 && fsize("out/CFGBAK.TMP") < 0);
    CHECK(Config_BackupToUsb() && fsize("out/CFGBAK.BIN") == (long)(CFG_IMG_HDR_LEN + CFG_IMG_LEN));
    CHECK(Config_RestoreFromUsb());
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    util_test();
    ring_test(128u * 1024u, 128, 3832, 4000);
    ring_test(64u * 1024u, 128, 1784, 4000);   /* (0x10000-0x2100)/32 */
    ring_test(32u * 1024u, 64, 760, 2300);     /* (0x8000-0x2100)/32 */
    ring_test(256u * 1024u, 256, 3832, 4100);  /* capped at 128 KB */
    wear_test();
    tear_test(128u * 1024u, 128, 600);
    tear_test(32u * 1024u, 64, 300);
    tear_boundary_test();
    clear_test();
    tx_test();
    adif_test();
    cat_test();
    usb_test();
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
