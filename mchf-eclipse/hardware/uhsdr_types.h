/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**                                                                                 **
**                               mcHF QRP Transceiver                              **
**                             K Atanassov - M0NKA 2014                            **
**                                                                                 **
**---------------------------------------------------------------------------------**
**                                                                                 **
**  File name:                                                                     **
**  Description:                                                                   **
**  Last Modified:                                                                 **
**  Licence:		GNU GPLv3                                                      **
************************************************************************************/

#ifndef __MCHF_TYPES_H
#define __MCHF_TYPES_H

#include <stdint.h>
#include "arm_math.h"
// defines float32_t

#ifndef uchar
typedef	unsigned char	uchar;
#endif

#ifndef ushort
typedef	unsigned short	ushort;
#endif

#ifndef uint
typedef	unsigned int	uint;
#endif

#ifndef ulong
typedef	unsigned long	ulong;
#endif

/* FENIX: the UHSDR core uses a 4-byte bool, <stdbool.h> a 1-byte _Bool. A source file that includes
 * <stdbool.h> (directly or through a FENIX header) BEFORE a core header would see ts, df, ads, nr_params,
 * band_enabled... with other offsets than the rest of the firmware and silently read and write the wrong
 * fields. Every core header that declares such data checks it with UHSDR_ASSERT_BOOL_LAYOUT.
 * If it fires: include the core headers first. */
#ifndef bool
typedef	int				bool;
#endif
#if defined(__arm__) && !defined(__cplusplus)
#define UHSDR_ASSERT_BOOL_LAYOUT _Static_assert(sizeof(bool) == sizeof(int), "include the UHSDR core headers before any header that uses <stdbool.h>")
#else
#define UHSDR_ASSERT_BOOL_LAYOUT _Static_assert(1, "")
#endif

#ifndef true
#define true			1
#endif

#ifndef false
#define false			0
#endif

typedef struct {
    float32_t i;
    float32_t q;
} iq_float_t;

typedef enum {
    IQ_TRANS_OFF = 0,
    IQ_TRANS_ON,
    IQ_TRANS_NUM
} iq_trans_idx_t;



#endif
