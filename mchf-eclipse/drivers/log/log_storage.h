/* EA2OY fork - storage shim for the QSO log: I2C EEPROM on target, RAM array on host tests. GPLv3. */
#ifndef LOG_STORAGE_H
#define LOG_STORAGE_H
#include <stdint.h>
#include <stdbool.h>

bool     LogStor_Init(void);                 /* detect chip; true if usable (supported, >= 32 KB) */
uint32_t LogStor_Size(void);                 /* bytes, 0 = no usable EEPROM */
uint16_t LogStor_PageSize(void);
bool     LogStor_Read(uint32_t addr, void* buf, uint16_t len);
bool     LogStor_Write(uint32_t addr, const void* buf, uint16_t len); /* blocking, ~5 ms per page */

#ifdef QSOLOG_HOST_TEST
void     LogStor_HostReset(uint32_t size, uint16_t page);  /* fill 0xFF, clear counters, power on */
uint32_t LogStor_HostPageWrites(uint32_t page_idx);
uint32_t LogStor_HostMaxPageWrites(void);
uint32_t LogStor_HostTotalWrites(void);
uint32_t LogStor_HostTotalReads(void);
/* Next write: bytes [0,byte_idx) are stored, byte byte_idx is stored xor'ed with xor_mask (!=0),
 * the rest is left untouched, the write fails and the chip stays "dead" until HostPowerOn. */
void     LogStor_HostArmTear(int32_t byte_idx, uint8_t xor_mask);
void     LogStor_HostPowerOn(void);
bool     LogStor_HostDead(void);
uint8_t* LogStor_HostRaw(void);
#endif
#endif
