/* EA2OY fork - small float FM demodulator shared by SSTV and WEFAX. GPLv3. */
#include "fm_demod.h"
#include <math.h>

#define SFM_PI 3.14159265f

float Sfm_Atan2(float y, float x)
{
    float ax = x < 0.0f ? -x : x;
    float ay = y < 0.0f ? -y : y;
    float mx = ax > ay ? ax : ay;
    float mn = ax > ay ? ay : ax;
    float a, s, r;
    if (mx <= 0.0f) { return 0.0f; }
    a = mn / mx;
    s = a * a;
    /* odd polynomial approximation of atan on [0,1] */
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) { r = (0.5f * SFM_PI) - r; }
    if (x < 0.0f) { r = SFM_PI - r; }
    if (y < 0.0f) { r = -r; }
    return r;
}

void Sfm_Init(Sfm_t* d, float fs, float fc, float cutoff)
{
    float w = 2.0f * SFM_PI * fc / fs;
    float K = tanf(SFM_PI * cutoff / fs);
    float r2 = 1.41421356f;
    float nrm = 1.0f / (1.0f + r2 * K + K * K);
    int i;
    d->pr = 1.0f; d->pi = 0.0f;
    d->wr = cosf(w); d->wi = -sinf(w);
    d->b0 = K * K * nrm; d->b1 = 2.0f * d->b0; d->b2 = d->b0;
    d->a1 = 2.0f * (K * K - 1.0f) * nrm;
    d->a2 = (1.0f - r2 * K + K * K) * nrm;
    for (i = 0; i < 8; i++) { d->s[i] = 0.0f; }
    d->zr = 0.0f; d->zi = 0.0f;
    d->k_hz = fs / (2.0f * SFM_PI);
    d->fc = fc;
    d->pwr = 0.0f;
    d->cnt = 0;
}

static inline float bq(const Sfm_t* d, float* st, float x)
{
    float y = d->b0 * x + st[0];
    st[0] = d->b1 * x - d->a1 * y + st[1];
    st[1] = d->b2 * x - d->a2 * y;
    return y;
}

float Sfm_Process(Sfm_t* d, float x)
{
    float nr, ni, I, Q, re, im;
    nr = d->pr * d->wr - d->pi * d->wi;
    ni = d->pr * d->wi + d->pi * d->wr;
    d->pr = nr; d->pi = ni;
    if (++d->cnt >= 64) {
        float m = 1.5f - 0.5f * (d->pr * d->pr + d->pi * d->pi);
        d->pr *= m; d->pi *= m; d->cnt = 0;
    }
    I = bq(d, &d->s[2], bq(d, &d->s[0], x * d->pr));
    Q = bq(d, &d->s[6], bq(d, &d->s[4], x * d->pi));
    re = I * d->zr + Q * d->zi;
    im = Q * d->zr - I * d->zi;
    d->zr = I; d->zi = Q;
    d->pwr += 0.0005f * ((I * I + Q * Q) - d->pwr);
    return d->fc + d->k_hz * Sfm_Atan2(im, re);
}
