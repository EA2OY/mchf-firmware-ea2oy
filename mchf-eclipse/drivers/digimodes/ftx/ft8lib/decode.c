#include "decode.h"
#include "constants.h"
#include "crc.h"
#include "ldpc.h"

#include <stdbool.h>
#include <math.h>

// #define LOG_LEVEL LOG_DEBUG
// #include "debug.h"

// Lookup table for y = 10*log10(1 + 10^(x/10)), where
//   y - increase in signal level dB when adding a weaker independent signal
//   x - specific relative strength of the weaker signal in dB
// Table index corresponds to x in dB (index 0: 0 dB, index 1: -1 dB etc)
#if 0 /* [EA2OY] unused */
static const float db_power_sum[40] = {
    3.01029995663981f, 2.53901891043867f, 2.1244260279434f, 1.76434862436485f, 1.45540463109294f,
    1.19331048066095f, 0.973227937086954f, 0.790097496525665f, 0.638920341433796f, 0.514969420252302f,
    0.413926851582251f, 0.331956199884278f, 0.265723755961025f, 0.212384019142551f, 0.16954289279533f,
    0.135209221080382f, 0.10774225511957f, 0.085799992300358f, 0.06829128312453f, 0.054333142200458f,
    0.043213737826426f, 0.034360947517284f, 0.027316043349389f, 0.021711921641451f, 0.017255250287928f,
    0.013711928326833f, 0.010895305999614f, 0.008656680827934f, 0.006877654943187f, 0.005464004928574f,
    0.004340774793186f, 0.003448354310253f, 0.002739348814965f, 0.002176083232619f, 0.001728613409904f,
    0.001373142636584f, 0.001090761428665f, 0.000866444976964f, 0.000688255828734f, 0.000546709946839f
};
#endif

/// Compute log likelihood log(p(1) / p(0)) of 174 message bits for later use in soft-decision LDPC decoding
/// @param[in] wf Waterfall data collected during message slot
/// @param[in] cand Candidate to extract the message from
/// @param[in] code_map Symbol encoding map
/// @param[out] log174 Output of decoded log likelihoods for each of the 174 message bits
static void ft4_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174);
static void ft8_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174);

/// Packs a string of bits each represented as a zero/non-zero byte in bit_array[],
/// as a string of packed bits starting from the MSB of the first byte of packed[]
/// @param[in] plain Array of bits (0 and nonzero values) with num_bits entires
/// @param[in] num_bits Number of bits (entries) passed in bit_array
/// @param[out] packed Byte-packed bits representing the data in bit_array
static void pack_bits(const uint8_t bit_array[], int num_bits, uint8_t packed[]);

static float max2(float a, float b);
static float max4(float a, float b, float c, float d);
static void heapify_down(ftx_candidate_t heap[], int heap_size);
static void heapify_up(ftx_candidate_t heap[], int heap_size);

static void ftx_normalize_logl(float* log174);
static void ft4_extract_symbol(const ftx_waterfall_t* wf, int row, int bin, float* logl);
static void ft8_extract_symbol(const ftx_waterfall_t* wf, int row, int bin, float* logl);

static int ft8_sync_score(const ftx_waterfall_t* wf, const ftx_candidate_t* candidate)
{
    int score = 0;
    int num_average = 0;

    const int rows = wf->time_osr * wf->freq_osr; // [EA2OY] rows per block

    // Compute average score over sync symbols (m+k = 0-7, 36-43, 72-79)
    for (int m = 0; m < FT8_NUM_SYNC; ++m)
    {
        for (int k = 0; k < FT8_LENGTH_SYNC; ++k)
        {
            int block = (FT8_SYNC_OFFSET * m) + k;          // relative to the message
            int block_abs = candidate->time_offset + block; // relative to the captured signal
            // Check for time boundaries ([EA2OY] first_block: capture may start late)
            if (block_abs < wf->first_block)
                continue;
            if (block_abs >= wf->num_blocks)
                break;

            const int row = ftx_wf_row(wf, block_abs, candidate->time_sub, candidate->freq_sub);

            // Weighted difference between the expected and all other symbols
            // Does not work as well as the alternative score below
            // score += 8 * p8[kFT8_Costas_pattern[k]] -
            //          p8[0] - p8[1] - p8[2] - p8[3] -
            //          p8[4] - p8[5] - p8[6] - p8[7];
            // ++num_average;

            // Check only the neighbors of the expected symbol frequency- and time-wise
            int sm = kFT8_Costas_pattern[k]; // Index of the expected bin
            const int bin = candidate->freq_offset + sm;
            const int mid = ftx_wf_get(wf, row, bin);
            if (sm > 0)
            {
                // look at one frequency bin lower
                score += mid - ftx_wf_get(wf, row, bin - 1);
                ++num_average;
            }
            if (sm < 7)
            {
                // look at one frequency bin higher
                score += mid - ftx_wf_get(wf, row, bin + 1);
                ++num_average;
            }
            if ((k > 0) && (block_abs > wf->first_block))
            {
                // look one symbol back in time
                score += mid - ftx_wf_get(wf, row - rows, bin);
                ++num_average;
            }
            if (((k + 1) < FT8_LENGTH_SYNC) && ((block_abs + 1) < wf->num_blocks))
            {
                // look one symbol forward in time
                score += mid - ftx_wf_get(wf, row + rows, bin);
                ++num_average;
            }
        }
    }

    if (num_average > 0)
        score /= num_average;

    return score;
}

static int ft4_sync_score(const ftx_waterfall_t* wf, const ftx_candidate_t* candidate)
{
    int score = 0;
    int num_average = 0;

    const int rows = wf->time_osr * wf->freq_osr; // [EA2OY] rows per block

    // Compute average score over sync symbols (block = 1-4, 34-37, 67-70, 100-103)
    for (int m = 0; m < FT4_NUM_SYNC; ++m)
    {
        for (int k = 0; k < FT4_LENGTH_SYNC; ++k)
        {
            int block = 1 + (FT4_SYNC_OFFSET * m) + k;
            int block_abs = candidate->time_offset + block;
            // Check for time boundaries ([EA2OY] first_block: capture may start late)
            if (block_abs < wf->first_block)
                continue;
            if (block_abs >= wf->num_blocks)
                break;

            const int row = ftx_wf_row(wf, block_abs, candidate->time_sub, candidate->freq_sub);

            int sm = kFT4_Costas_pattern[m][k]; // Index of the expected bin
            const int bin = candidate->freq_offset + sm;
            const int mid = ftx_wf_get(wf, row, bin);

            // score += (4 * p4[sm]) - p4[0] - p4[1] - p4[2] - p4[3];
            // num_average += 4;

            // Check only the neighbors of the expected symbol frequency- and time-wise
            if (sm > 0)
            {
                // look at one frequency bin lower
                score += mid - ftx_wf_get(wf, row, bin - 1);
                ++num_average;
            }
            if (sm < 3)
            {
                // look at one frequency bin higher
                score += mid - ftx_wf_get(wf, row, bin + 1);
                ++num_average;
            }
            if ((k > 0) && (block_abs > wf->first_block))
            {
                // look one symbol back in time
                score += mid - ftx_wf_get(wf, row - rows, bin);
                ++num_average;
            }
            if (((k + 1) < FT4_LENGTH_SYNC) && ((block_abs + 1) < wf->num_blocks))
            {
                // look one symbol forward in time
                score += mid - ftx_wf_get(wf, row + rows, bin);
                ++num_average;
            }
        }
    }

    if (num_average > 0)
        score /= num_average;

    return score;
}

// [EA2OY] The candidate search is a resumable loop nest: ftx_search_init() +
// ftx_search_step() (a bounded number of candidate positions per call) +
// ftx_search_finish() (heap sort). ftx_find_candidates() is the original
// one-shot API built on top of them.
void ftx_search_init(ftx_search_t* st, const ftx_waterfall_t* wf, int num_candidates, ftx_candidate_t heap[], int min_score)
{
    st->num_candidates = num_candidates;
    st->heap = heap;
    st->min_score = min_score;
    st->heap_size = 0;
    st->time_sub = 0;
    st->freq_sub = 0;
    st->freq_offset = 0;
    st->done = 0;
    st->num_tones = (wf->protocol == FTX_PROTOCOL_FT4) ? 4 : 8;
    /* [EA2OY] time_offset range, in blocks. FT2 (= FT4 frame at double symbol rate)
       needs the range doubled so the ABSOLUTE time coverage matches FT4: the standard
       TX signal (slot + 0.5 s delay) puts its first Costas block at ~21, beyond FT4's
       +20. FT8/FT4 keep the original [-10, +20) -> unchanged behaviour. */
    st->t_min = -10;
    st->t_max = 20;
    if (wf->symbol_period > 0.0f && wf->symbol_period < 0.75f * FT4_SYMBOL_PERIOD)
    {
        st->t_min = -20;
        st->t_max = 40;
    }
    st->time_offset = st->t_min;
}

// Evaluate up to max_positions candidate positions. Returns true when the search is complete.
bool ftx_search_step(ftx_search_t* st, const ftx_waterfall_t* wf, int max_positions)
{
    int (*sync_fun)(const ftx_waterfall_t*, const ftx_candidate_t*) = (wf->protocol == FTX_PROTOCOL_FT4) ? ft4_sync_score : ft8_sync_score;
    ftx_candidate_t* heap = st->heap;
    const int num_candidates = st->num_candidates;
    ftx_candidate_t candidate;

    // Here we allow time offsets that exceed signal boundaries, as long as we still have all data bits.
    // I.e. we can afford to skip the first 7 or the last 7 Costas symbols, as long as we track how many
    // sync symbols we included in the score, so the score is averaged.
    while (!st->done && max_positions > 0)
    {
        candidate.time_sub = (uint8_t)st->time_sub;
        candidate.freq_sub = (uint8_t)st->freq_sub;
        candidate.time_offset = (int16_t)st->time_offset;
        candidate.freq_offset = (int16_t)st->freq_offset;
        --max_positions;

        candidate.score = (int16_t)sync_fun(wf, &candidate);

        if (candidate.score >= st->min_score)
        {
            // If the heap is full AND the current candidate is better than
            // the worst in the heap, we remove the worst and make space
            if ((st->heap_size == num_candidates) && (candidate.score > heap[0].score))
            {
                --st->heap_size;
                heap[0] = heap[st->heap_size];
                heapify_down(heap, st->heap_size);
            }

            // If there's free space in the heap, we add the current candidate
            if (st->heap_size < num_candidates)
            {
                heap[st->heap_size] = candidate;
                ++st->heap_size;
                heapify_up(heap, st->heap_size);
            }
        }

        // advance the loop nest: freq_offset (inner), time_offset, freq_sub, time_sub (outer)
        if ((++st->freq_offset + st->num_tones - 1) >= wf->num_bins)
        {
            st->freq_offset = 0;
            if (++st->time_offset >= st->t_max)
            {
                st->time_offset = st->t_min;
                if (++st->freq_sub >= wf->freq_osr)
                {
                    st->freq_sub = 0;
                    if (++st->time_sub >= wf->time_osr)
                    {
                        st->done = 1;
                    }
                }
            }
        }
    }
    return st->done != 0;
}

// Sort the candidates by sync strength (descending) and return their number
int ftx_search_finish(ftx_search_t* st)
{
    ftx_candidate_t* heap = st->heap;
    int heap_size = st->heap_size;

    // Sort the candidates by sync strength - here we benefit from the heap structure
    int len_unsorted = heap_size;
    while (len_unsorted > 1)
    {
        // Take the top (index 0) element which is guaranteed to have the smallest score,
        // exchange it with the last element in the heap, and decrease the heap size.
        // Then restore the heap property in the new, smaller heap.
        // At the end the elements will be sorted in descending order.
        ftx_candidate_t tmp = heap[len_unsorted - 1];
        heap[len_unsorted - 1] = heap[0];
        heap[0] = tmp;
        len_unsorted--;
        heapify_down(heap, len_unsorted);
    }

    return heap_size;
}

int ftx_find_candidates(const ftx_waterfall_t* wf, int num_candidates, ftx_candidate_t heap[], int min_score)
{
    ftx_search_t st;
    ftx_search_init(&st, wf, num_candidates, heap, min_score);
    while (!ftx_search_step(&st, wf, 1 << 20))
    {
    }
    return ftx_search_finish(&st);
}

static void ft4_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174)
{
    // Go over FSK tones and skip Costas sync symbols
    for (int k = 0; k < FT4_ND; ++k)
    {
        // Skip either 5, 9 or 13 sync symbols
        // TODO: replace magic numbers with constants
        int sym_idx = k + ((k < 29) ? 5 : ((k < 58) ? 9 : 13));
        int bit_idx = 2 * k;

        // Check for time boundaries
        int block = cand->time_offset + sym_idx;
        if ((block < wf->first_block) || (block >= wf->num_blocks))
        {
            log174[bit_idx + 0] = 0;
            log174[bit_idx + 1] = 0;
        }
        else
        {
            ft4_extract_symbol(wf, ftx_wf_row(wf, block, cand->time_sub, cand->freq_sub), cand->freq_offset, log174 + bit_idx);
        }
    }
}

static void ft8_extract_likelihood(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, float* log174)
{
    // Go over FSK tones and skip Costas sync symbols
    for (int k = 0; k < FT8_ND; ++k)
    {
        // Skip either 7 or 14 sync symbols
        // TODO: replace magic numbers with constants
        int sym_idx = k + ((k < 29) ? 7 : 14);
        int bit_idx = 3 * k;

        // Check for time boundaries
        int block = cand->time_offset + sym_idx;
        if ((block < wf->first_block) || (block >= wf->num_blocks))
        {
            log174[bit_idx + 0] = 0;
            log174[bit_idx + 1] = 0;
            log174[bit_idx + 2] = 0;
        }
        else
        {
            ft8_extract_symbol(wf, ftx_wf_row(wf, block, cand->time_sub, cand->freq_sub), cand->freq_offset, log174 + bit_idx);
        }
    }
}

static void ftx_normalize_logl(float* log174)
{
    // Compute the variance of log174
    float sum = 0;
    float sum2 = 0;
    for (int i = 0; i < FTX_LDPC_N; ++i)
    {
        sum += log174[i];
        sum2 += log174[i] * log174[i];
    }
    float inv_n = 1.0f / FTX_LDPC_N;
    float variance = (sum2 - (sum * sum * inv_n)) * inv_n;

    // Normalize log174 distribution and scale it with experimentally found coefficient
    float norm_factor = sqrtf(24.0f / variance);
    for (int i = 0; i < FTX_LDPC_N; ++i)
    {
        log174[i] *= norm_factor;
    }
}

// [EA2OY] Candidate decoding split in start (likelihoods) / run (LDPC iterations) / finish (CRC)
// so that it can be sliced. ftx_decode_candidate() is the original one-shot API.
void ftx_decode_start(ftx_decode_work_t* work, const ftx_waterfall_t* wf, const ftx_candidate_t* cand)
{
    if (wf->protocol == FTX_PROTOCOL_FT4)
    {
        ft4_extract_likelihood(wf, cand, work->log174);
    }
    else
    {
        ft8_extract_likelihood(wf, cand, work->log174);
    }

    ftx_normalize_logl(work->log174);
    bp_init(&work->bp, work->log174);
}

// [EA2OY] Known bits: a likelihood far above those of the received ones (normalised: about 5)
#define AP_LOGL  18.0f
#define AP_WRONG 0.28f   // share of the received evidence that may contradict the result (noise: about one half)

void ftx_decode_start_ap(ftx_decode_work_t* work, const ftx_waterfall_t* wf, const ftx_candidate_t* cand, const uint8_t bits[10], const uint8_t mask[10])
{
    ftx_decode_start(work, wf, cand);
    for (int i = 0; i < 77; ++i)
    {
        const int sh = 7 - (i & 7);
        if ((mask[i >> 3] >> sh) & 1)
        {
            int bit = (bits[i >> 3] >> sh) & 1;
            if (wf->protocol == FTX_PROTOCOL_FT4)
                bit ^= (kFT4_XOR_sequence[i >> 3] >> sh) & 1;
            work->log174[i] = bit ? AP_LOGL : -AP_LOGL;
        }
    }
    work->bp.give_up = 1;
}

bool ftx_decode_agrees(const ftx_decode_work_t* work, const uint8_t mask[10])
{
    float good = 0.0f, bad = 0.0f;
    for (int i = 0; i < FTX_LDPC_N; ++i)
    {
        if (i < 77 && ((mask[i >> 3] >> (7 - (i & 7))) & 1))
            continue;
        const float l = work->log174[i];
        if ((l > 0.0f) == (work->bp.plain[i] != 0))
            good += fabsf(l);
        else
            bad += fabsf(l);
    }
    return bad <= AP_WRONG * (good + bad);
}

bool ftx_decode_run(ftx_decode_work_t* work, int max_iterations, int n_iters)
{
    return bp_iterate(&work->bp, max_iterations, n_iters);
}

bool ftx_decode_finish(ftx_decode_work_t* work, const ftx_waterfall_t* wf, ftx_message_t* message, ftx_decode_status_t* status)
{
    status->ldpc_errors = work->bp.min_errors;
    const uint8_t* plain174 = work->bp.plain;

    if (status->ldpc_errors > 0)
    {
        return false;
    }

    // Extract payload + CRC (first FTX_LDPC_K bits) packed into a byte array
    uint8_t a91[FTX_LDPC_K_BYTES];
    pack_bits(plain174, FTX_LDPC_K, a91);

    // Extract CRC and check it
    status->crc_extracted = ftx_extract_crc(a91);
    // [1]: 'The CRC is calculated on the source-encoded message, zero-extended from 77 to 82 bits.'
    a91[9] &= 0xF8;
    a91[10] &= 0x00;
    status->crc_calculated = ftx_compute_crc(a91, 96 - 14);

    if (status->crc_extracted != status->crc_calculated)
    {
        return false;
    }

    // Reuse CRC value as a hash for the message (TODO: 14 bits only, should perhaps use full 16 or 32 bits?)
    message->hash = status->crc_calculated;

    if (wf->protocol == FTX_PROTOCOL_FT4)
    {
        // '[..] for FT4 only, in order to avoid transmitting a long string of zeros when sending CQ messages,
        // the assembled 77-bit message is bitwise exclusive-OR'ed with [a] pseudorandom sequence before computing the CRC and FEC parity bits'
        for (int i = 0; i < 10; ++i)
        {
            message->payload[i] = a91[i] ^ kFT4_XOR_sequence[i];
        }
    }
    else
    {
        for (int i = 0; i < 10; ++i)
        {
            message->payload[i] = a91[i];
        }
    }

    return true;
}

bool ftx_decode_candidate(const ftx_waterfall_t* wf, const ftx_candidate_t* cand, int max_iterations, ftx_message_t* message, ftx_decode_status_t* status)
{
    ftx_decode_work_t work;
    ftx_decode_start(&work, wf, cand);
    while (!ftx_decode_run(&work, max_iterations, 1000))
    {
    }
    return ftx_decode_finish(&work, wf, message, status);
}

static float max2(float a, float b)
{
    return (a >= b) ? a : b;
}

static float max4(float a, float b, float c, float d)
{
    return max2(max2(a, b), max2(c, d));
}

static void heapify_down(ftx_candidate_t heap[], int heap_size)
{
    // heapify from the root down
    int current = 0; // root node
    while (true)
    {
        int left = 2 * current + 1;
        int right = left + 1;

        // Find the smallest value of (parent, left child, right child)
        int smallest = current;
        if ((left < heap_size) && (heap[left].score < heap[smallest].score))
        {
            smallest = left;
        }
        if ((right < heap_size) && (heap[right].score < heap[smallest].score))
        {
            smallest = right;
        }

        if (smallest == current)
        {
            break;
        }

        // Exchange the current node with the smallest child and move down to it
        ftx_candidate_t tmp = heap[smallest];
        heap[smallest] = heap[current];
        heap[current] = tmp;
        current = smallest;
    }
}

static void heapify_up(ftx_candidate_t heap[], int heap_size)
{
    // heapify from the last node up
    int current = heap_size - 1;
    while (current > 0)
    {
        int parent = (current - 1) / 2;
        if (!(heap[current].score < heap[parent].score))
        {
            break;
        }

        // Exchange the current node with its parent and move up
        ftx_candidate_t tmp = heap[parent];
        heap[parent] = heap[current];
        heap[current] = tmp;
        current = parent;
    }
}

// Compute unnormalized log likelihood log(p(1) / p(0)) of 2 message bits (1 FSK symbol)
static void ft4_extract_symbol(const ftx_waterfall_t* wf, int row, int bin, float* logl)
{
    // Cleaned up code for the simple case of n_syms==1
    float s2[4];

    for (int j = 0; j < 4; ++j)
    {
        s2[j] = (float)ftx_wf_get(wf, row, bin + kFT4_Gray_map[j]) * 0.5f - 120.0f;
    }

    logl[0] = max2(s2[2], s2[3]) - max2(s2[0], s2[1]);
    logl[1] = max2(s2[1], s2[3]) - max2(s2[0], s2[2]);
}

// Compute unnormalized log likelihood log(p(1) / p(0)) of 3 message bits (1 FSK symbol)
static void ft8_extract_symbol(const ftx_waterfall_t* wf, int row, int bin, float* logl)
{
    // Cleaned up code for the simple case of n_syms==1
#if 1
    float s2[8];

    for (int j = 0; j < 8; ++j)
    {
        s2[j] = (float)ftx_wf_get(wf, row, bin + kFT8_Gray_map[j]) * 0.5f - 120.0f;
    }

    logl[0] = max4(s2[4], s2[5], s2[6], s2[7]) - max4(s2[0], s2[1], s2[2], s2[3]);
    logl[1] = max4(s2[2], s2[3], s2[6], s2[7]) - max4(s2[0], s2[1], s2[4], s2[5]);
    logl[2] = max4(s2[1], s2[3], s2[5], s2[7]) - max4(s2[0], s2[2], s2[4], s2[6]);
#else
    float a[7] = {
        // (float)wf[7] - (float)wf[0], // 0: p(111) / p(000)
        (float)wf[5] - (float)wf[2], // 0: p(100) / p(011)
        (float)wf[3] - (float)wf[0], // 1: p(010) / p(000)
        (float)wf[6] - (float)wf[3], // 2: p(101) / p(010)
        (float)wf[6] - (float)wf[2], // 3: p(101) / p(011)
        (float)wf[7] - (float)wf[4], // 4: p(111) / p(110)
        (float)wf[4] - (float)wf[1], // 5: p(110) / p(001)
        (float)wf[5] - (float)wf[1]  // 6: p(100) / p(001)
    };
    float k = 1.0f;

    // logl[0] = k * (a[0] + a[2] + a[3] + a[5] + a[6]) / 5;
    // logl[1] = k * (a[0] / 4 + (a[1] - a[3]) * 5 / 24 + (a[5] - a[2]) / 6 + (a[4] - a[6]) / 24);
    // logl[2] = k * (a[0] / 4 + (a[1] - a[3]) / 24 + (a[2] - a[5]) / 6 + (a[4] - a[6]) * 5 / 24);
    logl[0] = k * (a[1] / 6 + a[2] / 3 + a[3] / 6 + a[4] / 6 + a[5] / 3 + a[6] / 6);
    logl[1] = k * (-a[0] / 4 + a[1] * 7 / 24 + (a[4] - a[3]) / 8 + a[5] / 3 + a[6] / 24);
    logl[2] = k * (-a[0] / 4 + (a[1] - a[6]) / 8 + a[2] / 3 + a[3] / 24 + a[4] * 7 / 24 - a[5] * 5 / 18);
#endif
    // for (int i = 0; i < 8; ++i)
    //     printf("%d ", WF_ELEM_MAG_INT(wf[i]));
    // for (int i = 0; i < 3; ++i)
    //     printf("%.1f ", logl[i]);
    // printf("\n");
}

// [EA2OY] ft8_decode_multi_symbols() removed (unused upstream, used a variable length array)

// Packs a string of bits each represented as a zero/non-zero byte in plain[],
// as a string of packed bits starting from the MSB of the first byte of packed[]
static void pack_bits(const uint8_t bit_array[], int num_bits, uint8_t packed[])
{
    int num_bytes = (num_bits + 7) / 8;
    for (int i = 0; i < num_bytes; ++i)
    {
        packed[i] = 0;
    }

    uint8_t mask = 0x80;
    int byte_idx = 0;
    for (int i = 0; i < num_bits; ++i)
    {
        if (bit_array[i])
        {
            packed[byte_idx] |= mask;
        }
        mask >>= 1;
        if (!mask)
        {
            mask = 0x80;
            ++byte_idx;
        }
    }
}