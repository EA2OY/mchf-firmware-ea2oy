/* Host (MSVC) stand-in for CMSIS core_cm4.h: lets the unmodified CMSIS-DSP
 * C sources (arm_rfft_fast_f32 & friends) build on the PC.  EA2OY P5. */
#ifndef HOST_CORE_CM4_H
#define HOST_CORE_CM4_H
#include <stdint.h>
#include <string.h>
#include <math.h>
#define __CORTEX_M          0x04U
#define __FPU_USED          0
#ifndef __STATIC_INLINE
#define __STATIC_INLINE     static __inline
#endif
#define __INLINE            __inline
#define __ASM               __asm
#endif
