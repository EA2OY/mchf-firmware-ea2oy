/* EA2OY fork - P16: the whole FENIX interface on the PC, with the real ui_v2_app.c and every application on a
 * simulated radio. Takes a picture of each scene in the three themes and touches every point / presses every key.
 *   test_p16 shots  [scene]    pictures
 *   test_p16 touch  [scene]    <scene>.touch.ppm: green = something happened, red = taken but nothing changed; text report
 *   test_p16 keys   [scene]    text report of F1..F5, BAND, STEP and the dials
 * GPLv3. */
#include "morse_app.h"
#include "stub_radio.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "ui_v2_radio.h"
#include "ui_v2_app.h"
#include "ui_v2_kbd.h"
#include "uhsdr_keypad.h"
#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "screen.h"
#include "screen_main.h"
#include "screen_ftx.h"
#include "screen_jtty.h"
#include "screen_voice.h"
#include "sstv_tx_screen.h"
#include "listen_apps.h"
#include "digitext.h"
#include "digitext_view.h"
#include "log_storage.h"
#include "log_fs.h"
#include "log_usb.h"
#include "qso_log.h"
#include "memories.h"
#include "timesync.h"
#include "timesync_store.h"
#include "tools_screens.h"
#include "station_id.h"
#include "menu_v2.h"
#include "wefax.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* ---- the state of the whole program = the writable sections of this exe (the C library lives in a DLL) ---- */
typedef struct { uint8_t* at; size_t n; uint8_t* copy; } Sect;
#pragma section(".keep", read, write)
__declspec(allocate(".keep")) static Sect s_sect[8] = { 0 };
__declspec(allocate(".keep")) static int s_nsect = 0;
__declspec(allocate(".keep")) static int s_fails = 0;
static void state_find(void)
{
    uint8_t* base = (uint8_t*)GetModuleHandle(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (!(s[i].Characteristics & IMAGE_SCN_MEM_WRITE) || !strncmp((char*)s[i].Name, ".keep", 5)) { continue; }
        s_sect[s_nsect].at = base + s[i].VirtualAddress; s_sect[s_nsect].n = s[i].Misc.VirtualSize; s_nsect++;
    }
}
typedef struct { uint8_t* p[8]; } State;
static State state_save(void) { State st = { { 0 } }; for (int i = 0; i < s_nsect; i++) { st.p[i] = malloc(s_sect[i].n); memcpy(st.p[i], s_sect[i].at, s_sect[i].n); } return st; }
static void  state_load(const State* st) { for (int i = 0; i < s_nsect; i++) { memcpy(s_sect[i].at, st->p[i], s_sect[i].n); } }
static void  state_free(State* st) { for (int i = 0; i < s_nsect; i++) { free(st->p[i]); } }

/* ---- time ---- */
static void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 20) { Sim_Tick(20); Timesync_IsrFrames(960); UiV2_Update(); } }
static void key(uint8_t k) { (void)UiV2_OnKey(k, false); run(40); }
static void keyn(uint8_t k, int n) { while (n-- > 0) { key(k); } }
static void app(int n) { UiV2_OpenApps(); run(40); keyn(BUTTON_F3_PRESSED, n); key(BUTTON_F1_PRESSED); run(100); }

static void boot(void)
{
    LogStor_HostReset(0x20000u, 256u);
    Tsstore_MockReset();
    Timesync_Init();
    Timesync_Set(1000ull * (uint64_t)(27u * 365u + 7u + 360u - 1u) * 86400ull + 1000ull * (18u * 3600u + 31u * 60u + 5u), TSRC_CAT);
    Sim_RadioReset();
    LogFs_HostSetDir("stick/"); LogFs_HostSetPresent(true); (void)LogFs_Mount();
    (void)Log_Init();
    static const char* const c[5] = { "DL1ABC", "K1ABC", "F5ABC", "G4ABC", "I2ABC" };
    for (int i = 0; i < 5; i++) { QsoRec r; memset(&r, 0, sizeof r); r.utc_s = 851000000u + 900u * (uint32_t)i; r.freq_hz = 14075200; snprintf(r.call, sizeof r.call, "%s", c[i]); r.rst_sent = -5; r.rst_rcvd = -9; r.band = 5; (void)Log_Append(&r); }
    UiV2_Init();
    UiV2_SetCallGrid("EA1XYZ", "IN80dk");      /* not a real station */
    UiV2_SaveStationConfig();
    static const mem_t mm[3] = { { 3760000, 1, 0, false, true, "SOCORRO 80" }, { 7110000, 1, 0, false, true, "RED EA" }, { 14074000, 6, 3, false, false, "FT8 20" } };
    for (int i = 0; i < 3; i++) { (void)Mem_Write(i, &mm[i]); }
    run(300);
}

/* ---- scenes ---- */
static void sc_main(void) { }
static void sc_main_tx(void) { UiV2Radio_TxStart(); run(200); }
static void sc_main_split(void) { sim.split = 1; sim.lock = 1; sim.att = 1; ts.vfo_mem_flag = 1; run(200); }
static void sc_main_cw(void) { ts.dmod_mode = DEMOD_CW; sim.cwdec = 1; run(3500); }
static void sc_main_band(void) { UiV2_OnTouch(170, 50, false); run(60); }
static void sc_main_osd(void) { UiV2Radio_AdjustFilter(1); run(60); }
static void sc_main_toast(void) { UiV2_Toast("MENSAJE DE PRUEBA"); run(60); }
static void sc_main_oob(void) { UiV2Radio_SetFreqHz(13500000); run(3500); }
static void sc_main_cb(void) { UiV2Radio_SelectCbBand(); run(3500); }
static void sc_main_keyer(void) { ts.dmod_mode = DEMOD_CW; ts.keyer_mode.active = true; run(3500); }
static void sc_apps1(void) { UiV2_OpenApps(); run(60); }
static void sc_apps2(void) { UiV2_OpenApps(); run(60); keyn(BUTTON_F3_PRESSED, 12); }
static const struct { int8_t snr; uint16_t hz; const char* t; } k_ft[] = {
    { -3, 712, "CQ DX K1ABC FN42" }, { 5, 1204, "EA1XYZ DL1ABC JO62" }, { -12, 1533, "G4ABC ZL1ABC RF72" }, { 1, 1810, "CQ F5ABC JN18" },
    { -18, 2040, "CQ POTA EA2ABC/P IN83" }, { -8, 2311, "PY2ABC EA8ABC R-12" }, { 11, 640, "I2ABC OH2ABC RR73" }, { -21, 2502, "CQ JA1ABC PM95" } };
static void sc_ft8(void)
{
    app(0); run(400);
    ftx_decode_t d[8]; memset(d, 0, sizeof d);
    for (int i = 0; i < 8; i++) { d[i].slot_utc_s = 100; d[i].snr = k_ft[i].snr; d[i].freq_hz = k_ft[i].hz; d[i].dt_10ms = 12; snprintf(d[i].text, sizeof d[i].text, "%s", k_ft[i].t); }
    ScreenFtx_FeedDecodes(100, d, 8); run(200);
}
static void sc_ft8_qm(void) { sc_ft8(); key(BUTTON_F1_PRESSED); run(60); }
static void sc_sstv(void) { app(1); }
static void sc_faxlist(void) { app(18); }
static void sc_faxsched(void) { app(18); key(BUTTON_F3_PRESSED); }
static void sc_wefax(void) { app(18); key(BUTTON_F1_PRESSED); run(200); }
/* a map with a circle: it must be round on the screen */
static void fax_audio(int lines, bool tone)
{
    static double ph;
    float x[120];
    for (int l = 0; l < lines; l++) {
        for (int i = 0; i < 6000; i += 120) {
            for (int k = 0; k < 120; k++) {
                const double u = (i + k) / 6000.0 * 1810.0, dx = u - 905.0, dy = l - 560.0, d = sqrt(dx * dx + dy * dy);
                double f = (fabs(d - 480.0) < 6.0 || fmod(u, 226.0) < 4.0 || l % 226 < 4) ? 1500 : 2300;
                if (tone) { f = (i + k) % 40 < 20 ? 2300 : 1500; }
                ph = fmod(ph + 6.283185307179586 * f / 12000.0, 6.283185307179586);
                x[k] = (float)(0.5 * sin(ph));
            }
            Wefax_IsrRx12k(x, 120); Wefax_Step(1000000u);
        }
    }
    run(40);
}
static void sc_faxtune(void) { sc_wefax(); fax_audio(6, false); run(200); }
static void sc_faxpic(void) { sc_wefax(); key(BUTTON_F4_PRESSED); fax_audio(1120, false); }
static void sc_nvkinds(void);
static void put(const char* s) { while (*s) { DigiText_Put(*s++); } run(40); }
static void sc_navtex(void) { app(16); put("ZCZC FE45\nWARNING NR 123\nGALE FORCE 8 IN GULF OF LION\nNNNN\nZCZC DD07\nSAR: MAYDAY RELAY VESSEL SINKING\nNNNN\n"); }
static void sc_nvkinds(void) { ts.ea2oy_navtex_hide = 0x2084; sc_navtex(); key(BUTTON_F2_PRESSED); }
static void sc_cw(void) { ts.dmod_mode = DEMOD_CW; app(2); put("CQ CQ DE EA1XYZ EA1XYZ PSE K\nTU 5NN TEST\n"); }
static void sc_psk(void) { ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_BPSK; app(2); put("cq cq de dl1abc dl1abc\n"); }
static void sc_rtty(void) { ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY; app(2); put("RYRYRY CQ CQ DE EA1XYZ\n"); }
static void sc_wspr(void) { app(3); }
static void sc_swr(void) { app(4); }
static void sc_swr_run(void) { app(4); key(BUTTON_F1_PRESSED); run(3500); }
static void sc_swr_done(void) { app(4); key(BUTTON_F1_PRESSED); run(15000); }
static void sc_prop(void) { app(5); }
static void sc_sun(void) { app(6); }
static void sc_wiz(void) { app(7); }
static void sc_log(void) { app(8); }
static void sc_jtty(void) { app(9); }
static void sc_contest(void) { app(10); }
static void sc_mem(void) { app(11); }
static void sc_wsprrx(void) { app(12); }
static void sc_ibp(void) { app(13); }
static void sc_dsc(void) { app(14); }
static void sc_texts(void) { ts.dmod_mode = DEMOD_CW; app(15); }
static void sc_sstvtx(void) { app(17); }
static void sc_voice(void) { VoiceScreen_Open(&MainScreen); run(60); }
static void sc_menu(void) { UiV2_OpenMenu(); run(60); }
static void sc_menu2(void) { UiV2_OpenMenu(); run(60); key(BUTTON_F3_PRESSED); }
static void sc_qm_ssb(void) { UiV2_OpenQuickMenu(); run(60); }
static void sc_qm_cw(void) { ts.dmod_mode = DEMOD_CW; run(40); UiV2_OpenQuickMenu(); run(60); }
static void sc_qm_digi(void) { ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY; run(40); UiV2_OpenQuickMenu(); run(60); }
static void sc_qm_sstv(void) { ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_SSTV; run(40); UiV2_OpenQuickMenu(); run(60); }
static void sc_call(void) { UiV2_OpenCallGridEditor(false, NULL); run(60); }
static void sc_grid(void) { UiV2_OpenCallGridEditor(true, NULL); run(60); }

static void morse_cfg(void) { ts.ea2oy_morse[0] = 0x120A; ts.ea2oy_morse[1] = 0x118; ts.ea2oy_morse[5] = 4210; }
static void sc_morse(void) { morse_cfg(); app(19); }
static void sc_morse_let(void) { sc_morse(); key(BUTTON_F1_PRESSED); run(900); }
static void sc_morse_call(void) { sc_morse(); keyn(BUTTON_F3_PRESSED, 3); key(BUTTON_F1_PRESSED); run(900); (void)MorseApp_OnUsbKey(0, 'e'); (void)MorseApp_OnUsbKey(0, 'a'); run(40); }
static void sc_morse_bad(void) { sc_morse_call(); key(BUTTON_F3_PRESSED); run(40); }
static void sc_morse_pile(void) { sc_morse(); keyn(BUTTON_F3_PRESSED, 4); key(BUTTON_F1_PRESSED); run(900); }
static void sc_morse_set(void) { sc_morse(); key(BUTTON_F4_PRESSED); }
static void sc_morse_res(void) { sc_morse_bad(); key(BUTTON_F5_PRESSED); }

/* the trainer played by ear: the sound is decoded and what is heard is typed */
static int morse_game(int game, int n, int* heard_ms)
{
    int good = 0;
    sc_morse(); keyn(BUTTON_F3_PRESSED, game); key(BUTTON_F1_PRESSED);
    for (int q = 0; q < n; q++) {
        char el[8] = "", word[16] = ""; int hi = 0, lo = 0, dot = 57600 / (18 + (game ? good : 0)), started = 0, best = 0; float pk = 0.0f;
        for (int ms = 0; ms < 20000; ms++) {
            float b[48];
            if (ms % 20 == 0) { run(20); }
            if (!Morse_Isr(b, 48)) { return -1; }
            pk = 0.0f; for (int i = 0; i < 48; i++) { if (fabsf(b[i]) > pk) { pk = fabsf(b[i]); } }
            if (pk > 8000.0f) { return -2; }
            if (pk > 3000.0f) { if (lo) { lo = 0; } hi += 48; started = 1; continue; }
            if (hi) { if (strlen(el) < 6) { strcat(el, hi > dot * 2 ? "-" : "."); } if (hi > best) { best = hi; } if (hi < dot * 2) { *heard_ms = hi / 48; } hi = 0; }
            lo += 48;
            if (started && lo > dot * 2 && el[0]) {
                for (const char* c = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/.,?"; *c; c++) { if (!strcmp(Morse_Code(*c), el)) { char x[2] = { *c, 0 }; strcat(word, x); } }
                el[0] = 0;
            }
            if (started && lo > dot * 9) { break; }
        }
        for (const char* c = word; *c; c++) { (void)MorseApp_OnUsbKey(0, *c); }
        if (game) { (void)MorseApp_OnUsbKey(0x28, 0); }
        const uint16_t* fb = Sim_Framebuffer(); int green = 0;
        for (int y = 61; y < 75; y++) { for (int x = 60; x < 260; x++) { if (fb[y * SIM_W + x] == Gfx_Theme()->ok) { green++; } } }
        good += green > 10; if (green <= 10) { printf("  %d: heard \"%s\"\n", q, word); }
        run(400);
    }
    return good;
}
static int morse_test(void)
{
    static const char* const nm[4] = { "letters", "groups", "words", "calls" };
    int bad = 0;
    State st = state_save();
    for (int g = 0; g < 4; g++) { state_load(&st); boot(); int ms = 0; const int r = morse_game(g, 12, &ms); printf("morse %s: %d/12 heard and right, dot %d ms\n", nm[g], r, ms); bad += r != 12; }
    state_load(&st); state_free(&st); boot(); sim.tx_dis = 1; sc_morse_pile(); bad += sim.tx_dis != 17; run(182000); bad += strcmp(Screen_Current()->name, "MORSE") != 0;
    key(BUTTON_F5_PRESSED); key(BUTTON_F5_PRESSED); { float b[8]; bad += Morse_Isr(b, 8) || Screen_Current() != &MainScreen || sim.tx_dis != 1; }
    printf("morse: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
/* the same in the other two panels */
static void panel(uint8_t n) { ts.ea2oy_panel = n; MainScreen_SetPanel(n); run(3500); }
static void sc_pn_main(void) { panel(1); sc_main(); }
static void sc_pn_main_tx(void) { panel(1); sc_main_tx(); }
static void sc_pn_main_split(void) { panel(1); sc_main_split(); }
static void sc_pn_main_cw(void) { panel(1); sc_main_cw(); }
static void sc_pn_main_band(void) { panel(1); sc_main_band(); }
static void sc_pn_main_osd(void) { panel(1); sc_main_osd(); }
static void sc_pn_main_oob(void) { panel(1); sc_main_oob(); }
static void sc_pn_main_keyer(void) { panel(1); sc_main_keyer(); }
static void sc_pr_main(void) { panel(2); sc_main(); }
static void sc_pr_main_tx(void) { panel(2); sc_main_tx(); }
static void sc_pr_main_split(void) { panel(2); sc_main_split(); }
static void sc_pr_main_cw(void) { panel(2); sc_main_cw(); }
static void sc_pr_main_band(void) { panel(2); sc_main_band(); }
static void sc_pr_main_osd(void) { panel(2); sc_main_osd(); }
static void sc_pr_main_oob(void) { panel(2); sc_main_oob(); }
static void sc_pr_main_keyer(void) { panel(2); sc_main_keyer(); }

typedef struct { const char* name; void (*open)(void); } Scene;
#define S(n) { #n, sc_##n }
static const Scene k_sc[] = { S(main), S(main_tx), S(main_split), S(main_cw), S(main_band), S(main_osd), S(main_toast), S(main_oob), S(main_cb), S(main_keyer),
    S(apps1), S(apps2), S(ft8), S(ft8_qm), S(sstv), S(sstvtx), S(faxlist), S(faxsched), S(wefax), S(faxtune), S(faxpic), S(nvkinds), S(navtex), S(cw), S(psk), S(rtty), S(wspr), S(swr), S(swr_run), S(swr_done), S(prop), S(sun), S(wiz),
    S(log), S(jtty), S(contest), S(mem), S(wsprrx), S(ibp), S(dsc), S(texts), S(voice), S(menu), S(menu2), S(qm_ssb), S(qm_cw), S(qm_digi), S(qm_sstv), S(call), S(grid), S(morse), S(morse_let), S(morse_call), S(morse_bad), S(morse_pile), S(morse_set), S(morse_res), S(pn_main), S(pn_main_tx), S(pn_main_split), S(pn_main_cw), S(pn_main_band), S(pn_main_osd), S(pn_main_oob), S(pn_main_keyer), S(pr_main), S(pr_main_tx), S(pr_main_split), S(pr_main_cw), S(pr_main_band), S(pr_main_osd), S(pr_main_oob), S(pr_main_keyer) };
#define NSC ((int)(sizeof k_sc / sizeof k_sc[0]))

/* ---- what an input did ---- */
typedef struct { bool taken, effect; char what[90]; } Res;
static void settle(void) { for (int i = 0; i < 4; i++) { Sim_Tick(20); Timesync_IsrFrames(960); UiV2_Update(); } }
static Res judge(bool taken, const uint16_t* ref, uint32_t calls0, const Screen* scr0)
{
    
    
    Res r = { taken, false, "" };
    int n = 0, x0 = 999, y0 = 999, x1 = -1, y1 = -1;
    const uint16_t* fb = Sim_Framebuffer();
    for (int i = 0; i < SIM_W * SIM_H; i++) { if (fb[i] != ref[i]) { n++; const int x = i % SIM_W, y = i / SIM_W; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } }
    r.effect = n > 0 || sim.calls != calls0 || Screen_Current() != scr0;
    if (Screen_Current() != scr0)     { snprintf(r.what, sizeof r.what, "-> %s", Screen_Current()->name); }
    else if (sim.calls != calls0)     { snprintf(r.what, sizeof r.what, "%s", sim.last); }
    else if (n)                       { snprintf(r.what, sizeof r.what, "draws %d..%d,%d..%d", x0, x1, y0, y1); }
    return r;
}

#define G 8
static void touch_map(const Scene* sc)
{
    State st = state_save();
    const uint32_t c0 = sim.calls; const Screen* s0 = Screen_Current();
    uint16_t* pic = malloc(SIM_W * SIM_H * 2); memcpy(pic, Sim_Framebuffer(), SIM_W * SIM_H * 2);
    settle();
    uint16_t* ref = malloc(SIM_W * SIM_H * 2); memcpy(ref, Sim_Framebuffer(), SIM_W * SIM_H * 2);
    const uint32_t c1 = sim.calls;
    (void)c0;
    uint8_t* map = calloc(2, (SIM_W / G) * (SIM_H / G));
    char (*last)[90] = calloc(2 * (SIM_W / G) * (SIM_H / G), 90);
    for (int h = 0; h < 2; h++) {
        for (int gy = 0; gy < SIM_H / G; gy++) {
            for (int gx = 0; gx < SIM_W / G; gx++) {
                state_load(&st);
                const bool t = UiV2_OnTouch(gx * G + G / 2, gy * G + G / 2, h != 0);
                settle();
                const Res r = judge(t, ref, c1, s0);
                const int k = h * (SIM_W / G) * (SIM_H / G) + gy * (SIM_W / G) + gx;
                map[k] = r.effect ? 2 : r.taken ? 1 : 0;
                memcpy(last[k], r.effect ? r.what : r.taken ? "TAKEN, NOTHING" : "", 90);
            }
        }
    }
    state_load(&st); state_free(&st);
    for (int h = 0; h < 2; h++) {
        /* list of rectangles with the same result */
        printf("== %s %s\n", sc->name, h ? "LONG" : "short");
        uint8_t* seen = calloc(1, (SIM_W / G) * (SIM_H / G));
        for (int gy = 0; gy < SIM_H / G; gy++) {
            for (int gx = 0; gx < SIM_W / G; gx++) {
                const int b = h * (SIM_W / G) * (SIM_H / G);
                if (seen[gy * (SIM_W / G) + gx] || !map[b + gy * (SIM_W / G) + gx]) { continue; }
                const char* w = last[b + gy * (SIM_W / G) + gx];
                int x1 = gx, y1 = gy;
                while (x1 + 1 < SIM_W / G && !seen[gy * (SIM_W / G) + x1 + 1] && !strcmp(last[b + gy * (SIM_W / G) + x1 + 1], w)) { x1++; }
                for (bool ok = true; ok && y1 + 1 < SIM_H / G; ) { for (int x = gx; x <= x1; x++) { if (seen[(y1 + 1) * (SIM_W / G) + x] || strcmp(last[b + (y1 + 1) * (SIM_W / G) + x], w)) { ok = false; } } if (ok) { y1++; } }
                for (int y = gy; y <= y1; y++) { for (int x = gx; x <= x1; x++) { seen[y * (SIM_W / G) + x] = 1; } }
                printf("  x%3d-%3d y%3d-%3d %s\n", gx * G, x1 * G + G - 1, gy * G, y1 * G + G - 1, w);
            }
        }
        free(seen);
        char fn[80]; snprintf(fn, sizeof fn, "%s.%s.ppm", sc->name, h ? "long" : "touch");
        FILE* f = fopen(fn, "wb"); fprintf(f, "P6\n%d %d\n255\n", SIM_W, SIM_H);
        for (int i = 0; i < SIM_W * SIM_H; i++) {
            const uint16_t p = pic[i]; int c[3] = { (p >> 11) << 3, ((p >> 5) & 63) << 2, (p & 31) << 3 };
            const int m = map[h * (SIM_W / G) * (SIM_H / G) + (i / SIM_W / G) * (SIM_W / G) + (i % SIM_W) / G];
            if (m == 2) { c[1] = c[1] / 2 + 90; } if (m == 1) { c[0] = c[0] / 2 + 120; }
            unsigned char o[3] = { (unsigned char)(c[0] > 255 ? 255 : c[0]), (unsigned char)(c[1] > 255 ? 255 : c[1]), (unsigned char)c[2] }; fwrite(o, 1, 3, f);
        }
        fclose(f);
    }
    free(pic); free(ref); free(map); free(last);
}

static void key_report(const Scene* sc)
{
    static const struct { const char* n; uint8_t k; } ks[] = { { "F1", BUTTON_F1_PRESSED }, { "F2", BUTTON_F2_PRESSED }, { "F3", BUTTON_F3_PRESSED }, { "F4", BUTTON_F4_PRESSED },
        { "F5", BUTTON_F5_PRESSED }, { "BAND+", BUTTON_BNDP_PRESSED }, { "BAND-", BUTTON_BNDM_PRESSED } };
    State st = state_save();
    const Screen* s0 = Screen_Current();
    settle();
    uint16_t* ref = malloc(SIM_W * SIM_H * 2); memcpy(ref, Sim_Framebuffer(), SIM_W * SIM_H * 2);
    const uint32_t c1 = sim.calls;
    printf("== %s\n", sc->name);
    for (int i = 0; i < 7 + 6; i++) {
        for (int h = 0; h < (i < 7 ? 2 : 1); h++) {
            state_load(&st);
            const int e = 1 + (i - 7) / 2, d = ((i - 7) & 1) ? 1 : -1;
            const bool t = i < 7 ? UiV2_OnKey(ks[i].k, h != 0) : UiV2_OnEnc((uint8_t)e, d); settle();
            const Res r = judge(t, ref, c1, s0);
            if (i < 7) { printf("  %s%s:", ks[i].n, h ? "L" : ""); } else { printf("  %s%+d:", e == 3 ? "DIAL" : e == 1 ? "ENC2" : "ENC3", d); }
            printf("%s", r.effect ? r.what : r.taken ? "**NOTHING**" : "native");
        }
        if (i == 4 || i == 12) { printf("\n"); }
    }
    state_load(&st); state_free(&st); free(ref);
}

int main(int argc, char** argv)
{
    const char* what = argc > 1 ? argv[1] : "shots"; const char* only = argc > 2 ? argv[2] : "";
    int part = 0, parts = 1;                                       /* "2/6": this process does one scene of each six */
    if (strchr(only, '/')) { sscanf(only, "%d/%d", &part, &parts); only = ""; }
    CreateDirectoryA("stick", NULL);
    state_find();
    if (!strcmp(what, "morse")) { return morse_test() ? 1 : 0; }
    State st = state_save();
    for (int i = 0; i < NSC; i++) {
        if ((*only && strcmp(only, k_sc[i].name)) || i % parts != part % parts) { continue; }
        for (int th = 0; th < (!strcmp(what, "shots") ? 3 : 1); th++) {
            state_load(&st);
            boot(); UiV2Radio_SetUiTheme((uint8_t)th); MainScreen_Invalidate(); run(60);
            k_sc[i].open();
            if (!strcmp(what, "shots")) { char fn[80]; snprintf(fn, sizeof fn, "%s.%d.ppm", k_sc[i].name, th); (void)Sim_WritePPM(fn); }
            else if (!strcmp(what, "touch")) { touch_map(&k_sc[i]); }
            else { key_report(&k_sc[i]); }
        }
        fflush(stdout);
    }
    return s_fails ? 1 : 0;
}
