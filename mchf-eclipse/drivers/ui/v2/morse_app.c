/* EA2OY fork - Morse trainer. GPLv3. See morse_app.h. Letters from zero (Koch), groups of five, words, callsigns and
 * pile-up. A right answer makes it faster and a wrong one slower. Same games as the LINCE one, by the same author. */
#include "morse_app.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "widgets.h"
#include "usb_kbd.h"
#include "../../../hardware/uhsdr_keypad.h"
#include <stdio.h>
#include <string.h>

enum { G_LETTERS = 0, G_GROUPS, G_WORDS, G_CALLS, G_PILEUP, GAMES };
enum { P_MENU = 0, P_GAME, P_RESULT, P_SETUP };
enum { S_BEFORE = 0, S_SOUND, S_SHOW };
#define TOTAL    25u
#define VOICES   3u
#define KOCH_N   40u
#define PILE_MS  180000u
static const char k_koch[] = "KMRSUAPTLOWI.NJEF0YV,G5/Q9ZH38B?427C1D6X";
static const char* const k_name[GAMES] = { "LETRAS", "GRUPOS DE 5", "PALABRAS", "INDICATIVOS", "PILE-UP" };
static const char* const k_what[GAMES] = { "Desde cero, de dos en dos", "Cinco letras al azar", "Abreviaturas y palabras de radio",
    "Como en un concurso: 25 seguidos", "Tres llaman a la vez, 3 minutos" };
static const char* const k_words[] = { "CQ", "DE", "TNX", "FER", "CALL", "UR", "RST", "599", "5NN", "NAME", "QTH", "PSE", "AGN", "QSL", "QRZ", "QRM",
    "QSB", "QRP", "QSO", "RIG", "ANT", "WX", "HR", "OP", "ES", "GM", "GA", "GE", "GN", "DR", "OM", "YL", "73", "88", "TU", "BK", "HW", "CPY", "FB",
    "CUL", "VY", "INFO", "QRV", "QSY", "TEST", "NR", "PWR", "WATTS", "DIPOLE", "VERT", "YAGI", "BEAM", "KEY", "RADIO", "SUNNY", "RAIN", "COLD",
    "MADRID", "SPAIN", "BAND", "NOISE", "SOLID", "COPY", "BEST", "DX", "GL", "TEMP", "AGE", "SRI", "RPT" };
static const char* const k_pre[] = { "EA", "EA", "EB", "EC", "CT", "F", "G", "M", "DL", "DK", "I", "IK", "IZ", "ON", "PA", "HB", "OE", "OK", "OM", "SP",
    "HA", "S5", "9A", "YU", "YO", "LZ", "SV", "UA", "RA", "UR", "LY", "YL", "ES", "OH", "SM", "LA", "OZ", "K", "W", "N", "AA", "KB", "VE", "JA",
    "JH", "LU", "PY", "CX", "CE", "VK", "ZL", "ZS", "4X", "TA", "CN", "EI", "GM", "GW", "TF", "9H" };

/* ================================================================ sound */
typedef struct {
    volatile bool on;               /* the main loop writes the rest only while it is false */
    char     t[12];
    uint32_t dot, gap, left;        /* samples */
    uint8_t  i, k, env;
    bool     tone;
    float    ph, inc, vol;
} Voice;
#ifdef _MSC_VER
#define BARRIER() _ReadWriteBarrier()
#include <intrin.h>
#else
#define BARRIER() __asm__ volatile ("" ::: "memory")
#endif
static Voice s_v[VOICES];
static volatile bool s_open, s_lamp;

const char* Morse_Code(char c)
{
    static const char* const az[26] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.",
        "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.." };
    static const char* const nn[10] = { "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
    if (c >= 'A' && c <= 'Z') { return az[c - 'A']; }
    if (c >= '0' && c <= '9') { return nn[c - '0']; }
    return c == '/' ? "-..-." : c == '.' ? ".-.-.-" : c == ',' ? "--..--" : c == '?' ? "..--.." : NULL;
}

/* eff: speed with longer gaps between letters (Farnsworth), 0 = the same */
static void play(uint32_t n, const char* t, uint32_t wpm, uint32_t eff, uint32_t hz, uint32_t vol)
{
    Voice* v = &s_v[n];
    v->on = false;
    BARRIER();
    snprintf(v->t, sizeof v->t, "%s", t);
    v->dot = 57600u / wpm;                                   /* 1.2 s / wpm, 48 kHz */
    /* PARIS: 31 dots of letters and 19 of gaps; the gaps take what is missing down to the effective speed */
    v->gap = 3u * (!eff || eff >= wpm ? v->dot : (2880000u / eff - 31u * v->dot) / 19u);
    v->i = v->k = v->env = 0u;
    v->tone = false;
    v->left = 4800u;
    v->ph = 0.0f;
    v->inc = 2.0f * (float)hz / 48000.0f;
    v->vol = (float)vol * 70.0f;
    BARRIER();
    v->on = v->t[0] != '\0';
}

static void hush(void) { for (uint32_t i = 0; i < VOICES; i++) { s_v[i].on = false; } s_lamp = false; }

static void voice_next(Voice* v)                             /* the piece that comes now */
{
    const char* c = v->t[v->i] ? Morse_Code(v->t[v->i]) : NULL;
    if (v->tone) {
        v->tone = false;
        v->k++;
        if (c && c[v->k]) { v->left = v->dot; } else { v->left = v->gap; v->i++; v->k = 0u; }
    } else if (!c) {
        v->on = false;
    } else {
        v->tone = true;
        v->left = c[v->k] == '-' ? 3u * v->dot : v->dot;
    }
}

bool Morse_Isr(float* a, int n)
{
    if (!s_open) { return false; }
    bool lamp = false;
    for (int i = 0; i < n; i++) { a[i] = 0.0f; }
    for (uint32_t j = 0; j < VOICES; j++) {
        Voice* v = &s_v[j];
        for (int i = 0; i < n && v->on; i++) {
            if (v->left) { v->left--; } else { voice_next(v); }
            if (v->tone) { if (v->env < 240u) { v->env++; } } else if (v->env) { v->env--; }      /* 5 ms: no clicks */
            v->ph += v->inc;
            if (v->ph >= 1.0f) { v->ph -= 2.0f; }
            const float y = 4.0f * v->ph * (1.0f - (v->ph < 0.0f ? -v->ph : v->ph));
            a[i] += (0.225f * (y * (y < 0.0f ? -y : y) - y) + y) * (float)v->env * (1.0f / 240.0f) * v->vol;
        }
        lamp = lamp || (v->on && v->tone);
    }
    s_lamp = lamp;
    return true;
}

/* ================================================================ game */
static struct {
    uint16_t* cfg;
    uint32_t (*now)(void);
    void     (*leave)(void);
    void     (*block)(uint8_t on);
    uint32_t seed, t, end;          /* t: when the state ends */
    uint32_t points, top, done, right, wpm;
    uint8_t  page, game, state, row, lamp, ac_n, ac_ok, again;
    int8_t   cur;                   /* key marked with the dial, -1 none */
    bool     dirty, record;
    char     ask[12], typed[12], last;
    char     pu[VOICES][12];
    uint8_t  pu_wpm[VOICES], pu_n;
    uint32_t pu_t[VOICES];
    uint32_t sec;
} M;

static uint32_t koch(void)  { const uint32_t k = M.cfg[0] & 0xFFu; return k < 2u ? 2u : k > KOCH_N ? KOCH_N : k; }
static uint32_t speed(void) { const uint32_t k = M.cfg[0] >> 8; return k < 5u ? 5u : k > 50u ? 50u : k; }
static uint32_t tone(void)  { const uint32_t k = (M.cfg[1] & 0xFFu) * 25u; return k < 400u ? 400u : k > 900u ? 900u : k; }
static bool     longer(void) { return (M.cfg[1] >> 8) != 0u; }
static void set0(uint32_t k, uint32_t w)  { M.cfg[0] = (uint16_t)(k | (w << 8)); }
static void set1(uint32_t hz, bool l)     { M.cfg[1] = (uint16_t)(hz / 25u | (l ? 256u : 0u)); }

void MorseApp_Init(uint16_t* cfg, uint32_t (*now_ms)(void), void (*leave)(void), void (*block_tx)(uint8_t on))
{
    M.block = block_tx;
    M.cfg = cfg; M.now = now_ms; M.leave = leave; M.cur = -1;
}

static uint32_t rnd(uint32_t n) { M.seed ^= M.seed << 13; M.seed ^= M.seed >> 17; M.seed ^= M.seed << 5; return n ? M.seed % n : 0u; }

static void callsign(char out[12])
{
    size_t n = (size_t)snprintf(out, 12, "%s", k_pre[rnd(sizeof k_pre / sizeof k_pre[0])]);
    if (out[n - 1u] > '9' || n < 2u) { out[n++] = (char)('0' + rnd(10)); }       /* S5, 9A... : those ending in a figure have it */
    for (uint32_t k = 1u + rnd(3) + (rnd(3) ? 0u : 1u); k && n < 8u; k--) { out[n++] = (char)('A' + rnd(26)); }
    if (!rnd(12)) { out[n++] = '/'; out[n++] = 'P'; }
    out[n] = '\0';
}

/* ---- keyboard on the screen ---- */
#define KB_Y 84
#define KB_H 33
static const char k_kb[] = "1234567890QWERTYUIOPASDFGHJKL/ZXCVBNM";      /* and three more: . , ?  or  <  OK */
#define KB_N 40
#define KEY_BACK '<'
#define KEY_OK   '\r'

static char kb_char(int i) { return i < 37 ? k_kb[i] : M.game == G_LETTERS ? ".,?"[i - 37] : i == 37 ? KEY_BACK : KEY_OK; }

static bool allowed(char c)        /* in the first game, only the letters given so far */
{
    if (M.game != G_LETTERS) { return true; }
    for (uint32_t i = 0; i < koch(); i++) { if (k_koch[i] == c) { return true; } }
    return false;
}

static void draw_key(int i)
{
    const GfxTheme* t = Gfx_Theme();
    const char c = kb_char(i);
    const bool ok = allowed(c), mark = i == M.cur || (c == KEY_OK && M.cur >= 38);
    int w = 30;
    if (c == KEY_OK) { if (i == 39) { return; } w = 62; }
    const uint16_t bg = mark ? t->accent : ok ? t->pill_off : t->bg, fg = mark ? t->on_accent : ok ? t->text : t->panel_alt;
    char s[3] = { c, '\0', '\0' };
    if (c == KEY_OK) { s[0] = 'O'; s[1] = 'K'; }
    const int x = i % 10 * 32 + 1, y = KB_Y + i / 10 * KB_H;
    Gfx_RRectAA(x, y, w, KB_H - 2, 4, bg, t->bg);
    Gfx_Text(x + w / 2, y + (KB_H - 2 - Gfx_Font16.height) / 2, s, &Gfx_Font16, fg, bg, GFX_ALIGN_CENTER);
}

static void draw_head(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[24];
    Gfx_TextFixedField(6, 3, 100, k_name[M.game], &Gfx_Font12, t->accent, t->panel, GFX_ALIGN_LEFT);
    if (M.game == G_PILEUP) { const uint32_t s = M.end > M.t ? (M.end - M.t) / 1000u : 0u; snprintf(b, sizeof b, "%u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60u)); }
    else                    { snprintf(b, sizeof b, "%u PPM", (unsigned)M.wpm); }
    Gfx_TextFixedField(110, 3, 60, b, &Gfx_Font12, t->warn, t->panel, GFX_ALIGN_CENTER);
    if (M.game == G_LETTERS)     { snprintf(b, sizeof b, "%u de %u letras", (unsigned)koch(), (unsigned)KOCH_N); }
    else if (M.game == G_PILEUP) { snprintf(b, sizeof b, "%u puntos", (unsigned)M.points); }
    else                         { snprintf(b, sizeof b, "%u/%u  %u p.", (unsigned)M.done, (unsigned)TOTAL, (unsigned)M.points); }
    Gfx_TextFixedField(180, 3, 134, b, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_RIGHT);
}

static void draw_typed(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_TextFixedField(48, 31, 224, M.typed[0] ? M.typed : M.state == S_SOUND ? "_" : "", &Gfx_Font16, t->text, t->panel, GFX_ALIGN_CENTER);
}

static void note(const char* s, uint16_t col) { Gfx_TextFixedField(4, 61, 312, s, &Gfx_Font12, col, Gfx_Theme()->bg, GFX_ALIGN_CENTER); }

static void draw_lamp(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_RRectAA(10, 28, 24, 24, 12, M.lamp ? t->warn : t->panel, t->bg);
}

static void game_keys(void)
{
    Widget_SoftKey(0, "REPITE", WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(1, M.cur >= 0 ? "PONER" : "BORRAR", M.cur < 0 && M.game == G_LETTERS ? WKEY_DISABLED : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(2, "OK", M.game == G_LETTERS ? WKEY_DISABLED : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(3, "NO SE", M.game == G_PILEUP ? WKEY_DISABLED : WKEY_NORMAL, &Gfx_Font12);
    Widget_SoftKey(4, "SALIR", WKEY_NORMAL, &Gfx_Font12);
}

static void sound(void)
{
    const uint32_t eff = longer() && (M.game == G_GROUPS || M.game == G_WORDS) && M.wpm > 12u ? M.wpm * 3u / 4u : 0u;
    play(0, M.ask, M.wpm, eff, tone(), 100u);
}

static void next(void)
{
    M.typed[0] = '\0';
    M.again = 0u;
    if (M.game == G_LETTERS) {
        do { M.ask[0] = k_koch[rnd(4) || koch() < 4u ? rnd(koch()) : koch() - 1u - rnd(2)]; } while (M.ask[0] == M.last && rnd(4));     /* the new ones, a little more */
        M.last = M.ask[0];
        M.ask[1] = '\0';
    } else if (M.game == G_GROUPS) {
        const uint32_t n = koch() < 10u ? KOCH_N : koch();
        for (int i = 0; i < 5; i++) { do { M.ask[i] = k_koch[rnd(n)]; } while (strchr(".,?", M.ask[i])); }
        M.ask[5] = '\0';
    } else if (M.game == G_WORDS) {
        snprintf(M.ask, sizeof M.ask, "%s", k_words[rnd(sizeof k_words / sizeof k_words[0])]);
    } else {
        callsign(M.ask);
    }
    M.state = S_BEFORE;
    M.t = M.now() + (M.game == G_LETTERS ? 250u : 500u);
}

static void pile_new(uint32_t i, uint32_t wait)
{
    callsign(M.pu[i]);
    M.pu_wpm[i] = (uint8_t)(speed() + rnd(9));
    M.pu_wpm[i] = (uint8_t)(M.pu_wpm[i] > 9u ? M.pu_wpm[i] - 4u : 5u);            /* each one at its pace */
    M.pu_t[i] = M.now() + wait + rnd(1500);
}

static void start(void)
{
    M.seed ^= M.now() * 2654435761u;
    if (!M.seed) { M.seed = 1u; }
    M.wpm = M.game == G_LETTERS && speed() < 15u ? 15u : speed();                 /* letters always fast: Koch's advice */
    M.points = M.top = M.done = M.right = 0u;
    M.ac_n = M.ac_ok = 0u;
    M.cur = -1;
    M.typed[0] = '\0';
    M.page = P_GAME;
    M.dirty = true;
    M.t = M.now();
    M.end = M.t + PILE_MS;
    hush();
    if (M.game == G_PILEUP) { M.state = S_SOUND; for (uint32_t i = 0; i < VOICES; i++) { pile_new(i, 400u); } } else { next(); }
}

static void finish(void)
{
    hush();
    const uint32_t best = M.cfg[2u + M.game], p = M.points > 65535u ? 65535u : M.points;
    M.record = p > best;
    if (M.record) { M.cfg[2u + M.game] = (uint16_t)p; }
    M.page = P_RESULT;
    M.dirty = true;
}

static void quit_game(void) { if (M.done) { finish(); } else { hush(); M.page = P_MENU; M.dirty = true; } }

static void answer(bool give_up)
{
    const GfxTheme* t = Gfx_Theme();
    const bool ok = !give_up && !strcmp(M.typed, M.ask);
    char b[32];
    uint32_t wait = ok ? 450u : 1900u;
    hush();
    M.done++;
    if (ok) {
        M.right++;
        M.points += M.wpm * (uint32_t)strlen(M.ask) / (M.again ? 2u : 1u);
        if (!M.again && M.wpm > M.top) { M.top = M.wpm; }
        note("BIEN", t->ok);
        if (M.game != G_LETTERS && !M.again && M.wpm < 60u) { M.wpm++; }
    } else {
        const char* c = M.game == G_LETTERS ? Morse_Code(M.ask[0]) : NULL;
        snprintf(b, sizeof b, "ERA  %s   %s", M.ask, c ? c : "");
        note(b, t->warn);
        if (M.game != G_LETTERS) { M.wpm = M.wpm > 6u ? M.wpm - 2u : 5u; }
    }
    if (M.game == G_LETTERS) {                               /* 18 right of 20: two more letters */
        M.ac_n++;
        M.ac_ok = (uint8_t)(M.ac_ok + ok);
        if (M.ac_n >= 20u) {
            const uint32_t k = koch();
            if (M.ac_ok >= 18u && k < KOCH_N) {
                set0(k + 2u, speed());
                snprintf(b, sizeof b, "NUEVAS:  %c %s   %c %s", k_koch[k], Morse_Code(k_koch[k]), k_koch[k + 1u], Morse_Code(k_koch[k + 1u]));
                note(b, t->accent);
                wait = 3000u;
            } else if (M.ac_ok < 12u && k > 2u) { set0(k - 2u, speed()); }
            if (koch() != k) { for (int i = 0; i < KB_N; i++) { draw_key(i); } }
            M.ac_n = M.ac_ok = 0u;
        }
    }
    M.state = S_SHOW;
    M.t = M.now() + wait;
    draw_head();
}

static void pile_answer(void)
{
    const GfxTheme* t = Gfx_Theme();
    const uint32_t now = M.now();
    bool some = false;
    if (!M.typed[0]) { note("ESCRIBE UN INDICATIVO, O UN TROZO", t->text_dim); return; }
    for (uint32_t i = 0; i < VOICES; i++) {
        if (strcmp(M.typed, M.pu[i])) { continue; }
        M.right++; M.done++;
        M.points += M.pu_wpm[i] * (uint32_t)strlen(M.pu[i]);
        if (M.pu_wpm[i] > M.top) { M.top = M.pu_wpm[i]; }
        note("TRABAJADO", t->ok);
        play(i, "TU", 28u, 0u, tone(), 90u);
        pile_new(i, 1500u);
        M.typed[0] = '\0';
        draw_typed(); draw_head();
        return;
    }
    for (uint32_t i = 0; i < VOICES; i++) { some = some || strstr(M.pu[i], M.typed) != NULL; }
    some = some && M.typed[1];
    if (some) { note("SOLO LOS QUE LLEVAN ESO", t->accent); } else { M.done++; note("NADIE: REPITEN TODOS", t->warn); }
    for (uint32_t i = 0; i < VOICES; i++) {                  /* a piece: only those who have it answer */
        const bool he = !some || strstr(M.pu[i], M.typed) != NULL;
        s_v[i].on = false;
        M.pu_t[i] = now + (he ? 300u + rnd(some ? 300u : 1200u) : 6000u);
    }
    M.typed[0] = '\0';
    draw_typed(); draw_head();
}

static void press(char c)
{
    const size_t n = strlen(M.typed);
    if (M.state == S_SHOW) { return; }
    if (c == KEY_OK) {
        if (M.game == G_PILEUP) { pile_answer(); }
        else if (n)             { answer(false); }
        else                    { note("ESCRIBE LO QUE OIGAS", Gfx_Theme()->text_dim); }
        return;
    }
    if (c == KEY_BACK) { if (n) { M.typed[n - 1u] = '\0'; draw_typed(); } return; }
    if (!Morse_Code(c) || !allowed(c) || n >= 10u) { return; }
    if (M.game == G_LETTERS && M.state != S_SOUND) { return; }          /* not heard yet */
    M.typed[n] = c;
    M.typed[n + 1u] = '\0';
    draw_typed();
    if (M.game == G_LETTERS) { answer(false); }
}

static void again(void)
{
    if (M.game == G_PILEUP) { for (uint32_t i = 0; i < VOICES; i++) { M.pu_t[i] = M.now() + rnd(900); } note("REPITEN TODOS", Gfx_Theme()->text_dim); }
    else if (M.state == S_SOUND) { M.again = 1u; note("OTRA VEZ (VALE LA MITAD)", Gfx_Theme()->text_dim); sound(); }
}

static void game_step(void)
{
    const uint32_t now = M.now();
    if (M.lamp != (uint8_t)s_lamp) { M.lamp = (uint8_t)s_lamp; draw_lamp(); }
    if (M.game == G_PILEUP) {
        M.t = now;
        if ((int32_t)(now - M.end) >= 0) { finish(); return; }
        if (M.sec != now / 1000u) { M.sec = now / 1000u; draw_head(); }
        for (uint32_t i = 0; i < VOICES; i++) {
            if ((int32_t)(now - M.pu_t[i]) < 0) { continue; }
            const uint32_t hz = tone() - 120u + 120u * i;
            play(i, M.pu[i], M.pu_wpm[i], 0u, hz, 45u + 15u * ((i + M.pu_n++) % 3u));
            M.pu_t[i] = now + 14000u * (uint32_t)strlen(M.pu[i]) / M.pu_wpm[i] + 1500u + rnd(4000);
        }
        return;
    }
    if (M.state == S_SOUND || (int32_t)(now - M.t) < 0) { return; }
    if (M.state == S_BEFORE) { M.state = S_SOUND; draw_typed(); sound(); return; }
    if (M.done >= TOTAL && M.game != G_LETTERS) { finish(); return; }
    note("", 0);
    next();
    draw_typed();
}

/* ================================================================ pages */
#define ROW_Y 24
#define ROW_H 38
#define SETUPS 4

static void draw_row(int i)
{
    const GfxTheme* t = Gfx_Theme();
    const int y = ROW_Y + i * ROW_H;
    const bool sel = i == M.row;
    const uint16_t bg = sel ? t->accent : t->panel, fg = sel ? t->on_accent : t->text, dim = sel ? t->on_accent : t->text_dim;
    char b[24];
    Gfx_RRectAA(4, y, 312, ROW_H - 4, 5, bg, t->bg);
    if (M.page == P_MENU) {
        Gfx_Text(12, y + 3, k_name[i], &Gfx_Font12, fg, bg, GFX_ALIGN_LEFT);
        Gfx_Text(12, y + 19, k_what[i], &Gfx_Font10, dim, bg, GFX_ALIGN_LEFT);
        if (i == G_LETTERS)       { snprintf(b, sizeof b, "%u de %u", (unsigned)koch(), (unsigned)KOCH_N); }
        else if (M.cfg[2 + i])    { snprintf(b, sizeof b, "Mejor: %u", (unsigned)M.cfg[2 + i]); }
        else                      { b[0] = '\0'; }
        Gfx_Text(308, y + 4, b, &Gfx_Font10, fg, bg, GFX_ALIGN_RIGHT);
        return;
    }
    static const char* const nm[SETUPS] = { "Velocidad al empezar", "Pausas largas", "Tono", "Letras que ya se" };
    if (i == 0)      { snprintf(b, sizeof b, "%u PPM", (unsigned)speed()); }
    else if (i == 1) { snprintf(b, sizeof b, "%s", longer() ? "SI" : "NO"); }
    else if (i == 2) { snprintf(b, sizeof b, "%u Hz", (unsigned)tone()); }
    else             { snprintf(b, sizeof b, "%u de %u", (unsigned)koch(), (unsigned)KOCH_N); }
    Gfx_Text(12, y + 10, nm[i], &Gfx_Font12, fg, bg, GFX_ALIGN_LEFT);
    for (int k = 0; k < 2; k++) {
        Gfx_RRectAA(k ? 278 : 176, y + 3, 34, ROW_H - 10, 4, t->pill_off, bg);
        Gfx_Text(k ? 295 : 193, y + 8, k ? "+" : "-", &Gfx_Font16, t->text, t->pill_off, GFX_ALIGN_CENTER);
    }
    Gfx_Text(244, y + 10, b, &Gfx_Font12, fg, bg, GFX_ALIGN_CENTER);
}

static int rows(void) { return M.page == P_MENU ? GAMES : SETUPS; }

static void select_row(int i)
{
    const int old = M.row;
    i = (i + rows()) % rows();
    M.row = (uint8_t)i;
    if (old != i) { if (old < rows()) { draw_row(old); } draw_row(i); }
}

static void change(int d)
{
    uint32_t k = koch(), w = speed(), hz = tone();
    bool l = longer();
    switch (M.row) {
    case 0:  w = d > 0 ? (w < 50u ? w + 1u : 50u) : (w > 5u ? w - 1u : 5u); break;
    case 1:  l = !l; break;
    case 2:  hz = d > 0 ? (hz < 900u ? hz + 25u : 900u) : (hz > 400u ? hz - 25u : 400u); break;
    default: k = d > 0 ? (k < KOCH_N ? k + 2u : KOCH_N) : (k > 3u ? k - 2u : 2u); break;
    }
    set0(k, w); set1(hz, l);
    draw_row(M.row);
    play(0, M.row == 3 ? (char[2]){ k_koch[k - 1u], '\0' } : "V", w < 12u ? 12u : w, 0u, hz, 100u);      /* how it sounds */
}

static void morse_draw_full(void)
{
    const GfxTheme* t = Gfx_Theme();
    char b[40];
    M.dirty = false;
    Gfx_Fill(0, 0, GFX_SCR_W, 20, t->panel);
    Gfx_Fill(0, 20, GFX_SCR_W, GFX_SCR_H - 20, t->bg);
    if (M.page == P_GAME) {
        draw_head();
        Gfx_RRectAA(44, 25, 232, 30, 5, t->panel, t->bg);
        draw_typed();
        draw_lamp();
        for (int i = 0; i < KB_N; i++) { draw_key(i); }
        game_keys();
        return;
    }
    static const char* const title[] = { "MORSE: ENTRENADOR (NO TRANSMITE)", "", "MORSE: RESULTADO", "MORSE: AJUSTES" };
    Gfx_Text(6, 3, title[M.page], &Gfx_Font12, t->accent, t->panel, GFX_ALIGN_LEFT);
    if (M.page == P_RESULT) {
        Gfx_Text(160, 40, k_name[M.game], &Gfx_Font16, t->text, t->bg, GFX_ALIGN_CENTER);
        snprintf(b, sizeof b, "%u PUNTOS", (unsigned)M.points);
        Gfx_Text(160, 72, b, &Gfx_Font16, t->warn, t->bg, GFX_ALIGN_CENTER);
        snprintf(b, sizeof b, "%u bien de %u", (unsigned)M.right, (unsigned)M.done);
        Gfx_Text(160, 104, b, &Gfx_Font12, t->text, t->bg, GFX_ALIGN_CENTER);
        if (M.top) { snprintf(b, sizeof b, "Lo mas rapido: %u PPM", (unsigned)M.top); Gfx_Text(160, 126, b, &Gfx_Font12, t->text, t->bg, GFX_ALIGN_CENTER); }
        if (M.record) { Gfx_Text(160, 152, "RECORD NUEVO", &Gfx_Font16, t->ok, t->bg, GFX_ALIGN_CENTER); }
        static const char* const k[5] = { "OTRA VEZ", "", "", "", "MENU" };
        for (int i = 0; i < 5; i++) { Widget_SoftKey(i, k[i], k[i][0] ? WKEY_NORMAL : WKEY_DISABLED, &Gfx_Font12); }
        return;
    }
    if (M.row >= rows()) { M.row = 0u; }
    for (int i = 0; i < rows(); i++) { draw_row(i); }
    static const char* const km[2][5] = { { "EMPEZAR", "ANT.", "SIG.", "AJUSTES", "SALIR" }, { "-", "ANT.", "SIG.", "+", "VOLVER" } };
    for (int i = 0; i < 5; i++) { Widget_SoftKey(i, km[M.page == P_SETUP][i], WKEY_NORMAL, &Gfx_Font12); }
}

static void go(uint8_t page) { hush(); if (page == P_SETUP) { M.game = M.row; } M.row = page == P_MENU ? M.game : 0u; M.page = page; M.dirty = true; }

static bool morse_on_key(uint8_t key, bool hold)
{
    (void)hold;
    int k;
    switch (key) {
    case BUTTON_F1_PRESSED: k = 0; break;
    case BUTTON_F2_PRESSED: k = 1; break;
    case BUTTON_F3_PRESSED: k = 2; break;
    case BUTTON_F4_PRESSED: k = 3; break;
    case BUTTON_F5_PRESSED: k = 4; break;
    default: return false;
    }
    if (M.page == P_GAME) {
        if (k == 0)      { again(); }
        else if (k == 1) { press(M.cur >= 0 ? kb_char(M.cur) : KEY_BACK); }
        else if (k == 2) { if (M.game != G_LETTERS) { press(KEY_OK); } }
        else if (k == 3) { if (M.game != G_PILEUP && M.state == S_SOUND) { answer(true); } }
        else             { quit_game(); }
    } else if (M.page == P_RESULT) {
        if (k == 0) { start(); } else if (k == 4) { M.row = M.game; go(P_MENU); }
    } else if (k == 1 || k == 2) {
        select_row(M.row + (k == 1 ? -1 : 1));
    } else if (M.page == P_SETUP) {
        if (k == 4) { go(P_MENU); } else { change(k == 0 ? -1 : 1); }
    } else if (k == 0) { M.game = M.row; start(); }
    else if (k == 3)   { go(P_SETUP); }
    else if (M.leave)  { M.leave(); }
    return true;
}

static void morse_on_enc(uint8_t enc, int delta)
{
    const int d = delta > 0 ? 1 : -1;
    if (delta == 0 || M.page == P_RESULT) { return; }
    if (M.page == P_GAME) {                                  /* without touching: the dial marks a letter and F2 puts it */
        const int old = M.cur;
        int n = 0;
        do { M.cur = (int8_t)((M.cur + d + KB_N) % KB_N); } while ((!allowed(kb_char(M.cur)) || M.cur == 39) && ++n < KB_N);
        if (old >= 0) { draw_key(old); } else { game_keys(); }
        draw_key(M.cur);
    } else if (M.page == P_SETUP && enc == 2u) { change(d); }
    else { select_row(M.row + d); }
}

bool MorseApp_OnTouch(int x, int y, bool hold)
{
    if (y >= WIDGET_SOFTKEY_Y) {
        static const uint8_t k[5] = { BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED };
        const int i = x / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < 5 && morse_on_key(k[i], hold);
    }
    if (M.page == P_GAME) {
        if (y < 58) { again(); return true; }                /* the box or the lamp: once more */
        const int i = (y - KB_Y) / KB_H * 10 + x / 32;
        if (y < KB_Y || i >= KB_N) { return false; }
        if (M.cur >= 0) { const int old = M.cur; M.cur = -1; draw_key(old); game_keys(); }
        press(kb_char(i));
        return true;
    }
    const int r = (y - ROW_Y) / ROW_H;
    if (M.page == P_RESULT || y < ROW_Y || r >= rows()) { return false; }
    select_row(r);
    if (M.page == P_MENU)            { M.game = M.row; start(); }
    else                             { change(x >= 168 && x < 216 ? -1 : 1); }
    return true;
}

bool MorseApp_OnUsbKey(uint8_t usage, char ch)
{
    if (!s_open || M.page != P_GAME) { return false; }
    if (ch >= 'a' && ch <= 'z') { ch = (char)(ch - 32); }
    press(usage == UK_BACKSPACE ? KEY_BACK : usage == UK_ENTER || usage == UK_KP_ENTER ? KEY_OK : ch == ' ' ? '\0' : ch);
    if (ch == ' ') { again(); }
    return true;
}

static void morse_enter(void)  { hush(); M.page = P_MENU; M.dirty = true; s_open = true; if (M.block) { M.block(1u); } }
static void morse_exit(void)   { s_open = false; hush(); if (M.block) { M.block(0u); } }
static void morse_update(void)
{
    if (M.dirty) { morse_draw_full(); return; }
    if (M.page == P_GAME) { game_step(); if (M.dirty) { morse_draw_full(); } }
}

const Screen Morse_Screen = { "MORSE", morse_enter, morse_exit, morse_draw_full, morse_update, morse_on_key, morse_on_enc };
