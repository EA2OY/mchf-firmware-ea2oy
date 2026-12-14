/* EA2OY fork - tiny EEPROM storage shim (target: SerialEEPROM_24Cxx_*, host: RAM mock). GPLv3. */
#ifndef TIMESYNC_STORE_H
#define TIMESYNC_STORE_H
#include <stdint.h>
/* NOTE: no <stdbool.h> here on purpose: the firmware defines 'typedef int bool' (uhsdr_types.h) and
 * serial_eeprom.h structs must keep that layout (LTO type merge). Returns are int 1/0. */

int Tsstore_Write(uint32_t addr, const uint8_t *buf, uint16_t len);
int Tsstore_Read(uint32_t addr, uint8_t *buf, uint16_t len);

/* Target: tell the shim which EEPROM is fitted (ts.ser_eeprom_type, after SerialEEPROM_Detect()).
 * Until then every access fails safely. No-op on host. */
void Tsstore_SetType(uint8_t eeprom_type);

#ifdef TIMESYNC_HOST_TEST
/* test controls */
void Tsstore_MockReset(void);
uint8_t *Tsstore_MockData(void);   /* 64 KiB-addressable window, only the first 0x2000 bytes kept */
#endif
#endif
