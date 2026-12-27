/* EA2OY fork - contest exchange, voice files, memories and scan, and the JTTY / CONCURSO / MEMORIAS screens. GPLv3.
 * The radio, the JTTY engine and the callsign editor are replaced by the small fakes below. */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "uhsdr_digi_buffer.h"
#include "adif.h"
#include "contest.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "jtty.h"
#include "lcd_sim.h"
#include "log_storage.h"
#include "log_util.h"
#include "memories.h"
#include "menu_v2.h"
#include "qso_log.h"
#include "screen_contest.h"
#include "screen_jtty.h"
#include "screen_memories.h"
#include "text_edit.h"
#include "timesync.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "overlay.h"
#include "uhsdr_keypad.h"
#include "voice_tx.h"
#include "voice_wav.h"
#include "voice_rec.h"
#include "screen_voice.h"
#include "screen_ftx.h"
#include "ui_v2_kbd.h"
#include "text_tx.h"
#include "msgs.h"
#include "screen_texts.h"
#include "tools_screens.h"
#include "sstv_tx_screen.h"
#include "audio_driver.h"
#include "codec.h"
#include "log_fs.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static char outdir[512] = ".";
static void save(const char* n) { char p[600]; snprintf(p, sizeof p, "%s/%s.ppm", outdir, n); CHECK(Sim_WritePPM(p) == 0); }

/* ---------------------------------------------------------------- fakes */
stub_ts_t ts;
stub_df_t df = { 14090000u };
static uint32_t now_ms = 5000u;
#define on_air ts.txrx_mode
static bool     refuse_tx, refuse_key, tx_allowed = true, ptt, mic_on;
stub_ads_t ads;
static int      n_tx_on, n_tx_off, n_editor, n_rxreset, dbm = -110;
static char     call[12] = "EA2OY";
static char     digi[128];
static const Screen Main = { .name = "main" };

void     UiV2Radio_GetSnapshot(UiV2Radio_Snapshot* s) { memset(s, 0, sizeof *s); s->freq_hz = df.tune_new; s->tx_active = on_air; s->s_dbm = (int16_t)dbm; s->dmod_mode = ts.dmod_mode; s->digital_mode = ts.digital_mode; s->tuning_step_hz = 100; }
uint32_t UiV2Radio_NowMs(void) { return now_ms; }
uint32_t UiV2Radio_NowUs(void) { return now_ms * 1000u; }
uint8_t  UiV2Radio_IsTx(void) { return on_air; }
uint8_t  UiV2Radio_IsTxAllowed(uint32_t f) { (void)f; return tx_allowed; }
void     UiV2Radio_TxStart(void) { n_tx_on++; if (!refuse_key) { on_air = true; } }
void     UiV2Radio_TxStop(void) { n_tx_off++; on_air = false; }
void     UiV2Radio_SetFreqHz(uint32_t f) { df.tune_new = f; }
void     UiV2Radio_SaveAndEnterDigiMode(uint8_t m, uint32_t f) { ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = m; df.tune_new = f; }
void     UiV2Radio_RestoreSavedMode(void) { ts.dmod_mode = DEMOD_USB; ts.digital_mode = 0; }
uint8_t  UiV2Radio_IsDigiLsb(void) { return 0; }
uint8_t  UiV2Radio_Recall(uint32_t f, uint8_t m, uint8_t d, uint8_t l) { (void)l; df.tune_new = f; ts.dmod_mode = m; ts.digital_mode = d; return 1; }
const char* UiV2_GetCallsign(void) { return call; }
void     UiV2_OpenCallGridEditor(bool g, const Screen* r) { (void)g; (void)r; n_editor++; }
void     UiV2_ReturnToMain(void) { Screen_Switch(&Main); }
void     UiV2_WorkedBegin(void) {}
bool     UiV2_WorkedStep(void) { return false; }
static char worked[4][12]; static int n_worked;
void     UiV2_MarkWorked(const char* c, uint8_t b, uint8_t m) { (void)b; (void)m; if (n_worked < 4) { strcpy(worked[n_worked++], c); } }
bool     UiV2_IsWorked(const char* c, uint8_t b, uint8_t m) { (void)b; (void)m; for (int i = 0; i < n_worked; i++) { if (!strcmp(worked[i], c)) { return true; } } return false; }
uint64_t Timesync_NowMs(void) { return 820000000000ull + now_ms; }
tsrc_t   Timesync_Source(void) { return TSRC_MANUAL; }
void*    Overlay_Acquire(uint8_t o, uint32_t* b) { static uint8_t m[34000]; (void)o; if (b) { *b = sizeof m; } return m; }
void     Overlay_Release(uint8_t o) { (void)o; }
void*    Overlay_GetFtxSram(uint32_t* b) { static uint8_t m[40960]; if (b) { *b = sizeof m; } return m; }
bool     is_demod_rtty(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == UIV2_DIGI_RTTY; }
bool     is_demod_psk(void) { return ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == UIV2_DIGI_BPSK; }
bool     RadioManagement_IsTxDisabled(void) { return false; }
uint32_t RadioManagement_GetTXDialFrequency(void) { return df.tune_new; }
void     RadioManagement_Request_TxOn(void) { n_tx_on++; if (!refuse_tx) { on_air = true; } }
int32_t  DigiModes_TxBufferPutChar(uint8_t c, digi_buff_consumer_t s) { size_t n = strlen(digi); (void)s; digi[n] = (char)c; digi[n + 1] = 0; return 0; }
void     DigiModes_TxBufferReset(void) { digi[0] = 0; }
void     UiV2_BandNext(void) {}
void     UiV2Radio_NextDemodMode(uint8_t a) { (void)a; }
bool     MorseApp_OnUsbKey(uint8_t u, char c) { (void)u; (void)c; return false; }
void     UiV2_OperatorHere(void) {}
static int n_eeprom; static char grid[8] = "IN91";
uint16_t ConfigStorage_CopyArray2Serial(uint32_t a, const uint8_t* b, uint16_t n) { CHECK(a == 0x1000u && b == ts.keyer_mode.macro[0] && n == 600u); n_eeprom++; return 0; }
const char* UiV2_GetGrid(void) { return grid; }
uint32_t HAL_GetTick(void) { return now_ms; }
bool     Board_PttDahLinePressed(void) { return ptt; }
void     RadioManagement_Request_TxOff(void) { n_tx_off++; on_air = 0; }
void     RadioManagement_MuteTemporarilyRxAudio(void) {}
void     Codec_MicInRx(bool on) { mic_on = on; }
static uint8_t s_ovl;
uint8_t  Overlay_Owner(void) { return s_ovl; }
static char toast[60];
void     UiV2_Toast(const char* t) { snprintf(toast, sizeof toast, "%s", t); }
bool     UiV2_IsActive(void) { return true; }
bool     UiV2_OnMainScreen(void) { return Screen_Current() == &Main; }
static bool own_tx; static int n_tune;
bool     UiV2_StopOwnTx(void) { const bool r = own_tx; if (r) { own_tx = false; on_air = 0; } return r; }
void     UiV2Radio_ToggleTune(void) { n_tune++; ts.tune = !ts.tune; on_air = ts.tune; }
static const Screen Menu = { .name = "menu" };
const Screen SwrAnalyzerScreen = { .name = "roe" }, PropScannerScreen = { .name = "prop" }, WsprBeacon_Screen = { .name = "wspr" }, SstvTx_Screen = { .name = "sstv tx" };
bool     UiV2_OnUsbKeyEditor(const usbkbd_key_t* k) { (void)k; return false; }
const Screen FtxScreen = { .name = "ftx" };
static int inj_key, inj_hold, n_inj;
void     UiDriver_InjectKey(uint8_t id, uint8_t hold) { inj_key = id; inj_hold = hold; n_inj++; }
volatile int32_t g_enc_inject[4];

/* the engine: lines appear when the test says so */
static jtty_line_t L[JTTY_LINES]; static int nl; static uint32_t next_id = 1; static bool changed, txa; static char sent[90]; static uint8_t spec[JTTY_BINS];
bool Jtty_Start(void* a, uint32_t b, void* c, uint32_t d, uint32_t (*n)(void)) { (void)n; nl = 0; return a && b >= 32768u && c && d >= 40960u; }
void Jtty_Stop(void) {}
void Jtty_RxReset(void) { n_rxreset++; }
bool Jtty_Step(uint32_t t) { (void)t; bool c = changed; changed = false; return c; }
int  Jtty_LineCount(void) { return nl; }
const jtty_line_t* Jtty_Line(int i) { return (i >= 0 && i < nl) ? &L[i] : NULL; }
static uint32_t line(const char* t, int hz, int snr, bool open)
{
    if (nl == JTTY_LINES) { memmove(L, L + 1, sizeof(L[0]) * (JTTY_LINES - 1)); nl--; }
    jtty_line_t* l = &L[nl++];
    memset(l, 0, sizeof *l);
    l->id = next_id++; l->hz = (uint16_t)hz; l->snr = (int8_t)snr; l->open = open; l->utc_s = 820000000u;
    snprintf(l->text, sizeof l->text, "%s", t);
    changed = true;
    return l->id;
}
static void close_line(uint32_t id, const char* t) { for (int i = 0; i < nl; i++) { if (L[i].id == id) { L[i].open = 0; strcpy(L[i].text, t); } } changed = true; }
void Jtty_AddLine(const char* t, uint16_t hz, uint32_t u) { (void)u; line(t, hz, -128, false); }
const uint8_t* Jtty_Spectrum(uint32_t* s) { if (s) { *s = now_ms; } return spec; }
bool Jtty_TxPrepare(const char* t, jtty_profile_t p, uint16_t hz) { (void)p; (void)hz; snprintf(sent, sizeof sent, "%s", t); return true; }
bool Jtty_TxStart(void) { txa = true; return true; }
bool Jtty_TxActive(void) { return txa; }
void Jtty_TxAbort(void) { txa = false; }
void Jtty_TxKill(void) { txa = false; }

static void tick(int n) { while (n--) { now_ms += 50u; Screen_Update(); } }
static void end_tx(void) { tick(2); txa = false; tick(2); CHECK(!on_air); }
static void key(uint8_t k) { (void)Screen_OnKey(k, false); }

/* ---------------------------------------------------------------- tests */
static void test_contest(void)
{
    char o[80]; bool adv;
    LogStor_HostReset(0x20000u, 128u);
    Contest_Load();
    CHECK(Contest_Get()->serial == 1u && !Contest_Get()->use_text);
    adv = Contest_Expand("CQ TEST", o, sizeof o, true);  CHECK(!strcmp(o, "CQ TEST") && !adv);
    adv = Contest_Expand("5NN #", o, sizeof o, true);    CHECK(!strcmp(o, "5NN 001"));
    adv = Contest_Expand("TU#+", o, sizeof o, true);     CHECK(!strcmp(o, "TU") && adv);
    adv = Contest_Expand("# # #", o, 8, false);          CHECK(!strcmp(o, "001 001"));
    Contest_SetSerial(907); Contest_SetCut(true);
    Contest_Exchange(o, true);  CHECK(!strcmp(o, "NT7"));
    Contest_Exchange(o, false); CHECK(!strcmp(o, "907"));
    Contest_SetSerial(9999); Contest_Advance(); CHECK(Contest_Get()->serial == 1u);
    Contest_SetSerial(0); CHECK(Contest_Get()->serial == 9999u);
    CHECK(!Contest_SetText("DEMASIADO") && !Contest_SetText("A.B") && Contest_SetText("na14"));
    Contest_SetUseText(true); Contest_Exchange(o, false); CHECK(!strcmp(o, "NA14"));
    CHECK(Contest_SetText("") && !Contest_Get()->use_text);
    Contest_SetText("NA"); Contest_SetUseText(true); Contest_SetSerial(128);
    /* writes once, 2 s after the last change, and next to nothing else */
    memset(LogStor_HostRaw() + 0x1880, 0x5A, 0x40); memset(LogStor_HostRaw() + 0x18E0, 0xA5, 0x20);
    const uint32_t w = LogStor_HostTotalWrites();
    for (uint32_t t = 0; t < 1900u; t += 10u) { Contest_SetSerial(200 + (int)(t / 10u)); Contest_Tick(1000u + t); }
    CHECK(LogStor_HostTotalWrites() == w);
    Contest_Tick(1000u + 1890u + 2000u); CHECK(LogStor_HostTotalWrites() > w);
    const uint32_t w2 = LogStor_HostTotalWrites();
    Contest_Tick(60000u); CHECK(LogStor_HostTotalWrites() == w2);
    for (int i = 0; i < 0x40; i++) { CHECK(LogStor_HostRaw()[0x1880 + i] == 0x5A); }
    for (int i = 0; i < 0x20; i++) { CHECK(LogStor_HostRaw()[0x18E0 + i] == 0xA5); }
    Contest_Load(); CHECK(Contest_Get()->serial == 389u && Contest_Get()->use_text && !strcmp(Contest_Get()->text, "NA") && Contest_Get()->cut);
    LogStor_HostRaw()[CONTEST_EE_ADDR + 5] ^= 1u;
    Contest_Load(); CHECK(Contest_Get()->serial == 1u);
}

static void test_adif(void)
{
    static const uint16_t nr[] = { 0, 1, 127, 128, 255, 256, 9999 };
    char b[ADIF_MAX_RECORD], want[40];
    int longest = 0;
    LogStor_HostReset(0x20000u, 128u);
    CHECK(Log_Init());
    for (unsigned i = 0; i < sizeof nr / sizeof nr[0]; i++) {
        QsoRec r, g;
        memset(&r, 0, sizeof r);
        r.utc_s = 820000000u; r.freq_hz = 14091500u; memcpy(r.call, "EA8/EA2OY/P1", 12); r.mode = QM_JTTY; r.band = Log_BandFromHz(r.freq_hz);
        r.flags = QSOF_CONTEST; memcpy(r.grid, i & 1 ? "0042" : "NA14", 4);
        Qso_SetSentSerial(&r, nr[i]);
        CHECK(Log_Append(&r) && Log_Get((uint16_t)i, &g) && Qso_SentSerial(&g) == nr[i]);
        const int n = Adif_FormatRecord(&g, b, sizeof b);
        CHECK(n > 0); if (n > longest) { longest = n; }
        CHECK(strstr(b, "<RST_SENT:3>599") && strstr(b, "<RST_RCVD:3>599") && !strstr(b, "GRIDSQUARE") && strstr(b, "<SUBMODE:4>JTTY"));
        CHECK(strstr(b, i & 1 ? "<SRX:4>0042" : "<SRX_STRING:4>NA14") != NULL);
        snprintf(want, sizeof want, ">%u", nr[i]);
        if (nr[i]) { CHECK(strstr(b, "<STX:") && strstr(strstr(b, "<STX:"), want)); } else { CHECK(!strstr(b, "<STX")); }
    }
    printf("longest contest ADIF record: %d of %d\n", longest, ADIF_MAX_RECORD);
}

static uint32_t put_hdr(uint8_t* p, uint32_t rate, int ch, int bits, uint32_t len, uint32_t list)
{
    uint32_t n = 0;
#define W4(x) do { uint32_t v = (x); p[n++] = (uint8_t)v; p[n++] = (uint8_t)(v >> 8); p[n++] = (uint8_t)(v >> 16); p[n++] = (uint8_t)(v >> 24); } while (0)
#define W2(x) do { p[n++] = (uint8_t)(x); p[n++] = (uint8_t)((x) >> 8); } while (0)
    memcpy(p, "RIFF", 4); n = 4; W4(36u + len); memcpy(p + n, "WAVEfmt ", 8); n += 8;
    W4(16u); W2(1); W2(ch); W4(rate); W4(rate * (uint32_t)(ch * bits / 8)); W2(ch * bits / 8); W2(bits);
    if (list) { memcpy(p + n, "LIST", 4); n += 4; W4(list); n += list + (list & 1u); }
    memcpy(p + n, "data", 4); n += 4; W4(len);
    return n;
}

static double tone_out(uint32_t rate, double f, uint32_t* outs)
{
    static vw_resamp_t r;
    VoiceWav_ResampInit(&r, rate);
    double c = 0, s = 0; uint32_t k = 0, used = 0; const double pi = 3.14159265358979;
    for (uint32_t i = 0; i < rate; i++) {
        int16_t o[2];
        const int n = VoiceWav_Push(&r, (float)(10000.0 * sin(2 * pi * f * i / rate)), o);
        for (int j = 0; j < n; j++, k++) {
            if (k < 1000u || k >= 11000u) { continue; }
            double fo = f; while (fo > 6000.0) { fo = fabs(fo - 12000.0); }       /* where an alias would show up */
            c += o[j] * cos(2 * pi * fo * k / 12000.0); s += o[j] * sin(2 * pi * fo * k / 12000.0); used++;
        }
    }
    *outs = k;
    return 2.0 * sqrt(c * c + s * s) / used / 10000.0;
}

static void test_wav(void)
{
    static uint8_t f[4000];
    vw_info_t w; uint32_t next;
    uint32_t h = put_hdr(f, 44100u, 2, 16, 1000u, 0u);
    CHECK(VoiceWav_Parse(f, 512u, 0u, true, &w, &next) == VW_OK && w.rate == 44100u && w.channels == 2u && w.data_off == h && w.data_len == 1000u);
    memset(f, 0, sizeof f); h = put_hdr(f, 8000u, 1, 16, 500u, 1301u);            /* the data starts beyond the first block */
    CHECK(VoiceWav_Parse(f, 512u, 0u, true, &w, &next) == VW_MORE);
    CHECK(VoiceWav_Parse(f + next, 512u, next, false, &w, &next) == VW_OK && w.data_off == h && w.rate == 8000u);
    put_hdr(f, 44100u, 1, 8, 500u, 0u);  CHECK(VoiceWav_Parse(f, 512u, 0u, true, &w, &next) == VW_BAD);
    put_hdr(f, 96000u, 1, 16, 500u, 0u); CHECK(VoiceWav_Parse(f, 512u, 0u, true, &w, &next) == VW_BAD);
    put_hdr(f, 44100u, 1, 16, 500u, 0u); f[20] = 3; CHECK(VoiceWav_Parse(f, 512u, 0u, true, &w, &next) == VW_BAD);
    CHECK(VoiceWav_Parse((const uint8_t*)"ID3 not a wav file", 18u, 0u, true, &w, &next) == VW_BAD);
    /* damaged files must neither crash nor read outside: random bytes over a valid header */
    srand(1);
    for (int i = 0; i < 200000; i++) {
        put_hdr(f, 44100u, 1, 16, 500u, (uint32_t)(rand() % 60));
        for (int k = 0; k < 4; k++) { f[4 + rand() % 60] = (uint8_t)rand(); }
        (void)VoiceWav_Parse(f, (uint32_t)(8 + rand() % 504), 0u, true, &w, &next);
    }
    static const uint32_t rates[] = { 8000u, 11025u, 12000u, 16000u, 22050u, 24000u, 32000u, 44100u, 48000u };
    for (int i = 0; i < 9; i++) {
        uint32_t outs;
        for (double q = 300.0; q <= 2700.0; q += 400.0) {
            const double g = tone_out(rates[i], q, &outs);
            CHECK(g > 0.94 && g < 1.06);
            CHECK(outs >= 11999u && outs <= 12001u);
        }
        if (rates[i] > 18000u) {
            const double a = tone_out(rates[i], 9000.0, &outs);                   /* would fall on 3 kHz */
            CHECK(a < 0.01);
        }
    }
}

static void test_memories(void)
{
    LogStor_HostReset(0x20000u, 128u);
    memset(LogStor_HostRaw() + 0x1250, 0x11, 0x30); memset(LogStor_HostRaw() + 0x1780, 0x22, 0x90);
    mem_t m, g;
    for (int i = 0; i < MEM_COUNT; i++) {
        CHECK(!Mem_Read(i, &g));
        memset(&m, 0, sizeof m); m.freq_hz = 7000000u + (uint32_t)i * 1000u; m.dmod = (uint8_t)(i % 7); m.digi = 2; m.scan = i & 1; m.digi_lsb = (i & 2) != 0;
        snprintf(m.name, sizeof m.name, "MEMORIA  %03d", i);
        CHECK(Mem_Write(i, &m) && Mem_Read(i, &g) && g.freq_hz == m.freq_hz && g.dmod == m.dmod && g.digi == 2 && g.scan == m.scan && g.digi_lsb == m.digi_lsb && !strcmp(g.name, m.name));
    }
    CHECK(!Mem_Read(-1, &g) && !Mem_Read(MEM_COUNT, &g) && !Mem_Write(MEM_COUNT, &m));
    CHECK(Mem_Erase(5) && !Mem_Read(5, &g) && Mem_Read(4, &g) && Mem_Read(6, &g));
    LogStor_HostRaw()[MEM_EE_ADDR + 6 * 32 + 5] ^= 4u; CHECK(!Mem_Read(6, &g));
    for (int i = 0; i < 0x30; i++) { CHECK(LogStor_HostRaw()[0x1250 + i] == 0x11); }
    for (int i = 0; i < 0x90; i++) { CHECK(LogStor_HostRaw()[0x1780 + i] == 0x22); }

    /* scanner: order by frequency, up and down */
    uint32_t f[MEM_COUNT] = { 0 }; scan_t s; uint32_t t = 0u;
    f[3] = 14200000u; CHECK(!Scan_Start(&s, f, 0u, -85, 0u));
    f[9] = 7100000u; f[20] = 7050000u; f[1] = 14300000u;
    CHECK(Scan_Start(&s, f, 7090000u, -85, 0u) && s.slot[s.pos] == 9);
    static const int want[] = { 3, 1, 3, 9, 20, 9, 3, 1 };
    for (int i = 0; i < 8; i++) {
        const uint32_t t0 = t;
        while (!Scan_Step(&s, -100, t)) { t += 10u; CHECK(t - t0 < 2000u); }
        CHECK(s.slot[s.pos] == want[i] && t - t0 >= SCAN_SETTLE_MS + SCAN_LISTEN_MS - 10u);
    }
    /* a signal holds it, short pauses do not release it, 3 s of silence do */
    t += SCAN_SETTLE_MS;
    for (int i = 0; i < 3000; i++) { CHECK(!Scan_Step(&s, (i / 200) & 1 ? -100 : -70, t)); t += 10u; }
    CHECK(s.held);
    const uint32_t t1 = t; while (!Scan_Step(&s, -100, t)) { t += 10u; }
    CHECK(t - t1 <= 3000u && !s.held);
    /* what the S-meter still shows from the previous frequency is ignored */
    CHECK(!Scan_Step(&s, -40, t + 100u) && !s.held);
}

static void test_jtty_screen(void)
{
    char c[12], x[5];
    CHECK(JttyScreen_FindCall("TU EA2OY CQ", "EA2OY", c) == false);
    CHECK(JttyScreen_FindCall("EA2OY K1ABC 599 14", "EA2OY", c) && !strcmp(c, "K1ABC"));
    CHECK(JttyScreen_FindCall("CQ DL1ABC CQ", "EA2OY", c) && !strcmp(c, "DL1ABC"));
    CHECK(JttyScreen_FindCall("EA2OY EA8/G4XYZ", "EA2OY", c) && !strcmp(c, "EA8/G4XYZ"));
    CHECK(JttyScreen_FindExchange("EA2OY 599 0123", x) && !strcmp(x, "0123"));
    CHECK(!JttyScreen_FindExchange("1599 12", x) && !JttyScreen_FindExchange("599 ", x) && !JttyScreen_FindExchange("599 12345", x));

    LogStor_HostReset(0x20000u, 128u); CHECK(Log_Init()); Contest_Load(); Contest_SetSerial(41);
    for (int i = 0; i < JTTY_BINS; i++) { spec[i] = (uint8_t)(60 + rand() % 6 + (i > 81 && i < 90 ? 35 : 0)); }
    JttyScreen_RegisterTouch();
    JttyScreen_SetDial(14090000u);
    Screen_Switch(&Jtty_Screen); tick(3);

    /* no callsign, no transmission */
    call[0] = 0; const int on0 = n_tx_on;
    key(BUTTON_F1_PRESSED); key(BUTTON_F2_PRESSED); key(BUTTON_F3_PRESSED); CHECK(n_tx_on == on0 && n_editor >= 1 && Log_Count() == 0u);
    strcpy(call, "EA2OY");
    tx_allowed = false; key(BUTTON_F1_PRESSED); CHECK(n_tx_on == on0); tx_allowed = true;

    /* a full contact in RUN. Two stations answer at the same time and the later line finishes first */
    key(BUTTON_F1_PRESSED); CHECK(on_air && !strcmp(sent, "CQ EA2OY CQ"));
    key(BUTTON_F2_PRESSED); CHECK(!strcmp(sent, "CQ EA2OY CQ"));
    const int rs = n_rxreset; end_tx(); CHECK(n_rxreset == rs + 1);
    line("CQ DL1ABC CQ", 900, 5, false);
    const uint32_t a = line("EA2OY K1", 1495, -3, true), b = line("EA2OY G4", 1700, 2, true);
    tick(2);
    close_line(b, "EA2OY G4XYZ"); tick(2);
    save("p13_jtty_rx");
    close_line(a, "EA2OY K1ABC"); tick(2);
    key(BUTTON_F2_PRESSED); CHECK(!strcmp(sent, "K1ABC 599 041")); save("p13_jtty_tx"); end_tx();
    line("K1ABC 599 0732", 1496, -4, false); tick(2);
    key(BUTTON_F3_PRESSED); CHECK(!strcmp(sent, "TU EA2OY CQ") && Log_Count() == 1u && Contest_Get()->serial == 42u); end_tx();
    QsoRec r; CHECK(Log_Get(0, &r) && !memcmp(r.call, "K1ABC\0", 6) && Qso_SentSerial(&r) == 41u && !memcmp(r.grid, "0732", 4) && r.mode == QM_JTTY && r.freq_hz == 14091500u && (r.flags & QSOF_CONTEST));
    CHECK(UiV2_IsWorked("K1ABC", 0, 0));
    key(BUTTON_F3_PRESSED); CHECK(!on_air && Log_Count() == 1u);        /* nobody to log */

    /* the radio does not key: the generator is stopped too */
    refuse_key = true; key(BUTTON_F1_PRESSED); tick(30); CHECK(!txa); refuse_key = false;
    /* something else ends the transmission */
    key(BUTTON_F1_PRESSED); tick(2); on_air = false; tick(1); CHECK(!txa);
    /* F5 stops, and only then leaves */
    key(BUTTON_F1_PRESSED); tick(1); key(BUTTON_F5_PRESSED); tick(1); CHECK(!on_air && Screen_Current() == &Jtty_Screen);

    /* S&P: pick a station from the list; the TX tone goes to it, and it logs once */
    key(BUTTON_F4_PRESSED);
    while (Jtty_LineCount() > 0) { nl = 0; }
    line("CQ DL1ABC CQ", 900, 5, false); for (int i = 0; i < 9; i++) { line("CQ F5XX CQ", 2000, 1, false); } tick(3);
    CHECK(Screen_OnTouch(150, 46 + 5, false));
    key(BUTTON_F1_PRESSED); CHECK(!strcmp(sent, "EA2OY") && on_air); end_tx();
    line("EA2OY 599 14", 902, 5, false); tick(2);
    key(BUTTON_F2_PRESSED); CHECK(!strcmp(sent, "599 042")); end_tx();
    key(BUTTON_F3_PRESSED); key(BUTTON_F3_PRESSED); CHECK(!on_air && Log_Count() == 2u && Contest_Get()->serial == 43u);
    CHECK(Log_Get(1, &r) && !memcmp(r.call, "DL1ABC", 6) && !memcmp(r.grid, "14\0\0", 4) && r.freq_hz == 14090900u);
    tick(2); save("p13_jtty_sp");

    /* free text from the USB keyboard */
    CHECK(JttyScreen_OnUsbKey(4, 'a') && JttyScreen_OnUsbKey(0x24, '7') && JttyScreen_OnUsbKey(0x24, '7') && JttyScreen_OnUsbKey(0x2A, 0) && JttyScreen_OnUsbKey(0x28, '\n'));
    CHECK(!strcmp(sent, "A7") && on_air); 
    /* leaving on air ends the transmission */
    Screen_Switch(&Main); CHECK(!on_air && !txa && ts.dmod_mode == DEMOD_USB);
    CHECK(!JttyScreen_OnUsbKey(4, 'a'));
}

static void test_contest_screen(void)
{
    ContestScreen_RegisterTouch(); TextEdit_RegisterTouch();
    ts.dmod_mode = DEMOD_USB; Contest_SetSerial(7); Contest_SetText(""); Contest_SetCut(true); digi[0] = 0;
    Screen_Switch(&Contest_Screen); tick(6);
    const int on0 = n_tx_on;
    LogFs_HostSetPresent(false);
    key(BUTTON_F2_PRESSED); CHECK(n_tx_on == on0 && !on_air); tick(5); save("p13_concurso_voz");
    ts.dmod_mode = DEMOD_CW; tick(6);
    key(BUTTON_F1_PRESSED); CHECK(!strcmp(digi, "CQ TEST EA2OY EA2OY TEST ") && on_air);
    key(BUTTON_F2_PRESSED); CHECK(!strncmp(digi, "CQ", 2));
    key(BUTTON_F5_PRESSED); CHECK(!on_air && !digi[0]);
    key(BUTTON_F2_PRESSED); CHECK(!strcmp(digi, "5NN TT7 ")); on_air = false;
    key(BUTTON_F3_PRESSED); CHECK(!strcmp(digi, "TU EA2OY TEST ") && Contest_Get()->serial == 8u); on_air = false;
    tick(6); save("p13_concurso_cw");
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = UIV2_DIGI_RTTY;
    key(BUTTON_F2_PRESSED); CHECK(!strcmp(digi, "599 008 008 \x04")); on_air = false;
    call[0] = 0; digi[0] = 0; const int e = n_editor; key(BUTTON_F1_PRESSED); CHECK(!on_air && !digi[0] && n_editor == e + 1); strcpy(call, "EA2OY");
    ts.dmod_mode = DEMOD_CW; ts.cw_keyer_mode = CW_KEYER_MODE_STRAIGHT; key(BUTTON_F1_PRESSED); CHECK(!on_air); ts.cw_keyer_mode = 0;
    /* fixed text through the editor: "B" then "2" */
    (void)Screen_OnKey(BUTTON_F4_PRESSED, true);
    key(BUTTON_F3_PRESSED); key(BUTTON_F3_PRESSED); Screen_OnEnc(UIV2_ENC2, 1); Screen_OnEnc(UIV2_ENC3, 29); tick(1); save("p13_editor");
    key(BUTTON_F1_PRESSED); CHECK(Screen_Current() == &Contest_Screen && !strcmp(Contest_Get()->text, "B2") && Contest_Get()->use_text);
    const uint32_t f = df.tune_new; Screen_OnEnc(UIV2_ENCFREQ, -3); CHECK(df.tune_new == f - 300u);
}

static void ukey(uint8_t u, char c, int mod);
static void utype(const char* s);

static void test_texts_screen(void)
{
    char o[MSG_OUT + 1]; uint8_t next;
    TextsScreen_RegisterTouch(); ts.dmod_mode = DEMOD_CW; ts.cw_keyer_mode = 0; Contest_SetUseText(false); Contest_SetCut(false); Contest_SetSerial(12); digi[0] = 0;
    CHECK(Msg_Expand("! DE @", o, sizeof o, true, &next) && !strcmp(o, "___ DE EA2OY"));
    Msg_SetHis("K1ABC");
    CHECK(!Msg_Expand("! DE @ LOC & NR # #+", o, sizeof o, true, &next) && next && !strcmp(o, "K1ABC DE EA2OY LOC IN91 NR 012 "));
    CHECK(Msg_Expand("@@@@", o, 8, true, NULL) && !strcmp(o, "EA2OYEA")); CHECK(!Msg_Expand("@73", o, 8, true, NULL) && !strcmp(o, "EA2OY73"));
    grid[0] = 0; CHECK(Msg_Expand("&", o, sizeof o, true, NULL)); strcpy(grid, "IN91"); Msg_SetHis("");
    Screen_Switch(&Texts_Screen); tick(6);
    key(BUTTON_F1_PRESSED); CHECK(on_air && !strcmp(digi, "CQ CQ CQ DE EA2OY EA2OY EA2OY K ")); tick(6);
    key(BUTTON_F1_PRESSED); CHECK(!on_air && !digi[0]); tick(6);
    Screen_OnEnc(UIV2_ENC2, 1); key(BUTTON_F1_PRESSED); CHECK(!on_air && Screen_Current() != &Texts_Screen);     /* asks for his call */
    ukey(0x0E, 'k', 0); ukey(0x1E, '1', 0); ukey(0x04, 'a', 0); ukey(0x05, 'b', 0); ukey(UK_ENTER, 0, 0);
    CHECK(Screen_Current() == &Texts_Screen && !strcmp(Msg_His(), "K1AB"));
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = UIV2_DIGI_RTTY;
    key(BUTTON_F1_PRESSED); CHECK(on_air && !strcmp(digi, "K1AB DE EA2OY EA2OY K\x04")); on_air = false; tick(6);
    key(BUTTON_F3_PRESSED); CHECK(Screen_Current() == &Texts_Screen);                    /* the ready-made ones are not edited */
    Screen_OnEnc(UIV2_ENC2, -1); Screen_OnEnc(UIV2_ENC2, -1); CHECK(Screen_Current() == &Texts_Screen);
    key(BUTTON_F1_PRESSED); CHECK(!on_air);                                              /* TEXTO 3 is empty */
    key(BUTTON_F3_PRESSED); utype("! mi antena es un dipolo, 73 @ #+"); tick(1); save("p13_textos_editor"); ukey(UK_ENTER, 0, 0);
    CHECK(Screen_Current() == &Texts_Screen && n_eeprom == 1 && !strcmp((char*)ts.keyer_mode.macro[2], "! MI ANTENA ES UN DIPOLO. 73 @ #+"));
    tick(6); save("p13_textos");
    key(BUTTON_F1_PRESSED); CHECK(on_air && !strcmp(digi, "K1AB MI ANTENA ES UN DIPOLO. 73 EA2OY \x04") && Contest_Get()->serial == 13u);
    Screen_Switch(&Main); CHECK(!on_air);                                                /* leaving ends the transmission */
    ts.dmod_mode = DEMOD_USB; Screen_Switch(&Texts_Screen); key(BUTTON_F1_PRESSED); CHECK(!on_air); Screen_Switch(&Main);
    memset(ts.keyer_mode.macro, 0, sizeof ts.keyer_mode.macro);
}

static void test_mem_screen(void)
{
    LogStor_HostReset(0x20000u, 128u);
    MemScreen_RegisterTouch(); ts.dmod_mode = DEMOD_LSB; df.tune_new = 7100000u; on_air = false;
    Screen_Switch(&Memories_Screen); tick(2);
    key(BUTTON_F2_PRESSED);
    Screen_OnEnc(UIV2_ENC2, 1); df.tune_new = 14200000u; ts.dmod_mode = DEMOD_USB; key(BUTTON_F2_PRESSED);
    Screen_OnEnc(UIV2_ENC2, 1); df.tune_new = 14060000u; ts.dmod_mode = DEMOD_CW; key(BUTTON_F2_PRESSED); tick(2);
    mem_t m; CHECK(Mem_Read(0, &m) && !strcmp(m.name, "LSB 7100") && m.scan && Mem_Read(2, &m) && !strcmp(m.name, "CW 14060"));
    save("p13_memorias");
    Screen_OnEnc(UIV2_ENC2, -2); key(BUTTON_F1_PRESSED); CHECK(df.tune_new == 7100000u && ts.dmod_mode == DEMOD_LSB);
    dbm = -110; const uint32_t w = LogStor_HostTotalWrites();
    key(BUTTON_F4_PRESSED); tick(20); CHECK(df.tune_new == 14060000u); dbm = -60; tick(200); CHECK(df.tune_new == 14060000u); save("p13_scan");
    dbm = -110; tick(65); CHECK(df.tune_new != 14060000u); CHECK(LogStor_HostTotalWrites() == w);
    df.tune_new = 14123000u; tick(100); CHECK(df.tune_new == 14123000u);                      /* the dial stops it */
    key(BUTTON_F4_PRESSED); tick(2); on_air = true; tick(1); on_air = false; const uint32_t f = df.tune_new; tick(100); CHECK(df.tune_new == f);
    (void)Screen_OnKey(BUTTON_F3_PRESSED, true); (void)Screen_OnKey(BUTTON_F1_PRESSED, false);
    (void)Screen_OnKey(BUTTON_F3_PRESSED, true); CHECK(Mem_Read(2, &m) || Mem_Read(1, &m) || Mem_Read(0, &m));
    int n = 0; for (int i = 0; i < 3; i++) { n += Mem_Read(i, &m); } CHECK(n == 3);
    (void)Screen_OnKey(BUTTON_F3_PRESSED, true); n = 0; for (int i = 0; i < 3; i++) { n += Mem_Read(i, &m); } CHECK(n == 2);
}

/* ---------------------------------------------------------------- voice: the radio, 1 ms at a time */
static double mic_amp = 3000.0, out_e; static uint32_t mic_n, out_n; static int stall_ms;
static void run(int ms)
{
    static uint32_t rest;
    while (ms--) {
        now_ms++;
        rest += 48u;
        while (rest >= 32u) {
            float b[32]; rest -= 32u;
            for (int i = 0; i < 32; i++) { b[i] = (float)(mic_amp * sin(6.283185307 * 1000.0 * mic_n++ / 48000.0)); }
            if (!on_air && VoiceRec_Active()) { VoiceRec_Isr(b, 32); }
            if (on_air ? VoiceTx_Isr(b, 32) : VoiceTx_IsrListen(b, 32)) { for (int i = 0; i < 32; i++) { out_e += b[i] * b[i]; out_n++; } }
        }
        if (stall_ms) { stall_ms--; continue; }
        if (now_ms % 5u == 0u) { VoiceTx_Pump(); VoiceRec_Pump(); }
        if (now_ms % 50u == 0u) { Screen_Update(); }
    }
}
static double rms(void) { const double r = out_n ? sqrt(out_e / out_n) : 0; out_e = 0; out_n = 0; return r; }
static bool has(const char* n) { return LogFs_Exists(n); }
static long size(const char* n) { char p[600]; snprintf(p, sizeof p, "%s/%s", outdir, n); FILE* f = fopen(p, "rb"); if (!f) { return -1; } fseek(f, 0, SEEK_END); const long l = ftell(f); fclose(f); return l; }

static void test_voice(void)
{
    char d[520]; snprintf(d, sizeof d, "%s/", outdir); LogFs_HostSetDir(d);
    LogFs_Remove("VOZ1.WAV"); LogFs_Remove("VOZ2.WAV"); LogFs_Remove("VOZ3.WAV"); LogFs_Remove("VOZTMP.WAV");
    Contest_Load(); Contest_SetVoicePause(5); Contest_SetVoiceLevel(100);
    ts.dmod_mode = DEMOD_USB; ts.tx_gain[TX_AUDIO_MIC] = 4; on_air = 0; const int on0 = n_tx_on;           /* gain 2 */
    VoiceScreen_RegisterTouch();
    LogFs_HostSetPresent(false); CHECK(VoiceRec_Start(1) == VT_NO_USB && VoiceTx_Play(1) == VT_NO_USB);
    LogFs_HostSetPresent(true); (void)LogFs_Mount(); CHECK(VoiceTx_Play(1) == VT_NO_FILE && VoiceTx_Listen(1) == VT_NO_FILE && VoiceTx_Seconds(1) == -1);
    VoiceScreen_Open(&Contest_Screen); run(200); save("p13_voz_vacio");

    /* record 4 s with F1, without ever keying */
    key(BUTTON_F1_PRESSED); CHECK(VoiceRec_Active() && mic_on); run(4000); CHECK(has("VOZTMP.WAV") && !has("VOZ1.WAV")); save("p13_voz_graba");
    CHECK(VoiceTx_Play(1) == VT_BUSY && VoiceTx_Listen(2) == VT_BUSY && VoiceTx_Repeat(1) == VT_BUSY);
    key(BUTTON_F1_PRESSED); CHECK(!VoiceRec_Active() && !mic_on && has("VOZ1.WAV") && !has("VOZTMP.WAV") && !LogFs_IsOpen());
    const long s1 = size("VOZ1.WAV"); CHECK(s1 > 44 + 2 * 12000 * 34 / 10 && s1 < 44 + 2 * 12000 * 38 / 10);
    run(200); CHECK(VoiceTx_Seconds(1) == 4); save("p13_voz_hecha");
    /* listen: the level recorded, in RX */
    key(BUTTON_F2_PRESSED); CHECK(VoiceTx_Listening() && VoiceTx_Busy() && !VoiceTx_Active()); (void)rms(); run(2000);
    { const double r = rms(); CHECK(r > 0.95 * 6000 / 1.41421 && r < 1.05 * 6000 / 1.41421); }
    run(2500); CHECK(!VoiceTx_Busy() && n_tx_on == on0 && !on_air && VoiceTx_LastError() == VT_OK && !LogFs_IsOpen());

    /* what goes wrong leaves the old file (off the screen, which reads the errors itself) */
    Screen_Switch(&Main);
    CHECK(VoiceRec_Start(1) == VT_OK); run(500); VoiceRec_Stop(true); CHECK(VoiceRec_LastError() == VT_SHORT);
    CHECK(VoiceRec_Start(1) == VT_OK); run(2000); VoiceRec_Stop(false); CHECK(VoiceRec_LastError() == VT_OK);
    CHECK(VoiceRec_Start(1) == VT_OK); run(1000); LogFs_HostFailWritesAfter(2000); run(1000); CHECK(!VoiceRec_Active() && VoiceRec_LastError() == VT_WRITE && !mic_on); LogFs_HostFailWritesAfter(-1);
    CHECK(VoiceRec_Start(1) == VT_OK); run(1000); stall_ms = 2500; run(2600); CHECK(!VoiceRec_Active() && VoiceRec_LastError() == VT_WRITE);
    CHECK(VoiceRec_Start(1) == VT_OK); run(1000); LogFs_HostSetPresent(false); run(100); CHECK(!VoiceRec_Active() && VoiceRec_LastError() == VT_CUT); LogFs_HostSetPresent(true); (void)LogFs_Mount();
    CHECK(VoiceRec_Start(1) == VT_OK); run(1000); on_air = 1; mic_on = true; run(10); CHECK(!VoiceRec_Active() && mic_on && VoiceRec_LastError() == VT_CUT); on_air = 0; mic_on = false;
    CHECK(VoiceRec_Start(1) == VT_OK); run(1000); s_ovl = OVL_SSTV; run(10); CHECK(!VoiceRec_Active()); s_ovl = 0; (void)VoiceRec_LastError();
    CHECK(size("VOZ1.WAV") == s1 && !has("VOZTMP.WAV") && !LogFs_IsOpen());
    ts.tx_audio_source = TX_AUDIO_DIG; CHECK(VoiceRec_Start(1) == VT_SOURCE); ts.tx_audio_source = TX_AUDIO_MIC;
    ptt = true; CHECK(VoiceRec_Start(1) == VT_BUSY && VoiceTx_Play(1) == VT_BUSY); ptt = false;
    /* a stick that stops for 1 s loses nothing; the warning of too much level; 90 s at most */
    CHECK(VoiceRec_Start(2) == VT_OK); mic_amp = 20000; run(1000); { bool c; CHECK(VoiceRec_Level(&c) == 100 && c); } stall_ms = 1000; run(100000); mic_amp = 3000;
    CHECK(!VoiceRec_Active() && size("VOZ2.WAV") > 44 + 24000 * 89 && size("VOZ2.WAV") <= 44 + 24000 * 90 + 2000 && VoiceTx_Seconds(2) == 90);
    Screen_Switch(&Main); CHECK(n_tx_on == on0);

    /* on air: once, with the level of the setting */
    Contest_SetVoiceLevel(50); CHECK(VoiceTx_Play(1) == VT_OK && on_air && VoiceTx_Active()); (void)rms(); run(2000);
    { const double r = rms(); CHECK(r > 0.45 * 6000 / 1.41421 && r < 0.55 * 6000 / 1.41421); }
    run(3000); CHECK(!on_air && !VoiceTx_Busy() && n_tx_on == on0 + 1); Contest_SetVoiceLevel(100);
    tx_allowed = false; CHECK(VoiceTx_Play(1) == VT_NO_TX && !on_air && VoiceTx_Repeat(1) == VT_NO_TX && !VoiceTx_Busy()); tx_allowed = true;
    ts.dmod_mode = DEMOD_CW; CHECK(VoiceTx_Play(1) == VT_MODE && VoiceTx_Repeat(1) == VT_MODE && !on_air); ts.dmod_mode = DEMOD_USB;

    /* repetition: 3.6 s of message and 5 s of pause, no more than 10 minutes */
#define REP() do { CHECK(VoiceTx_Repeat(1) == VT_OK && on_air); run(1000); } while (0)
#define PAUSE() do { run(4500); CHECK(!on_air && VoiceTx_Repeating() && VoiceTx_PauseMs() > 0u); } while (0)
    int a = n_tx_on; REP(); PAUSE(); run(5000); CHECK(on_air && n_tx_on == a + 2);
    { uint32_t t = 0; while (VoiceTx_Repeating() && t < 700000u) { run(1000); t += 1000; } CHECK(t > 580000u && t < 612000u); run(6000); CHECK(!on_air && !VoiceTx_Busy() && n_tx_on - a > 60); }
    /* everything that ends it, in the pause: and then nothing keys again */
#define ENDS(what, undo) do { REP(); PAUSE(); a = n_tx_on; what; run(300); CHECK(!VoiceTx_Repeating()); undo; run(20000); CHECK(n_tx_on == a && !on_air); (void)VoiceTx_LastError(); } while (0)
    ENDS(VoiceTx_Stop(), (void)0);
    ENDS(ptt = true, ptt = false);
    ENDS(ts.ptt_req = true, ts.ptt_req = false);
    ENDS(on_air = 1, on_air = 0);
    ENDS(df.tune_new += 10, (void)0);
    ENDS(ts.dmod_mode = DEMOD_LSB, ts.dmod_mode = DEMOD_USB);
    ENDS(s_ovl = OVL_FTX, s_ovl = 0);
    ENDS(ts.tune = true, ts.tune = false);
    ENDS((LogFs_HostSetPresent(false), run(6000)), (LogFs_HostSetPresent(true), (void)LogFs_Mount()));
    ENDS((tx_allowed = false, run(6000)), tx_allowed = true);
    /* and on air */
    REP(); a = n_tx_on; VoiceTx_Stop(); CHECK(!on_air); run(20000); CHECK(n_tx_on == a);
    REP(); a = n_tx_on; ptt = true; run(10); CHECK(!VoiceTx_Busy() && on_air); ptt = false; on_air = 0; run(20000); CHECK(n_tx_on == a);          /* the operator takes over */
    REP(); a = n_tx_on; on_air = 0; run(20000); CHECK(n_tx_on == a && VoiceTx_LastError() == VT_CUT);                                      /* something cut the transmission */
    refuse_tx = true; CHECK(VoiceTx_Repeat(1) == VT_OK); a = n_tx_on; run(20000); CHECK(!VoiceTx_Busy() && n_tx_on == a); refuse_tx = false; (void)VoiceTx_LastError();
    /* FM with squelch: waits while somebody talks, and a second more */
    ts.dmod_mode = DEMOD_FM; ts.fm_sql_threshold = 5; ads.fm_conf.squelched = true; REP(); PAUSE(); a = n_tx_on; ads.fm_conf.squelched = false; run(20000); CHECK(n_tx_on == a && VoiceTx_Repeating());
    ads.fm_conf.squelched = true; run(700); CHECK(!on_air); run(600); CHECK(on_air); VoiceTx_Stop(); ts.dmod_mode = DEMOD_USB; ts.fm_sql_threshold = 0;

    /* the screen: F4 needs to be held, leaving discards what is being recorded */
    VoiceScreen_Open(&Main); run(100); key(BUTTON_F4_PRESSED); CHECK(has("VOZ1.WAV")); (void)Screen_OnKey(BUTTON_F4_PRESSED, true); CHECK(!has("VOZ1.WAV") && has("VOZ2.WAV"));
    key(BUTTON_F1_PRESSED); run(1500); CHECK(VoiceRec_Active() && Screen_OnKey(BUTTON_BNDP_PRESSED, false)); key(BUTTON_F5_PRESSED); CHECK(!VoiceRec_Active() && !has("VOZ1.WAV") && !has("VOZTMP.WAV") && Screen_Current() == &Main);
    LogFs_Remove("VOZ2.WAV");
}

/* ---------------------------------------------------------------- USB keyboard */
static void ukey(uint8_t u, char c, int mod) { const usbkbd_key_t k = { u, c, (mod & 1) != 0, (mod & 2) != 0, 0, (mod & 4) != 0 }; UiV2Kbd_OnKey(&k); }
static void utype(const char* s) { for (; *s; s++) { ukey(*s >= '1' && *s <= '9' ? (uint8_t)(0x1E + *s - '1') : 4, *s, 0); } }
static void test_kbd(void)
{
    Screen_Switch(&Main); ts.dmod_mode = DEMOD_USB; on_air = 0; digi[0] = 0; int a = n_tx_on, n = n_inj;
    /* function keys: as those of the radio, once per press */
    ukey(UK_F1 + 2, 0, 0); CHECK(inj_key == BUTTON_F3_PRESSED && !inj_hold && n_inj == n + 1);
    ukey(UK_F1 + 2, 0, 4); ukey(UK_PGUP, 0, 4); CHECK(n_inj == n + 1);
    ukey(UK_F1, 0, 1); CHECK(inj_key == BUTTON_F1_PRESSED && inj_hold);
    ukey(UK_PGDN, 0, 0); CHECK(inj_key == BUTTON_BNDM_PRESSED && !inj_hold);
    ukey(UK_UP, 0, 0); ukey(UK_UP, 0, 4); ukey(UK_DOWN, 0, 0); CHECK(g_enc_inject[UIV2_ENCFREQ] == 1);
    ukey(UK_RIGHT, 0, 0); CHECK(inj_key == BUTTON_STEPP_PRESSED); n = n_inj; ukey(UK_ESC, 0, 0); CHECK(n_inj == n);
    /* frequency: a digit opens the editor */
#define FREQ(t, hz) do { utype(t); CHECK(Screen_Current() != &Main); ukey(UK_ENTER, 0, 0); CHECK(Screen_Current() == &Main && df.tune_new == (hz)); } while (0)
    FREQ("7074", 7074000u); FREQ("14074.5", 14074500u); FREQ("7.074", 7074000u); FREQ("14,2", 14200000u); FREQ("28", 28000000u); FREQ("145500", 145500000u); FREQ("10138.75", 10138750u);
    utype("5"); tick(1); save("p13_frecuencia"); ukey(UK_BACKSPACE, 0, 0); ukey(UK_ENTER, 0, 0); CHECK(Screen_Current() != &Main);
    utype("1.2.3"); ukey(UK_ENTER, 0, 0); CHECK(Screen_Current() != &Main); ukey(UK_ESC, 0, 0); CHECK(Screen_Current() == &Main && df.tune_new == 10138750u);
    on_air = 1; utype("7"); CHECK(Screen_Current() == &Main); on_air = 0; utype("a"); CHECK(!UiV2Kbd_Line() && Screen_Current() == &Main);
    /* text: nothing is sent while typing, only with Enter, and not if it is being held */
    ts.dmod_mode = DEMOD_CW; utype("cq de EA2OY 7x"); ukey(UK_BACKSPACE, 0, 0); CHECK(!on_air && n_tx_on == a && !digi[0] && !strcmp(UiV2Kbd_Line(), "cq de EA2OY 7"));
    ukey(UK_ENTER, 0, 4); CHECK(!on_air);
    call[0] = 0; n = n_editor; ukey(UK_ENTER, 0, 0); CHECK(!on_air && n_editor == n + 1); strcpy(call, "EA2OY");
    ts.cw_keyer_mode = CW_KEYER_MODE_STRAIGHT; ukey(UK_ENTER, 0, 0); CHECK(!on_air && UiV2Kbd_Line()); ts.cw_keyer_mode = 0;
    ukey(UK_ENTER, 0, 0); CHECK(on_air && n_tx_on == a + 1 && !strcmp(digi, "cq de EA2OY 7 ") && !UiV2Kbd_Line());
    utype("tu"); ukey(UK_ENTER, 0, 0); CHECK(n_tx_on == a + 1 && !strcmp(UiV2Kbd_Line(), "tu"));                     /* still on air: waits */
    ukey(UK_ESC, 0, 0); CHECK(!on_air && !digi[0] && UiV2Kbd_Line()); ukey(UK_ESC, 0, 0); CHECK(!UiV2Kbd_Line());
    ukey(UK_ENTER, 0, 0); CHECK(!on_air);
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = UIV2_DIGI_RTTY; for (int i = 0; i < 100; i++) { utype("A"); } CHECK(strlen(UiV2Kbd_Line()) == 59u);
    ts.digital_mode = UIV2_DIGI_BPSK; CHECK(!UiV2Kbd_Line());                                                       /* another mode: another line */
    utype("73"); tx_allowed = false; ukey(UK_ENTER, 0, 0); CHECK(!on_air); tx_allowed = true; ukey(UK_ENTER, 0, 0); CHECK(on_air && !strcmp(digi, "73\x04")); on_air = 0;
    ukey(9, 'f', 2); CHECK(Screen_Current() != &Main); ukey(UK_ESC, 0, 0); a = n_tx_on;
    /* another screen: Esc is its key to leave, arrows are ENC2 and ENC3, characters do nothing */
    ts.dmod_mode = DEMOD_CW; Contest_SetSerial(10); Screen_Switch(&Contest_Screen); tick(1); n = n_inj;
    utype("abc"); ukey(UK_ENTER, 0, 0); CHECK(!on_air && !UiV2Kbd_Line()); ukey(UK_RIGHT, 0, 0); CHECK(Contest_Get()->serial == 11u);
    ukey(UK_ESC, 0, 0); CHECK(n_inj == n + 1 && inj_key == BUTTON_F5_PRESSED);
    /* the text editor */
    Contest_SetText("OLD"); (void)Screen_OnKey(BUTTON_F4_PRESSED, true); utype("na.1/"); ukey(UK_LEFT, 0, 0); ukey(UK_BACKSPACE, 0, 0); ukey(UK_ENTER, 0, 0);
    CHECK(Screen_Current() == &Contest_Screen && !strcmp(Contest_Get()->text, "NA/"));
    (void)Screen_OnKey(BUTTON_F4_PRESSED, true); ukey(UK_END, 0, 0); utype("2"); ukey(UK_ENTER, 0, 0); CHECK(!strcmp(Contest_Get()->text, "NA/2"));
    (void)Screen_OnKey(BUTTON_F4_PRESSED, true); utype("123456789"); ukey(UK_BACKSPACE, 0, 0); ukey(UK_BACKSPACE, 0, 0); ukey(UK_ENTER, 0, 0); CHECK(!strcmp(Contest_Get()->text, "123456"));
    /* JTTY takes it all, but a key held down neither sends nor presses F1 twice */
    Screen_Switch(&Jtty_Screen); tick(2); txa = false; a = n_tx_on; utype("hi"); ukey(UK_ENTER, 0, 4); CHECK(!on_air && n_tx_on == a); ukey(UK_ENTER, 0, 0); CHECK(on_air && !strcmp(sent, "HI"));
    n = n_inj; ukey(UK_ESC, 0, 0); tick(3); CHECK(!on_air && Screen_Current() == &Jtty_Screen && n_inj == n); utype("x"); ukey(UK_ESC, 0, 0); CHECK(n_inj == n);
    ukey(UK_ESC, 0, 0); CHECK(n_inj == n + 1 && inj_key == BUTTON_F5_PRESSED); Screen_Switch(&Main); on_air = 0;

    /* Esc never leaves the radio on air: RTTY, PSK and CW text with a menu open, tuning, T1 and FT8 under a menu */
    static const int md[3][2] = { { DEMOD_DIGI, UIV2_DIGI_RTTY }, { DEMOD_DIGI, UIV2_DIGI_BPSK }, { DEMOD_CW, 0 } };
    for (int i = 0; i < 3; i++) for (int m = 0; m < 2; m++) {
        ts.dmod_mode = (uint8_t)md[i][0]; ts.digital_mode = (uint8_t)md[i][1]; Screen_Switch(&Main);
        utype("cq"); ukey(UK_ENTER, 0, 0); CHECK(on_air); utype("left"); if (m) { Screen_Switch(&Menu); }
        n = n_inj; int off = n_tx_off; ukey(UK_ESC, 0, 0); CHECK(!on_air && n_tx_off == off + 1 && !digi[0] && n_inj == n && Screen_Current() == (m ? &Menu : &Main));
        ukey(UK_ESC, 0, 0); CHECK(n_inj == n + m && (m || !UiV2Kbd_Line()));
    }
    Screen_Switch(&Menu); ts.tune = true; on_air = 1; ukey(UK_ESC, 0, 0); CHECK(!ts.tune && !on_air && n_tune == 1);
    own_tx = true; on_air = 1; ukey(UK_ESC, 0, 0); CHECK(!own_tx && !on_air && n_tune == 1);
    /* the screens that key the radio get their own key SALIR and nothing else, also with a line left on the main screen */
    const Screen* const self[] = { &SwrAnalyzerScreen, &PropScannerScreen, &WsprBeacon_Screen, &SstvTx_Screen, &FtxScreen, &Contest_Screen };
    ts.dmod_mode = DEMOD_CW;
    for (int i = 0; i < 6; i++) {
        Screen_Switch(&Main); on_air = 0; ts.tune = false; utype("left"); CHECK(UiV2Kbd_Line());
        Screen_Switch(self[i]); on_air = 1; ts.tune = i == 0; n = n_inj; ukey(UK_ESC, 0, 0);
        CHECK(n_inj == n + 1 && inj_key == BUTTON_F5_PRESSED && !inj_hold && n_tune == 1 && ts.tune == (i == 0));
        if (self[i] == &Contest_Screen) { (void)Screen_OnKey(BUTTON_F5_PRESSED, false); CHECK(!on_air && Screen_Current() == &Contest_Screen); }
        ts.tune = false; on_air = 0;
    }
    Screen_Switch(&Main); ukey(UK_ESC, 0, 0); on_air = 0;
}

int main(int argc, char** argv)
{
    if (argc > 1) { snprintf(outdir, sizeof outdir, "%s", argv[1]); }
    test_contest(); test_adif(); test_wav(); test_memories();
    test_jtty_screen(); test_contest_screen(); test_mem_screen(); test_voice(); test_kbd(); test_texts_screen();
    printf("p13: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
