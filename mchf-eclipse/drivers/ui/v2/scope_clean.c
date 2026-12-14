/* FENIX (EA2OY fork) - cosmetic scope cleaning. GPLv3.
 *
 * AUTO: the bins around DC (LO leakage + codec DC offset) are replaced by the mean of the
 *       neighbouring bins. Only at magnify 0, where DC is FFT bin 0 (in zoom modes the
 *       spike is moved away from the tuned frequency or out of view).
 * CAL:  a stored per-bin attenuation profile, measured without antenna, divides out fixed
 *       internal spurs (DC spike included). Applied only at the magnify level it was
 *       measured at; otherwise AUTO is used.
 *
 * Both act on the FFT magnitude feeding scope and waterfall only. Audio and the
 * receive passband are not affected; the S-meter (computed in the passband, 6 kHz
 * away from DC with frequency translation on) is practically unaffected.
 */
#include "scope_clean.h"
#include "log_storage.h"
#include "qso_log.h"
#include <string.h>
#include <math.h>

#define SC_MAX_BINS        512u
#define SC_DC_HALF         3        /* bins replaced on each side of DC in AUTO */
#define SC_EEPROM_ADDR     0x1900u  /* 0x1900..0x1B1F, below the QSO log at 0x2000 */
#define SC_CAL_SETTLE      48u      /* spectrum frames to wait before taking the snapshot */
#define SC_THRESH          1.5f     /* bin must exceed its local floor by 1.5x (3.5 dB) */
#define SC_ATT_STEP_DB     0.25f    /* profile resolution */

typedef struct {
    char     magic[4];              /* "DCP1" */
    uint16_t len;
    uint8_t  magnify;
    uint8_t  spurs_hi;
    uint8_t  spurs_lo;
    uint8_t  rsv[3];
    uint16_t crc16;                 /* over header (crc16 = 0) + att[0..len) */
} ScHeader;

static uint8_t  s_att[SC_MAX_BINS];  /* attenuation in 0.25 dB steps, 0 = untouched */
static ScHeader s_hdr;
static uint8_t  s_have_profile;
static uint8_t  s_cal_state = SCOPE_CAL_IDLE;
static uint16_t s_cal_frames;

static uint16_t sc_crc(const ScHeader* h, const uint8_t* att, uint16_t len)
{
    ScHeader t = *h;
    t.crc16 = 0u;
    uint16_t c = Log_Crc16(0xFFFFu, &t, (uint32_t)sizeof(t));
    return Log_Crc16(c, att, len);
}

void ScopeClean_Init(void)
{
    s_have_profile = 0u;
    if (LogStor_Size() < 0x2000u) {
        return;
    }
    ScHeader h;
    if (!LogStor_Read(SC_EEPROM_ADDR, &h, (uint16_t)sizeof(h))) {
        return;
    }
    if (memcmp(h.magic, "DCP1", 4) != 0 || h.len == 0u || h.len > SC_MAX_BINS) {
        return;
    }
    if (!LogStor_Read(SC_EEPROM_ADDR + sizeof(h), s_att, h.len)) {
        return;
    }
    if (sc_crc(&h, s_att, h.len) != h.crc16) {
        memset(s_att, 0, sizeof s_att);
        return;
    }
    s_hdr = h;
    s_have_profile = 1u;
}

static void apply_auto(float* mag, uint16_t len)
{
    /* neighbours just outside the replaced window, on both sides of DC (circular) */
    float ref = 0.0f;
    for (int k = SC_DC_HALF + 1; k <= SC_DC_HALF + 3; k++) {
        ref += mag[k] + mag[len - (uint16_t)k];
    }
    ref *= (1.0f / 6.0f);
    for (int k = 0; k <= SC_DC_HALF; k++) {
        if (mag[k] > ref) { mag[k] = ref; }
        if (k > 0 && mag[len - (uint16_t)k] > ref) { mag[len - (uint16_t)k] = ref; }
    }
}

void ScopeClean_ApplyMag(float* mag, uint16_t len, uint8_t magnify, uint8_t mode)
{
    if (mag == 0 || len < 16u || len > SC_MAX_BINS) {
        return;
    }
    if (s_cal_state == SCOPE_CAL_RUNNING || mode == SCOPE_CLEAN_OFF) {
        return;   /* calibration measures the raw spectrum */
    }
    if (mode == SCOPE_CLEAN_CAL && s_have_profile && s_hdr.len == len && s_hdr.magnify == magnify) {
        for (uint16_t i = 0u; i < len; i++) {
            if (s_att[i]) {
                /* 10^(-dB/20) with dB = att*0.25 */
                mag[i] *= powf(10.0f, -(float)s_att[i] * (SC_ATT_STEP_DB / 20.0f));
            }
        }
        return;
    }
    if ((magnify & 0x7Fu) == 0u) {   /* key: zoom level, bit 7 = 96 kHz mode */
        apply_auto(mag, len);
    }
}

static float local_floor(const float* avg, uint16_t len, uint16_t i)
{
    /* mean of two side windows (6..12 bins away), take the lower one: robust next to
     * strong spurs and on sloped noise floors */
    float l = 0.0f, r = 0.0f;
    for (int k = 6; k <= 12; k++) {
        l += avg[(uint16_t)((i + len - (uint16_t)k) % len)];
        r += avg[(uint16_t)((i + (uint16_t)k) % len)];
    }
    return (l < r ? l : r) * (1.0f / 7.0f);
}

void ScopeClean_AfterAverage(const float* avg, uint16_t len, uint8_t magnify, uint8_t is_tx)
{
    if (s_cal_state != SCOPE_CAL_RUNNING) {
        return;
    }
    if (is_tx || avg == 0 || len < 16u || len > SC_MAX_BINS) {
        s_cal_state = SCOPE_CAL_FAILED;
        return;
    }
    if (++s_cal_frames < SC_CAL_SETTLE) {
        return;
    }

    uint16_t spurs = 0u;
    for (uint16_t i = 0u; i < len; i++) {
        float fl = local_floor(avg, len, i);
        uint8_t a = 0u;
        if (fl > 0.0f && avg[i] > fl * SC_THRESH) {
            float db = 20.0f * log10f(avg[i] / fl);
            float q = db / SC_ATT_STEP_DB + 0.5f;
            a = (q > 255.0f) ? 255u : (uint8_t)q;
            spurs++;
        }
        s_att[i] = a;
    }

    ScHeader h;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, "DCP1", 4);
    h.len      = len;
    h.magnify  = magnify;
    h.spurs_hi = (uint8_t)(spurs >> 8);
    h.spurs_lo = (uint8_t)(spurs & 0xFFu);
    h.crc16    = sc_crc(&h, s_att, len);
    s_hdr = h;
    s_have_profile = 1u;

    uint8_t ok = 1u;
    if (LogStor_Size() >= 0x2000u) {
        ok = LogStor_Write(SC_EEPROM_ADDR, &h, (uint16_t)sizeof h) &&
             LogStor_Write(SC_EEPROM_ADDR + sizeof h, s_att, len);
    }
    s_cal_state = ok ? SCOPE_CAL_DONE : SCOPE_CAL_FAILED;
}

void ScopeClean_StartCalibration(void)
{
    s_cal_frames = 0u;
    s_cal_state  = SCOPE_CAL_RUNNING;
}

uint8_t  ScopeClean_CalState(void)  { return s_cal_state; }
uint8_t  ScopeClean_HasProfile(void) { return s_have_profile; }

uint16_t ScopeClean_CalSpurs(void)
{
    return s_have_profile ? (uint16_t)(((uint16_t)s_hdr.spurs_hi << 8) | s_hdr.spurs_lo) : 0u;
}

const char* ScopeClean_ModeName(uint8_t mode)
{
    static const char* const names[SCOPE_CLEAN_NUM] = { "Off", "Auto", "Calibrado" };
    return (mode < SCOPE_CLEAN_NUM) ? names[mode] : names[0];
}
