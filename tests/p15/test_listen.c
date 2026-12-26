/* EA2OY fork - the receive-only screens (WSPR RX, beacons, DSC) with their real decoders and a simulated radio. GPLv3. */
#include "uhsdr_board.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "lcd_sim.h"
#include "listen_apps.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_keypad.h"
#include "overlay.h"
#include "timesync.h"
#include "digitext.h"
#include "digitext_view.h"
#include "ibp.h"
#include "wspr.h"
#include "wspr_rx.h"
#include "cw2.h"
#include "navtex.h"
#include "psk_afc.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static void save(const char* n) { char p[80]; snprintf(p, sizeof p, "%s.ppm", n); CHECK(Sim_WritePPM(p) == 0); }

stub_ts_t ts;
static uint64_t now = 0;                 /* ms */
static uint32_t dial = 14100000u;
static int      saved, restored;
static uint8_t  owner;
static uint64_t ccm[4096], sram[5120];
static const Screen Main = { .name = "main" };
const Screen WsprBeacon_Screen = { .name = "tx" };
uint64_t Timesync_NowMs(void) { return now; }
tsrc_t   Timesync_Source(void) { return TSRC_FT8; }
uint32_t UiV2Radio_NowMs(void) { return (uint32_t)now; }
uint32_t UiV2Radio_NowUs(void) { static uint32_t u; return u += 3000u; }
void     UiV2Radio_SetFreqHz(uint32_t f) { dial = f; }
void     UiV2Radio_SaveAndEnterDigiMode(uint8_t m, uint32_t f) { CHECK(m == UIV2_DIGI_LISTEN); dial = f; saved++; }
void     UiV2Radio_RestoreSavedMode(void) { restored++; }
void     UiV2_ReturnToMain(void) { Screen_Switch(&Main); }
const char* UiV2_GetGrid(void) { return "IN91"; }
void* Overlay_Acquire(uint8_t o, uint32_t* b) { owner = o; *b = 32768u; return ccm; }
void  Overlay_Release(uint8_t o) { CHECK(o == owner); owner = 0; }
uint8_t Overlay_Owner(void) { return owner; }
void* Overlay_GetFtxSram(uint32_t* b) { *b = 40960u; return sram; }
float Cw2_ToneHz(void) { return 700.0f; } bool Cw2_IsLocked(void) { return false; } float Cw2_Wpm(void) { return 0; } float Cw2_Snr(void) { return 0; }
void Cw2_Hold(bool h) { (void)h; } int Cw2_GetEnvelope(uint8_t* o, int n) { memset(o, 0, (size_t)n); return n; }
void Navtex_Hold(bool h) { (void)h; } int Navtex_TuningOffsetHz(void) { return 0; } float Navtex_Snr(void) { return 0; } bool Navtex_IsLocked(void) { return false; }
void PskAfc_Hold(bool h) { (void)h; } float PskAfc_Baud(void) { return 0; } int PskAfc_TuningOffsetHz(void) { return 0; } float PskAfc_Snr(void) { return 0; } bool PskAfc_IsLocked(void) { return false; }

static uint64_t rs = 99;
static float noise(void) { float s = 0; for (int i = 0; i < 6; i++) { rs = rs * 6364136223846793005ull + 1442695040888963407ull; s += (float)(rs >> 40) / 16777216.0f - 0.5f; } return s * 1.414f; }

/* what is on the air: function of the time in samples from 0 h */
static float (*air)(uint64_t n);
static void run(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 10u) {
        float x[8];
        for (int b = 0; b < 15; b++) {
            for (int i = 0; i < 8; i++) { x[i] = 300.0f * (noise() + (air ? air(now * 12u + (uint64_t)(b * 8 + i)) : 0.0f)); }
            Listen_IsrRx12k(x, 8);
        }
        now += 10u;
        if (DscApp_IsOpen()) { DscApp_Step(dial); }
        Screen_Update();
    }
}

/* four WSPR stations, in every slot */
static uint8_t sym[4][WSPR_SYMBOL_COUNT];
static double ph[4];
static float air_wspr(uint64_t n)
{
    static const float hz[4] = { 1420.3f, 1465.0f, 1511.7f, 1580.0f }, a[4] = { 0.6f, 0.15f, 0.08f, 0.3f };
    const uint32_t at = (uint32_t)(n % 1440000u);
    float v = 0.0f;
    if (at < 12000u || at >= 12000u + 162u * 8192u) { return 0.0f; }
    for (int k = 0; k < 4; k++) {
        ph[k] += (hz[k] + (sym[k][(at - 12000u) / 8192u] - 1.5f) * 1.46484375f) / 12000.0;
        if (ph[k] > 1.0) { ph[k] -= 1.0; }
        v += a[k] * sinf((float)ph[k] * 6.2831853f);
    }
    return v;
}

/* OH2B (13) and CS3B (14), when it is their turn on the band that is tuned */
static float air_ibp(uint64_t n)
{
    static const char* const m[2] = { "--- .... ..--- -...", "-.-. ... ...-- -..." };
    const uint32_t s = (uint32_t)(n / 12000u % 180u);
    for (uint32_t b = 0; b < IBP_BANDS; b++) {
        if (dial + 1000u != Ibp_Hz[b]) { continue; }
        const uint32_t k = Ibp_Turn(s, b);
        if (k < 13u || k > 14u) { return 0.0f; }
        uint32_t at = (uint32_t)(n % 120000u) / 654u;          /* dots of 54.5 ms: 22 words per minute */
        const char* c = m[k - 13u];
        for (; *c; c++) {
            const uint32_t on = *c == '-' ? 3u : *c == '.' ? 1u : 0u, len = *c == ' ' ? 2u : on + 1u;
            if (at < len) { return at < on ? 0.8f * sinf(6.2831853f * (float)(n % 12u) / 12.0f) : 0.0f; }
            at -= len;
        }
    }
    return 0.0f;
}

/* a distress call on DSC, 3 s after `from`: 100 baud, the character and its repetition five places later */
static uint64_t from;
static uint8_t  dbit[1000];
static uint32_t dn;
static double   dph;
static void dsc_char(int v)
{
    int zeros = 7;
    for (int k = 0; k < 7; k++) { dbit[dn++] = (uint8_t)(v >> k & 1); zeros -= v >> k & 1; }
    for (int k = 2; k >= 0; k--) { dbit[dn++] = (uint8_t)(zeros >> k & 1); }
}
static void dsc_make(const int* msg, int n)
{
    int s[40], k = 0, x = 0;
    s[k++] = msg[0];
    for (int i = 0; i < n; i++) { s[k++] = msg[i]; x ^= msg[i]; }
    s[k++] = x; s[k++] = msg[n - 1]; s[k++] = msg[n - 1];
    for (int i = 0; i < 6 + k; i++) { dsc_char(i < 6 ? 125 : s[i - 6]); dsc_char(i < 8 ? 111 - i : s[i - 8]); }
}
static float air_dsc(uint64_t n)
{
    if (n < from + 36000u || (n - from - 36000u) / 120u >= dn) { return 0.0f; }
    dph += (1700.0 + (dbit[(n - from - 36000u) / 120u] ? -85.0 : 85.0)) / 12000.0;
    dph -= floor(dph);
    return 1.5f * sinf((float)dph * 6.2831853f);
}

int main(void)
{
    static const char* const who[4][2] = { { "K1ABC", "FN42" }, { "G4XYZ", "IO91" }, { "VK3QQ", "QF22" }, { "EA8XY", "IL18" } };
    for (int k = 0; k < 4; k++) { CHECK(Wspr_Encode(who[k][0], who[k][1], 23 + 7 * (k & 1), sym[k])); }
    Gfx_SetTheme(GFX_THEME_DARK);
    ListenApps_RegisterTouch();
#if PART == 1
    WsprRxApp_SetDial(14095600u);
    now = 86400000ull * 20000u + 50400000u - 15000u;             /* 13:59:45 */
    air = air_wspr;
    Screen_Switch(&WsprRx_Screen);
    CHECK(owner == OVL_FTX && dial == 14095600u);
    run(20000);
    CHECK(WsprRx_State() == WSPR_RX_LISTENING);
    run(113000);
    save("wspr_rx");
    run(117000);                                                 /* the next slot is heard too */
    save("wspr_rx2");
    CHECK(Screen_OnKey(BUTTON_F2_PRESSED, false));               /* hopping: another band in the next slot */
    run(14000);
    CHECK(dial == 18104600u && WsprRx_State() == WSPR_RX_LISTENING);
    WsprRxApp_BandChanged(7038600u);
    CHECK(WsprRx_State() == WSPR_RX_IDLE);
    CHECK(Screen_OnKey(BUTTON_F5_PRESSED, false));
    CHECK(owner == 0 && saved == 1 && restored == 1 && Screen_Current() == &Main);
#elif PART == 2
    now = 86400000ull * 20000u + 50400000u + 500000u - 3000u;     /* the turns of CS3B and OH2B come at both ends */
    air = air_ibp;
    Screen_Switch(&Ibp_Screen);
    CHECK(owner == OVL_FTX);
    run(400000);
    save("ibp");
    CHECK(Screen_OnKey(BUTTON_F1_PRESSED, false));               /* one band, and stays there */
    const uint32_t d = dial;
    run(60000);
    CHECK(dial == d);
    CHECK(Screen_OnKey(BUTTON_F5_PRESSED, false));
    CHECK(owner == 0 && restored == 1);
#else
    static const int sos[] = { 112, 22, 41, 23, 45, 60, 100, 14, 32, 10, 8, 24, 12, 34, 100, 127 };
    dsc_make(sos, 16);
    now = 86400000ull * 20000u + 50400000u;
    from = now * 12u;
    air = air_dsc;
    CHECK(DscApp_Open(8412800u) && owner == OVL_FTX && dial == 8412800u);
    DigiTextView_SetFonts(&Gfx_Font10, &Gfx_Font12);
    DigiTextView_Init(DTV_MODE_DSC);
    Screen_Switch(&DigiTextView_Screen);
    run(16000);
    char l[DTV_VIS_LINES][DTV_LINE_CAP], shown[DTV_VIS_LINES * DTV_LINE_CAP] = "";
    const int nl = DigiTextView_GetVisibleLines(l);
    for (int i = 0; i < nl; i++) { strcat(shown, l[i]); strcat(shown, "\n"); }
    CHECK(strstr(shown, "8414.5 kHz") && strstr(shown, "SOCORRO: INCENDIO") && strstr(shown, "DE BARCO 224123456"));
    dial = 2185800u;
    run(5000);
    save("dsc");
    DscApp_Close(); DscApp_Close();
    CHECK(owner == 0 && restored == 1 && !DscApp_IsOpen());
#endif
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
