/* EA2OY fork - WAV header + conversion to 12 kHz mono. GPLv3. See voice_wav.h. */
#include "voice_wav.h"
#include <math.h>
#include <string.h>

static uint32_t rd32(const uint8_t* p) { return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static void wr32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) { p[i] = (uint8_t)(v >> (8 * i)); } }

void VoiceWav_Header(uint8_t h[VW_HEADER], uint32_t data_len)
{
    memcpy(h, "RIFF", 4);       wr32(h + 4, data_len + VW_HEADER - 8u);
    memcpy(h + 8, "WAVEfmt ", 8); wr32(h + 16, 16u);
    wr32(h + 20, 0x00010001u);                   /* PCM, 1 channel */
    wr32(h + 24, VW_RATE);      wr32(h + 28, VW_RATE * 2u);
    wr32(h + 32, 0x00100002u);                   /* 2 bytes per sample, 16 bits */
    memcpy(h + 36, "data", 4);  wr32(h + 40, data_len);
}

vw_res_t VoiceWav_Parse(const uint8_t* p, uint32_t n, uint32_t file_off, bool fresh, vw_info_t* w, uint32_t* next_off)
{
    uint32_t i = 0;
    if (fresh) {
        memset(w, 0, sizeof(*w));
        if (n < 12u || memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0) { return VW_BAD; }
        i = 12u;
    }
    while (i + 8u <= n) {
        const uint32_t len = rd32(p + i + 4u);
        if (memcmp(p + i, "data", 4) == 0) {
            w->data_off = file_off + i + 8u;
            w->data_len = len;
            const bool rate_ok = w->rate >= 8000u && w->rate <= 48000u;
            return (rate_ok && len && (w->channels == 1u || w->channels == 2u) && w->bits == 16u) ? VW_OK : VW_BAD;
        }
        if (memcmp(p + i, "fmt ", 4) == 0) {
            if (len < 16u) { return VW_BAD; }
            if (i + 8u + 16u > n) {
                if (i == 0u) { return VW_BAD; }           /* truncated file */
                break;
            }
            const uint16_t fmt = rd16(p + i + 8u);
            if (fmt != 1u && fmt != 0xFFFEu) { return VW_BAD; }          /* PCM, also in its "extensible" form */
            w->channels = rd16(p + i + 10u);
            w->rate = rd32(p + i + 12u);
            w->bits = rd16(p + i + 22u);
        }
        if (len > 0x7FFFFFFFu) { return VW_BAD; }
        const uint32_t adv = 8u + len + (len & 1u);
        if (adv > n - i) { *next_off = file_off + i + adv; return VW_MORE; }
        i += adv;
    }
    *next_off = file_off + i;
    return VW_MORE;
}

void VoiceWav_ResampInit(vw_resamp_t* r, uint32_t rate)
{
    memset(r, 0, sizeof(*r));
    r->rate = rate;
    const uint32_t slow = rate < VW_RATE ? rate : VW_RATE;
    const float cut = rate < VW_RATE ? 0.46f : 0.40f;         /* of the slower rate: 4.8 kHz at 12 kHz; going up there is nothing to alias */
    const float pi = 3.14159265f;
    for (int i = 0; i <= VW_HALF * VW_RES; i++) {
        const float x = (float)i / (float)VW_RES;
        const float s = (i == 0) ? 2.0f * cut : sinf(2.0f * pi * cut * x) / (pi * x);
        r->tab[i] = s * (0.54f + 0.46f * cosf(pi * x / (float)VW_HALF));
    }
    r->scale = (float)VW_RES * (float)slow / (float)rate;
    r->gain = (float)slow / (float)rate;
    r->half = (int)(((uint32_t)VW_HALF * rate + slow - 1u) / slow);
    r->wait = 0;
}

int VoiceWav_Push(vw_resamp_t* r, float s, int16_t out[2])
{
    r->hist[r->in_n & (VW_HIST - 1u)] = s;
    const uint32_t newest = r->in_n++;
    int k = 0;
    while (r->wait < (int32_t)VW_RATE && k < 2) {
        /* output at "half" samples before the newest one, plus the fraction */
        const float frac = (float)r->wait / (float)VW_RATE;
        float acc = 0.0f;
        for (int j = -r->half + 1; j <= r->half; j++) {
            const float x = fabsf((float)j - frac) * r->scale;
            const int i = (int)x;
            if (i >= VW_HALF * VW_RES) { continue; }
            const float c = r->tab[i] + (r->tab[i + 1] - r->tab[i]) * (x - (float)i);
            acc += c * r->hist[(newest - (uint32_t)r->half + (uint32_t)j) & (VW_HIST - 1u)];
        }
        acc *= r->gain;
        out[k++] = (int16_t)(acc > 32767.0f ? 32767.0f : acc < -32767.0f ? -32767.0f : acc);
        r->wait += (int32_t)r->rate;
    }
    r->wait -= (int32_t)VW_RATE;
    return k;
}
