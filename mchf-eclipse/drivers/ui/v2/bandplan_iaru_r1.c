/* EA2OY fork - IARU Region 1 HF Band Plan (160m..10m).
 * Data verified against third_party/iaru/hf_r1_bandplan.pdf (effective 16 OCT 2020). GPLv3.
 * EA2OY addition: the CB (27 MHz citizen band) segment below is NOT part of the IARU plan;
 * it was added for the v2 CB feature (band selector, BAND±, channel display - see cb_band.c). */
#include "bandplan_iaru_r1.h"
#include <stddef.h>

#define ARRAY_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const BandPlanBand iaru_bands[] = {
    { "160m",  1810000u,  2000000u },
    { "80m",   3500000u,  3800000u },
    { "60m",   5351500u,  5366500u },
    { "40m",   7000000u,  7200000u },
    { "30m",  10100000u, 10150000u },
    { "20m",  14000000u, 14350000u },
    { "17m",  18068000u, 18168000u },
    { "15m",  21000000u, 21450000u },
    { "12m",  24890000u, 24990000u },
    { "CB",   26965000u, 27405000u },   /* EA2OY: 27 MHz citizen band (40 ch @ 10 kHz) */
    { "10m",  28000000u, 29700000u },
};

/* Segments ordered strictly ascending by min_hz, non-overlapping within each band. */
static const BandPlanSegment iaru_segments[] = {
    /* 160m: 1810 - 2000 kHz */
    {  1810000u,  1838000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    {  1838000u,  1840000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    {  1840000u,  1843000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    {  1843000u,  2000000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* 80m: 3500 - 3800 kHz */
    {  3500000u,  3570000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    {  3570000u,  3580000u, BP_MODE_DIGI,   BP_FLAG_NONE,   200u },
    {  3580000u,  3600000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    {  3600000u,  3620000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    {  3620000u,  3800000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* 60m: 5351.5 - 5366.5 kHz */
    {  5351500u,  5354000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    {  5354000u,  5366000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },
    {  5366000u,  5366500u, BP_MODE_DIGI,   BP_FLAG_NONE,    20u },

    /* 40m: 7000 - 7200 kHz */
    {  7000000u,  7040000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    {  7040000u,  7050000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    {  7050000u,  7060000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    {  7060000u,  7200000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* 30m: 10100 - 10150 kHz (no phone) */
    { 10100000u, 10130000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    { 10130000u, 10150000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },

    /* 20m: 14000 - 14350 kHz */
    { 14000000u, 14070000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    { 14070000u, 14099000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    { 14099000u, 14101000u, BP_MODE_BEACON, BP_FLAG_NO_TX,    0u },
    { 14101000u, 14112000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    { 14112000u, 14350000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* 17m: 18068 - 18168 kHz */
    { 18068000u, 18095000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    { 18095000u, 18109000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    { 18109000u, 18111000u, BP_MODE_BEACON, BP_FLAG_NO_TX,    0u },
    { 18111000u, 18120000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    { 18120000u, 18168000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* 15m: 21000 - 21450 kHz */
    { 21000000u, 21070000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    { 21070000u, 21110000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    { 21110000u, 21120000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    { 21120000u, 21149000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    { 21149000u, 21151000u, BP_MODE_BEACON, BP_FLAG_NO_TX,    0u },
    { 21151000u, 21450000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* 12m: 24890 - 24990 kHz */
    { 24890000u, 24915000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    { 24915000u, 24929000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    { 24929000u, 24931000u, BP_MODE_BEACON, BP_FLAG_NO_TX,    0u },
    { 24931000u, 24940000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    { 24940000u, 24990000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },

    /* CB (EA2OY, not IARU): 26.965 - 27.405 MHz, 40 channels @ 10 kHz (see cb_band.c).
     * No BP_FLAG_NO_TX: TX here is allowed by the band plan (operator responsibility). */
    { 26965000u, 27405000u, BP_MODE_CB,     BP_FLAG_NONE,    0u },

    /* 10m: 28000 - 29700 kHz */
    { 28000000u, 28070000u, BP_MODE_CW,     BP_FLAG_NONE,   200u },
    { 28070000u, 28190000u, BP_MODE_DIGI,   BP_FLAG_NONE,   500u },
    { 28190000u, 28225000u, BP_MODE_BEACON, BP_FLAG_NO_TX,    0u },
    { 28225000u, 28300000u, BP_MODE_BEACON, BP_FLAG_NO_TX, 2700u },
    { 28300000u, 28320000u, BP_MODE_DIGI,   BP_FLAG_NONE,  2700u },
    { 28320000u, 29200000u, BP_MODE_PHONE,  BP_FLAG_NONE,  2700u },
    { 29200000u, 29300000u, BP_MODE_DIGI,   BP_FLAG_NONE,  6000u },
    { 29300000u, 29510000u, BP_MODE_PHONE,  BP_FLAG_NONE,  6000u },
    { 29510000u, 29520000u, BP_MODE_GUARD,  BP_FLAG_NO_TX,    0u },
    { 29520000u, 29700000u, BP_MODE_PHONE,  BP_FLAG_NONE,  6000u },
};

const BandPlanBand* BandPlan_FindBand(uint32_t freq_hz)
{
    for (int i = 0; i < ARRAY_LEN(iaru_bands); i++) {
        if (freq_hz >= iaru_bands[i].min_hz && freq_hz <= iaru_bands[i].max_hz) {
            return &iaru_bands[i];
        }
    }
    return NULL;
}

const BandPlanSegment* BandPlan_Lookup(uint32_t freq_hz)
{
    const BandPlanBand* b = BandPlan_FindBand(freq_hz);
    if (!b) {
        return NULL;
    }
    for (int i = 0; i < ARRAY_LEN(iaru_segments); i++) {
        const BandPlanSegment* s = &iaru_segments[i];
        if (freq_hz >= s->min_hz &&
            (freq_hz < s->max_hz || (freq_hz == b->max_hz && freq_hz == s->max_hz))) {
            return s;
        }
    }
    return NULL;
}

BandPlanMode BandPlan_ModeAt(uint32_t freq_hz)
{
    const BandPlanSegment* s = BandPlan_Lookup(freq_hz);
    return s ? (BandPlanMode)s->mode : BP_MODE_OUT_OF_BAND;
}

const char* BandPlan_ModeName(BandPlanMode mode)
{
    switch (mode) {
    case BP_MODE_CW:     return "CW";
    case BP_MODE_DIGI:   return "DIGI";
    case BP_MODE_PHONE:  return "SSB";
    case BP_MODE_BEACON: return "BCN";
    case BP_MODE_GUARD:  return "GUARD";
    case BP_MODE_CB:     return "CB";
    default:             return "OOB";
    }
}

bool BandPlan_InBand(uint32_t freq_hz)
{
    return BandPlan_FindBand(freq_hz) != NULL;
}

bool BandPlan_IsTxAllowed(uint32_t freq_hz)
{
    const BandPlanSegment* s = BandPlan_Lookup(freq_hz);
    if (!s) {
        return false;
    }
    return (s->flags & BP_FLAG_NO_TX) == 0u;
}

int BandPlan_BandCount(void)
{
    return ARRAY_LEN(iaru_bands);
}

const BandPlanBand* BandPlan_GetBand(int index)
{
    if (index < 0 || index >= ARRAY_LEN(iaru_bands)) {
        return NULL;
    }
    return &iaru_bands[index];
}

int BandPlan_SegmentCount(void)
{
    return ARRAY_LEN(iaru_segments);
}

const BandPlanSegment* BandPlan_GetSegment(int index)
{
    if (index < 0 || index >= ARRAY_LEN(iaru_segments)) {
        return NULL;
    }
    return &iaru_segments[index];
}
