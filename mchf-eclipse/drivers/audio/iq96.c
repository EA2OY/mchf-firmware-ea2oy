/* FENIX (EA2OY fork) - 96k <-> 48k halfband resampling. GPLv3. See iq96.h. */
#include "iq96.h"
#include <string.h>

/* Kaiser halfband, N=59, beta=7.50: passband 0..20 kHz ripple 0.003 dB, stopband 28..48 kHz >= 75.3 dB (fs 96 kHz) */
#define HB_NPAIRS 15
static const float hb_pairs[HB_NPAIRS] = {
    3.1699063700e-01f,
    -1.0220369404e-01f,
    5.7346530826e-02f,
    -3.7001195055e-02f,
    2.5073692366e-02f,
    -1.7202899930e-02f,
    1.1713278521e-02f,
    -7.8065311860e-03f,
    5.0328303816e-03f,
    -3.1001259261e-03f,
    1.7967181664e-03f,
    -9.5803488050e-04f,
    4.5222490660e-04f,
    -1.7387814714e-04f,
    4.0931265022e-05f
};
#define HB_CENTER (4.9999903147e-01f)

#define HB_N     59u
#define HB_HALF  29u    /* (N-1)/2 */

static uint8_t s_active;

uint8_t Iq96_Active(void)          { return s_active; }
void    Iq96_SetActive(uint8_t on) { s_active = on ? 1u : 0u; }

void Iq96_DecimInit(Iq96Decim* st)   { memset(st, 0, sizeof *st); }
void Iq96_InterpInit(Iq96Interp* st) { memset(st, 0, sizeof *st); }

void Iq96_Decimate(Iq96Decim* st, const float* in64, float* out32)
{
    float* b = st->hist;                          /* b[0..57] history, b[58..121] new */
    memcpy(&b[HB_N - 1u], in64, IQ96_BLOCK_IN * sizeof(float));
    for (uint32_t m = 0u; m < IQ96_BLOCK_OUT; m++) {
        const float* c = &b[2u * m + 1u + HB_HALF];   /* centre of the 59-tap window */
        float acc = HB_CENTER * c[0];
        for (uint32_t j = 0u; j < HB_NPAIRS; j++) {
            const uint32_t d = 2u * j + 1u;
            acc += hb_pairs[j] * (c[-(int32_t)d] + c[d]);
        }
        out32[m] = acc;
    }
    memmove(b, &b[IQ96_BLOCK_IN], (HB_N - 1u) * sizeof(float));
}

void Iq96_Interpolate(Iq96Interp* st, const float* in32, float* out64)
{
    float* b = st->hist;                          /* b[0..28] history, b[29..60] new */
    memcpy(&b[29u], in32, IQ96_BLOCK_OUT * sizeof(float));
    for (uint32_t k = 0u; k < IQ96_BLOCK_OUT; k++) {
        const float* x = &b[k + 14u];             /* x[-14..+15] available */
        float acc = 0.0f;
        for (uint32_t j = 0u; j < HB_NPAIRS; j++) {
            acc += hb_pairs[j] * (x[-(int32_t)j] + x[j + 1u]);
        }
        out64[2u * k]      = 2.0f * HB_CENTER * x[0];
        out64[2u * k + 1u] = 2.0f * acc;
    }
    memmove(b, &b[IQ96_BLOCK_OUT], 29u * sizeof(float));
}
