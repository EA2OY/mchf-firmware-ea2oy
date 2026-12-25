/* EA2OY fork - memories with a name, and the scanner. GPLv3. See memories.h. */
#include "memories.h"
#include "log_storage.h"
#include "qso_log.h"
#include <string.h>

typedef struct {
    uint8_t  magic;                             /* 'M' */
    uint8_t  flags;                             /* bit0 scan, bit1 digi_lsb */
    uint8_t  dmod, digi;
    uint32_t freq_hz;
    char     name[MEM_NAME_LEN];
    uint8_t  spare[10];
    uint16_t crc;
} ee_mem_t;
typedef char mem_rec_must_be_32[(sizeof(ee_mem_t) == 32) ? 1 : -1];
typedef char mem_area_must_end_before_time[(MEM_EE_ADDR + MEM_COUNT * 32u <= 0x1800u) ? 1 : -1];

static uint32_t addr(int slot) { return MEM_EE_ADDR + (uint32_t)slot * (uint32_t)sizeof(ee_mem_t); }
static bool ready(int slot)    { return slot >= 0 && slot < MEM_COUNT && LogStor_Size() >= 0x2000u && !Log_Busy(); }

bool Mem_Read(int slot, mem_t* m)
{
    ee_mem_t r;
    memset(m, 0, sizeof(*m));
    if (!ready(slot) || !LogStor_Read(addr(slot), &r, sizeof(r)) || r.magic != 'M' ||
        r.crc != Log_Crc16(0xFFFFu, &r, sizeof(r) - 2u)) { return false; }
    m->freq_hz = r.freq_hz;
    m->dmod = r.dmod;
    m->digi = r.digi;
    m->scan = (r.flags & 1u) != 0u;
    m->digi_lsb = (r.flags & 2u) != 0u;
    memcpy(m->name, r.name, MEM_NAME_LEN);
    return true;
}

bool Mem_Write(int slot, const mem_t* m)
{
    ee_mem_t r, chk;
    if (!ready(slot)) { return false; }
    memset(&r, 0, sizeof(r));
    r.magic = 'M';
    r.flags = (uint8_t)((m->scan ? 1u : 0u) | (m->digi_lsb ? 2u : 0u));
    r.dmod = m->dmod;
    r.digi = m->digi;
    r.freq_hz = m->freq_hz;
    for (int i = 0; i < MEM_NAME_LEN && m->name[i]; i++) { r.name[i] = m->name[i]; }
    r.crc = Log_Crc16(0xFFFFu, &r, sizeof(r) - 2u);
    return LogStor_Write(addr(slot), &r, sizeof(r)) && LogStor_Read(addr(slot), &chk, sizeof(chk)) && memcmp(&r, &chk, sizeof(r)) == 0;
}

bool Mem_Erase(int slot)
{
    ee_mem_t r;
    if (!ready(slot)) { return false; }
    memset(&r, 0xFF, sizeof(r));
    return LogStor_Write(addr(slot), &r, sizeof(r));
}

/* ---------------------------------------------------------------- scanner */

bool Scan_Start(scan_t* s, const uint32_t freqs[MEM_COUNT], uint32_t now_hz, int16_t thr_dbm, uint32_t now_ms)
{
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < MEM_COUNT; i++) {
        if (!freqs[i]) { continue; }
        int k = s->n++;
        while (k > 0 && freqs[s->slot[k - 1]] > freqs[i]) { s->slot[k] = s->slot[k - 1]; k--; }
        s->slot[k] = (uint8_t)i;
    }
    if (s->n < 2u) { return false; }
    uint32_t best = UINT32_MAX;
    for (int i = 0; i < s->n; i++) {
        const uint32_t f = freqs[s->slot[i]], d = f > now_hz ? f - now_hz : now_hz - f;
        if (d < best) { best = d; s->pos = (uint8_t)i; }
    }
    s->up = true;
    s->thr_dbm = thr_dbm;
    s->t0 = now_ms;
    return true;
}

void Scan_Next(scan_t* s, uint32_t now_ms)
{
    /* up and down by frequency, so the band filters switch as little as possible */
    if (s->up && s->pos + 1u >= s->n) { s->up = false; }
    else if (!s->up && s->pos == 0u)  { s->up = true; }
    s->pos = (uint8_t)(s->up ? s->pos + 1u : s->pos - 1u);
    s->held = false;
    s->t0 = now_ms;
}

bool Scan_Step(scan_t* s, int dbm, uint32_t now_ms)
{
    const uint32_t dt = now_ms - s->t0;
    if (dt < SCAN_SETTLE_MS) { return false; }
    if (dbm >= s->thr_dbm) { s->held = true; s->last_sig = now_ms; return false; }
    if (s->held ? (uint32_t)(now_ms - s->last_sig) < SCAN_HOLD_MS : dt < SCAN_SETTLE_MS + SCAN_LISTEN_MS) { return false; }
    Scan_Next(s, now_ms);
    return true;
}
