/* EA2OY fork - simulated radio of the interface tests. GPLv3. */
#ifndef STUB_RADIO_H
#define STUB_RADIO_H
#include <stdint.h>
typedef struct {
    uint32_t now_ms, calls, saves, tx_count, step, vfo_b, sv_freq; char last[40];
    uint8_t split, vfo_sel, tx, nr, nb, agc, att, power, filter, tx_dis, cwdec, lock, t1, ntheme, saved, sv_dmod, sv_digi, wpm, enc_sel[3];
    uint16_t sidetone, vbat; int16_t s_dbm; int enc_val[3]; uint32_t zoom; float drive, load_swr;
} SimRadio;
extern SimRadio sim;
void Sim_RadioReset(void);
void Sim_Tick(uint32_t ms);
#endif
