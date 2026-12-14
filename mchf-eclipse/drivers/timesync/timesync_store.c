/* EA2OY fork - tiny EEPROM storage shim. GPLv3. */
#include "timesync_store.h"
#include <string.h>

#ifdef TIMESYNC_HOST_TEST

#define MOCK_SIZE 0x2000u
static uint8_t mock[MOCK_SIZE];
void Tsstore_SetType(uint8_t t) { (void)t; }
void Tsstore_MockReset(void) { memset(mock, 0xFF, sizeof mock); }
uint8_t *Tsstore_MockData(void) { return mock; }
int Tsstore_Write(uint32_t a, const uint8_t *b, uint16_t n)
{
    if (a + n > MOCK_SIZE) { return 0; }
    memcpy(&mock[a], b, n);
    return 1;
}
int Tsstore_Read(uint32_t a, uint8_t *b, uint16_t n)
{
    if (a + n > MOCK_SIZE) { return 0; }
    memcpy(b, &mock[a], n);
    return 1;
}

#else

/* The EEPROM type is handed in by the integration code (Tsstore_SetType) instead of reading
 * the global "ts" here: including uhsdr_board.h into this TU makes the LTO type merge of "ts" warn. */
#define TSSTORE_DESC_NUM 20u            /* == SERIAL_EEPROM_DESC_NUM */
#include "uhsdr_types.h"        /* project typedef of bool, must precede serial_eeprom.h */
#include "serial_eeprom.h"

static uint8_t g_type = 0xFFu;
void Tsstore_SetType(uint8_t t) { g_type = t; }

static int usable(uint32_t a, uint16_t n)
{
    return g_type < TSSTORE_DESC_NUM && SerialEEPROM_eepromTypeDescs[g_type].supported != 0 &&
           SerialEEPROM_eepromTypeDescs[g_type].size >= a + n;
}

int Tsstore_Write(uint32_t a, const uint8_t *b, uint16_t n)
{
    if (!usable(a, n)) { return 0; }
    return SerialEEPROM_24Cxx_WriteBulk(a, b, n, g_type) == 0;
}

int Tsstore_Read(uint32_t a, uint8_t *b, uint16_t n)
{
    if (!usable(a, n)) { return 0; }
    return SerialEEPROM_24Cxx_ReadBulk(a, b, n, g_type) == 0;
}

#endif
