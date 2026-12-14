/* EA2OY fork - storage shim for the QSO log. GPLv3. */
#ifndef QSOLOG_HOST_TEST
#include "uhsdr_board.h"
#include "serial_eeprom.h"
#endif
#include "log_storage.h"
#include <string.h>

#ifndef QSOLOG_HOST_TEST
/* ------------------------------------------------------------------ target */
#define MIN_USABLE 0x4000u

static uint32_t stor_size;
static uint16_t stor_page;

bool LogStor_Init(void)
{
    stor_size = 0;
    stor_page = 0;
    const uint8_t t = ts.ser_eeprom_type;
    if (t < SERIAL_EEPROM_DESC_NUM)
    {
        const SerialEEPROM_EEPROMTypeDescriptor* d = &SerialEEPROM_eepromTypeDescs[t];
        if (d->supported && d->size >= MIN_USABLE && d->pagesize >= 32 && (d->pagesize % 32u) == 0)
        {
            stor_size = d->size;
            stor_page = d->pagesize;
        }
    }
    return stor_size != 0;
}

uint32_t LogStor_Size(void) { return stor_size; }
uint16_t LogStor_PageSize(void) { return stor_page; }

bool LogStor_Read(uint32_t addr, void* buf, uint16_t len)
{
    if (stor_size == 0 || addr > stor_size || len > stor_size - addr) { return false; }
    return SerialEEPROM_24Cxx_ReadBulk(addr, (uint8_t*)buf, len, ts.ser_eeprom_type) == 0;
}

bool LogStor_Write(uint32_t addr, const void* buf, uint16_t len)
{
    if (stor_size == 0 || addr > stor_size || len > stor_size - addr) { return false; }
    return SerialEEPROM_24Cxx_WriteBulk(addr, (const uint8_t*)buf, len, ts.ser_eeprom_type) == 0;
}

#else
/* ---------------------------------------------------------------- host test */
#define HOST_MAX 0x40000u

static uint8_t  ram[HOST_MAX];
static uint32_t wcount[HOST_MAX / 32];
static uint32_t stor_size;
static uint16_t stor_page;
static uint32_t total_writes, total_reads;
static bool     dead;
static int32_t  tear_idx = -1;
static uint8_t  tear_xor;

void LogStor_HostReset(uint32_t size, uint16_t page)
{
    memset(ram, 0xFF, sizeof ram);
    memset(wcount, 0, sizeof wcount);
    stor_size = size;
    stor_page = page;
    total_writes = 0; total_reads = 0;
    dead = false;
    tear_idx = -1;
}
bool LogStor_Init(void) { return stor_size >= 0x4000u && stor_page >= 32; }
uint32_t LogStor_Size(void) { return LogStor_Init() ? stor_size : 0; }
uint16_t LogStor_PageSize(void) { return stor_page; }

bool LogStor_Read(uint32_t addr, void* buf, uint16_t len)
{
    if (dead || !LogStor_Init() || addr > stor_size || len > stor_size - addr) { return false; }
    total_reads++;
    memcpy(buf, &ram[addr], len);
    return true;
}

bool LogStor_Write(uint32_t addr, const void* buf, uint16_t len)
{
    const uint8_t* src = (const uint8_t*)buf;
    if (dead || !LogStor_Init() || addr > stor_size || len > stor_size - addr) { return false; }
    uint16_t done = 0;
    while (done < len)
    {
        uint32_t a = addr + done;
        uint32_t room = stor_page - (a % stor_page);
        uint32_t rest = (uint32_t)(len - done);
        uint32_t n = rest < room ? rest : room;
        wcount[a / stor_page]++;
        total_writes++;
        for (uint32_t k = 0; k < n; k++)
        {
            int32_t gi = (int32_t)(done + k);
            if (tear_idx >= 0 && gi >= tear_idx)
            {
                if (gi == tear_idx) { ram[a + k] = (uint8_t)(src[done + k] ^ tear_xor); }
                dead = true;
                tear_idx = -1;
                return false;
            }
            ram[a + k] = src[done + k];
        }
        done = (uint16_t)(done + n);
    }
    return true;
}

uint32_t LogStor_HostPageWrites(uint32_t p) { return wcount[p]; }
uint32_t LogStor_HostMaxPageWrites(void)
{
    uint32_t m = 0;
    for (uint32_t i = 0; i < stor_size / stor_page; i++) /* page count */ { if (wcount[i] > m) { m = wcount[i]; } }
    return m;
}
uint32_t LogStor_HostTotalReads(void) { return total_reads; }
uint32_t LogStor_HostTotalWrites(void) { return total_writes; }
void LogStor_HostArmTear(int32_t b, uint8_t x) { tear_idx = b; tear_xor = x ? x : 1; }
void LogStor_HostPowerOn(void) { dead = false; tear_idx = -1; }
bool LogStor_HostDead(void) { return dead; }
uint8_t* LogStor_HostRaw(void) { return ram; }
#endif
