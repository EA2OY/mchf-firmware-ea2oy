/* EA2OY fork - CB (27 MHz citizen band) channel plan + country/region selector. GPLv3.
 * Tables are const ROM (~160 bytes); the only state is one uint8 region index. */
#include "cb_band.h"

#define ARRAY_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* 40 CB channel centres in kHz, ch1..ch40. Identical for FCC (US) and CEPT/EU:
 * 47 CFR 95.963; ECC/DEC(11)03 / Ofcom IR2027 table 3.2. Note the gaps
 * (no 26.995 / 27.045 / 27.095 / 27.145 / 27.195) and the ch23/24/25 swap. */
static const uint16_t k_cb_ch_khz[40] = {
    26965, 26975, 26985, 27005, 27015, 27025, 27035, 27055,
    27065, 27075, 27085, 27105, 27115, 27125, 27135, 27155,
    27165, 27175, 27185, 27205, 27215, 27225, 27255, 27235,
    27245, 27265, 27275, 27285, 27295, 27305, 27315, 27325,
    27335, 27345, 27355, 27365, 27375, 27385, 27395, 27405,
};

typedef struct {
    const char*    name;     /* short label shown in the CB pill */
    const char*    note;     /* regional power/mode note (toast on change) */
    const uint16_t* ch_khz;  /* channel table (const ROM; per region so plans can diverge) */
    int            nch;
} CbRegionInfo;

/* EU and US share the 40-channel table today; each region keeps its own pointer
 * so a future region (UK 27/81, Germany 41-80, ...) only adds a row here. */
static const CbRegionInfo k_cb_regions[CB_REGION_COUNT] = {
    { "EU", "EU/CEPT: 4W AM/FM, 12W PEP SSB",      k_cb_ch_khz, ARRAY_LEN(k_cb_ch_khz) },
    { "US", "US FCC: 4W, 12W SSB, ch9 emerg",      k_cb_ch_khz, ARRAY_LEN(k_cb_ch_khz) },
};

/* One byte of state; resets to EU on power cycle (a tuning aid, not radio config). */
static uint8_t s_region = CB_REGION_EU;

static const CbRegionInfo* region_info(void)
{
    return &k_cb_regions[Cb_RegionGet()];
}

bool Cb_InBand(uint32_t freq_hz)
{
    return freq_hz >= CB_MIN_HZ && freq_hz <= CB_MAX_HZ;
}

int Cb_ChannelAt(uint32_t freq_hz)
{
    if (!Cb_InBand(freq_hz)) {
        return -1;
    }
    const CbRegionInfo* ri = region_info();
    int best = 0;
    uint32_t bestd = 0xFFFFFFFFu;
    for (int i = 0; i < ri->nch; i++) {
        uint32_t f = (uint32_t)ri->ch_khz[i] * 1000u;
        uint32_t d = (f >= freq_hz) ? (f - freq_hz) : (freq_hz - f);
        if (d < bestd) {          /* strict <: a tie keeps the lower channel number */
            bestd = d;
            best = i;
        }
    }
    return best + 1;
}

uint32_t Cb_ChannelFreq(int channel)
{
    const CbRegionInfo* ri = region_info();
    if (channel < 1 || channel > ri->nch) {
        return 0u;
    }
    return (uint32_t)ri->ch_khz[channel - 1] * 1000u;
}

CbRegion Cb_RegionGet(void)
{
    return (CbRegion)(s_region % CB_REGION_COUNT);
}

void Cb_RegionSet(CbRegion r)
{
    s_region = (uint8_t)((int)r % CB_REGION_COUNT);
}

void Cb_RegionCycle(int delta)
{
    int n = (int)Cb_RegionGet() + ((delta >= 0) ? 1 : -1);
    if (n < 0) { n = CB_REGION_COUNT - 1; }
    s_region = (uint8_t)(n % CB_REGION_COUNT);
}

const char* Cb_RegionName(CbRegion r)
{
    return k_cb_regions[(int)r % CB_REGION_COUNT].name;
}

const char* Cb_RegionNote(CbRegion r)
{
    return k_cb_regions[(int)r % CB_REGION_COUNT].note;
}
