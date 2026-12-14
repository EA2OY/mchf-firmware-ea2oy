/* EA2OY fork - FT8/FT4 DT based clock corrector. GPLv3.
 *
 * Per slot the decoder hands in the DT of every decode (10 ms units, WSJT-X sign: DT > 0 means
 * our clock is early). Stations in a busy band are mostly right to within ~100 ms, so the median
 * of >= 3 DTs is a robust estimate of our own clock error. Outliers (wrong stations, false
 * decodes) are rejected by the median and by a MAD test on the slot. */
#include "timesync.h"
#include <stdlib.h>

#define DT_MAX_N        32
#define DT_START_MS     80      /* ignore |median| below this (hysteresis: start)        */
#define DT_STOP_MS      40      /* once correcting, continue until |median| below this    */
#define DT_STEP_MAX_MS  500     /* limit per slot                                          */
#define DT_GAIN_NUM     7       /* low pass: apply 70 % of the measured error per slot    */
#define DT_GAIN_DEN     10
#define DT_AGREE_MS     200     /* two start slots must agree within this */
#define DT_MAD_MAX_MS   400     /* slot rejected if decodes disagree too much             */
#define DT_UNC_FLOOR_MS 40
#define DT_UNC_FIRST_MS 200

static uint8_t  g_active;       /* inside a correction sequence */
static uint8_t  g_pend_valid;   /* one slot of evidence waiting for confirmation */
static int32_t  g_pend;
static uint16_t g_unc;          /* uncertainty we report while the source is FT8 */

void Timesync_DtReset(void) { g_active = 0; g_pend_valid = 0; g_unc = DT_UNC_FIRST_MS; }

static void isort(int32_t *a, int n)
{
    for (int i = 1; i < n; i++) {
        const int32_t v = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
        a[j + 1] = v;
    }
}

/* median of a sorted array, result in the same unit x 1 (rounded toward zero for even n) */
static int32_t med_sorted(const int32_t *a, int n)
{
    return (n & 1) ? a[n / 2] : (a[n / 2 - 1] + a[n / 2]) / 2;
}

int32_t Timesync_FeedFtxDt(const int16_t *dt_10ms, int n, uint8_t proto)
{
    (void)proto;                                    /* same statistics for FT8 and FT4 */
    if (dt_10ms == 0 || n < 3) { return 0; }
    if (n > DT_MAX_N) { n = DT_MAX_N; }

    int32_t a[DT_MAX_N], d[DT_MAX_N];
    for (int i = 0; i < n; i++) { a[i] = ((int32_t)dt_10ms[i] - FTX_DT_REF_10MS) * 10; }
    isort(a, n);
    const int32_t m = med_sorted(a, n);
    for (int i = 0; i < n; i++) { d[i] = abs(a[i] - m); }
    isort(d, n);
    if (med_sorted(d, n) > DT_MAD_MAX_MS) { return 0; }

    const int32_t am = abs(m);
    const tsrc_t cur = Timesync_Source();
    /* the date/hour of an unconfirmed estimate must not be promoted by a sub-slot refinement */
    const tsrc_t keep_src = (cur == TSRC_NONE || cur == TSRC_EEPROM_EST) ? cur : TSRC_FT8;

    if ((!g_active && am < DT_START_MS) || (g_active && am < DT_STOP_MS)) {
        g_active = 0; g_pend_valid = 0;
        if (cur == TSRC_FT8) {                      /* consistent slot: confidence grows */
            g_unc = (uint16_t)((g_unc * 3u) / 4u);
            if (g_unc < DT_UNC_FLOOR_MS) { g_unc = DT_UNC_FLOOR_MS; }
            Timesync_NudgeUnc(0, TSRC_FT8, g_unc);
        } else if (keep_src == TSRC_FT8 && (cur == TSRC_MANUAL || cur == TSRC_CAT)) {
            g_unc = DT_UNC_FIRST_MS;                /* confirms the manual/CAT time */
            Timesync_NudgeUnc(0, TSRC_FT8, g_unc);
        }
        return 0;
    }

    if (!g_active) {
        /* a sequence starts only when two consecutive slots agree (a single slot of 3 decodes may be
         * dominated by false decodes) */
        const int32_t p = g_pend;
        if (!g_pend_valid || abs(m - p) > DT_AGREE_MS) {
            g_pend = m; g_pend_valid = 1;
            return 0;
        }
    }
    g_active = 1; g_pend_valid = 0;
    int32_t step = (m * (n < 5 ? DT_GAIN_NUM - 2 : DT_GAIN_NUM)) / DT_GAIN_DEN;
    if (step == 0) { step = (m > 0) ? 1 : -1; }
    if (step >  DT_STEP_MAX_MS) { step =  DT_STEP_MAX_MS; }
    if (step < -DT_STEP_MAX_MS) { step = -DT_STEP_MAX_MS; }

    int32_t u = am - abs(step);
    if (u < DT_UNC_FIRST_MS) { u = DT_UNC_FIRST_MS; }
    g_unc = (uint16_t)(u > 5000 ? 5000 : u);
    const uint16_t unc = (keep_src == TSRC_FT8) ? g_unc : Timesync_UncertaintyMs();
    Timesync_NudgeUnc(-step, keep_src, unc);
    return -step;
}
