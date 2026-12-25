/* JTTY codec against the vectors of WSJT-X itself (vectors/: pack_cases.tsv, MANIFEST.tsv; GPLv3, by way of mfsk-core). */
#include "jtty_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_fail, s_checks;
#define CHECK(c, ...) do { s_checks++; if (!(c)) { if (s_fail++ < 20) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static int split(char* l, char** f, int max)
{
    int n = 0;
    l[strcspn(l, "\r\n")] = '\0';
    for (char* p = l; n < max;) { f[n++] = p; p = strchr(p, '\t'); if (!p) { break; } *p++ = '\0'; }
    return n;
}

int main(int argc, char** argv)
{
    static char line[8192];
    char* f[16];
    char path[512];
    snprintf(path, sizeof(path), "%s/pack_cases.tsv", argv[1]);
    FILE* fp = fopen(path, "r");
    if (!fp) { printf("no %s\n", path); return 2; }
    int cases = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#') { continue; }
        const int n = split(line, f, 16);
        if (n < 3) { continue; }
        uint32_t w[16];
        const int want = atoi(f[2]), got = Jtty_Pack(f[1], (jtty_profile_t)(f[0][0] - '0'), w, NULL);
        CHECK(got == want, "[%s] frames %d, WSJT-X %d", f[1], got, want);
        cases++;
        if (got != want || want <= 0) { continue; }
        const char* p = f[3];
        for (int k = 0; k < got; k++) {
            char* e;
            const unsigned long long v = strtoull(p, &e, 16);
            const bool eom = (k == got - 1) && f[0][1] != 'n';
            CHECK(v == (((unsigned long long)w[k] << 2) | (eom ? 1u : 0u)), "[%s] frame %d", f[1], k);
            p = e + 1;
        }
    }
    fclose(fp);
    snprintf(path, sizeof(path), "%s/MANIFEST.tsv", argv[1]);
    fp = fopen(path, "r");
    if (!fp) { return 2; }
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || split(line, f, 16) < 8) { continue; }
        uint32_t w[16];
        static uint8_t t[JTTY_MAX_TONES];
        const jtty_profile_t pr = strstr(f[1], "roundup") ? JTTY_PROF_RTTY_RU : strstr(f[1], "field") ? JTTY_PROF_FIELD_DAY : JTTY_PROF_NONE;
        const int ns = Jtty_WordsToTones(w, Jtty_Pack(f[2], pr, w, NULL), true, t);
        CHECK(ns == atoi(f[6]), "%s: %d symbols", f[0], ns);
        const char* p = f[7];
        for (int i = 0; i < ns; i++, p += 2) { CHECK(*p == '0' + t[i], "%s tone %d", f[0], i); }
        cases++;
    }
    fclose(fp);
    /* every valid word survives the frame; a flipped bit does not */
    for (uint32_t i = 1; i < 200000u; i++) {
        uint32_t x = i * 2654435761u, y;
        char r[24];
        bool t5, eom;
        const uint64_t info = Jtty_InfoFromWord(x, i & 1u);
        const bool ok = Jtty_InfoToWord(info, &y, &eom);
        CHECK(ok == (Jtty_RenderWord(x, r, &t5) > 0) && (!ok || (y == x && eom == (i & 1u))), "word %08lx", (unsigned long)x);
        CHECK(!Jtty_InfoToWord(info ^ (1ull << (i % 46u)), &y, &eom), "bit flip");
    }
    printf("codec: %d reference messages, %d checks, %d failures\n", cases, s_checks, s_fail);
    return s_fail != 0;
}
