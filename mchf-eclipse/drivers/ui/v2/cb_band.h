/* EA2OY fork - CB (27 MHz citizen band) channel plan + country/region selector. GPLv3.
 *
 * Channel table: 40 channels, 26.965-27.405 MHz. Verified identical for the US FCC plan
 * (47 CFR 95.963) and the CEPT/EU plan (ECC/DEC(11)03, Ofcom IR2027 table 3.2):
 * ch1 = 26.965 ... ch40 = 27.405, with the official gaps (26.995 / 27.045 / 27.095 /
 * 27.145 / 27.195 MHz are NOT channels) and the ch23/24/25 order swap
 * (ch23 = 27.255, ch24 = 27.235, ch25 = 27.245). Do NOT compute channels as a fixed
 * 10 kHz step from ch1 - the real table has gaps and the swap above.
 *
 * Regional difference today is power/mode notes only (both 4 W AM/FM, 12 W PEP SSB);
 * the region struct carries its own table pointer so a region can diverge later
 * (e.g. UK 27/81 FM-only plan 27.60125-27.99125, Germany ch41-80 extension). */
#ifndef CB_BAND_H
#define CB_BAND_H

#include <stdint.h>
#include <stdbool.h>

#define CB_MIN_HZ            26965000u
#define CB_MAX_HZ            27405000u
#define CB_DEFAULT_FREQ_HZ   27185000u   /* channel 19: the common calling channel */

/* true when freq_hz is inside the CB band window (inclusive) */
bool Cb_InBand(uint32_t freq_hz);
/* nearest CB channel (1..40) of freq_hz; -1 when outside the CB band. Ties -> lower channel. */
int  Cb_ChannelAt(uint32_t freq_hz);
/* centre frequency (Hz) of CB channel 1..40; 0 when the channel is invalid */
uint32_t Cb_ChannelFreq(int channel);

/* Country/region plan selector (EU and US today; structured for more regions). */
typedef enum {
    CB_REGION_EU = 0,
    CB_REGION_US,
    CB_REGION_COUNT
} CbRegion;

CbRegion    Cb_RegionGet(void);
void        Cb_RegionSet(CbRegion r);
void        Cb_RegionCycle(int delta);       /* +1 / -1 with wrap */
const char* Cb_RegionName(CbRegion r);       /* short label for the CB pill ("EU" / "US") */
const char* Cb_RegionNote(CbRegion r);       /* regional power/mode note (toast, <= 35 chars) */

#endif
