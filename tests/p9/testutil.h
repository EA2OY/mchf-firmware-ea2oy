/* EA2OY P9 host test helpers: PRNG, Gaussian noise, token edit distance. Original code. */
#ifndef TESTUTIL_H
#define TESTUTIL_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define PI_D 3.14159265358979323846

static uint64_t tu_state = 88172645463325252ULL;
static void tu_seed(uint64_t s) { tu_state = s * 2685821657736338717ULL + 1442695040888963407ULL; if (!tu_state) tu_state = 1; }
static uint64_t tu_next(void) { tu_state ^= tu_state >> 12; tu_state ^= tu_state << 25; tu_state ^= tu_state >> 27; return tu_state * 2685821657736338717ULL; }
static double tu_uni(void) { return (double)(tu_next() >> 11) / 9007199254740992.0; }          /* [0,1) */
static double tu_gauss(void)
{
    double u1 = tu_uni() + 1e-300, u2 = tu_uni();
    return sqrt(-2.0 * log(u1)) * cos(2.0 * PI_D * u2);
}
static int tu_int(int n) { return (int)(tu_uni() * n); }

/* tokens: a char, or "<XX>" prosign folded to one value >= 256 */
static int tu_tokenize(const char* s, int* out, int max)
{
    int n = 0;
    while (*s && n < max)
    {
        if (*s == '<')
        {
            const char* e = strchr(s, '>');
            if (e && e - s <= 6)
            {
                int h = 256;
                for (const char* p = s; p <= e; p++) h = h * 31 + (unsigned char)*p;
                out[n++] = h; s = e + 1; continue;
            }
        }
        out[n++] = (unsigned char)*s++;
    }
    return n;
}

/* semi-global edit distance: ref must be fully matched, decoded may have free leading/trailing garbage.
 * returns number of ref-side errors (substitutions + insertions + deletions). */
static int tu_edit_semi(const int* ref, int nr, const int* dec, int nd)
{
    int* prev = (int*)malloc(sizeof(int) * (size_t)(nd + 1));
    int* cur = (int*)malloc(sizeof(int) * (size_t)(nd + 1));
    for (int j = 0; j <= nd; j++) prev[j] = 0;
    for (int i = 1; i <= nr; i++)
    {
        cur[0] = i;
        for (int j = 1; j <= nd; j++)
        {
            int c = prev[j - 1] + (ref[i - 1] != dec[j - 1]);
            if (prev[j] + 1 < c) c = prev[j] + 1;
            if (cur[j - 1] + 1 < c) c = cur[j - 1] + 1;
            cur[j] = c;
        }
        int* t = prev; prev = cur; cur = t;
    }
    int best = prev[0];
    for (int j = 1; j <= nd; j++) if (prev[j] < best) best = prev[j];
    free(prev); free(cur);
    return best;
}
#endif
