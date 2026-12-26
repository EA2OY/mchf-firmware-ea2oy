/* EA2OY fork - FSKID, see fskid.h. GPLv3. */
#include "fskid.h"
#include <math.h>
#include <string.h>

#define STEP 33u                /* samples between looks */

void Fskid_Begin(Fskid_t* f) { memset(f, 0, sizeof *f); }

static int plausible(const char* t, uint32_t n)      /* letters, figures, / and -, with one letter and one figure at least */
{
    uint32_t l = 0u, c = 0u;
    for (uint32_t i = 0; i < n; i++) {
        if (t[i] >= 'A' && t[i] <= 'Z') { l++; }
        else if (t[i] >= '0' && t[i] <= '9') { c++; }
        else if (t[i] != '/' && t[i] != '-') { return 0; }
    }
    return n >= 3u && l && c;
}

static int one_bit(Fskid_t* s, uint32_t k, uint32_t b, char* out)
{
    s->f[k].reg = (s->f[k].reg >> 1 | b << 11) & 0xFFFu;             /* the last two letters */
    if (!s->f[k].in) {
        if (s->f[k].reg != (0x20u | 0x2Au << 6)) { return 0; }       /* the waiting tone and its start bit look like a 20 */
        s->f[k].in = 1u;
        s->f[k].bits = s->f[k].n = s->f[k].x = 0u;
        return 0;
    }
    if (++s->f[k].bits < 6u) { return 0; }
    s->f[k].bits = 0u;
    const uint32_t c = s->f[k].reg >> 6;
    if (s->f[k].in == 2u) {                                          /* the check */
        s->f[k].in = 0u;
        s->f[k].t[s->f[k].n] = '\0';
        if (c != s->f[k].x || !plausible(s->f[k].t, s->f[k].n)) { return 0; }
        strcpy(out, s->f[k].t);
        return 1;
    }
    if (c == 1u) {
        s->f[k].in = 2u;
    } else if (s->f[k].n == FSKID_MAX) {
        s->f[k].in = 0u;
    } else {
        s->f[k].x ^= c;
        s->f[k].t[s->f[k].n++] = (char)(c + 32u);
    }
    return 0;
}

int Fskid_Hear(Fskid_t* s, float x, char out[FSKID_MAX + 1u])
{
    static const uint32_t inc[2] = { 680034441u, 751616987u };       /* 1900 and 2100 Hz: f / 12000 x 2^32 */
    for (uint32_t k = 0; k < 2u; k++) {
        const float a = 1.4629180792e-9f * (float)(int32_t)s->ang[k], c = x * cosf(a), q = x * sinf(a);
        s->ang[k] += inc[k];
        s->sc[k] += c - s->zc[k][s->zp];
        s->ss[k] += q - s->zs[k][s->zp];
        s->zc[k][s->zp] = c;
        s->zs[k][s->zp] = q;
    }
    s->zp = s->zp + 1u == FSKID_WIN ? 0u : s->zp + 1u;
    if (++s->np < STEP) { return 0; }
    s->np = 0u;
    s->turn = (s->turn + 1u) & 7u;
    return one_bit(s, s->turn, s->sc[0] * s->sc[0] + s->ss[0] * s->ss[0] > s->sc[1] * s->sc[1] + s->ss[1] * s->ss[1], out);
}

float Fskid_Ms(const char* call) { return call && call[0] ? 122.0f + 132.0f * (float)(strlen(call) + 3u) + 100.0f : 0.0f; }

float Fskid_Tone(const char* call, float t)
{
    const uint32_t n = (uint32_t)strlen(call);
    if (t < 100.0f) { return 2100.0f; }
    if (t < 122.0f) { return 1900.0f; }
    const uint32_t b = (uint32_t)((t - 122.0f) / 22.0f), k = b / 6u;
    uint32_t c = 0x2Au;
    if (k >= n + 3u) { return 1500.0f; }
    if (k == n + 1u) {
        c = 1u;
    } else if (k == n + 2u) {
        c = 0u;
        for (uint32_t i = 0; i < n; i++) { c ^= (uint32_t)(call[i] - 32) & 63u; }
    } else if (k) {
        c = (uint32_t)(call[k - 1u] - 32) & 63u;
    }
    return c >> (b % 6u) & 1u ? 1900.0f : 2100.0f;
}
