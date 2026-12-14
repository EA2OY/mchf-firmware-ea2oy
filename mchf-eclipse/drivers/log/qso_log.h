/* EA2OY fork - QSO log in I2C EEPROM (0x2000..0x1FFFF ring) + ADIF export. GPLv3. */
#ifndef QSO_LOG_H
#define QSO_LOG_H
#include <stdint.h>
#include <stdbool.h>
typedef struct __attribute__((packed)) {
    uint32_t utc_s;        /* seconds since 2000-01-01 */
    uint32_t freq_hz;      /* dial + audio offset */
    char     call[12];
    char     grid[4];
    int8_t   rst_sent;     /* dB for FT modes */
    int8_t   rst_rcvd;
    uint8_t  mode;         /* 0=FT8 1=FT4 2=SSB 3=CW ... */
    uint8_t  band;
    uint8_t  time_src;     /* tsrc_t at logging time; ADIF export flags uncertain time */
    uint8_t  flags;
    uint16_t crc;
} QsoRec;                  /* 32 bytes */
bool     Log_Init(void);
bool     Log_Append(const QsoRec* r);   /* RX only, never during TX (shared I2C bus with codec) */
uint16_t Log_Count(void);
bool     Log_Get(uint16_t i, QsoRec* r);
bool     Log_ExportAdif(void);          /* USB stick, LOG.ADI */
bool     Config_BackupToUsb(void);
bool     Config_RestoreFromUsb(void);
#endif
