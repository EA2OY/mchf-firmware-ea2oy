/* EA2OY fork - SSTV TX screen. GPLv3.
 *
 * Operator-facing TX screen for the SSTV modulator (sstv_tx.c) fed by the USB
 * BMP streamer (sstv_tx_feed.c):
 *   F1 ARCH.  USB file explorer (directories + 320-wide 24-bit BMPs)
 *   F2 MODO   cycle the TX-capable modes (all but Robot)
 *   F3 ENVIAR explicit Send (becomes PARAR while transmitting)
 *   F5 SALIR  leave (restores the pre-digital-mode radio state)
 * In the explorer: M2/M3 or the tuning knob move the cursor, touch opens an entry.
 *
 * TX SAFETY (project rule: PROHIBIDO TRANSMITIR sin antena):
 *   - entering the screen NEVER keys the radio and NEVER arms the feed;
 *   - the feed is armed only by an explicit F3 press, gated on
 *     UiV2Radio_IsTxAllowed(); restricted band-plan segments (beacon/guard/OOB)
 *     only WARN ("AVISO: seg. restringido") - TX is allowed (EA2OY warn-but-allow);
 *   - the radio is keyed (UiV2Radio_TxStart) only together with the armed feed,
 *     and unkeyed on completion / PARAR / screen exit (was_keyed tracking —
 *     independent of the asynchronous ts.txrx_mode switch);
 *   - Sstv_TxIsrSample48k() outputs silence whenever the feed is not armed, so
 *     the TX-audio wiring is inert during SSTV RX.
 *
 * The modulator emits VIS, so a receiving station in auto-VIS picks the mode up
 * automatically (RX side stays untouched). Robot 36/72 are not TX-capable yet
 * (modulator rejects them) and are not offered here.
 *
 * Real-time caveat (PC-only env): the main-loop pump vs 48 kHz ISR rate match
 * and the per-row FatFs latency need an on-air confirmation on the real F407. */
#include "sstv_tx_screen.h"
#include "sstv_tx_feed.h"
#include "sstv.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "screen.h"
#include "ui_v2_radio.h"
#include "bandplan_iaru_r1.h"
#include "ui_v2_app.h"
#include "uhsdr_keypad.h"
#include <stdio.h>
#include <string.h>

#define TXS_HDR_Y   0
#define TXS_HDR_H   18
#define TXS_MODES   13
#define TXS_ENTRIES 10          /* explorer rows (incl. ".." when not at root) */
#define TXS_REL_MAX 40          /* FatFs path budget: "0:/" + rel must fit mkpath */

/* TX-capable modes (Robot 36/72 need the separator layout: modulator TODO) */
static const int8_t k_tx_modes[TXS_MODES] = {
    (int8_t)SSTV_MARTIN_M1, (int8_t)SSTV_MARTIN_M2,
    (int8_t)SSTV_SCOTTIE_S1, (int8_t)SSTV_SCOTTIE_S2,
    (int8_t)SSTV_SCOTTIE_DX, (int8_t)SSTV_SC2_180,
    (int8_t)SSTV_PD50,      (int8_t)SSTV_PD90,
    (int8_t)SSTV_PD120,     (int8_t)SSTV_PD160,
    (int8_t)SSTV_PD180,     (int8_t)SSTV_PD240,
    (int8_t)SSTV_PD290
};

static struct {
    bool    active;
    bool    dirty;
    uint8_t mode_idx;              /* index into k_tx_modes */
    /* file explorer */
    bool    explorer;
    char    rel[TXS_REL_MAX];      /* current directory, relative ("": root) */
    SstvTx_DirEntry ent[TXS_ENTRIES + 1]; /* one more than shown: tells if there is a next page */
    int     nent;                  /* rows shown */
    int     first;                 /* list index of the first row (".." is index 0 in a subdirectory) */
    bool    more;                  /* there are entries below the last row */
    int     cursor;
    /* selected image */
    bool    sel_ok;
    char    sel_rel[TXS_REL_MAX];
    uint16_t sel_rows;
    /* TX state */
    bool    sending;
    bool    was_keyed;             /* we keyed the radio and must unkey it */
    bool    seen_tx;               /* the radio did go to TX */
    uint32_t start_ms;
    uint8_t last_pct;
    char    msg[24];
} s_txs;

static void txs_msg(const char* m)
{
    snprintf(s_txs.msg, sizeof(s_txs.msg), "%s", m);
    s_txs.dirty = true;
}

static int txs_mode(void) { return k_tx_modes[s_txs.mode_idx % TXS_MODES]; }

/* ---------------------------------------------------------------- explorer */
/* loads the rows from list index s_txs.first on; the cursor is left alone */
static void txs_load(void)
{
    int updir = (s_txs.rel[0] != '\0') ? 1 : 0;
    int base  = (updir && s_txs.first == 0) ? 1 : 0;
    if (base) {
        strcpy(s_txs.ent[0].name, "..");
        s_txs.ent[0].is_dir = 1u;
    }
    int n = SstvTx_ListDir(s_txs.rel, s_txs.first - (base ? 0 : updir),
                           &s_txs.ent[base], TXS_ENTRIES + 1 - base);
    if (n < 0) {
        n = 0;
        txs_msg("Error lect. USB");
    }
    s_txs.nent = base + n;
    s_txs.more = (s_txs.nent > TXS_ENTRIES);
    if (s_txs.more) { s_txs.nent = TXS_ENTRIES; }
    s_txs.dirty = true;
}

static void txs_list(void)
{
    s_txs.first = 0;
    txs_load();
    s_txs.cursor = (s_txs.rel[0] != '\0' && s_txs.nent > 1) ? 1 : 0;
}

/* cursor movement; past the edges the list scrolls */
static void txs_move(int delta)
{
    int c = s_txs.cursor + delta;
    if (c < 0) {
        if (s_txs.first > 0) {
            s_txs.first = (s_txs.first + c > 0) ? s_txs.first + c : 0;
            txs_load();
        }
        c = 0;
    } else if (c >= s_txs.nent) {
        if (s_txs.more) {
            s_txs.first += 1;
            txs_load();
        }
        c = s_txs.nent - 1;
    }
    s_txs.cursor = (c > 0) ? c : 0;
    s_txs.dirty = true;
}

static void txs_open_explorer(void)
{
    if (!SstvTx_FsReady()) { txs_msg("Sin pendrive USB"); return; }
    s_txs.rel[0] = '\0';
    s_txs.explorer = true;
    txs_list();
}

static bool txs_join(char* out, unsigned cap, const char* base, const char* name)
{
    int n = base[0] ? snprintf(out, cap, "%s/%s", base, name)
                    : snprintf(out, cap, "%s", name);
    return (n > 0 && (unsigned)n < cap);
}

static void txs_up_dir(void)
{
    char* slash = strrchr(s_txs.rel, '/');
    if (slash) { *slash = '\0'; } else { s_txs.rel[0] = '\0'; }
    txs_list();
}

static void txs_open_entry(void)
{
    char tmp[TXS_REL_MAX];
    const SstvTx_DirEntry* e;
    if (s_txs.cursor < 0 || s_txs.cursor >= s_txs.nent) { return; }
    e = &s_txs.ent[s_txs.cursor];
    if (s_txs.cursor == 0 && s_txs.first == 0 && s_txs.rel[0] != '\0') {   /* ".." */
        txs_up_dir();
        return;
    }
    if (!txs_join(tmp, sizeof(tmp), s_txs.rel, e->name)) {
        txs_msg("Ruta demasiado larga");
        return;
    }
    if (e->is_dir) {
        strcpy(s_txs.rel, tmp);
        txs_list();
        return;
    }
    /* BMP: validate header (320-wide, 24-bit, uncompressed) before selecting */
    uint16_t w = 0u, rows = 0u;
    if (!SstvTx_BmpInfo(tmp, &w, &rows)) {
        txs_msg("BMP no valido (320/24b)");
        return;
    }
    strcpy(s_txs.sel_rel, tmp);
    s_txs.sel_rows = rows;
    s_txs.sel_ok = true;
    s_txs.explorer = false;
    txs_msg("IMG seleccionada");
}

/* ---------------------------------------------------------------- TX control */
static void txs_draw_full(void);

static void txs_stop_feed(bool show_msg)
{
    if (s_txs.sending || Sstv_TxFeedActive()) {
        Sstv_TxFeedStop();
        if (s_txs.was_keyed) {
            UiV2Radio_TxStop();
            s_txs.was_keyed = false;
        }
        s_txs.sending = false;
        if (show_msg) { txs_msg("TX parado"); }
    }
}

static void txs_send(void)
{
    UiV2Radio_Snapshot snap;
    int mode;
    uint16_t rows;

    if (!s_txs.sel_ok)          { txs_msg("Elija imagen (F1)");   return; }
    if (!SstvTx_FsReady())      { txs_msg("Sin pendrive USB");    return; }
    UiV2Radio_GetSnapshot(&snap);
    if (!UiV2Radio_IsTxAllowed(snap.freq_hz)) {
        txs_msg("TX no permitida");
        return;
    }
    /* EA2OY: restricted band-plan segments (beacon/guard/OOB) warn but do NOT block TX;
     * the main screen banner keeps showing the restriction (was a hard gate).
     * Message must fit s_txs.msg (24 bytes -> max 23 chars). */
    bool restricted = !BandPlan_IsTxAllowed(snap.freq_hz);
    mode = txs_mode();
    rows = Sstv_ModeHeight(mode);
    if (!Sstv_TxFeedStartStream(mode, s_txs.sel_rel, rows)) {
        txs_msg("Error BMP / modo");
        return;
    }
    /* feed armed -> now (and only now) key the radio */
    s_txs.sending = true;
    s_txs.was_keyed = true;
    s_txs.seen_tx = false;
    s_txs.last_pct = 0u;
    txs_msg(restricted ? "TX: seg. restringido" : "ENVIANDO...");
    txs_draw_full();               /* the slow full redraw happens before the ring starts draining */
    s_txs.start_ms = UiV2Radio_NowMs();
    UiV2Radio_TxStart();
}

/* ---------------------------------------------------------------- drawing */
static void txs_draw_header(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, TXS_HDR_Y, GFX_SCR_W, TXS_HDR_H, t->panel);

    int x = 3;
    x += Widget_PillState(x, 2, 14, "SSTV TX", &Gfx_Font10, WPILL_ACCENT, t->panel) + 4;

    char info[28];
    snprintf(info, sizeof(info), "%s", Sstv_ModeName(txs_mode()));
    Gfx_TextFixedField(x, 3, 150, info, &Gfx_Font10, t->text, t->panel, GFX_ALIGN_LEFT);

    const char* st_txt;
    uint8_t st_pill;
    if (s_txs.explorer)      { st_txt = "ARCHIVO"; st_pill = WPILL_WARN; }
    else if (s_txs.sending)  {
        static char txp[12];
        snprintf(txp, sizeof(txp), "TX %u%%", (unsigned)Sstv_TxFeedProgressPct());
        st_txt = txp; st_pill = WPILL_ALERT;
    }
    else if (!s_txs.sel_ok)  { st_txt = "SIN IMG"; st_pill = WPILL_OFF; }
    else                     { st_txt = "LISTO";   st_pill = WPILL_OK; }
    int pw = Widget_PillWidth(st_txt, &Gfx_Font10);
    Widget_PillState(GFX_SCR_W - pw - 4, 2, 14, st_txt, &Gfx_Font10, st_pill, t->panel);
}

/* only what changes with the percentage: a full redraw at each step would starve the audio ring */
static void txs_draw_progress(uint8_t from_pct)
{
    const GfxTheme* t = Gfx_Theme();
    char line[32];
    uint8_t pct = s_txs.last_pct;
    int x0 = ((int)from_pct * 288) / 100, x1 = ((int)pct * 288) / 100;
    if (x1 > x0) { Gfx_Fill(16 + x0, 62, x1 - x0, 12, t->tx); }
    snprintf(line, sizeof(line), "Progreso: %u%%  (F3 para)", (unsigned)pct);
    Gfx_TextFixedField(16, 80, 288, line, &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
}

static void txs_draw_body_normal(void)
{
    const GfxTheme* t = Gfx_Theme();
    char line[64];

    Gfx_Fill(0, TXS_HDR_H, GFX_SCR_W, 200 - TXS_HDR_H, t->panel_alt);

    if (s_txs.sel_ok) {
        snprintf(line, sizeof(line), "IMG: %s (%u filas)", s_txs.sel_rel,
                 (unsigned)s_txs.sel_rows);
    } else {
        snprintf(line, sizeof(line), "IMG: ninguna. Toca aqui para elegirla");
    }
    Gfx_TextFixedField(8, 26, GFX_SCR_W - 16, line, &Gfx_Font10, t->text, t->panel_alt, GFX_ALIGN_LEFT);

    snprintf(line, sizeof(line), "Modo TX: %s  (toca para cambiarlo)", Sstv_ModeName(txs_mode()));
    Gfx_TextFixedField(8, 42, GFX_SCR_W - 16, line, &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);

    if (s_txs.sending) {
        Gfx_Fill(16, 62, 288, 12, t->panel);
        txs_draw_progress(0u);
    }

    if (s_txs.msg[0]) {
        Gfx_TextFixedField(8, 180, GFX_SCR_W - 16, s_txs.msg, &Gfx_Font10,
                           t->warn, t->panel_alt, GFX_ALIGN_LEFT);
    }
}

static void txs_draw_body_explorer(void)
{
    const GfxTheme* t = Gfx_Theme();
    char line[64];

    Gfx_Fill(0, TXS_HDR_H, GFX_SCR_W, 200 - TXS_HDR_H, t->panel_alt);

    snprintf(line, sizeof(line), "DIR: %s", (s_txs.rel[0] != '\0') ? s_txs.rel : "/");
    Gfx_TextFixedField(8, 22, GFX_SCR_W - 16, line, &Gfx_Font10, t->accent, t->panel_alt, GFX_ALIGN_LEFT);

    for (int i = 0; i < s_txs.nent && i < TXS_ENTRIES; i++) {
        int y = 36 + i * 13;
        bool sel = (i == s_txs.cursor);
        uint16_t bg  = sel ? t->accent : t->panel_alt;
        uint16_t fg  = sel ? t->on_accent : t->text;
        const SstvTx_DirEntry* e = &s_txs.ent[i];
        if (sel) { Gfx_Fill(4, y - 1, GFX_SCR_W - 8, 13, bg); }
        if (e->is_dir) {
            snprintf(line, sizeof(line), "%s/", e->name);
        } else {
            snprintf(line, sizeof(line), "%s", e->name);
        }
        Gfx_TextFixedField(8, y, GFX_SCR_W - 16, line, &Gfx_Font10, fg, bg, GFX_ALIGN_LEFT);
    }
    if (s_txs.nent == 0) {
        Gfx_TextFixedField(8, 36, GFX_SCR_W - 16, "(vacio)", &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
    }
    Gfx_TextFixedField(8, 184, GFX_SCR_W - 16, s_txs.more ? "Mando: mover   F1 abrir   F2 subir   (hay mas)" : "Mando: mover   F1 abrir   F2 subir",
                       &Gfx_Font10, t->text_dim, t->panel_alt, GFX_ALIGN_LEFT);
}

static void txs_draw_keys(void)
{
    const char* labels[WIDGET_SOFTKEY_COUNT];
    uint8_t mask = 0u;
    if (s_txs.explorer) {
        labels[0] = "ABRIR"; labels[1] = "SUBIR"; labels[2] = "ANT.";
        labels[3] = "SIG.";  labels[4] = "CERRAR";
    } else {
        labels[0] = "ARCH."; labels[1] = "MODO";
        labels[2] = s_txs.sending ? "PARAR" : "ENVIAR";
        labels[3] = "RECIBIR"; labels[4] = "SALIR";
        if (s_txs.sending) { mask = (uint8_t)(1u << 2); }
    }
    Widget_SoftKeys(labels, mask, &Gfx_Font10);
}

static void txs_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    txs_draw_header();
    if (s_txs.explorer) { txs_draw_body_explorer(); }
    else                { txs_draw_body_normal(); }
    txs_draw_keys();
    s_txs.dirty = false;
}

/* ---------------------------------------------------------------- screen API */
static void txs_enter(void)
{
    s_txs.active = true;
    s_txs.explorer = false;
    s_txs.sending = false;          /* never auto-start TX on entering */
    s_txs.was_keyed = false;
    s_txs.dirty = true;
    if (s_txs.msg[0] == '\0') {
        txs_msg("F1 archivo  F3 enviar");
    }
}

static void txs_exit(void)
{
    s_txs.active = false;
    txs_stop_feed(false);           /* stop feed + unkey if we keyed */
    UiV2Radio_RestoreSavedMode();
}

static void txs_update(void)
{
    if (!s_txs.active) { return; }
    Sstv_TxFeedPump();              /* MAIN LOOP: modulator -> ring (no-op idle) */
    if (s_txs.sending) {
        uint8_t pct = Sstv_TxFeedProgressPct();
        if (pct != s_txs.last_pct) {
            uint8_t from = s_txs.last_pct;
            s_txs.last_pct = pct;
            if (!s_txs.dirty) { txs_draw_progress(from); }
        }
        if (UiV2Radio_IsTx()) { s_txs.seen_tx = true; }
        else if (Sstv_TxFeedActive() &&
                 (s_txs.seen_tx || (uint32_t)(UiV2Radio_NowMs() - s_txs.start_ms) > 1000u)) {
            /* the radio did not key, or something else ended the transmission */
            txs_stop_feed(false);
            txs_msg("TX interrumpida");
        }
        if (s_txs.sending && !Sstv_TxFeedActive()) {
            /* frame fully rendered and played: close the file, unkey, report */
            Sstv_TxFeedStop();
            s_txs.sending = false;
            if (s_txs.was_keyed) {
                UiV2Radio_TxStop();
                s_txs.was_keyed = false;
            }
            snprintf(s_txs.msg, sizeof(s_txs.msg), "ENVIADO und=%lu",
                     (unsigned long)Sstv_TxFeedUnderruns());
            s_txs.dirty = true;
        }
    }
    if (s_txs.dirty) { txs_draw_full(); }
}

static bool txs_on_key(uint8_t key, bool hold)
{
    (void)hold;
    /* the file on air stays open and its mode is on the screen: neither may change while sending */
    if (s_txs.sending && (key == BUTTON_F1_PRESSED || key == BUTTON_F2_PRESSED)) { return true; }
    if (s_txs.explorer) {
        switch (key) {
        case BUTTON_F1_PRESSED: txs_open_entry();  return true;
        case BUTTON_F2_PRESSED: txs_up_dir();      return true;
        case BUTTON_F3_PRESSED: txs_move(-1);     return true;
        case BUTTON_F4_PRESSED: txs_move(1);      return true;
        case BUTTON_F5_PRESSED:
            s_txs.explorer = false;
            s_txs.dirty = true;
            return true;
        default: return false;
        }
    }
    switch (key) {
    case BUTTON_F1_PRESSED: txs_open_explorer(); return true;
    case BUTTON_F2_PRESSED:
        s_txs.mode_idx = (uint8_t)((s_txs.mode_idx + 1u) % TXS_MODES);
        s_txs.dirty = true;
        return true;
    case BUTTON_F3_PRESSED:
        if (s_txs.sending) { txs_stop_feed(true); }
        else               { txs_send(); }
        return true;
    case BUTTON_F4_PRESSED:
        if (!s_txs.sending) { UiV2_OpenSstvRx(); }
        return true;
    case BUTTON_F5_PRESSED:
        UiV2_ReturnToMain();
        return true;
    default:
        return false;
    }
}

static int txs_softkey_hit(int x, int y)
{
    if (y < WIDGET_SOFTKEY_Y || y >= GFX_SCR_H) { return -1; }
    for (int i = 0; i < WIDGET_SOFTKEY_COUNT; i++) {
        int kx = 1 + i * (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        if (x >= kx && x < kx + WIDGET_SOFTKEY_W) { return i; }
    }
    return -1;
}

static bool txs_on_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED,
        BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    int sk = txs_softkey_hit(x, y);
    if (sk >= 0) { return txs_on_key(kmap[sk], hold); }
    if (s_txs.explorer) {
        int idx = (y - 35) / 13;
        if (y >= 35 && idx < s_txs.nent) {
            s_txs.cursor = idx;
            txs_open_entry();
            return true;
        }
        if (y >= TXS_HDR_H && y < 35) { return txs_on_key(BUTTON_F2_PRESSED, false); }       /* the folder: up */
        return false;
    }
    if (s_txs.sending) { return false; }
    if (y >= 22 && y < 40)                                      { return txs_on_key(BUTTON_F1_PRESSED, false); }
    if ((y >= 40 && y < 58) || (y < TXS_HDR_H && x >= 70 && x < 220)) { return txs_on_key(BUTTON_F2_PRESSED, false); }
    return false;
}

static void txs_on_enc(uint8_t enc, int delta)
{
    (void)enc;
    if (delta == 0 || s_txs.sending) { return; }
    if (s_txs.explorer) { txs_move(delta > 0 ? 1 : -1); return; }
    s_txs.mode_idx = (uint8_t)((s_txs.mode_idx + (delta > 0 ? 1u : TXS_MODES - 1u)) % TXS_MODES);
    s_txs.dirty = true;
}

bool SstvTx_DialTunes(void) { return !s_txs.explorer && !s_txs.sending; }

const Screen SstvTx_Screen = {
    .name      = "SSTV TX",
    .enter     = txs_enter,
    .exit      = txs_exit,
    .draw_full = txs_draw_full,
    .update    = txs_update,
    .on_key    = txs_on_key,
    .on_enc    = txs_on_enc
};

void SstvTx_RegisterTouch(void)
{
    Screen_SetTouchHandler(&SstvTx_Screen, txs_on_touch);
}
