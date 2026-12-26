//
// LDPC decoder for FT8.
//
// given a 174-bit codeword as an array of log-likelihood of zero,
// return a 174-bit corrected codeword, or zero-length array.
// last 87 bits are the (systematic) plain-text.
// this is an implementation of the sum-product algorithm
// from Sarah Johnson's Iterative Error Correction book.
// codeword[i] = log ( P(x=0) / P(x=1) )
//

#include "ldpc.h"
#include "constants.h"

#include <stdbool.h>

static int ldpc_check(uint8_t codeword[]);
static float fast_tanh(float x);
static float fast_atanh(float x);

// [EA2OY] ldpc_decode() (sum-product with 2 x 60 kB stack arrays) removed: unused upstream.

//
// does a 174-bit codeword pass the FT8's LDPC parity checks?
// returns the number of parity errors.
// 0 means total success.
//
static int ldpc_check(uint8_t codeword[])
{
    int errors = 0;

    for (int m = 0; m < FTX_LDPC_M; ++m)
    {
        uint8_t x = 0;
        for (int i = 0; i < kFTX_LDPC_Num_rows[m]; ++i)
        {
            x ^= codeword[kFTX_LDPC_Nm[m][i] - 1];
        }
        if (x != 0)
        {
            ++errors;
        }
    }
    return errors;
}

// [EA2OY] Belief propagation split into init / iterate so a decode can be sliced over several main loop calls.
// Same algorithm and results as bp_decode(), check by check instead of bit by bit: a third less work.
// (Using the new values at once within an iteration converges sooner but reads fewer weak stations: 744 against 756.)
void bp_init(bp_state_t* st, const float* codeword)
{
    st->codeword = codeword;
    st->iter = 0;
    st->min_errors = FTX_LDPC_M;
    st->done = 0;
    st->last_errors = FTX_LDPC_M;
    st->stuck = 0;
    st->give_up = 0;
    for (int n = 0; n < FTX_LDPC_N; ++n)
    {
        st->total[n] = codeword[n];
    }
    for (int m = 0; m < FTX_LDPC_M; ++m)
    {
        for (int k = 0; k < 7; ++k)
        {
            st->toc[m][k] = 0.0f;
        }
    }
}

// Run up to n_iters more iterations. Returns true when the decoder is finished
// (found a codeword, converged to all-zero or reached max_iters).
bool bp_iterate(bp_state_t* st, int max_iters, int n_iters)
{
    float* total = st->total;
    uint8_t* plain = st->plain;

    while (!st->done && n_iters-- > 0)
    {
        if (st->iter >= max_iters)
        {
            st->done = 1;
            break;
        }
        ++st->iter;

        // Do a hard decision guess (the received values in iter 0)
        int plain_sum = 0;
        for (int n = 0; n < FTX_LDPC_N; ++n)
        {
            plain[n] = (total[n] > 0) ? 1 : 0;
            plain_sum += plain[n];
        }

        if (plain_sum == 0)
        {
            // message converged to all-zeros, which is prohibited
            st->done = 1;
            break;
        }

        // Check to see if we have a codeword (check before we do any iter)
        int errors = ldpc_check(plain);

        if (errors < st->min_errors)
        {
            // we have a better guess - update the result
            st->min_errors = errors;

            if (errors == 0)
            {
                st->done = 1; // Found a perfect answer
                break;
            }
        }

        st->stuck = (errors < st->last_errors) ? 0 : st->stuck + 1;
        st->last_errors = errors;
        if (st->give_up && st->stuck >= 3 && st->iter > 6 && errors > 15)
        {
            st->done = 1;
            break;
        }

        for (int m = 0; m < FTX_LDPC_M; ++m)
        {
            const uint8_t* bits = kFTX_LDPC_Nm[m];
            const int nb = kFTX_LDPC_Num_rows[m];
            float* toc = st->toc[m];
            float t[7], after[8];
            for (int k = 0; k < nb; ++k)
            {
                t[k] = fast_tanh((toc[k] - total[bits[k] - 1]) / 2); // what the others say about this bit
            }
            after[nb] = 1.0f;
            for (int k = nb - 1; k > 0; --k)
            {
                after[k] = after[k + 1] * t[k];
            }
            float before = 1.0f;
            for (int k = 0; k < nb; ++k)
            {
                toc[k] = -2 * fast_atanh(before * after[k + 1]);
                before *= t[k];
            }
        }
        for (int n = 0; n < FTX_LDPC_N; ++n)
        {
            total[n] = st->codeword[n];
        }
        for (int m = 0; m < FTX_LDPC_M; ++m)
        {
            for (int k = 0; k < kFTX_LDPC_Num_rows[m]; ++k)
            {
                total[kFTX_LDPC_Nm[m][k] - 1] += st->toc[m][k];
            }
        }
    }
    if (st->iter >= max_iters)
    {
        st->done = 1;
    }
    return st->done != 0;
}

void bp_decode(float codeword[], int max_iters, uint8_t plain[], int* ok)
{
    bp_state_t st;
    bp_init(&st, codeword);
    while (!bp_iterate(&st, max_iters, 1000))
    {
    }
    for (int n = 0; n < FTX_LDPC_N; ++n)
    {
        plain[n] = st.plain[n];
    }
    *ok = st.min_errors;
}

// Ideas for approximating tanh/atanh:
// * https://varietyofsound.wordpress.com/2011/02/14/efficient-tanh-computation-using-lamberts-continued-fraction/
// * http://functions.wolfram.com/ElementaryFunctions/ArcTanh/10/0001/
// * https://mathr.co.uk/blog/2017-09-06_approximating_hyperbolic_tangent.html
// * https://math.stackexchange.com/a/446411

static float fast_tanh(float x)
{
    if (x < -4.97f)
    {
        return -1.0f;
    }
    if (x > 4.97f)
    {
        return 1.0f;
    }
    float x2 = x * x;
    // float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    // float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    // float a = x * (10395.0f + x2 * (1260.0f + x2 * 21.0f));
    // float b = 10395.0f + x2 * (4725.0f + x2 * (210.0f + x2));
    float a = x * (945.0f + x2 * (105.0f + x2));
    float b = 945.0f + x2 * (420.0f + x2 * 15.0f);
    return a / b;
}

static float fast_atanh(float x)
{
    float x2 = x * x;
    // float a = x * (-15015.0f + x2 * (19250.0f + x2 * (-5943.0f + x2 * 256.0f)));
    // float b = (-15015.0f + x2 * (24255.0f + x2 * (-11025.0f + x2 * 1225.0f)));
    // float a = x * (-1155.0f + x2 * (1190.0f + x2 * -231.0f));
    // float b = (-1155.0f + x2 * (1575.0f + x2 * (-525.0f + x2 * 25.0f)));
    float a = x * (945.0f + x2 * (-735.0f + x2 * 64.0f));
    float b = (945.0f + x2 * (-1050.0f + x2 * 225.0f));
    return a / b;
}
