/* EA2OY fork - JTTY screen. GPLv3.
 *
 *   F1  CQ (or CALL in S&P): sends "CQ <me> CQ" / "<me>"        F4  RUN <-> S&P; held: "AGN?"
 *   F2  exchange: "<dx> 599 <nr>" / "599 <nr>"                  F5  leaves; on air, stops the transmission
 *   F3  TU: logs the QSO, next number and "TU <me> CQ" (S&P: only logs)
 *   knob / ENC2: message list, ENC3: TX tone, touch: list, spectrum, header. USB keyboard: free text, Enter sends.
 *
 * Nothing is sent without a key press, and nothing at all without a callsign. */
#include "screen_jtty.h"
#include "jtty.h"
#include "contest.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "log_util.h"
#include "menu_v2.h"
#include "overlay.h"
#include "qso_log.h"
#include "station_id.h"
#include "text_edit.h"
#include "timesync.h"
#include "timesync_util.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

#define Y_SPEC    18
#define H_SPEC    26
#define Y_LIST    46
#define ROW_H     14
#define ROWS      10
#define Y_INFO    188
#define Y_NEXT    203
#define TX_STEP   10
#define NEAR_HZ   60

static struct {
    bool     open;
    bool     dirty;                         /* full redraw */
    bool     dirty_list, dirty_info, dirty_hdr;
    bool     snp;                           /* search and pounce */
    bool     follow;                        /* the selection stays on the newest line */
    int      sel, first;
    uint32_t sel_id;                        /* the selection follows its message when old lines drop out */
    uint16_t tx_hz;
    uint32_t dial, freq;
    char     dx[12];
    uint16_t dx_hz;
    char     rx_exch[5];
    bool     logged;                        /* this dx is already in the log: no second record */
    char     typed[JTTY_MAX_CHARS + 1];
    char     sending[JTTY_MAX_CHARS + 1];
    bool     keyed, seen_tx;
    uint32_t start_ms;
    char     msg[34];
    uint32_t spec_seq, spec_ms, last_sec;
    uint32_t seen[24];                      /* ids of the finished lines already examined for an answer */
    uint8_t  seen_n;
} S = { .tx_hz = 1500u, .follow = true };

/* ---------------------------------------------------------------- text */

bool JttyScreen_FindCall(const char* text, const char* my_call, char out[12])
{
    char w[12], alt[12] = "";
    bool found = false;
    for (const char* p = text; *p;) {
        const size_t n = strcspn(p, " ");
        if (n >= 3u && n < sizeof(w)) {
            memcpy(w, p, n);
            w[n] = '\0';
            if (strcmp(w, my_call) != 0) {
                if (Jtty_IsStdCall(w)) { strcpy(out, w); found = true; }        /* the last one: "TU NOW K1ABC" */
                else if (strchr(w, '/') && Station_CallValid(w)) { strcpy(alt, w); }
            }
        }
        p += n;
        while (*p == ' ') { p++; }
    }
    if (!found && alt[0]) { strcpy(out, alt); found = true; }
    return found;
}

bool JttyScreen_FindExchange(const char* text, char out[5])
{
    const char* p = strstr(text, "599 ");
    if (!p || (p != text && p[-1] != ' ')) { return false; }
    p += 4;
    const size_t n = strcspn(p, " ");
    if (n < 1u || n > 4u) { return false; }
    memcpy(out, p, n);
    out[n] = '\0';
    return true;
}

static void say(const char* m)
{
    snprintf(S.msg, sizeof(S.msg), "%s", m);
    S.dirty_info = true;
}

static uint32_t utc_now(void)
{
    return Timesync_Source() == TSRC_NONE ? 0u : (uint32_t)(Timesync_NowMs() / 1000u);
}

static void set_dx(const char* call, uint16_t hz)
{
    if (strcmp(S.dx, call) != 0) {
        snprintf(S.dx, sizeof(S.dx), "%s", call);
        S.rx_exch[0] = '\0';
        S.logged = false;
    }
    S.dx_hz = hz;
    S.dirty_info = true;
}

/* ---------------------------------------------------------------- transmit */

static void tx_end(void)
{
    if (!S.keyed) { return; }
    S.keyed = false;
    Jtty_TxKill();
    UiV2Radio_TxStop();
    Jtty_RxReset();                         /* the audio before and after the transmission is not continuous */
    S.dirty_hdr = S.dirty_info = true;
}

static bool tx_send(const char* text)
{
    if (S.keyed) { return false; }
    if (!Station_CallValid(UiV2_GetCallsign())) {
        UiV2_OpenCallGridEditor(false, &Jtty_Screen);
        return false;
    }
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    if (!UiV2Radio_IsTxAllowed(snap.freq_hz)) { say("TX no permitida aqui"); return false; }
    if (!Jtty_TxPrepare(text, JTTY_PROF_NONE, S.tx_hz)) { say("Mensaje no valido"); return false; }
    if (!Jtty_TxStart()) { return false; }
    snprintf(S.sending, sizeof(S.sending), "%s", text);
    Jtty_AddLine(text, S.tx_hz, utc_now());
    S.msg[0] = '\0';
    S.keyed = true;
    S.seen_tx = false;
    S.start_ms = UiV2Radio_NowMs();
    S.dirty_hdr = S.dirty_info = S.dirty_list = true;
    UiV2Radio_TxStart();                    /* the generator is armed already: it starts with 100 ms of silence */
    return true;
}

static void send_cq(void)
{
    char b[40];
    snprintf(b, sizeof(b), S.snp ? "%s" : "CQ %s CQ", UiV2_GetCallsign());
    (void)tx_send(b);
}

static void send_exchange(void)
{
    char x[CONTEST_TEXT_LEN + 1], b[40];
    Contest_Exchange(x, false);
    if (S.snp)          { snprintf(b, sizeof(b), "599 %s", x); }
    else if (S.dx[0])   { snprintf(b, sizeof(b), "%s 599 %s", S.dx, x); }
    else                { say("Elige antes una estacion"); return; }
    (void)tx_send(b);
}

static bool log_qso(void)
{
    if (!S.dx[0]) { say("No hay QSO que guardar"); return false; }
    if (S.logged) { return true; }
    QsoRec r;
    memset(&r, 0, sizeof(r));
    r.utc_s = (uint32_t)(Timesync_NowMs() / 1000u);
    r.freq_hz = S.freq + S.tx_hz;
    memcpy(r.call, S.dx, strlen(S.dx));
    r.mode = QM_JTTY;
    r.band = Log_BandFromHz(S.freq);
    r.time_src = (uint8_t)Timesync_Source();
    r.flags = QSOF_CONTEST;
    memcpy(r.grid, S.rx_exch, strlen(S.rx_exch));
    Qso_SetSentSerial(&r, Contest_Get()->use_text ? 0u : Contest_Get()->serial);
    if (Log_AppendEx(&r) != LOGERR_OK) { say("LOG: no se pudo guardar"); return false; }
    UiV2_MarkWorked(S.dx, r.band, QM_JTTY);
    Contest_Advance();
    S.logged = true;
    char b[34];
    snprintf(b, sizeof(b), "%s al log%s", S.dx, r.time_src <= (uint8_t)TSRC_EEPROM_EST ? " (hora sin ajustar)" : "");
    say(b);
    S.dirty_hdr = S.dirty_list = true;
    return true;
}

static void send_tu(void)
{
    /* without a callsign nothing is logged either: the QSO could not have taken place */
    if (!Station_CallValid(UiV2_GetCallsign())) { UiV2_OpenCallGridEditor(false, &Jtty_Screen); return; }
    if (S.keyed || !log_qso() || S.snp) { return; }
    char b[40], keep[34];
    strcpy(keep, S.msg);
    snprintf(b, sizeof(b), "TU %s CQ", UiV2_GetCallsign());
    if (tx_send(b)) {
        say(keep);
        S.dx[0] = S.rx_exch[0] = '\0';
    }
}

/* ---------------------------------------------------------------- drawing */

static void draw_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[24];
    Gfx_Fill(0, 0, GFX_SCR_W, 18, t->panel);
    int x = 3;
    x += Widget_PillState(x, 2, 14, "JTTY", &Gfx_Font10, WPILL_ACCENT, t->panel) + 4;
    x += Widget_PillState(x, 2, 14, S.snp ? "S&P" : "RUN", &Gfx_Font10, WPILL_ON, t->panel) + 5;
    snprintf(b, sizeof(b), "%lu.%03lu.%02lu", (unsigned long)(S.freq / 1000000u),
             (unsigned long)((S.freq / 1000u) % 1000u), (unsigned long)((S.freq / 10u) % 100u));
    Gfx_TextFixedField(x, 3, 74, b, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
    char ex[CONTEST_TEXT_LEN + 1];
    Contest_Exchange(ex, false);
    snprintf(b, sizeof(b), "NR %s", ex);
    Gfx_TextFixedField(x + 78, 3, 66, b, &Gfx_Font10, t->accent, t->panel, GFX_ALIGN_LEFT);
    if (Timesync_Source() != TSRC_NONE) {
        tsu_civil_t c;
        Tsu_MsToCivil(Timesync_NowMs(), &c);
        snprintf(b, sizeof(b), "%02u:%02uZ", (unsigned)c.hour, (unsigned)c.min);
    } else {
        snprintf(b, sizeof(b), "--:--Z");
    }
    Gfx_TextFixedField(236, 3, 42, b, &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_LEFT);
    Widget_PillState(GFX_SCR_W - 34, 2, 14, S.keyed ? " TX " : " RX ", &Gfx_Font10, S.keyed ? WPILL_ALERT : WPILL_OK, t->panel);
    S.dirty_hdr = false;
}

static int hz_to_x(int hz)  { return ((hz - JTTY_F_MIN_HZ) * 128) / 1000; }       /* 2 px per 15.625 Hz */

static void draw_spectrum(void)
{
    const GfxTheme* t = Gfx_Theme();
    uint16_t line[GFX_SCR_W];
    const uint8_t* s = Jtty_Spectrum(NULL);
    if (!s) { return; }
    int lo = 255;
    for (int i = 4; i < JTTY_BINS - 4; i++) { if (s[i] < lo) { lo = s[i]; } }
    const int x0 = hz_to_x(S.tx_hz) - 1, x1 = x0 + 14;
    const int d0 = S.dx[0] ? hz_to_x(S.dx_hz) + 6 : -1;
    for (int y = 0; y < H_SPEC; y++) {
        const int level = lo + 4 + (H_SPEC - 1 - y) * 2;        /* 1 dB per line */
        for (int i = 0; i < JTTY_BINS; i++) {
            uint16_t c = (s[i] >= level) ? t->accent : t->panel_alt;
            const int x = 2 * i;
            if (x >= x0 && x <= x1 && s[i] < level) { c = Gfx_Blend16(t->tx, t->panel_alt, 6u); }
            line[x] = line[x + 1] = c;
        }
        if (x0 >= 0 && x0 < GFX_SCR_W) { line[x0] = t->tx; }
        if (x1 >= 0 && x1 < GFX_SCR_W) { line[x1] = t->tx; }
        if (d0 >= 0 && d0 < GFX_SCR_W && y < 5) { line[d0] = t->ok; }
        Gfx_Blit(0, Y_SPEC + y, GFX_SCR_W, 1, line);
    }
}

/* the end of the text when it does not fit: that is where a message in progress grows */
static const char* fit_tail(const char* s, int w, char* buf, size_t cap)
{
    snprintf(buf, cap, "%s", s);
    size_t n = strlen(buf);
    while (n && buf[n - 1] == ' ') { buf[--n] = '\0'; }
    const char* p = buf;
    while (*p && Gfx_TextWidth(p, &Gfx_Font10) > w) { p++; }
    return p;
}

static void draw_row(int r)
{
    const GfxTheme* t = Gfx_Theme();
    const int y = Y_LIST + r * ROW_H, i = S.first + r;
    const jtty_line_t* l = Jtty_Line(i);
    const bool sel = l && i == S.sel;
    const uint16_t bg = sel ? t->accent : (r & 1) ? t->panel_alt : t->panel;
    Gfx_Fill(0, y, GFX_SCR_W, ROW_H, bg);
    if (!l) { return; }
    char b[JTTY_MAX_CHARS + 1];
    const uint16_t dim = sel ? t->on_accent : t->text_dim;
    if (l->utc_s) {
        tsu_civil_t c;
        Tsu_MsToCivil((uint64_t)l->utc_s * 1000u, &c);
        snprintf(b, sizeof(b), "%02u%02u", (unsigned)c.hour, (unsigned)c.min);
        Gfx_TextFixedField(3, y + 1, 28, b, &Gfx_Font10, dim, bg, GFX_ALIGN_LEFT);
    }
    const bool mine = l->snr == -128;
    if (mine) { snprintf(b, sizeof(b), "TX"); } else { snprintf(b, sizeof(b), "%+d", l->snr); }
    Gfx_TextFixedField(32, y + 1, 26, b, &Gfx_Font10, mine && !sel ? t->tx : dim, bg, GFX_ALIGN_RIGHT);
    snprintf(b, sizeof(b), "%u", l->hz);
    Gfx_TextFixedField(60, y + 1, 30, b, &Gfx_Font10, dim, bg, GFX_ALIGN_RIGHT);
    char dx[12];
    const char* me = UiV2_GetCallsign();
    uint16_t fg = t->text;
    if (mine) { fg = t->tx; }
    else if (me[0] && strstr(l->text, me)) { fg = t->warn; }
    else if (JttyScreen_FindCall(l->text, me, dx) && UiV2_IsWorked(dx, Log_BandFromHz(S.freq), QM_JTTY)) { fg = t->text_dim; }
    else if (strncmp(l->text, "CQ ", 3) == 0) { fg = t->ok; }
    const int w = GFX_SCR_W - 98 - (l->open ? 10 : 0);
    Gfx_TextFixedField(96, y + 1, w, fit_tail(l->text, w, b, sizeof(b)), &Gfx_Font10, sel ? t->on_accent : fg, bg, GFX_ALIGN_LEFT);
    if (l->open) { Gfx_Fill(GFX_SCR_W - 8, y + 4, 5, 5, sel ? t->on_accent : t->ok); }
}

static void draw_list(void)
{
    const int n = Jtty_LineCount();
    if (S.follow || S.sel >= n) { S.sel = n - 1; }
    else {
        int i = n - 1;
        while (i > 0 && Jtty_Line(i)->id != S.sel_id) { i--; }
        S.sel = i;
    }
    if (S.sel < 0 && n > 0) { S.sel = 0; }
    if (S.sel < S.first) { S.first = S.sel; }
    if (S.sel >= S.first + ROWS) { S.first = S.sel - ROWS + 1; }
    if (S.first > n - ROWS) { S.first = n - ROWS; }
    if (S.first < 0) { S.first = 0; }
    for (int r = 0; r < ROWS; r++) { draw_row(r); }
    if (n == 0) {
        const GfxTheme* t = Gfx_Theme();
        Gfx_TextFixedField(8, Y_LIST + 4 * ROW_H + 1, 300, "Escuchando 200-2700 Hz...", &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_CENTER);
    }
    S.dirty_list = false;
}

static void draw_info(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[JTTY_MAX_CHARS + 8], c[JTTY_MAX_CHARS + 8];
    Gfx_Fill(0, Y_LIST + ROWS * ROW_H, GFX_SCR_W, WIDGET_SOFTKEY_Y - (Y_LIST + ROWS * ROW_H), t->panel);
    const bool dup = S.dx[0] && !S.logged && UiV2_IsWorked(S.dx, Log_BandFromHz(S.freq), QM_JTTY);
    snprintf(b, sizeof(b), "QSO %s%s%s%s", S.dx[0] ? S.dx : "--", S.rx_exch[0] ? "  recibido " : "", S.rx_exch,
             dup ? "  YA TRABAJADA" : "");
    Gfx_TextFixedField(4, Y_INFO, 236, b, &Gfx_Font10, dup ? t->warn : t->text, t->panel, GFX_ALIGN_LEFT);
    snprintf(b, sizeof(b), "TX %u Hz", S.tx_hz);
    Gfx_TextFixedField(244, Y_INFO, 72, b, &Gfx_Font10, t->tx, t->panel, GFX_ALIGN_RIGHT);
    if (S.keyed) {
        snprintf(b, sizeof(b), "TX> %s", S.sending);
        Gfx_TextFixedField(4, Y_NEXT, 312, fit_tail(b, 312, c, sizeof(c)), &Gfx_Font10, t->tx, t->panel, GFX_ALIGN_LEFT);
    } else if (S.typed[0]) {
        snprintf(b, sizeof(b), "> %s_", S.typed);
        Gfx_TextFixedField(4, Y_NEXT, 312, fit_tail(b, 312, c, sizeof(c)), &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);
    } else {
        Gfx_TextFixedField(4, Y_NEXT, 312, S.msg, &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_LEFT);
    }
    const char* k[WIDGET_SOFTKEY_COUNT] = { S.snp ? "LLAMAR" : "CQ", "INTERC.", S.snp ? "AL LOG" : "TU+LOG",
                                            S.snp ? "A RUN" : "A S&P", S.keyed ? "PARAR" : "SALIR" };
    Widget_SoftKeys(k, S.keyed ? (1u << 4) : 0u, &Gfx_Font10);
    S.dirty_info = false;
}

static void jtty_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    draw_header();
    draw_spectrum();
    draw_list();
    draw_info();
    S.dirty = false;
}

/* ---------------------------------------------------------------- screen */

void JttyScreen_SetDial(uint32_t freq_hz) { S.dial = freq_hz; }

static char s_next_dx[12];                          /* written in the editor: this screen starts again when it closes */

static bool dx_done(const char* s)
{
    if (s[0] && !Station_CallValid(s)) { return false; }
    snprintf(s_next_dx, sizeof(s_next_dx), "%s", s);
    return true;
}

static bool exch_done(const char* s)                /* only figures: the running number. Anything else: a fixed text */
{
    int n = 0;
    const char* p = s;
    while (*p >= '0' && *p <= '9') { n = n * 10 + (*p++ - '0'); }
    if (s[0] && !*p) { Contest_SetUseText(false); Contest_SetSerial(n); return true; }
    if (!Contest_SetText(s)) { return false; }
    Contest_SetUseText(s[0] != '\0');
    return true;
}

static void jtty_enter(void)
{
    uint32_t b1 = 0u, b2 = 0u;
    UiV2Radio_SaveAndEnterDigiMode(UIV2_DIGI_JTTY, S.dial);
    void* m1 = Overlay_Acquire(OVL_FTX, &b1);        /* same owner id as FT8: the text decoders respect it */
    void* m2 = Overlay_GetFtxSram(&b2);
    S.open = Jtty_Start(m1, b1, m2, b2, UiV2Radio_NowUs);
    S.freq = S.dial;
    S.sel = -1;
    S.first = 0;
    S.follow = true;
    S.keyed = false;
    memset(S.seen, 0, sizeof(S.seen));
    S.seen_n = 0u;
    S.typed[0] = S.dx[0] = S.rx_exch[0] = S.msg[0] = '\0';
    snprintf(S.dx, sizeof(S.dx), "%s", s_next_dx);
    s_next_dx[0] = '\0';
    S.dirty = true;
    if (!S.open) { say("Sin memoria para JTTY"); }
    UiV2_WorkedBegin();
}

static void jtty_exit(void)
{
    if (S.keyed) { tx_end(); }
    S.dial = S.freq;                                  /* coming back from the callsign editor */
    Jtty_Stop();
    S.open = false;
    Overlay_Release(OVL_FTX);
    UiV2Radio_RestoreSavedMode();
}

static bool already_seen(uint32_t id)
{
    for (unsigned i = 0; i < sizeof(S.seen) / sizeof(S.seen[0]); i++) { if (S.seen[i] == id) { return true; } }
    S.seen[S.seen_n] = id;
    S.seen_n = (uint8_t)((S.seen_n + 1u) % (sizeof(S.seen) / sizeof(S.seen[0])));
    return false;
}

/* a finished line can be the answer to our CQ, or carry the exchange of the station being worked.
 * Each one is looked at once, in the order they finish: several stations may answer at the same time. */
static void examine_lines(void)
{
    const char* me = UiV2_GetCallsign();
    for (int i = 0; i < Jtty_LineCount(); i++) {
        const jtty_line_t* l = Jtty_Line(i);
        if (l->snr == -128 || l->open || already_seen(l->id)) { continue; }
        char w[12];
        const int off = (int)l->hz - (int)(S.dx[0] ? S.dx_hz : S.tx_hz);
        const bool near = off > -NEAR_HZ && off < NEAR_HZ;
        if (!S.snp && !S.dx[0] && near && strncmp(l->text, "CQ ", 3) != 0 && JttyScreen_FindCall(l->text, me, w)) {
            set_dx(w, l->hz);
        }
        if (S.dx[0] && !S.logged && (near || strstr(l->text, S.dx) || (me[0] && strstr(l->text, me)))) {
            char x[5];
            if (JttyScreen_FindExchange(l->text, x)) {
                strcpy(S.rx_exch, x);
                S.dirty_info = true;
            }
        }
    }
}

static void jtty_update(void)
{
    if (!S.open) { if (S.dirty) { jtty_draw_full(); } return; }
    UiV2Radio_Snapshot snap;
    UiV2Radio_GetSnapshot(&snap);
    if (snap.freq_hz != S.freq) { S.freq = snap.freq_hz; Jtty_RxReset(); S.dirty_hdr = true; }

    if (S.keyed) {
        if (snap.tx_active) { S.seen_tx = true; }
        if (!Jtty_TxActive()) {
            tx_end();
        } else if (!snap.tx_active && (S.seen_tx || (uint32_t)(UiV2Radio_NowMs() - S.start_ms) > 1000u)) {
            tx_end();                                 /* the radio did not key, or something else stopped it */
            say("TX INTERRUMPIDA");
        }
    } else {
        if (Jtty_Step(utc_now())) { S.dirty_list = true; examine_lines(); }
        if (UiV2_WorkedStep()) { S.dirty_list = S.dirty_info = true; }
    }

    const uint32_t now = UiV2Radio_NowMs(), sec = (uint32_t)(Timesync_NowMs() / 60000u);
    if (sec != S.last_sec) { S.last_sec = sec; S.dirty_hdr = true; }
    if (S.dirty) { jtty_draw_full(); return; }
    if (S.dirty_hdr) { draw_header(); }
    if (S.dirty_info) { draw_info(); }
    if (S.dirty_list) { draw_list(); return; }        /* one large thing per pass */
    uint32_t seq;
    (void)Jtty_Spectrum(&seq);
    if (seq != S.spec_seq && (uint32_t)(now - S.spec_ms) >= 200u) {
        S.spec_seq = seq;
        S.spec_ms = now;
        draw_spectrum();
    }
}

static void pick_line(int i)
{
    const jtty_line_t* l = Jtty_Line(i);
    char w[12];
    if (!l) { return; }
    S.sel = i;
    S.sel_id = l->id;
    S.follow = (i == Jtty_LineCount() - 1);
    if (l->snr != -128 && !S.keyed) {
        if (JttyScreen_FindCall(l->text, UiV2_GetCallsign(), w)) {
            set_dx(w, l->hz);
            if (JttyScreen_FindExchange(l->text, w)) { strcpy(S.rx_exch, w); }
        }
        if (S.snp) { S.tx_hz = l->hz; }               /* call on the frequency of the station */
    }
    S.dirty_list = S.dirty_info = true;
}

static bool jtty_on_key(uint8_t key, bool hold)
{
    if (key == BUTTON_F5_PRESSED) {
        if (S.keyed) { Jtty_TxAbort(); } else { UiV2_ReturnToMain(); }
        return true;
    }
    if (key != BUTTON_F1_PRESSED && key != BUTTON_F2_PRESSED && key != BUTTON_F3_PRESSED && key != BUTTON_F4_PRESSED) { return false; }
    if (S.keyed || !S.open) { return true; }
    switch (key) {
    case BUTTON_F1_PRESSED: send_cq(); break;
    case BUTTON_F2_PRESSED: send_exchange(); break;
    case BUTTON_F3_PRESSED: send_tu(); break;
    default:
        if (hold) { (void)tx_send("AGN?"); }
        else      { S.snp = !S.snp; S.dirty_hdr = S.dirty_info = true; }
        break;
    }
    return true;
}

static void set_tx_hz(int hz)
{
    if (S.keyed) { return; }
    hz = hz < JTTY_F_MIN_HZ ? JTTY_F_MIN_HZ : hz > JTTY_F_MAX_HZ - 125 ? JTTY_F_MAX_HZ - 125 : hz;
    S.tx_hz = (uint16_t)hz;
    S.spec_seq = 0u;
    S.spec_ms = 0u;
    S.dirty_info = true;
}

static void jtty_on_enc(uint8_t enc, int delta)
{
    if (delta == 0) { return; }
    if (enc == UIV2_ENC3) { set_tx_hz((int)S.tx_hz + delta * TX_STEP); return; }
    const int n = Jtty_LineCount();
    if (n == 0) { return; }
    int i = S.sel + (delta > 0 ? 1 : -1);
    pick_line(i < 0 ? 0 : i >= n ? n - 1 : i);
}

static bool jtty_on_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    if (y >= WIDGET_SOFTKEY_Y) {
        const int i = (x - 1) / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < WIDGET_SOFTKEY_COUNT && jtty_on_key(kmap[i], hold);
    }
    if (y < Y_SPEC) {
        if (x >= 280)     { if (S.keyed) { Jtty_TxAbort(); return true; } return false; }
        if (S.keyed)      { return false; }
        if (x < 90)       { S.snp = !S.snp; S.dirty_hdr = S.dirty_info = true; return true; }
        if (x < 168)      { UiV2_BandNext(); return true; }
        if (x >= 234)     { return false; }
        char ex[CONTEST_TEXT_LEN + 1];
        Contest_Exchange(ex, false);
        TextEdit_Open("NUMERO O INTERCAMBIO", ex, CONTEST_TEXT_LEN, true, exch_done, &Jtty_Screen);
        return true;
    }
    if (y < Y_SPEC + H_SPEC) { set_tx_hz(JTTY_F_MIN_HZ + (x * 1000) / 128 - 47); return true; }
    if (y >= Y_LIST && y < Y_LIST + ROWS * ROW_H) { pick_line(S.first + (y - Y_LIST) / ROW_H); return true; }
    if (y >= Y_INFO - 2 && y < Y_NEXT && !S.keyed) {
        if (x < 240) { TextEdit_Open("INDICATIVO DE LA OTRA ESTACION", S.dx, 11, true, dx_done, &Jtty_Screen); }
        else         { set_tx_hz(1500); }                                         /* back to the middle */
        return true;
    }
    return false;
}

bool JttyScreen_OnUsbKey(uint8_t keycode, char ascii)
{
    if (!S.open) { return false; }
    const size_t n = strlen(S.typed);
    if (keycode >= 0x3Au && keycode <= 0x3Eu) {           /* F1..F5 as on the radio */
        static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
        return jtty_on_key(k[keycode - 0x3Au], false);
    }
    if (keycode == 0x29u) {                               /* Esc */
        if (S.keyed) { Jtty_TxAbort(); }
        else if (!n) { return false; }                    /* nothing to stop or to discard: leaves the screen */
        S.typed[0] = '\0';
    } else if (keycode == 0x2Au) {                        /* Backspace */
        if (n) { S.typed[n - 1] = '\0'; }
    } else if (keycode == 0x28u || keycode == 0x58u) {    /* Enter */
        if (n && !S.keyed) {
            char b[sizeof(S.typed)];
            strcpy(b, S.typed);
            if (tx_send(b)) { S.typed[0] = '\0'; }
        }
    } else if (ascii >= ' ' && ascii < 127 && n < JTTY_MAX_CHARS) {
        S.typed[n] = (ascii >= 'a' && ascii <= 'z') ? (char)(ascii - 32) : ascii;
        S.typed[n + 1] = '\0';
    }
    S.dirty_info = true;
    return true;
}

const Screen Jtty_Screen = {
    .name      = "JTTY",
    .enter     = jtty_enter,
    .exit      = jtty_exit,
    .draw_full = jtty_draw_full,
    .update    = jtty_update,
    .on_key    = jtty_on_key,
    .on_enc    = jtty_on_enc
};

void JttyScreen_RegisterTouch(void) { Screen_SetTouchHandler(&Jtty_Screen, jtty_on_touch); }
