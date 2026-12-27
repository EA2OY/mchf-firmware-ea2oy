/* EA2OY fork - SWR from the forward and reflected power of the coupler. GPLv3.
 *
 * The plain formula goes wrong exactly where it matters: with everything reflected (open or shorted antenna, and a
 * coupler that is never exact) rev can read a bit more than fwd, the result is negative and every "swr > limit" fails. */
#ifndef VSWR_CALC_H
#define VSWR_CALC_H

#include <math.h>

#define VSWR_MAX 99.0f

/* fwd must be a power that can be trusted (> 0). Always 1.0 .. VSWR_MAX */
static inline float Vswr_FromPower(float fwd, float rev)
{
    if (!(rev > 0.0f)) { return 1.0f; }
    if (!(rev < fwd)) { return VSWR_MAX; }
    const float g = sqrtf(rev / fwd);
    if (!(g < (VSWR_MAX - 1.0f) / (VSWR_MAX + 1.0f))) { return VSWR_MAX; }
    return (1.0f + g) / (1.0f - g);
}

#endif
