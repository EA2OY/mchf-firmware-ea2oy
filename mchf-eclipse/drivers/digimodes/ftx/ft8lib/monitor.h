#ifndef _INCLUDE_MONITOR_H_
#define _INCLUDE_MONITOR_H_

// [EA2OY] Rewritten waterfall builder (upstream: common/monitor.c).
// - no malloc: all memory comes from the caller (see monitor_mem_*)
// - streaming: one windowed FFT per call, reading straight from a 16 bit sample ring
// - no kiss_fft: the (non power of two) nfft = block_size * freq_osr point real FFT is
//   computed as P = nfft / M interleaved M point real FFTs (M = power of two, CMSIS
//   arm_rfft_fast_f32) recombined with P-point DFT butterflies for the wanted bins only
//   (mixed radix decimation in time, exact, no resampling).

#include "decode.h"
#include <stddef.h>
#include <arm_math.h>

#ifdef __cplusplus
extern "C"
{
#endif

/// Configuration options for FT4/FT8 monitor
typedef struct
{
    float f_min;             ///< Lower frequency bound for analysis
    float f_max;             ///< Upper frequency bound for analysis
    int sample_rate;         ///< Sample rate in Hertz
    int time_osr;            ///< Number of time subdivisions
    int freq_osr;            ///< Number of frequency subdivisions
    ftx_protocol_t protocol; ///< Protocol: FT4 or FT8
    /* [EA2OY] FT2 timing override: 0 = derive from protocol (FT8/FT4, unchanged).
       FT2 reuses the FT4 decode path but runs at double symbol rate, so the
       waterfall must be built with FT2_SYMBOL_PERIOD / FT2_SLOT_TIME. */
    float symbol_period;     ///< Symbol period in seconds (0: derive from protocol)
    float slot_time;         ///< Slot duration in seconds (0: derive from protocol)
    bool pack4;              ///< [EA2OY] 4 bits per waterfall cell (see ftx_wf_get)
} monitor_config_t;

typedef struct
{
    float symbol_period; ///< FT4/FT8 symbol period in seconds
    int min_bin;         ///< First FFT bin in the frequency range (begin)
    int max_bin;         ///< First FFT bin outside the frequency range (end)
    int block_size;      ///< Number of samples per symbol (block)
    int subblock_size;   ///< Analysis shift size (number of samples)
    int nfft;            ///< FFT size
    int fft_p;           ///< odd factor P of nfft (nfft = P * M)
    int fft_m;           ///< power of two factor M of nfft
    int sub_idx;         ///< time subdivision of the next frame inside the current block
    float fft_norm;      ///< FFT normalization factor
    float* costab;       ///< quarter wave cosine table, nfft/4 + 1 entries
    float* scratch;      ///< FFT scratch, nfft + fft_m floats
    ftx_waterfall_t wf;  ///< Waterfall object
    float max_mag;       ///< Maximum detected magnitude (debug stats)
    arm_rfft_fast_instance_f32 rfft; ///< CMSIS real FFT (size fft_m)
} monitor_t;

/// Memory needs for a configuration (bytes). Any pointer may be NULL.
/// Returns false if the configuration is not supported.
bool monitor_mem_size(const monitor_config_t* cfg, size_t* wf_bytes, size_t* scratch_bytes, size_t* table_bytes);

/// All three memory areas must be 4 byte aligned and at least the sizes reported above.
bool monitor_init(monitor_t* me, const monitor_config_t* cfg, void* wf_mem, void* scratch_mem, void* table_mem);

/// Start a new slot; first_block > 0 means that capture starts late (blocks before it are not used).
void monitor_reset(monitor_t* me, int first_block);

/// Compute one windowed FFT (one time subdivision) whose newest sample is ring[(end_pos - 1) & mask].
/// Samples before 'valid_from' (absolute positions, modulo 2^32 arithmetic) are treated as zero.
/// Samples are 16 bit, scaled by 1/32768. After time_osr calls one block is complete.
/// Returns false when the waterfall is already full.
bool monitor_process_ring(monitor_t* me, const int16_t* ring, uint32_t mask, uint32_t end_pos, uint32_t valid_from);

/// Test hook: complex DFT bins k0..k1-1 of nfft real samples x (no window) into out (re, im pairs).
void monitor_dft_bins(monitor_t* me, const float* x, int k0, int k1, float* out_ri);

#ifdef __cplusplus
}
#endif

#endif // _INCLUDE_MONITOR_H_
