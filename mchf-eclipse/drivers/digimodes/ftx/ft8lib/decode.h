#ifndef _INCLUDE_DECODE_H_
#define _INCLUDE_DECODE_H_

#include <stdint.h>
#include <stdbool.h>

#include "constants.h"
#include "message.h"
#include "ldpc.h"

#ifdef __cplusplus
extern "C"
{
#endif

typedef struct
{
    float mag;
    float phase;
} waterfall_cpx_t;

// #define WATERFALL_USE_PHASE

#ifdef WATERFALL_USE_PHASE
#define WF_ELEM_T          waterfall_cpx_t
#define WF_ELEM_MAG(x)     ((x).mag)
#define WF_ELEM_MAG_INT(x) (int)(2 * ((x).mag + 120.0f))
#else
#define WF_ELEM_T          uint8_t
#define WF_ELEM_MAG(x)     ((float)(x)*0.5f - 120.0f)
#define WF_ELEM_MAG_INT(x) (int)(x)
#endif

/// Input structure to ftx_find_sync() function. This structure describes stored waterfall data over the whole message slot.
/// Fields time_osr and freq_osr specify additional oversampling rate for time and frequency resolution.
/// If time_osr=1, FFT magnitude data is collected once for every symbol transmitted, i.e. every 1/6.25 = 0.16 seconds.
/// Values time_osr > 1 mean each symbol is further subdivided in time.
/// If freq_osr=1, each bin in the FFT magnitude data corresponds to 6.25 Hz, which is the tone spacing.
/// Values freq_osr > 1 mean the tone spacing is further subdivided by FFT analysis.
typedef struct
{
    int max_blocks;          ///< number of blocks (symbols) allocated in the mag array
    int first_block;         ///< [EA2OY] first valid block (capture may start late in the slot); 0 normally
    int num_blocks;          ///< number of blocks (symbols) stored in the mag array
    int num_bins;            ///< number of FFT bins in terms of 6.25 Hz
    int time_osr;            ///< number of time subdivisions
    int freq_osr;            ///< number of frequency subdivisions
    WF_ELEM_T* mag;          ///< FFT magnitudes stored as uint8_t[blocks][time_osr][freq_osr][num_bins]
    int block_stride;        ///< Helper value = time_osr * freq_osr * num_bins
    ftx_protocol_t protocol; ///< Indicate if using FT4 or FT8
    uint8_t* row_mean;       ///< [EA2OY] NULL: one byte per cell. Else 4 bits per cell (mag is the packed array, first
                             ///< cell in the low nibble) and one mean per row [blocks][time_osr][freq_osr]
    float symbol_period;     ///< [EA2OY] resolved symbol period in seconds (FT2 = 0.024; FT8/FT4 as before)
} ftx_waterfall_t;

/// [EA2OY] 4 bit cells: 4 dB steps from 6 dB below the mean of their row
#define WF_PACK_STEP   8
#define WF_PACK_BELOW  12

/// [EA2OY] Row number of a time/frequency subdivision, and the cell of a row in 0.5 dB units, for both kinds of storage
static inline int ftx_wf_row(const ftx_waterfall_t* wf, int block, int time_sub, int freq_sub)
{
    return (block * wf->time_osr + time_sub) * wf->freq_osr + freq_sub;
}

static inline int ftx_wf_get(const ftx_waterfall_t* wf, int row, int bin)
{
    const uint32_t i = (uint32_t)row * (uint32_t)wf->num_bins + (uint32_t)bin;
    if (!wf->row_mean)
    {
        return wf->mag[i];
    }
    const int v = (int)wf->row_mean[row] - WF_PACK_BELOW + WF_PACK_STEP * ((wf->mag[i >> 1] >> ((i & 1u) << 2)) & 15);
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

/// Output structure of ftx_find_sync() and input structure of ftx_decode().
/// Holds the position of potential start of a message in time and frequency.
typedef struct
{
    int16_t score;       ///< Candidate score (non-negative number; higher score means higher likelihood)
    int16_t time_offset; ///< Index of the time block
    int16_t freq_offset; ///< Index of the frequency bin
    uint8_t time_sub;    ///< Index of the time subdivision used
    uint8_t freq_sub;    ///< Index of the frequency subdivision used
} ftx_candidate_t;

/// Structure that contains the status of various steps during decoding of a message
typedef struct
{
    float freq;
    float time;
    int ldpc_errors;         ///< Number of LDPC errors during decoding
    uint16_t crc_extracted;  ///< CRC value recovered from the message
    uint16_t crc_calculated; ///< CRC value calculated over the payload
    // int unpack_status;       ///< Return value of the unpack routine
} ftx_decode_status_t;

/// Localize top N candidates in frequency and time according to their sync strength (looking at Costas symbols)
/// We treat and organize the candidate list as a min-heap (empty initially).
/// @param[in] power Waterfall data collected during message slot
/// @param[in] sync_pattern Synchronization pattern
/// @param[in] num_candidates Number of maximum candidates (size of heap array)
/// @param[in,out] heap Array of ftx_candidate_t type entries (with num_candidates allocated entries)
/// @param[in] min_score Minimal score allowed for pruning unlikely candidates (can be zero for no effect)
/// @return Number of candidates filled in the heap
int ftx_find_candidates(const ftx_waterfall_t* power, int num_candidates, ftx_candidate_t heap[], int min_score);

/// Attempt to decode a message candidate. Extracts the bit probabilities, runs LDPC decoder, checks CRC and unpacks the message in plain text.
/// @param[in] power Waterfall data collected during message slot
/// @param[in] cand Candidate to decode
/// @param[in] max_iterations Maximum allowed LDPC iterations (lower number means faster decode, but less precise)
/// @param[out] message ftx_message_t structure that will receive the decoded message
/// @param[out] status ftx_decode_status_t structure that will be filled with the status of various decoding steps
/// @return True if the decoding was successful, false otherwise (check status for details)
bool ftx_decode_candidate(const ftx_waterfall_t* power, const ftx_candidate_t* cand, int max_iterations, ftx_message_t* message, ftx_decode_status_t* status);

// [EA2OY] Resumable candidate search (see decode.c)
typedef struct
{
    int num_candidates;
    ftx_candidate_t* heap;
    int min_score;
    int heap_size;
    int time_sub, freq_sub, time_offset, freq_offset;
    int num_tones;
    int done;
    int t_min, t_max;   ///< [EA2OY] time_offset search range (FT2: doubled for the 2x symbol rate)
} ftx_search_t;

void ftx_search_init(ftx_search_t* st, const ftx_waterfall_t* wf, int num_candidates, ftx_candidate_t heap[], int min_score);
bool ftx_search_step(ftx_search_t* st, const ftx_waterfall_t* wf, int max_positions);
int ftx_search_finish(ftx_search_t* st);

// [EA2OY] Resumable candidate decode: start -> run (repeat until true) -> finish
typedef struct
{
    float log174[FTX_LDPC_N];
    bp_state_t bp;
} ftx_decode_work_t;

void ftx_decode_start(ftx_decode_work_t* work, const ftx_waterfall_t* wf, const ftx_candidate_t* cand);
/// [EA2OY] a priori knowledge: the message bits set in mask are taken as those of bits (77 bits, first in the MSB, before the
/// XOR of FT4). ftx_decode_agrees: the rest of the decoded word does not contradict what was received.
void ftx_decode_start_ap(ftx_decode_work_t* work, const ftx_waterfall_t* wf, const ftx_candidate_t* cand, const uint8_t bits[10], const uint8_t mask[10]);
bool ftx_decode_agrees(const ftx_decode_work_t* work, const uint8_t mask[10]);
bool ftx_decode_run(ftx_decode_work_t* work, int max_iterations, int n_iters);
bool ftx_decode_finish(ftx_decode_work_t* work, const ftx_waterfall_t* wf, ftx_message_t* message, ftx_decode_status_t* status);

#ifdef __cplusplus
}
#endif

#endif // _INCLUDE_DECODE_H_
