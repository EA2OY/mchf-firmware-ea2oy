#ifndef _INCLUDE_LDPC_H_
#define _INCLUDE_LDPC_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include "constants.h"

// [EA2OY] resumable belief propagation decoder state (~4.4 kB, keep in work memory)
typedef struct
{
    const float* codeword;        // 174 log-likelihoods (must stay valid while decoding)
    float tov[FTX_LDPC_N][3];
    float toc[FTX_LDPC_M][7];
    uint8_t plain[FTX_LDPC_N];    // hard decision of the last iteration (valid codeword if min_errors == 0)
    int iter;
    int min_errors;
    int done;
} bp_state_t;

void bp_init(bp_state_t* st, const float* codeword);
bool bp_iterate(bp_state_t* st, int max_iters, int n_iters);

// codeword is 174 log-likelihoods, plain is a return value (174 values 0 or 1).
// ok == 0 on success (number of failed parity checks).
void bp_decode(float codeword[], int max_iters, uint8_t plain[], int* ok);

#ifdef __cplusplus
}
#endif

#endif // _INCLUDE_LDPC_H_
