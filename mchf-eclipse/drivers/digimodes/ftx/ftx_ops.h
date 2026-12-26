/* EA2OY fork - help for the FT8 operator: new countries, watched stations and a free place to transmit.
 * The free place is taken from hueco.c of LINCE 7300 (EA2OY). No hardware here, testable on the PC. GPLv3. */
#ifndef FTX_OPS_H
#define FTX_OPS_H

#include <stdbool.h>
#include <stdint.h>

/* ---- countries: worked ever and worked on each band (from the QSO log, all the modes) ---- */
typedef enum { FTX_CTY_KNOWN = 0, FTX_CTY_NEW_BAND, FTX_CTY_NEW } ftx_cty_new_t;

void          FtxCty_Clear(void);
void          FtxCty_Worked(const char* call, uint8_t band);   /* band: qso_band_t */
void          FtxCty_SetReady(bool ready);                     /* the whole log has been read */
bool          FtxCty_Ready(void);
ftx_cty_new_t FtxCty_Status(const char* call, uint8_t band);   /* KNOWN too if not ready, unknown call or empty log */

/* ---- watched stations ---- */
#define FTX_WATCH_MAX 16
#define FTX_WATCH_LEN 11
/* A complete callsign, or its beginning ("EA8", "3Y"): text that does not go on after its last figure */
bool        FtxWatch_Is(const char* call);
bool        FtxWatch_Toggle(const char* text);                 /* adds or takes away; false: not valid or list full */
bool        FtxWatch_Has(const char* text);                    /* this very text is in the list */
int         FtxWatch_Count(void);
const char* FtxWatch_Get(int i);
void        FtxWatch_Clear(void);
bool        FtxWatch_TakeDirty(void);                          /* true once after a change: to be saved */

/* ---- free place ---- */
#define FTX_SPOT_CELLS 54                                      /* of 50 Hz, from 0 */
#define FTX_SPOT_MIN   400
#define FTX_SPOT_MAX   2400
void     FtxSpot_Clear(void);
/* a slot just heard: mean level of every cell in half dB (0: not known) */
void     FtxSpot_Heard(uint8_t parity, const uint8_t level[FTX_SPOT_CELLS]);
void     FtxSpot_Signal(uint8_t parity, int hz, int width);    /* and on top of it, a decoded station */
bool     FtxSpot_Known(uint8_t parity);
/* lowest tone for a signal of that width: the quietest place, the nearest to near_hz among equals. near_hz if that
 * parity has not been heard */
uint16_t FtxSpot_Find(uint8_t parity, int width, uint16_t near_hz, uint16_t from_hz);

#endif
