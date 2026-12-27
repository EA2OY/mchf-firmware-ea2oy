/* EA2OY fork - NAVTEX messages. GPLv3. See navtex_msg.h.
 * The header alone does not identify a warning (two far stations may share the letter): the first characters
 * of the text must match too. A message counts as received only when it came whole and nearly clean. */
#include "navtex_msg.h"
#include <string.h>

#define SEEN      16
#define SIG       16                 /* characters of the text that are compared */
#define SEEN_MIN  (72u * 60u)        /* a station repeats a warning for three days at most */

typedef struct { char hdr[4]; char sig[SIG]; uint32_t min; uint8_t band; uint8_t used; } seen_t;
static seen_t  s_seen[SEEN];
static uint8_t s_seen_n;

static struct {
    enum { OUTSIDE = 0, HEADER, TEXT, DOUBT, SILENT } st;    /* DOUBT: looks repeated, waiting for its first characters */
    char     tail[4], hdr[4], sig[SIG], held[64];
    uint8_t  hdr_n, sig_n, held_n, colour, wait;
    uint16_t n, bad;
} M;
static uint16_t s_hidden, s_cnt[3];

static const struct { char letter; const char* name; } k_kind[NVM_KINDS] = {
    { 'A', "NAVEGACION" }, { 'B', "TEMPORAL" }, { 'C', "HIELOS" }, { 'D', "SALVAMENTO" }, { 'E', "PRONOSTICO" },
    { 'F', "PRACTICOS" }, { 'G', "AIS" }, { 'H', "LORAN" }, { 'J', "SATELITES" }, { 'K', "OTRAS AYUDAS" },
    { 'L', "NAVEGACION 2" }, { 'V', "ESPECIALES" }, { 'I', "OTROS" }, { 'Z', "SIN MENSAJES" }
};

const char* NavtexMsg_KindName(int k)   { return (k >= 0 && k < NVM_KINDS) ? k_kind[k].name : ""; }
char        NavtexMsg_KindLetter(int k) { return (k >= 0 && k < NVM_KINDS) ? k_kind[k].letter : ' '; }
bool        NavtexMsg_KindAlways(int k) { return NavtexMsg_KindLetter(k) == 'D'; }
void        NavtexMsg_SetHidden(uint16_t mask) { s_hidden = mask; }

static int kind_of(char c)
{
    if (c >= 'V' && c <= 'Y') { c = 'V'; }
    for (int k = 0; k < NVM_KINDS; k++) { if (k_kind[k].letter == c) { return k; } }
    return 12;                        /* OTROS */
}

void NavtexMsg_Reset(void)
{
    memset(&M, 0, sizeof M);
    memset(s_cnt, 0, sizeof s_cnt);
}

void NavtexMsg_Forget(void)
{
    memset(s_seen, 0, sizeof s_seen);
    s_seen_n = 0u;
    NavtexMsg_Reset();
}

void NavtexMsg_Counts(uint16_t* shown, uint16_t* repeated, uint16_t* hidden)
{
    *shown = s_cnt[0]; *repeated = s_cnt[1]; *hidden = s_cnt[2];
}

static seen_t* find(uint8_t band, uint32_t now)
{
    for (int i = 0; i < SEEN; i++) {
        seen_t* v = &s_seen[i];
        if (v->used && v->band == band && now - v->min < SEEN_MIN && memcmp(v->hdr, M.hdr, 4) == 0) { return v; }
    }
    return NULL;
}

static void puts_out(navtex_msg_out_t out, const char* s, uint8_t col) { while (*s) { out(*s++, col); } }

static void title(navtex_msg_out_t out, const char* what, uint8_t col)
{
    const char t[] = { M.hdr[0], M.hdr[1], M.hdr[2], M.hdr[3], ' ', '\0' };
    puts_out(out, t, col);
    puts_out(out, NavtexMsg_KindName(kind_of(M.hdr[1])), col);
    if (what) { puts_out(out, what, col); }
    out('\n', col);
}

static void show_or_hide(navtex_msg_out_t out)
{
    const int k = kind_of(M.hdr[1]);
    const bool urgent = NavtexMsg_KindAlways(k) || (M.hdr[2] == '0' && M.hdr[3] == '0');     /* number 00: always */
    if (!urgent && ((s_hidden >> k) & 1u)) {
        title(out, ": OCULTO", NVM_DIM);
        s_cnt[2]++;
        M.st = SILENT;
        return;
    }
    M.colour = M.hdr[1] == 'D' ? NVM_ALERT : (M.hdr[1] == 'A' || M.hdr[1] == 'B' || M.hdr[1] == 'L') ? NVM_WARN : NVM_NORMAL;
    title(out, NULL, M.colour);
    for (int i = 0; i < M.held_n; i++) { out(M.held[i], M.colour); }
    M.held_n = 0u;
    s_cnt[0]++;
    M.st = TEXT;
}

/* what was being held must not be lost if the message ends there */
static void finish(navtex_msg_out_t out, bool whole, uint8_t band, uint32_t now)
{
    if (M.st == DOUBT) { show_or_hide(out); }
    if (M.st == TEXT && whole && M.sig_n == SIG && M.n >= 20u && M.bad * 25u <= M.n) {
        seen_t* v = find(band, now);
        if (!v) { v = &s_seen[s_seen_n]; s_seen_n = (uint8_t)((s_seen_n + 1u) % SEEN); }
        memcpy(v->hdr, M.hdr, 4);
        memcpy(v->sig, M.sig, SIG);
        v->min = now; v->band = band; v->used = 1u;
    }
    if (M.st == TEXT) { out('\n', NVM_NORMAL); }
    M.st = OUTSIDE;
}

void NavtexMsg_Put(char c, uint8_t band, uint32_t now, navtex_msg_out_t out)
{
    memmove(M.tail, M.tail + 1, 3);
    M.tail[3] = c;
    if (memcmp(M.tail, "ZCZC", 4) == 0) {
        if (M.st == OUTSIDE) { out('\n', NVM_DIM); }
        else { finish(out, false, band, now); }
        M.wait = 0u;
        memset(M.hdr, 0, sizeof M.hdr);
        M.hdr_n = M.sig_n = M.held_n = 0u;
        M.n = M.bad = 0u;
        M.st = HEADER;
        return;
    }
    switch (M.st) {
    case HEADER:
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '*') { M.hdr[M.hdr_n++] = c; }
        else if (M.hdr_n == 0u && (c == ' ' || c == '\n')) { return; }
        if (M.hdr_n == 4u) {
            if (memchr(M.hdr, '*', 4) == NULL && M.hdr[1] != 'D' && find(band, now)) { M.st = DOUBT; }
            else { show_or_hide(out); }
        } else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '*')) {      /* odd header: show it as it is */
            for (int i = 0; i < M.hdr_n; i++) { out(M.hdr[i], NVM_NORMAL); }
            out(c, NVM_NORMAL);
            M.colour = NVM_NORMAL;
            M.st = TEXT;
        }
        return;
    case TEXT:
    case DOUBT:
    case SILENT: {
        const bool end = memcmp(M.tail, "NNNN", 4) == 0;
        M.n++;
        if (c == '*') { M.bad++; }
        if (M.sig_n < SIG && c > ' ') { M.sig[M.sig_n++] = c; }
        if (M.st == TEXT) { if (c != '\n' || M.n > 1u) { out(c, M.colour); } }
        else if (M.st == DOUBT) {
            M.held[M.held_n++] = c;
            const seen_t* v = find(band, now);
            if (!v || M.held_n >= sizeof M.held) { show_or_hide(out); }
            else if (M.sig_n == SIG) {
                int diff = 0;
                for (int i = 0; i < SIG; i++) { diff += v->sig[i] != M.sig[i]; }
                if (diff <= 4) { title(out, ": YA RECIBIDO", NVM_DIM); s_cnt[1]++; M.st = SILENT; }
                else { show_or_hide(out); }
            }
        }
        if (end) { finish(out, true, band, now); }
        return;
    }
    default: {                                               /* between messages: a message caught half way, or noise */
        const uint8_t n = memcmp(M.tail + 1, "ZCZ", 3) == 0 ? 3u : memcmp(M.tail + 2, "ZC", 2) == 0 ? 2u : c == 'Z' ? 1u : 0u;
        for (int i = 3 - M.wait; i <= 3 - n; i++) { out(M.tail[i], NVM_NORMAL); }     /* what may be the start of ZCZC waits */
        M.wait = n;
        return;
    }
    }
}
