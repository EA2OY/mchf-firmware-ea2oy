// [EA2OY] Derived from kgoba/ft8_lib common/monitor.c (MIT). See VENDOR.md.
#include "monitor.h"
#include "common.h"
#include "debug.h"

#include <math.h>
#include <string.h>

// ---- helpers ---------------------------------------------------------------------------------

static int largest_pow2_divisor(int n)
{
    return n & (-n);
}

// cos(2 pi j / n) for 0 <= j < n from the quarter wave table T[0..n/4]
static inline float cos_j(const float* T, int n, int j)
{
    const int q = n >> 2;
    if (j > 2 * q)
    {
        j = n - j;
    }
    return (j <= q) ? T[j] : -T[2 * q - j];
}

static inline float sin_j(const float* T, int n, int j)
{
    j -= (n >> 2);
    if (j < 0)
    {
        j += n;
    }
    return cos_j(T, n, j);
}

bool monitor_mem_size(const monitor_config_t* cfg, size_t* wf_bytes, size_t* scratch_bytes, size_t* table_bytes)
{
    // [EA2OY] cfg->symbol_period/slot_time > 0 override the protocol-derived timing (FT2)
    const float slot_time = (cfg->slot_time > 0.0f) ? cfg->slot_time
                          : ((cfg->protocol == FTX_PROTOCOL_FT4) ? FT4_SLOT_TIME : FT8_SLOT_TIME);
    const float symbol_period = (cfg->symbol_period > 0.0f) ? cfg->symbol_period
                              : ((cfg->protocol == FTX_PROTOCOL_FT4) ? FT4_SYMBOL_PERIOD : FT8_SYMBOL_PERIOD);
    const int block_size = (int)(cfg->sample_rate * symbol_period);
    const int nfft = block_size * cfg->freq_osr;
    const int m = largest_pow2_divisor(nfft);
    if (cfg->time_osr < 1 || cfg->freq_osr < 1 || (block_size % cfg->time_osr) != 0 || m < 32 || m > 4096 || (nfft % 4) != 0)
    {
        return false;
    }
    const int max_blocks = (int)(slot_time / symbol_period);
    const int min_bin = (int)(cfg->f_min * symbol_period);
    const int max_bin = (int)(cfg->f_max * symbol_period) + 1;
    const int num_bins = max_bin - min_bin;
    if (num_bins < 8 || max_bin * cfg->freq_osr > nfft / 2)
    {
        return false;
    }
    const size_t rows = (size_t)max_blocks * cfg->time_osr * cfg->freq_osr;
    if (cfg->pack4 && (size_t)cfg->freq_osr * num_bins > (size_t)m * sizeof(float))
    {
        return false; // the row being packed uses the last m floats of the scratch
    }
    if (wf_bytes)
        *wf_bytes = cfg->pack4 ? (rows * num_bins + 1u) / 2u + rows : rows * num_bins * sizeof(WF_ELEM_T);
    if (scratch_bytes)
        *scratch_bytes = (size_t)(nfft + m) * sizeof(float);
    if (table_bytes)
        *table_bytes = (size_t)(nfft / 4 + 1) * sizeof(float);
    return true;
}

bool monitor_init(monitor_t* me, const monitor_config_t* cfg, void* wf_mem, void* scratch_mem, void* table_mem)
{
    if (!monitor_mem_size(cfg, NULL, NULL, NULL))
    {
        return false;
    }
    // [EA2OY] cfg->symbol_period/slot_time > 0 override the protocol-derived timing (FT2)
    float slot_time = (cfg->slot_time > 0.0f) ? cfg->slot_time
                    : ((cfg->protocol == FTX_PROTOCOL_FT4) ? FT4_SLOT_TIME : FT8_SLOT_TIME);
    float symbol_period = (cfg->symbol_period > 0.0f) ? cfg->symbol_period
                        : ((cfg->protocol == FTX_PROTOCOL_FT4) ? FT4_SYMBOL_PERIOD : FT8_SYMBOL_PERIOD);
    // Compute DSP parameters that depend on the sample rate
    me->block_size = (int)(cfg->sample_rate * symbol_period); // samples corresponding to one FSK symbol
    me->subblock_size = me->block_size / cfg->time_osr;
    me->nfft = me->block_size * cfg->freq_osr;
    me->fft_norm = 2.0f / me->nfft;
    me->fft_m = largest_pow2_divisor(me->nfft);
    me->fft_p = me->nfft / me->fft_m;
    me->sub_idx = 0;

    me->costab = (float*)table_mem;
    me->scratch = (float*)scratch_mem;
    for (int i = 0; i <= me->nfft / 4; ++i)
    {
        me->costab[i] = cosf(2.0f * (float)M_PI * (float)i / (float)me->nfft);
    }
    arm_rfft_fast_init_f32(&me->rfft, (uint16_t)me->fft_m);

    // Allocate enough blocks to fit the entire FT8/FT4 slot in memory
    const int max_blocks = (int)(slot_time / symbol_period);
    // Keep only FFT bins in the specified frequency range (f_min/f_max)
    me->min_bin = (int)(cfg->f_min * symbol_period);
    me->max_bin = (int)(cfg->f_max * symbol_period) + 1;
    const int num_bins = me->max_bin - me->min_bin;

    ftx_waterfall_t* wf = &me->wf;
    wf->max_blocks = max_blocks;
    wf->num_blocks = 0;
    wf->first_block = 0;
    wf->num_bins = num_bins;
    wf->time_osr = cfg->time_osr;
    wf->freq_osr = cfg->freq_osr;
    wf->block_stride = (cfg->time_osr * cfg->freq_osr * num_bins);
    wf->mag = (WF_ELEM_T*)wf_mem;
    wf->row_mean = cfg->pack4 ? (uint8_t*)wf_mem + ((size_t)max_blocks * wf->block_stride + 1u) / 2u : NULL;
    wf->protocol = cfg->protocol;
    wf->symbol_period = symbol_period;   /* [EA2OY] FT2 search range scales with it */

    me->symbol_period = symbol_period;
    me->max_mag = -120.0f;
    return true;
}

void monitor_reset(monitor_t* me, int first_block)
{
    me->wf.num_blocks = first_block;
    me->wf.first_block = first_block;
    me->sub_idx = 0;
    me->max_mag = -120.0f;
}

// ---- mixed radix real FFT ----------------------------------------------------------------------
// X[k] = sum_{n2=0}^{P-1} W_N^{n2 k} * F_{n2}[k mod M],  F_{n2} = M point DFT of x[P m + n2],  W_N = exp(-2 pi i / N)

// Spectrum rows are stored by arm_rfft_fast_f32 in packed form: {re0, re(M/2), re1, im1, re2, im2, ...}
static inline void row_bin(const float* row, int m, int kk, float* re, float* im)
{
    const int h = m >> 1;
    if (kk == 0)
    {
        *re = row[0];
        *im = 0.0f;
    }
    else if (kk == h)
    {
        *re = row[1];
        *im = 0.0f;
    }
    else if (kk < h)
    {
        *re = row[2 * kk];
        *im = row[2 * kk + 1];
    }
    else
    {
        *re = row[2 * (m - kk)];
        *im = -row[2 * (m - kk) + 1];
    }
}

// rows: P rows of M floats (output of the M point real FFTs); computes bins k0..k1-1 and calls store(ctx, k, re, im)
typedef void (*bin_store_fn)(void* ctx, int k, float re, float im);

static void combine_bins(const monitor_t* me, const float* rows, int k0, int k1, bin_store_fn store, void* ctx)
{
    const int n = me->nfft;
    const int m = me->fft_m;
    const int p = me->fft_p;
    const float* tab = me->costab;

    for (int k = k0; k < k1; ++k)
    {
        const int kk = k & (m - 1);
        float acc_r = 0.0f;
        float acc_i = 0.0f;
        int j = 0; // (n2 * k) mod n
        for (int n2 = 0; n2 < p; ++n2)
        {
            float re, im;
            row_bin(rows + n2 * m, m, kk, &re, &im);
            const float c = cos_j(tab, n, j);
            const float s = sin_j(tab, n, j);
            acc_r += re * c + im * s;
            acc_i += im * c - re * s;
            j += k;
            if (j >= n)
            {
                j -= n;
            }
        }
        store(ctx, k, acc_r, acc_i);
    }
}

typedef struct
{
    float* out;
    int k0;
} dft_ctx_t;

static void store_ri(void* c, int k, float re, float im)
{
    dft_ctx_t* d = (dft_ctx_t*)c;
    d->out[2 * (k - d->k0)] = re;
    d->out[2 * (k - d->k0) + 1] = im;
}

void monitor_dft_bins(monitor_t* me, const float* x, int k0, int k1, float* out_ri)
{
    float* tmp = me->scratch + me->nfft; // M floats
    float* rows = me->scratch;
    for (int n2 = 0; n2 < me->fft_p; ++n2)
    {
        for (int i = 0; i < me->fft_m; ++i)
        {
            tmp[i] = x[me->fft_p * i + n2];
        }
        arm_rfft_fast_f32(&me->rfft, tmp, rows + n2 * me->fft_m, 0);
    }
    dft_ctx_t d = { out_ri, k0 };
    combine_bins(me, rows, k0, k1, store_ri, &d);
}

typedef struct
{
    monitor_t* me;
    WF_ELEM_T* base; // waterfall offset of (block, time_sub)
} wf_ctx_t;

static void store_wf(void* c, int src_bin, float re, float im)
{
    wf_ctx_t* w = (wf_ctx_t*)c;
    monitor_t* me = w->me;
    const int freq_osr = me->wf.freq_osr;
    const int bin = src_bin / freq_osr;
    const int freq_sub = src_bin - bin * freq_osr;

    float mag2 = (im * im) + (re * re);
    float db = 10.0f * log10f(1E-12f + mag2);

    // Scale decibels to unsigned 8-bit range and clamp the value
    // Range 0-240 covers -120..0 dB in 0.5 dB steps
    int scaled = (int)(2 * db + 240);
    w->base[freq_sub * me->wf.num_bins + (bin - me->min_bin)] = (scaled < 0) ? 0 : ((scaled > 255) ? 255 : (WF_ELEM_T)scaled);

    if (db > me->max_mag)
        me->max_mag = db;
}

// [EA2OY] rows of 8 bit cells (one per frequency subdivision) -> 4 bits per cell. All share one mean.
static void pack_rows(ftx_waterfall_t* wf, int row, const uint8_t* v)
{
    const int n = wf->freq_osr * wf->num_bins;
    uint32_t sum = 0;
    for (int i = 0; i < n; ++i)
    {
        sum += v[i];
    }
    const int mean = (int)(sum / (uint32_t)n);
    for (int k = 0; k < wf->freq_osr; ++k)
    {
        wf->row_mean[row + k] = (uint8_t)mean;
    }
    uint32_t cell = (uint32_t)row * (uint32_t)wf->num_bins;
    for (int i = 0; i < n; ++i, ++cell)
    {
        const int d = (int)v[i] - (mean - WF_PACK_BELOW);
        int q = d < 0 ? 0 : (d + WF_PACK_STEP / 2) / WF_PACK_STEP;
        if (q > 15)
        {
            q = 15;
        }
        uint8_t* p = &wf->mag[cell >> 1];
        *p = (cell & 1u) ? (uint8_t)((*p & 0x0Fu) | (uint32_t)(q << 4)) : (uint8_t)((*p & 0xF0u) | (uint32_t)q);
    }
}

bool monitor_process_ring(monitor_t* me, const int16_t* ring, uint32_t mask, uint32_t end_pos, uint32_t valid_from)
{
    // Check if we can still store more waterfall data
    if (me->wf.num_blocks >= me->wf.max_blocks)
        return false;

    const int n = me->nfft;
    const int m = me->fft_m;
    const int p = me->fft_p;
    const float inv_n = 1.0f / (float)n;
    const float s16 = 1.0f / 32768.0f;
    const uint32_t start = end_pos - (uint32_t)n;
    float* tmp = me->scratch + n;
    float* rows = me->scratch;

    // Hann window (fft_norm * sin^2(pi i / n) == (1 - cos(2 pi i / n)) / n) applied while
    // de-interleaving the last nfft samples into P sequences of M samples
    for (int n2 = 0; n2 < p; ++n2)
    {
        int i = n2;
        for (int k = 0; k < m; ++k, i += p)
        {
            const uint32_t pos = start + (uint32_t)i;
            float v = 0.0f;
            if ((int32_t)(pos - valid_from) >= 0)
            {
                v = (float)ring[pos & mask] * s16 * ((1.0f - cos_j(me->costab, n, i)) * inv_n);
            }
            tmp[k] = v;
        }
        arm_rfft_fast_f32(&me->rfft, tmp, rows + n2 * m, 0);
    }

    const int row = ftx_wf_row(&me->wf, me->wf.num_blocks, me->sub_idx, 0);
    wf_ctx_t w;
    w.me = me;
    w.base = me->wf.row_mean ? (WF_ELEM_T*)tmp : me->wf.mag + (size_t)row * me->wf.num_bins;
    combine_bins(me, rows, me->min_bin * me->wf.freq_osr, me->max_bin * me->wf.freq_osr, store_wf, &w);
    if (me->wf.row_mean)
    {
        pack_rows(&me->wf, row, w.base);
    }

    if (++me->sub_idx >= me->wf.time_osr)
    {
        me->sub_idx = 0;
        ++me->wf.num_blocks;
    }
    return true;
}
