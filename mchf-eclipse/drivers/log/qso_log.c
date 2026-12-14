/* EA2OY fork - QSO log ring buffer in the I2C EEPROM. GPLv3.
 *
 * Index scheme (no sequence number fits the 32-byte record):
 *  - every record CRC (CCITT) is seeded with a 32-bit "epoch" kept in two superblocks, so
 *    Log_Clear is just two page writes: all older records stop validating;
 *  - bit 7 of flags is the lap parity: it flips every time the ring wraps;
 *  - slots [0,head) carry the current parity, slots [head,N) hold the previous lap (opposite
 *    parity) or are erased/torn, hence "valid && parity==parity(slot0)" is monotone and the head
 *    is found by binary search: ~12 reads instead of reading 120 KB.
 * A write is one 32 B transfer inside one EEPROM page; a torn write fails the CRC and the same
 * slot is simply rewritten on the next append. */
#include "qso_log.h"
#include "log_storage.h"
#include <string.h>

#define HDR_A        (LOG_AREA_START)
#define HDR_B        (LOG_AREA_START + 0x80u)
#define RING_BASE    (LOG_AREA_START + 0x100u)
#define SLOT_SIZE    32u
#define MIN_SLOTS    64u
static const uint8_t HDR_MAGIC[4] = { 'Q', 'L', 'H', '1' };

bool (*qsolog_is_tx)(void) = 0;

static struct {
    bool     ready;
    uint16_t nslots;
    uint16_t head;       /* next slot to write */
    uint8_t  lap;        /* parity written into the next record (0/1) */
    bool     wrapped;    /* ring has been filled at least once */
    bool     skip;       /* wrapped and the slot at head is destroyed: oldest record is head+1 */
    uint32_t epoch;
    LogErr   err;
} L;

bool Log_Busy(void) { return qsolog_is_tx != 0 && qsolog_is_tx(); }

uint16_t Log_Crc16(uint16_t crc, const void* data, uint32_t len)
{
    const uint8_t* p = (const uint8_t*)data;
    while (len--)
    {
        crc ^= (uint16_t)((uint16_t)*p++ << 8);
        for (int i = 0; i < 8; i++) { crc = (uint16_t)((crc & 0x8000u) ? (crc << 1) ^ 0x1021u : (crc << 1)); }
    }
    return crc;
}

static void put32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t get32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rec_crc(const uint8_t b[32], uint32_t epoch)
{
    uint8_t e[4];
    put32(e, epoch);
    uint16_t c = Log_Crc16(0xFFFFu, e, 4);
    return Log_Crc16(c, b, 30);
}

static bool rec_valid(const uint8_t b[32], uint32_t epoch)
{
    bool allff = true;
    for (int i = 0; i < 32; i++) { if (b[i] != 0xFF) { allff = false; break; } }
    if (allff) { return false; }
    uint16_t stored = (uint16_t)(b[30] | ((uint16_t)b[31] << 8));
    return stored == rec_crc(b, epoch);
}

static bool hdr_read(uint32_t addr, uint32_t* epoch)
{
    uint8_t b[32];
    if (!LogStor_Read(addr, b, sizeof b)) { return false; }
    if (memcmp(b, HDR_MAGIC, 4) != 0) { return false; }
    uint16_t c = Log_Crc16(0xFFFFu, b, 30);
    if (c != (uint16_t)(b[30] | ((uint16_t)b[31] << 8))) { return false; }
    *epoch = get32(&b[4]);
    return true;
}

static bool hdr_write(uint32_t addr, uint32_t epoch)
{
    uint8_t b[32];
    memset(b, 0, sizeof b);
    memcpy(b, HDR_MAGIC, 4);
    put32(&b[4], epoch);
    uint16_t c = Log_Crc16(0xFFFFu, b, 30);
    b[30] = (uint8_t)c; b[31] = (uint8_t)(c >> 8);
    return LogStor_Write(addr, b, sizeof b);
}

/* flags byte of the record: 4+4+12+4+1+1+1+1+1 = 29 */
#define LAP_OFS 29u

/* read slot; returns 1 valid, 0 invalid/erased, -1 I/O error */
static int slot_read(uint16_t slot, uint8_t b[32])
{
    if (!LogStor_Read(RING_BASE + (uint32_t)slot * SLOT_SIZE, b, SLOT_SIZE)) { return -1; }
    return rec_valid(b, L.epoch) ? 1 : 0;
}

static int slot_probe(uint16_t slot, uint8_t* lap)
{
    uint8_t b[32];
    int r = slot_read(slot, b);
    if (r == 1 && lap) { *lap = (uint8_t)(b[LAP_OFS] >> 7); }
    return r;
}

bool Log_Init(void)
{
    uint32_t ea = 0, eb = 0;
    memset(&L, 0, sizeof L);
    if (!LogStor_Init()) { L.err = LOGERR_NO_STORAGE; return false; }
    uint32_t end = LogStor_Size();
    if (end > LOG_AREA_LIMIT) { end = LOG_AREA_LIMIT; }
    if (end < RING_BASE + MIN_SLOTS * SLOT_SIZE) { L.err = LOGERR_NO_STORAGE; return false; }
    L.nslots = (uint16_t)((end - RING_BASE) / SLOT_SIZE);

    bool va = hdr_read(HDR_A, &ea);
    bool vb = hdr_read(HDR_B, &eb);
    L.epoch = va ? (vb && eb > ea ? eb : ea) : (vb ? eb : 0u);

    const uint16_t n = L.nslots;
    uint8_t lap0 = 0;
    int r0 = slot_probe(0, &lap0);
    if (r0 < 0) { L.err = LOGERR_IO; return false; }
    if (r0 == 1)
    {
        uint16_t lo = 0, hi = n;      /* pred(lo) true, pred(hi) false (sentinel) */
        while (hi - lo > 1)
        {
            uint16_t mid = (uint16_t)(lo + (hi - lo) / 2);
            uint8_t lp = 0;
            int r = slot_probe(mid, &lp);
            if (r < 0) { L.err = LOGERR_IO; return false; }
            if (r == 1 && lp == lap0) { lo = mid; } else { hi = mid; }
        }
        if (hi == n)
        {
            L.head = 0; L.lap = (uint8_t)(lap0 ^ 1u); L.wrapped = true;
        }
        else
        {
            L.head = hi; L.lap = lap0;
            int rh = slot_probe(hi, 0);
            if (rh < 0) { L.err = LOGERR_IO; return false; }
            if (rh == 1) { L.wrapped = true; }
            else if ((uint16_t)(hi + 1u) < n)
            {
                int rn = slot_probe((uint16_t)(hi + 1u), 0);
                if (rn < 0) { L.err = LOGERR_IO; return false; }
                if (rn == 1) { L.wrapped = true; L.skip = true; }
            }
        }
    }
    else
    {
        /* slot 0 erased or torn: either empty log or a torn first write of a new lap */
        uint8_t lp1 = 0;
        int r1 = slot_probe(1, &lp1);
        if (r1 < 0) { L.err = LOGERR_IO; return false; }
        L.head = 0;
        if (r1 == 1) { L.wrapped = true; L.skip = true; L.lap = (uint8_t)(lp1 ^ 1u); }
    }
    L.ready = true;
    L.err = LOGERR_OK;
    return true;
}

uint16_t Log_Capacity(void) { return L.ready ? L.nslots : 0; }
LogErr   Log_LastError(void) { return L.err; }

uint16_t Log_Count(void)
{
    if (!L.ready) { return 0; }
    uint16_t c = L.wrapped ? L.nslots : L.head;
    return L.skip ? (uint16_t)(c - 1u) : c;
}

static LogErr gate(void)
{
    if (!L.ready) { return L.err == LOGERR_NO_STORAGE ? LOGERR_NO_STORAGE : LOGERR_NOT_INIT; }
    if (Log_Busy()) { return LOGERR_TX; }
    return LOGERR_OK;
}

LogErr Log_AppendEx(const QsoRec* r)
{
    uint8_t b[32];
    LogErr e = gate();
    if (e != LOGERR_OK) { L.err = e; return e; }
    memcpy(b, r, 32);
    b[LAP_OFS] = (uint8_t)((b[LAP_OFS] & 0x7Fu) | (uint8_t)(L.lap << 7));
    uint16_t c = rec_crc(b, L.epoch);
    b[30] = (uint8_t)c; b[31] = (uint8_t)(c >> 8);
    if (!LogStor_Write(RING_BASE + (uint32_t)L.head * SLOT_SIZE, b, SLOT_SIZE))
    {
        if (L.wrapped) { L.skip = true; }   /* old record in that slot may be gone */
        L.err = LOGERR_IO;
        return LOGERR_IO;
    }
    L.skip = false;
    if (++L.head >= L.nslots) { L.head = 0; L.wrapped = true; L.lap ^= 1u; }
    L.err = LOGERR_OK;
    return LOGERR_OK;
}

bool Log_Append(const QsoRec* r) { return Log_AppendEx(r) == LOGERR_OK; }

bool Log_Get(uint16_t i, QsoRec* r)
{
    uint8_t b[32];
    LogErr e = gate();
    if (e != LOGERR_OK) { L.err = e; return false; }
    if (i >= Log_Count()) { L.err = LOGERR_RANGE; return false; }
    uint32_t start = L.wrapped ? L.head : 0u;
    uint32_t s = (start + (L.skip ? 1u : 0u) + i) % L.nslots;
    if (!LogStor_Read(RING_BASE + s * SLOT_SIZE, b, SLOT_SIZE)) { L.err = LOGERR_IO; return false; }
    if (!rec_valid(b, L.epoch)) { L.err = LOGERR_CORRUPT; return false; }
    b[LAP_OFS] &= 0x7Fu;
    memcpy(r, b, 32);
    r->crc = 0;
    L.err = LOGERR_OK;
    return true;
}

bool Log_Clear(uint32_t token)
{
    if (token != LOG_CLEAR_TOKEN) { L.err = LOGERR_TOKEN; return false; }
    LogErr e = gate();
    if (e != LOGERR_OK) { L.err = e; return false; }
    uint32_t ne = L.epoch + 1u;
    if (!hdr_write(HDR_A, ne)) { L.err = LOGERR_IO; return false; }
    L.epoch = ne;
    L.head = 0; L.lap = 0; L.wrapped = false; L.skip = false;
    if (!hdr_write(HDR_B, ne)) { L.err = LOGERR_IO; return false; }
    L.err = LOGERR_OK;
    return true;
}
