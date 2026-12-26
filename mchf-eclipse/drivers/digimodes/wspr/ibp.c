/* EA2OY fork - NCDXF/IARU beacons (from LINCE 7300). GPLv3. See ibp.h. */
#include "ibp.h"
#include <math.h>
#include <string.h>

const IbpBeacon Ibp_List[IBP_N] = {
    { "4U1UN", "NUEVA YORK", "FN30" }, { "VE8AT", "CANADA", "CP38" }, { "W6WX", "CALIFORNIA", "CM97" },
    { "KH6RS", "HAWAI", "BL10" }, { "ZL6B", "N. ZELANDA", "RE78" }, { "VK6RBP", "AUSTRALIA", "OF87" },
    { "JA2IGY", "JAPON", "PM84" }, { "RR9O", "SIBERIA", "NO14" }, { "VR2B", "HONG KONG", "OL72" },
    { "4S7B", "SRI LANKA", "MJ96" }, { "ZS6DN", "SUDAFRICA", "KG33" }, { "5Z4B", "KENIA", "KI88" },
    { "4X6TU", "ISRAEL", "KM72" }, { "OH2B", "FINLANDIA", "KP20" }, { "CS3B", "MADEIRA", "IM12" },
    { "LU4AA", "ARGENTINA", "GF05" }, { "OA4B", "PERU", "FH17" }, { "YV5B", "VENEZUELA", "FK60" } };
const uint32_t Ibp_Hz[IBP_BANDS] = { 14100000, 18110000, 21150000, 24930000, 28200000 };

#define BLK   240u                                       /* 20 ms at 12 kHz: 50 Hz wide */
#define STRIP 1024u                                       /* 20 s; a power of two */
#define BINS  5u                                         /* -40, -20, 0, 20 and 40 Hz: the error of the radio */
#define LONGEST 280u                                    /* the longest call, in blocks, with some margin */

typedef struct { float a[STRIP][BINS], re[BINS], im[BINS], c[BINS], s[BINS], hz; float dc[BINS], ds[BINS]; uint32_t n, w; float key[LONGEST]; } Ibp;

uint32_t Ibp_Bytes(void) { return (uint32_t)sizeof(Ibp); }
void Ibp_Init(void *mem) { memset(mem, 0, sizeof(Ibp)); }
uint32_t Ibp_Now(const void *mem) { return ((const Ibp *)mem)->w; }
uint32_t Ibp_Turn(uint32_t sec, uint32_t band) { return (sec / 10u + IBP_N - band) % IBP_N; }

void Ibp_Isr(void *mem, const float *x, uint32_t n, float hz)
{
    Ibp *const b = (Ibp *)mem;
    if (b->hz != hz) {
        b->hz = hz;
        for (uint32_t k = 0; k < BINS; k++) {
            const float w = 6.2831853f * (hz + ((float)k - 2.0f) * 20.0f) / 12000.0f;
            b->dc[k] = cosf(w); b->ds[k] = -sinf(w);
            b->c[k] = 1.0f; b->s[k] = b->re[k] = b->im[k] = 0.0f;
        }
        b->n = 0;
    }
    for (uint32_t i = 0; i < n; i++) {
        const float v = x[i];
        for (uint32_t k = 0; k < BINS; k++) {
            b->re[k] += v * b->c[k];
            b->im[k] += v * b->s[k];
            const float c = b->c[k] * b->dc[k] - b->s[k] * b->ds[k];
            b->s[k] = b->c[k] * b->ds[k] + b->s[k] * b->dc[k];
            b->c[k] = c;
        }
        if (++b->n < BLK)
            continue;
        b->n = 0;
        for (uint32_t k = 0; k < BINS; k++) {
            b->a[b->w % STRIP][k] = sqrtf(b->re[k] * b->re[k] + b->im[k] * b->im[k]);
            b->re[k] = b->im[k] = 0.0f;
            const float g = 1.0f / sqrtf(b->c[k] * b->c[k] + b->s[k] * b->s[k]);
            b->c[k] *= g; b->s[k] *= g;
        }
        b->w++;
    }
}

static const char *const letter[26] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.",
    "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.." };
static const char *const digit[10] = { "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };

/* how much of each 20 ms block is key down, 0 to 1; returns the number of blocks */
static uint32_t keying(const char *call, float wpm, float *p)
{
    const float dot = 60.0f / wpm;                     /* 1200 / wpm ms, in blocks of 20 */
    float t = 0.0f;
    memset(p, 0, LONGEST * sizeof *p);
    for (; *call; call++) {
        const char *m = *call >= '0' && *call <= '9' ? digit[*call - '0'] : letter[*call - 'A'];
        for (; *m; m++) {
            const float end = t + (*m == '-' ? 3.0f : 1.0f) * dot;
            for (uint32_t k = (uint32_t)t; k < LONGEST && (float)k < end; k++) {
                const float a = t > (float)k ? t : (float)k, z = end < (float)(k + 1u) ? end : (float)(k + 1u);
                p[k] += z - a;
            }
            t = end + dot;
        }
        t += 2.0f * dot;
    }
    t -= 3.0f * dot;
    return (uint32_t)t + 1u < LONGEST ? (uint32_t)t + 1u : LONGEST;
}

/* the best likeness with that call in columns k0..k1; where, and at what speed */
static float search(const Ibp *b, uint32_t t0, uint32_t which, uint32_t k0, uint32_t k1, float *p, int32_t *dm, uint32_t *km, float *vm)
{
    float best = 0.0f;
    for (uint32_t v = 0; v < 3u; v++) {                  /* 21, 22 and 23 words per minute */
        const uint32_t n = keying(Ibp_List[which].call, 21.0f + (float)v, p);
        float sp = 0.0f, spp = 0.0f;
        for (uint32_t i = 0; i < n; i++) { sp += p[i]; spp += p[i] * p[i]; }
        for (int32_t d = -75; d <= 100; d++) {           /* from 1.5 s before to 2 s after: the clock of the radio */
            if ((int32_t)(b->w - t0) < d + (int32_t)n)
                break;
            for (uint32_t k = k0; k <= k1; k++) {
                float sa = 0.0f, saa = 0.0f, sap = 0.0f;
                for (uint32_t i = 0; i < n; i++) {
                    const float a = b->a[(t0 + (uint32_t)d + i) % STRIP][k];
                    sa += a; saa += a * a; sap += a * p[i];
                }
                const float q = (saa - sa * sa / (float)n) * (spp - sp * sp / (float)n);
                const float r = q > 0.0f ? (sap - sa * sp / (float)n) / sqrtf(q) : 0.0f;
                if (r > best) { best = r; *dm = d; *km = k; *vm = 21.0f + (float)v; }
            }
        }
    }
    return best;
}

int Ibp_Look(void *mem, uint32_t t0, uint32_t which, int32_t *db, int32_t *ms, float *like)
{
    Ibp *const b = (Ibp *)mem;
    float *const p = b->key;
    int32_t d = 0, dx;
    uint32_t k = 0, kx;
    float v = 22.0f, vx, on = 0.0f, off = 0.0f, no = 1e-9f, nf = 1e-9f;
    const float r = search(b, t0, which, 0, BINS - 1u, p, &d, &k, &v);
    *like = r;
    *ms = d * 20;
    *db = -40;
    if (r < 0.42f)
        return 0;
    const uint32_t n = keying(Ibp_List[which].call, v, p);
    for (uint32_t i = 1; i + 1u < n; i++) {              /* not the edges: part of a dash falls there */
        const float a = b->a[(t0 + (uint32_t)d + i) % STRIP][k];
        if (p[i] > 0.9f) { on += a * a; no += 1.0f; }
        else if (p[i - 1u] + p[i] + p[i + 1u] < 0.05f) { off += a * a; nf += 1.0f; }
    }
    on /= no; off /= nf;
    const float rel = off > 0.0f ? (on - off) / off : 1e6f;                         /* in 50 Hz */
    if (rel <= 1e-4f)
        return 0;
    *db = (int32_t)floorf(10.0f * log10f(rel) - 17.0f + 0.5f);
    if (rel > 10.0f && r < 0.75f)                        /* so strong, it should look much more like it: something else */
        return 0;
    for (uint32_t i = 0; i < IBP_N; i++)                 /* and more than any other */
        if (i != which && search(b, t0, i, k, k, p, &dx, &kx, &vx) >= r)
            return 0;
    return 1;
}
