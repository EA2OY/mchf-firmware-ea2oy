/* EA2OY fork - FT8/FT4 continuous-phase GFSK TX generator with interpolated DDS. GPLv3. */
#include "ftx_internal.h"
#include "ft8lib/encode.h"
#include <math.h>
#include <string.h>

#define FTX_GFSK_CONST_K   5.336446f  /* pi * sqrt(2 / ln(2)) */
#define FTX_FT8_BT         2.0f
#define FTX_FT4_BT         1.0f
#define FTX_TX_ABORT_N     ((FTX_TX_FS * 5u) / 1000u)  /* 5 ms ramp down = 240 samples */

enum
{
    TX_NONE = 0,
    TX_ARMED = 1,
    TX_DUE = 2,
    TX_RUNNING = 3,
    TX_RAMPDOWN = 4
};

static int16_t s_tx_level = FTX_TX_LEVEL_DEFAULT;

static void build_pulse(ftx_ctx_t* c)
{
    /* [EA2OY] FT2 shares the FT4 Gaussian BT = 1.0 (only the symbol timing differs). */
    const float bt = (c->proto == FTX_FT4 || c->proto == FTX_FT2) ? FTX_FT4_BT : FTX_FT8_BT;
    for (int i = 0; i <= 3 * FTX_TX_PULSE_Q; ++i)
    {
        float t = (float)i / (float)FTX_TX_PULSE_Q - 1.5f;
        float arg1 = FTX_GFSK_CONST_K * bt * (t + 0.5f);
        float arg2 = FTX_GFSK_CONST_K * bt * (t - 0.5f);
        c->tx_pulse[i] = 0.5f * (erff(arg1) - erff(arg2));
    }
    c->tx_pulse[3 * FTX_TX_PULSE_Q + 1] = 0.0f;
    c->tx_pulse_proto = c->proto;
    c->tx_pulse_ok = 1;
}

/* Raised-cosine envelope 0..1 using sin^2(pi/2 * t) from the sine quarter-table [0..256]. */
static inline float ramp_env(uint32_t pos, uint32_t len)
{
    if (pos >= len || len == 0u)
        return 1.0f;
    float p = ((float)pos * 256.0f) / (float)len;
    uint32_t idx = (uint32_t)p;
    if (idx >= 256u)
        return 1.0f;
    float frac = p - (float)idx;
    float s = ftx_sin_tab[idx] + frac * (ftx_sin_tab[idx + 1u] - ftx_sin_tab[idx]);
    return s * s;
}

void ftx_tx_init(ftx_ctx_t* c)
{
    if (!c)
        return;
    c->tx_state = TX_NONE;
    c->tx_abort = 0;
    c->tx_level = s_tx_level;
    build_pulse(c);
}

void Ftx_SetTxLevel(int16_t peak)
{
    if (peak < 0)
        peak = (int16_t)(-peak);
    s_tx_level = peak;
    if (g_ftx)
        g_ftx->tx_level = peak;
}

uint16_t Ftx_TxFreq(void)
{
    return g_ftx ? g_ftx->tx_freq : 0u;
}

bool Ftx_QueueTx(const char* msg, uint16_t audio_hz, uint8_t parity)
{
    ftx_ctx_t* c = g_ftx;
    if (!c || !msg)
        return false;
    if (c->tx_state == TX_RUNNING || c->tx_state == TX_RAMPDOWN)
        return false;

    uint8_t payload[FTX_PAYLOAD_LENGTH_BYTES];
    if (!Ftx_PackMessage(msg, payload))
        return false;

    uint8_t tones[FT4_NN];
    uint8_t nsym;
    if (c->lib_proto == FTX_PROTOCOL_FT4)
    {
        ft4_encode(payload, tones);
        nsym = FT4_NN;
        if (c->proto == FTX_FT2)
        {
            /* [EA2OY] FT2 = FT4 frame at double symbol rate (lib_proto is FT4 for both;
               c->proto is the real one). 0.024 s symbol -> 1152 samples @ 48 kHz. */
            c->tx_sps = (uint32_t)(FT2_SYMBOL_PERIOD * (float)FTX_TX_FS + 0.5f);
            c->tx_spacing_hz = 1.0f / FT2_SYMBOL_PERIOD;
        }
        else
        {
            c->tx_sps = 2304u;
            c->tx_spacing_hz = 1.0f / FT4_SYMBOL_PERIOD;
        }
    }
    else
    {
        ft8_encode(payload, tones);
        nsym = FT8_NN;
        c->tx_sps = 7680u;
        c->tx_spacing_hz = 1.0f / FT8_SYMBOL_PERIOD;
    }

    if (audio_hz < 200u)
        audio_hz = 200u;
    else if (audio_hz > 2500u)
        audio_hz = 2500u;

    c->tx_tones[0] = tones[0];
    memcpy(&c->tx_tones[1], tones, nsym);
    c->tx_tones[nsym + 1u] = tones[nsym - 1u];

    if (!c->tx_pulse_ok || c->tx_pulse_proto != c->proto)
        build_pulse(c);

    c->tx_nsym = nsym;
    c->tx_freq = audio_hz;
    c->tx_parity = parity & 1u;
    c->tx_total = (uint32_t)nsym * c->tx_sps;
    c->tx_ramp = c->tx_sps / 8u;
    c->tx_pstep = ((uint32_t)FTX_TX_PULSE_Q << 16) / c->tx_sps;
    c->tx_abort = 0;
    /* its slot has just begun (the answer to what was decoded a moment ago): still in time */
    const uint32_t open_ms = FTX_TX_MAX_LATE_MS(c->proto) - 200u;
    const bool now = !c->slot_used && c->slot_parity == c->tx_parity && (c->isr_total - c->pend_pos) < open_ms * (FTX_RX_FS / 1000);
    c->tx_state = now ? TX_DUE : TX_ARMED;
    return true;
}

bool Ftx_TxDue(void)
{
    ftx_ctx_t* c = g_ftx;
    return c && (c->tx_state == TX_DUE);
}

bool Ftx_TxStart(uint32_t ms_since_slot_start)
{
    ftx_ctx_t* c = g_ftx;
    if (!c || (c->tx_state != TX_ARMED && c->tx_state != TX_DUE))
        return false;

    if (ms_since_slot_start > FTX_TX_MAX_LATE_MS(c->proto))
    {
        c->tx_state = TX_ARMED;      /* the next slot of this parity */
        c->slot_used = 1u;
        return false;
    }

    c->tx_k = 0;
    c->tx_sym = 0;
    c->tx_u = 0;
    c->tx_pfp = 0;
    c->tx_phase = 0;
    c->tx_abort = 0;

    if (ms_since_slot_start <= FTX_TX_DELAY_MS)
    {
        c->tx_delay = (FTX_TX_DELAY_MS - ms_since_slot_start) * (FTX_TX_FS / 1000u);
    }
    else
    {
        c->tx_delay = 0;
        uint32_t skip = (ms_since_slot_start - FTX_TX_DELAY_MS) * (FTX_TX_FS / 1000u);
        if (skip >= c->tx_total)
        {
            c->tx_state = TX_NONE;
            return false;
        }
        c->tx_k = skip;
        c->tx_sym = skip / c->tx_sps;
        c->tx_u = skip % c->tx_sps;
        c->tx_pfp = c->tx_u * c->tx_pstep;
    }

    c->slot_used = 1u;
    c->tx_state = TX_RUNNING;
    return true;
}

bool Ftx_TxActive(void)
{
    ftx_ctx_t* c = g_ftx;
    return c && (c->tx_state == TX_RUNNING || c->tx_state == TX_RAMPDOWN);
}

void Ftx_TxCancel(void)
{
    ftx_ctx_t* c = g_ftx;
    if (c && (c->tx_state == TX_ARMED || c->tx_state == TX_DUE))
        c->tx_state = TX_NONE;
}

void Ftx_TxAbort(void)
{
    ftx_ctx_t* c = g_ftx;
    if (!c)
        return;
    if (c->tx_state == TX_ARMED || c->tx_state == TX_DUE)
    {
        c->tx_state = TX_NONE;
    }
    else if (c->tx_state == TX_RUNNING)
    {
        c->tx_abort = 1;
    }
}

void Ftx_TxKill(void)
{
    ftx_ctx_t* c = g_ftx;
    if (c)
    {
        c->tx_state = TX_NONE;
        c->tx_abort = 0;
    }
}

int16_t Ftx_IsrTxSample48k(void)
{
    ftx_ctx_t* c = g_ftx;
    if (!c)
        return 0;

    uint8_t st = c->tx_state;
    if (st < TX_RUNNING)
        return 0;

    if (c->tx_abort && st == TX_RUNNING)
    {
        c->tx_abort = 0;
        if (c->tx_delay > 0u)
        {
            c->tx_state = TX_NONE;
            return 0;
        }
        c->tx_abort_n = FTX_TX_ABORT_N;
        c->tx_abort_left = FTX_TX_ABORT_N;
        c->tx_state = TX_RAMPDOWN;
        st = TX_RAMPDOWN;
    }

    if (st == TX_RUNNING && c->tx_delay > 0u)
    {
        --c->tx_delay;
        return 0;
    }

    if (c->tx_k >= c->tx_total || c->tx_sym >= c->tx_nsym)
    {
        c->tx_state = TX_NONE;
        return 0;
    }

    uint32_t q = c->tx_pfp >> 16;
    if (q >= (uint32_t)FTX_TX_PULSE_Q)
        q = (uint32_t)FTX_TX_PULSE_Q - 1u;
    float frac_p = (float)(c->tx_pfp & 0xFFFFu) * (1.0f / 65536.0f);

    float p0 = c->tx_pulse[q] + frac_p * (c->tx_pulse[q + 1u] - c->tx_pulse[q]);
    float p1 = c->tx_pulse[q + FTX_TX_PULSE_Q]
             + frac_p * (c->tx_pulse[q + FTX_TX_PULSE_Q + 1u] - c->tx_pulse[q + FTX_TX_PULSE_Q]);
    float p2 = c->tx_pulse[q + 2u * FTX_TX_PULSE_Q]
             + frac_p * (c->tx_pulse[q + 2u * FTX_TX_PULSE_Q + 1u] - c->tx_pulse[q + 2u * FTX_TX_PULSE_Q]);

    float tone_eff = (float)c->tx_tones[c->tx_sym] * p2
                   + (float)c->tx_tones[c->tx_sym + 1u] * p1
                   + (float)c->tx_tones[c->tx_sym + 2u] * p0;

    float freq = (float)c->tx_freq + tone_eff * c->tx_spacing_hz;
    uint32_t dphi = (uint32_t)(freq * (4294967296.0f / (float)FTX_TX_FS) + 0.5f);

    uint32_t s_idx = c->tx_phase >> 22;
    float s_frac = (float)(c->tx_phase & 0x3FFFFFu) * (1.0f / 4194304.0f);
    float sample = ftx_sin_tab[s_idx] + s_frac * (ftx_sin_tab[s_idx + 1u] - ftx_sin_tab[s_idx]);
    c->tx_phase += dphi;

    float env = 1.0f;
    if (c->tx_k < c->tx_ramp)
    {
        env = ramp_env(c->tx_k, c->tx_ramp);
    }
    else if ((c->tx_total - 1u - c->tx_k) < c->tx_ramp)
    {
        env = ramp_env(c->tx_total - 1u - c->tx_k, c->tx_ramp);
    }

    if (st == TX_RAMPDOWN)
    {
        if (c->tx_abort_left == 0u)
        {
            c->tx_state = TX_NONE;
            return 0;
        }
        --c->tx_abort_left;
        env *= ramp_env(c->tx_abort_left, c->tx_abort_n);
        if (c->tx_abort_left == 0u)
            c->tx_state = TX_NONE;
    }

    ++c->tx_k;
    if (++c->tx_u >= c->tx_sps)
    {
        c->tx_u = 0;
        c->tx_pfp = 0;
        ++c->tx_sym;
    }
    else
    {
        c->tx_pfp += c->tx_pstep;
    }

    float out = sample * env * (float)c->tx_level;
    if (out > 32767.0f)
        out = 32767.0f;
    else if (out < -32767.0f)
        out = -32767.0f;
    return (int16_t)out;
}
