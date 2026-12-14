/* FENIX (EA2OY fork) - cosmetic scope cleaning: centre (DC / LO leakage) spike suppression
 * and calibrated removal of fixed internal spurs. Display only: audio is never touched.
 * GPLv3. */
#ifndef SCOPE_CLEAN_H
#define SCOPE_CLEAN_H
#include <stdint.h>

enum { SCOPE_CLEAN_OFF = 0, SCOPE_CLEAN_AUTO = 1, SCOPE_CLEAN_CAL = 2, SCOPE_CLEAN_NUM };

enum { SCOPE_CAL_IDLE = 0, SCOPE_CAL_RUNNING, SCOPE_CAL_DONE, SCOPE_CAL_FAILED };

/* Load the stored calibration profile from EEPROM (call once after config storage init). */
void        ScopeClean_Init(void);

/* Called by the spectrum task right after the FFT magnitude (natural FFT order, DC = bin 0). */
void        ScopeClean_ApplyMag(float* mag, uint16_t len, uint8_t magnify, uint8_t mode);

/* Called by the spectrum task right after the magnitude averaging (same order as above). */
void        ScopeClean_AfterAverage(const float* avg, uint16_t len, uint8_t magnify, uint8_t is_tx);

/* Start a background calibration (do it without antenna or with a dummy load, in RX). */
void        ScopeClean_StartCalibration(void);
uint8_t     ScopeClean_CalState(void);
uint16_t    ScopeClean_CalSpurs(void);       /* number of corrected bins in the stored profile */
uint8_t     ScopeClean_HasProfile(void);
const char* ScopeClean_ModeName(uint8_t mode);

#endif
