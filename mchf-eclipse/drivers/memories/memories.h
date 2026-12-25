/* EA2OY fork - 40 memories with a name, in the I2C EEPROM. GPLv3. */
#ifndef MEMORIES_H
#define MEMORIES_H
#include <stdbool.h>
#include <stdint.h>

#define MEM_COUNT    40
#define MEM_NAME_LEN 12
#define MEM_EE_ADDR  0x1280u                    /* 40 x 32 bytes: 0x1280..0x177F */

typedef struct {
    uint32_t freq_hz;
    uint8_t  dmod, digi;                        /* DEMOD_xxx and DigitalMode_xxx of the core */
    bool     digi_lsb;
    bool     scan;                              /* visited by the scanner */
    char     name[MEM_NAME_LEN + 1];
} mem_t;

/* All of them false if the slot is empty or damaged, there is no EEPROM, or the radio is transmitting. */
bool Mem_Read(int slot, mem_t* m);
bool Mem_Write(int slot, const mem_t* m);
bool Mem_Erase(int slot);

/* ---- scanner: pure logic. The caller tunes and measures */
#define SCAN_SETTLE_MS  350u                    /* after tuning, before the S-meter counts */
#define SCAN_LISTEN_MS  450u
#define SCAN_HOLD_MS    3000u                   /* silence before going on after a signal */
typedef struct {
    uint8_t  n, pos;
    uint8_t  slot[MEM_COUNT];                   /* by frequency */
    bool     up;
    bool     held;                              /* stopped on a signal */
    int16_t  thr_dbm;
    uint32_t t0, last_sig;
} scan_t;
/* freqs[i] = 0: not scanned. Starts at the one nearest to now_hz. False with fewer than two */
bool Scan_Start(scan_t* s, const uint32_t freqs[MEM_COUNT], uint32_t now_hz, int16_t thr_dbm, uint32_t now_ms);
/* Returns true when the radio must move to slot[pos] */
bool Scan_Step(scan_t* s, int dbm, uint32_t now_ms);
void Scan_Next(scan_t* s, uint32_t now_ms);     /* leave this one; the caller tunes slot[pos] */
#endif
