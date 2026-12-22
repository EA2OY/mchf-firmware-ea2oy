/* EA2OY fork - IARU Region 1 HF Band Plan (160m..10m, effective 16 Oct 2020). GPLv3. */
#ifndef BANDPLAN_IARU_R1_H
#define BANDPLAN_IARU_R1_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BP_MODE_OUT_OF_BAND = 0,
    BP_MODE_CW,
    BP_MODE_DIGI,
    BP_MODE_PHONE,
    BP_MODE_BEACON,
    BP_MODE_GUARD,
    BP_MODE_CB        /* EA2OY: 27 MHz citizen band (appended; not IARU) */
} BandPlanMode;

enum {
    BP_FLAG_NONE  = 0u,
    BP_FLAG_NO_TX = 1u << 0   /* exclusive beacon or guard channel */
};

typedef struct BandPlanBand {
    const char* name;         /* e.g. "20m" */
    uint32_t    min_hz;
    uint32_t    max_hz;
} BandPlanBand;

typedef struct BandPlanSegment {
    uint32_t min_hz;
    uint32_t max_hz;
    uint8_t  mode;            /* BandPlanMode */
    uint8_t  flags;           /* BP_FLAG_* */
    uint16_t max_bw_hz;       /* 0 = unspecified/unrestricted */
} BandPlanSegment;

const BandPlanBand*    BandPlan_FindBand(uint32_t freq_hz);
const BandPlanSegment* BandPlan_Lookup(uint32_t freq_hz);
BandPlanMode           BandPlan_ModeAt(uint32_t freq_hz);
const char*            BandPlan_ModeName(BandPlanMode mode);
bool                   BandPlan_InBand(uint32_t freq_hz);
bool                   BandPlan_IsTxAllowed(uint32_t freq_hz);

int                    BandPlan_BandCount(void);
const BandPlanBand*    BandPlan_GetBand(int index);
int                    BandPlan_SegmentCount(void);
const BandPlanSegment* BandPlan_GetSegment(int index);

#endif
