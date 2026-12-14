/* EA2OY fork - ISR-safe text ring for decoders. GPLv3. Original code.
 *
 * Design: free running 32 bit counters. Only the producer writes 'head', only the consumer writes 'rd'.
 * The producer never looks at 'rd': when the ring is full it simply overwrites the oldest slot.
 * The consumer detects (before and after copying a slot) that the producer lapped it, and then skips
 * forward to the oldest slot that is still intact. A slot at index head is being overwritten while
 * head has not yet been incremented, so the intact window is [head-SIZE+1, head-1].
 */
#include "digitext.h"

#define DT_MASK  (DIGITEXT_SIZE - 1u)
#define DS_MASK  (DIGITEXT_STATUS_SIZE - 1u)

#if (DIGITEXT_SIZE & (DIGITEXT_SIZE - 1)) || (DIGITEXT_STATUS_SIZE & (DIGITEXT_STATUS_SIZE - 1))
#error ring sizes must be powers of two
#endif

static volatile char     dt_buf[DIGITEXT_SIZE];
static volatile uint32_t dt_head;      /* written by producer only */
static volatile uint32_t dt_rd;        /* written by consumer only */
static volatile uint32_t dt_dropped;   /* written by consumer only */

static volatile uint32_t ds_buf[DIGITEXT_STATUS_SIZE];
static volatile uint32_t ds_head;
static volatile uint32_t ds_rd;

void DigiText_Put(char c)
{
    uint32_t h = dt_head;
    dt_buf[h & DT_MASK] = c;
    dt_head = h + 1u;
}

int DigiText_Get(char* buf, int max)
{
    int n = 0;
    uint32_t r = dt_rd;
    while (n < max)
    {
        uint32_t h = dt_head;
        if (h == r) { break; }
        if ((uint32_t)(h - r) >= DIGITEXT_SIZE)
        {
            /* producer lapped us: skip to oldest intact char */
            uint32_t nr = h - DIGITEXT_SIZE + 1u;
            dt_dropped += nr - r;
            r = nr;
        }
        char c = dt_buf[r & DT_MASK];
        uint32_t h2 = dt_head;
        if ((uint32_t)(h2 - r) >= DIGITEXT_SIZE)
        {
            continue; /* slot may have been overwritten while copying: resync and retry */
        }
        buf[n++] = c;
        r++;
    }
    dt_rd = r;
    return n;
}

void DigiText_Clear(void)
{
    dt_rd = dt_head;
}

uint32_t DigiText_Dropped(void)
{
    return dt_dropped;
}

void DigiText_PutStatus(uint8_t code, int16_t value)
{
    uint32_t h = ds_head;
    ds_buf[h & DS_MASK] = ((uint32_t)code << 16) | (uint32_t)(uint16_t)value;
    ds_head = h + 1u;
}

int DigiText_GetStatus(uint8_t* code, int16_t* value)
{
    uint32_t r = ds_rd;
    for (;;)
    {
        uint32_t h = ds_head;
        if (h == r) { ds_rd = r; return 0; }
        if ((uint32_t)(h - r) >= DIGITEXT_STATUS_SIZE)
        {
            r = h - DIGITEXT_STATUS_SIZE + 1u;
        }
        uint32_t v = ds_buf[r & DS_MASK];
        uint32_t h2 = ds_head;
        if ((uint32_t)(h2 - r) >= DIGITEXT_STATUS_SIZE) { continue; }
        ds_rd = r + 1u;
        *code = (uint8_t)(v >> 16);
        *value = (int16_t)(uint16_t)v;
        return 1;
    }
}
