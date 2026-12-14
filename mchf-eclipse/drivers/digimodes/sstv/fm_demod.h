/* EA2OY fork - small float FM demodulator shared by SSTV and WEFAX.
 * Original code, GPLv3.
 *
 * Complex mixer (rotating phasor) -> two cascaded identical 2nd-order low-pass
 * biquads on I and Q -> phase difference of consecutive baseband samples ->
 * instantaneous frequency in Hz.  Amplitude independent.  Float only. */
#ifndef SFM_DEMOD_H
#define SFM_DEMOD_H
#include <stdint.h>

typedef struct {
    float pr, pi;            /* mixer phasor */
    float wr, wi;            /* per-sample rotation (conjugate: down-mix) */
    float b0, b1, b2, a1, a2;/* biquad coefficients */
    float s[8];              /* TDF-II states, 4 biquads x 2 */
    float zr, zi;            /* previous baseband sample */
    float k_hz;              /* fs / (2 pi) */
    float fc;                /* mixer frequency, Hz */
    float pwr;               /* slow average of |z|^2 */
    uint16_t cnt;
} Sfm_t;

/* fs: sample rate, fc: mixer (centre) frequency, cutoff: -3 dB of each biquad (Hz) */
void  Sfm_Init(Sfm_t* d, float fs, float fc, float cutoff);
/* returns instantaneous frequency in Hz (fc +- fs/2) */
float Sfm_Process(Sfm_t* d, float x);

/* fast atan2, max error about 1e-4 rad; returns 0 for (0,0) */
float Sfm_Atan2(float y, float x);

#endif
