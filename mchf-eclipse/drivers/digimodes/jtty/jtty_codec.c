/* EA2OY fork - JTTY frame and message codec. GPLv3. See jtty_codec.h. */
#include "jtty_codec.h"
#include <stdio.h>
#include <string.h>

const uint8_t jtty_sync[JTTY_SYNC_N] = { 0, 2, 2, 3, 0, 0, 3, 2, 1, 3, 1, 2, 0 };

static const char k_alpha[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +-./?!\"#$%,&*()_'=[]{}<>|:;";
static const char* const k_control[18] = {
    "AGN?", "CALL?", "AGN CALL", "NR?", "AGN NR", "EXCH?", "STATE?", "SECTION?", "ZONE?", "GRID?",
    "RPRT?", "QSL TU", "TU", "QRZ?", "QSO B4", "WAIT", "NIL?", "OK?"
};
static const char k_sections[86][4] = {
    "AB", "AK", "AL", "AR", "AZ", "BC", "CO", "CT", "DE", "EB", "EMA", "ENY", "EPA", "EWA", "GA",
    "GH", "IA", "ID", "IL", "IN", "KS", "KY", "LA", "LAX", "NS", "MB", "MDC", "ME", "MI", "MN",
    "MO", "MS", "MT", "NC", "ND", "NE", "NFL", "NH", "NL", "NLI", "NM", "NNJ", "NNY", "TER", "NTX",
    "NV", "OH", "OK", "ONE", "ONN", "ONS", "OR", "ORG", "PAC", "PR", "QC", "RI", "SB", "SC", "SCV",
    "SD", "SDG", "SF", "SFL", "SJV", "SK", "SNJ", "STX", "SV", "TN", "UT", "VA", "VI", "VT", "WCF",
    "WI", "WMA", "WNY", "WPA", "WTX", "WV", "WWA", "WY", "DX", "PE", "NB"
};

static bool is_dig(char c) { return c >= '0' && c <= '9'; }
static bool is_up(char c)  { return c >= 'A' && c <= 'Z'; }

/* ---------------------------------------------------------------- channel code */

static uint32_t parity(uint32_t v)
{
    v ^= v >> 8;
    v ^= v >> 4;
    return (0x6996u >> (v & 15u)) & 1u;
}

uint8_t Jtty_RegTone(uint32_t reg)
{
    const uint32_t b0 = parity(reg & 01167u), b1 = parity(reg & 01545u);
    return (uint8_t)(2u * b0 + (b0 ^ b1));
}

static uint32_t crc12(uint64_t bits, int n)     /* the n low bits, highest first */
{
    uint32_t reg = 0u;
    while (n-- > 0) {
        reg ^= (uint32_t)((bits >> n) & 1u) << 11;
        reg = ((reg & 0x800u) ? ((reg << 1) ^ 0x80Fu) : (reg << 1)) & 0xFFFu;
    }
    return reg;
}

uint64_t Jtty_InfoFromWord(uint32_t word, bool eom)
{
    const uint64_t pay = ((uint64_t)word << 2) | (eom ? 1u : 0u);
    return (pay << 12) | crc12(pay, JTTY_PAYLOAD_N);
}

bool Jtty_InfoToWord(uint64_t info, uint32_t* word, bool* eom)
{
    if (crc12(info, JTTY_DATA_N) != 0u) { return false; }
    const uint64_t pay = info >> 12;
    char tmp[24];
    bool t5;
    if ((pay & 2u) || Jtty_RenderWord((uint32_t)(pay >> 2), tmp, &t5) == 0) { return false; }
    *word = (uint32_t)(pay >> 2);
    *eom  = (pay & 1u) != 0u;
    return true;
}

void Jtty_InfoToTones(uint64_t info, uint8_t tones[JTTY_DATA_N])
{
    uint32_t state = (uint32_t)(info & 0x1FFu);     /* tail-biting: starts where it will end */
    for (int i = 0; i < JTTY_DATA_N; i++) {
        const uint32_t reg = (state << 1) | (uint32_t)((info >> (JTTY_DATA_N - 1 - i)) & 1u);
        tones[i] = Jtty_RegTone(reg);
        state = reg & 0x1FFu;
    }
}

/* ---------------------------------------------------------------- calls */

#define CALL28_BASE (2063592u + 4194304u)     /* tokens and hashes live below the standard calls */

static bool chk_call(const char* c)
{
    const int n = (int)strlen(c);
    if (n < 3 || n > 6 || c[0] == 'Q' || !(is_up(c[0]) || is_up(c[1]))) { return false; }
    int s = is_dig(c[2]) ? 3 : is_dig(c[1]) ? 2 : 0;
    if (s == 0 || n - s < 1 || n - s > 3) { return false; }
    for (int i = 0; i < n; i++) {
        if (!is_up(c[i]) && !(is_dig(c[i]) && i < s)) { return false; }
    }
    return strncmp(c, "3D0", 3) != 0;            /* that code stands for 3DA0, which does not fit */
}

static uint32_t call28(const char* c)            /* 0 = not a standard call */
{
    if (!chk_call(c)) { return 0u; }
    char b[7] = "      ";
    const int n = (int)strlen(c), off = is_dig(c[2]) ? 0 : 1;
    if (n + off > 6) { return 0u; }
    memcpy(b + off, c, (size_t)n);
    uint32_t v = (b[0] == ' ') ? 0u : is_dig(b[0]) ? (uint32_t)(b[0] - '0' + 1) : (uint32_t)(b[0] - 'A' + 11);
    v = v * 36u + (is_dig(b[1]) ? (uint32_t)(b[1] - '0') : (uint32_t)(b[1] - 'A' + 10));
    v = v * 10u + (uint32_t)(b[2] - '0');
    for (int i = 3; i < 6; i++) { v = v * 27u + ((b[i] == ' ') ? 0u : (uint32_t)(b[i] - 'A' + 1)); }
    return CALL28_BASE + v;
}

static bool uncall28(uint32_t v, char out[8])
{
    if (v < CALL28_BASE) { return false; }
    v -= CALL28_BASE;
    char b[7];
    b[6] = '\0';
    for (int i = 5; i > 2; i--) { b[i] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ"[v % 27u]; v /= 27u; }
    b[2] = (char)('0' + v % 10u); v /= 10u;
    b[1] = k_alpha[v % 36u];      v /= 36u;
    if (v > 36u) { return false; }
    b[0] = v ? k_alpha[v - 1u] : ' ';
    for (int i = 5; i > 2 && b[i] == ' '; i--) { b[i] = '\0'; }
    strcpy(out, (b[0] == ' ') ? b + 1 : b);
    return chk_call(out);
}

bool Jtty_IsStdCall(const char* call) { return call28(call) != 0u; }

/* ---------------------------------------------------------------- atoms */

enum { NK_SERIAL = 0, NK_CQZ, NK_ITUZ, NK_AGE, NK_POWER, NK_CHECK, NK_YEAR, NK_GENERIC };
#define MAX_NUMBER 131071u

static uint32_t struct30(uint32_t family, uint32_t body) { return (((body << 3) | family) << 2) | 2u; }

static bool base36(uint32_t v, int n, char out[4])
{
    if (v >= (n == 3 ? 46656u : 1296u) || (n == 3 && v < 1296u)) { return false; }
    out[n] = '\0';
    while (n-- > 0) { out[n] = k_alpha[v % 36u]; v /= 36u; }
    return true;
}

static int unbase36(const char* s, int n)        /* -1 = not a token */
{
    int v = 0;
    if (n < 2 || n > 3) { return -1; }
    for (int i = 0; i < n; i++) {
        if (!is_dig(s[i]) && !is_up(s[i])) { return -1; }
        v = v * 36 + (is_dig(s[i]) ? s[i] - '0' : s[i] - 'A' + 10);
    }
    return (n == 3 && v < 1296) ? -1 : v;
}

int Jtty_RenderWord(uint32_t w, char* out, bool* text5)
{
    char t[8];
    const uint32_t body = w >> 5;
    const char* r = ((body >> 26) & 1u) ? "599 " : "";
    *text5 = false;
    out[0] = '\0';
    if (w == 0u) { return 0; }
    switch (w & 3u) {
    case 0:
    case 1: {
        static const char* const fmt[6] = { "CQ %s CQ", "%s", "TU %s CQ", "%s TU", "%s AGN?", "TU NOW %s" };
        const uint32_t n2 = (w >> 2) & 3u, act = (w & 1u) ? n2 + 4u : n2;
        if (act > 5u || !uncall28(w >> 4, t)) { return 0; }
        return snprintf(out, 24, fmt[act], t);
    }
    case 3:
        for (int i = 0; i < 5; i++) { out[i] = k_alpha[(w >> (26 - 6 * i)) & 63u]; }
        out[5] = '\0';
        *text5 = true;
        return 5;
    default:
        break;
    }
    switch ((w >> 2) & 7u) {
    case 0: {
        const uint32_t kind = (body >> 22) & 15u, v = (body >> 5) & 0x1FFFFu;
        if ((body & 31u) || kind > NK_GENERIC || (kind == NK_CQZ && (v < 1u || v > 40u)) ||
            (kind == NK_ITUZ && (v < 1u || v > 90u)) || (kind == NK_YEAR && v > 9999u)) { return 0; }
        const int width = (kind == NK_SERIAL) ? 3 : (kind == NK_YEAR) ? 4 :
                          (kind == NK_CQZ || kind == NK_ITUZ || kind == NK_CHECK) ? 2 : 1;
        return snprintf(out, 24, "%s%0*lu", r, width, (unsigned long)v);
    }
    case 1:
        if ((body & 31u) || ((body >> 22) & 15u) > 4u ||
            !base36((body >> 5) & 0xFFFFu, 2 + (int)((body >> 21) & 1u), t)) { return 0; }
        return snprintf(out, 24, "%s%s", r, t);
    case 2: {
        const uint32_t pair = (body >> 1) & 0x7FFFFFu, hi = (pair >> 17) & 63u, sub = body >> 24;
        if ((body & 1u) || sub > 1u) { return 0; }
        if (sub == 0u) {
            if (hi < 1u || hi > 40u || !base36(pair & 0xFFFFu, 2 + (int)((pair >> 16) & 1u), t)) { return 0; }
            return snprintf(out, 24, "599 %02u %s", (unsigned)hi, t);
        }
        const uint32_t cls = (pair >> 14) & 7u, sec = (pair >> 7) & 127u;
        if (hi < 1u || hi > 32u || cls > 5u || sec < 1u || sec > 86u || (pair & 127u)) { return 0; }
        return snprintf(out, 24, "%u%c %s", (unsigned)hi, (char)('A' + cls), k_sections[sec - 1u]);
    }
    case 3: {
        const uint32_t ser = (body >> 12) & 0x3FFFu, min = (body >> 1) & 0x7FFu;
        if ((body & 1u) || min > 1439u) { return 0; }
        return snprintf(out, 24, "%s%03u %02u%02u", r, (unsigned)ser, (unsigned)(min / 60u), (unsigned)(min % 60u));
    }
    case 4: {
        const uint32_t sub = body >> 23;
        if (sub == 0u) {
            const uint32_t id = (body >> 16) & 127u;
            return ((body & 0xFFFFu) || id >= 18u) ? 0 : snprintf(out, 24, "%s", k_control[id]);
        }
        const uint32_t x = (body >> 7) & 0x7FFFu;
        if (sub != 1u || (body & 127u) || x >= 32400u) { return 0; }
        return snprintf(out, 24, "%s%c%c%u%u", ((body >> 22) & 1u) ? "599 " : "", (char)('A' + x / 1800u),
                        (char)('A' + (x / 100u) % 18u), (unsigned)((x / 10u) % 10u), (unsigned)(x % 10u));
    }
    default:
        return 0;
    }
}

/* ---------------------------------------------------------------- packer: dynamic program from the end */

typedef struct {
    const char* msg;
    int         n;
    uint32_t    word[JTTY_MAX_CHARS + 1];
    uint16_t    key[JTTY_MAX_CHARS + 1];          /* 700 = free text */
    uint8_t     cost[JTTY_MAX_CHARS + 1];
    uint8_t     next[JTTY_MAX_CHARS + 1];
} plan_t;

#define KEY_TEXT5 700u

static void consider(plan_t* p, int i, uint32_t word, unsigned key, int next)
{
    const int cost = 1 + p->cost[next];
    if (cost > JTTY_MAX_FRAMES || cost > p->cost[i]) { return; }
    if (cost == p->cost[i]) {
        const bool t = key == KEY_TEXT5, bt = p->key[i] == KEY_TEXT5;
        if (t && !bt) { return; }
        if (t == bt && (next < p->next[i] || (next == p->next[i] && key >= p->key[i]))) { return; }
    }
    p->cost[i] = (uint8_t)cost;
    p->next[i] = (uint8_t)next;
    p->word[i] = word;
    p->key[i]  = (uint16_t)key;
}

/* a structured atom counts only if it reads exactly as the text at i, followed by a space or the end */
static void offer(plan_t* p, int i, uint32_t word, unsigned key)
{
    char r[24];
    bool t5;
    const int len = Jtty_RenderWord(word, r, &t5), last = i + len;
    if (len == 0 || last > p->n || memcmp(p->msg + i, r, (size_t)len) != 0) { return; }
    if (last < p->n && p->msg[last] != ' ') { return; }
    consider(p, i, word, key, (last < p->n) ? last + 1 : p->n);
}

static long dec_value(const char* s, int n)      /* 1..6 digits up to MAX_NUMBER, else -1 */
{
    long v = 0;
    if (n < 1 || n > 6) { return -1; }
    for (int i = 0; i < n; i++) {
        if (!is_dig(s[i])) { return -1; }
        v = v * 10 + (s[i] - '0');
    }
    return (v <= (long)MAX_NUMBER) ? v : -1;
}

static void try_compact(plan_t* p, int i, jtty_profile_t prof)
{
    const char* w[3];
    int len[3] = { 0, 0, 0 }, nw = 0;
    for (int a = i; nw < 3 && a < p->n;) {
        const char* e = memchr(p->msg + a, ' ', (size_t)(p->n - a));
        w[nw] = p->msg + a;
        len[nw] = e ? (int)(e - w[nw]) : p->n - a;
        a += len[nw++] + 1;
    }
    for (int k = 0; k < nw; k++) {
        char c[8];
        if (len[k] > 6) { continue; }
        memcpy(c, w[k], (size_t)len[k]);
        c[len[k]] = '\0';
        const uint32_t n28 = call28(c);
        for (uint32_t act = 0u; n28 && act < 6u; act++) {
            offer(p, i, (n28 << 4) | ((act & 3u) << 2) | (act >> 2), 2u * act);
        }
    }
    for (uint32_t id = 0u; id < 18u; id++) { offer(p, i, struct30(4u, id << 16), 500u + 2u * id); }

    const bool rtty = (prof == JTTY_PROF_RTTY_RU);
    for (uint32_t role = 0u; role < 2u; role++) {
        if (role && (nw < 2 || len[0] != 3 || memcmp(w[0], "599", 3) != 0)) { break; }
        const char* f = w[role];
        const int fl = len[role];
        const long v = dec_value(f, fl);
        if (v >= 0) {
            offer(p, i, struct30(0u, (role << 26) | ((uint32_t)NK_GENERIC << 22) | ((uint32_t)v << 5)), 114u + role);
            if (role && rtty) { offer(p, i, struct30(0u, (role << 26) | ((uint32_t)v << 5)), 100u + role); }
        }
        if (fl == 4 && f[0] >= 'A' && f[0] <= 'R' && f[1] >= 'A' && f[1] <= 'R' && is_dig(f[2]) && is_dig(f[3])) {
            const uint32_t x = (uint32_t)((((f[0] - 'A') * 18 + (f[1] - 'A')) * 10 + (f[2] - '0')) * 10 + (f[3] - '0'));
            offer(p, i, struct30(4u, (1u << 23) | (role << 22) | (x << 7)), 600u + role);
        }
        const int tok = unbase36(f, fl);
        if (role && tok >= 0 && (is_up(f[0]) || is_up(f[1]) || (fl == 3 && is_up(f[2])))) {
            const uint32_t b = (role << 26) | ((uint32_t)(fl - 2) << 21) | ((uint32_t)tok << 5);
            offer(p, i, struct30(1u, b | (3u << 22)), 207u);
            if (rtty) { offer(p, i, struct30(1u, b), 201u); }
        }
    }
    if (nw >= 2 && len[0] >= 2 && len[0] <= 3 && len[1] <= 3) {
        const long cnt = dec_value(w[0], len[0] - 1);
        const char cls = w[0][len[0] - 1];
        for (uint32_t s = 0u; cnt >= 1 && cnt <= 32 && cls >= 'A' && cls <= 'F' && s < 86u; s++) {
            if ((int)strlen(k_sections[s]) == len[1] && memcmp(k_sections[s], w[1], (size_t)len[1]) == 0) {
                const uint32_t pair = ((uint32_t)cnt << 17) | ((uint32_t)(cls - 'A') << 14) | ((s + 1u) << 7);
                offer(p, i, struct30(2u, (1u << 24) | (pair << 1)), 302u);
            }
        }
    }
}

int Jtty_Pack(const char* text, jtty_profile_t prof, uint32_t words[JTTY_MAX_FRAMES], char* norm)
{
    char msg[JTTY_MAX_CHARS + 8];
    int n = 0;
    if (norm) { norm[0] = '\0'; }
    if (strlen(text) > JTTY_MAX_CHARS) { return -1; }
    for (const char* s = text; *s; s++) {
        char c = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : (*s == '~') ? ' ' : *s;
        if (!strchr(k_alpha, c)) { c = '#'; }
        if (c == ' ' && (n == 0 || msg[n - 1] == ' ')) { continue; }
        msg[n++] = c;
    }
    if (n > 0 && msg[n - 1] == ' ') { n--; }
    msg[n] = '\0';

    /* RTTY Roundup: serials travel with three digits at least */
    for (int i = 0; prof == JTTY_PROF_RTTY_RU && i + 4 < n; i++) {
        if (memcmp(msg + i, "599 ", 4) != 0 || (i > 0 && msg[i - 1] != ' ')) { continue; }
        int l = (int)strcspn(msg + i + 4, " ");
        const long v = dec_value(msg + i + 4, l);
        if (v < 0) { continue; }
        char b[8];
        const int bl = snprintf(b, sizeof(b), "%03ld", v);
        if (n - l + bl > JTTY_MAX_CHARS) { return -1; }
        memmove(msg + i + 4 + bl, msg + i + 4 + l, (size_t)(n - (i + 4 + l) + 1));
        memcpy(msg + i + 4, b, (size_t)bl);
        n += bl - l;
        i += 3 + bl;
    }
    if (norm) { strcpy(norm, msg); }
    if (n == 0) { return 0; }

    plan_t p;
    p.msg = msg;
    p.n = n;
    memset(p.cost, 200, sizeof(p.cost));
    p.cost[n] = 0u;
    for (int i = n - 1; i >= 0; i--) {
        uint32_t w = 0u;
        for (int k = 0; k < 5; k++) {
            const char c = (i + k < n) ? msg[i + k] : ' ';
            w = (w << 6) | (uint32_t)(strchr(k_alpha, c) - k_alpha);
        }
        consider(&p, i, (w << 2) | 3u, KEY_TEXT5, (i + 5 < n) ? i + 5 : n);
        if (i == 0 || msg[i - 1] == ' ') { try_compact(&p, i, prof); }
    }
    if (p.cost[0] > JTTY_MAX_FRAMES) { return -1; }
    int k = 0;
    for (int i = 0; i < n; i = p.next[i]) { words[k++] = p.word[i]; }
    return k;
}

int Jtty_WordsToTones(const uint32_t* words, int n, bool final, uint8_t* tones)
{
    for (int k = 0; k < n; k++) {
        memcpy(tones + k * JTTY_FRAME_N, jtty_sync, JTTY_SYNC_N);
        Jtty_InfoToTones(Jtty_InfoFromWord(words[k], final && k == n - 1), tones + k * JTTY_FRAME_N + JTTY_SYNC_N);
    }
    return n * JTTY_FRAME_N;
}
