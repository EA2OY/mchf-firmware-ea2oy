/* EA2OY fork - QSO log in I2C EEPROM (0x2000..end ring) + ADIF export. GPLv3.
 *
 * Storage layout (24LC1025, 128 KB):
 *   0x2000  superblock A (32 B used of a 128 B page)  - clear epoch, CRC16
 *   0x2080  superblock B (written second by Log_Clear)
 *   0x2100.. ring of 32-byte QsoRec slots up to min(chip size, 0x20000)
 * Every access to the EEPROM blocks the I2C bus shared with the audio codec,
 * therefore every call that touches the chip fails with LOGERR_TX while
 * qsolog_is_tx() reports transmit.
 */
#ifndef QSO_LOG_H
#define QSO_LOG_H
#include <stdint.h>
#include <stdbool.h>

#ifdef _MSC_VER
  #pragma pack(push, 1)
  #define QSO_PACKED
#else
  #define QSO_PACKED __attribute__((packed))
#endif
typedef struct QSO_PACKED {
    uint32_t utc_s;        /* seconds since 2000-01-01 */
    uint32_t freq_hz;      /* dial + audio offset */
    char     call[12];     /* upper case, NUL padded, NOT necessarily terminated */
    char     grid[4];      /* 4-char locator or 4 x NUL = unknown */
    int8_t   rst_sent;     /* dB for FT modes; RS(T) number (e.g. 59) otherwise; -128 = absent */
    int8_t   rst_rcvd;
    uint8_t  mode;         /* QsoMode: 0=FT8 1=FT4 2=SSB 3=CW ... (log_util.h) */
    uint8_t  band;         /* QsoBand (log_util.h) */
    uint8_t  time_src;     /* tsrc_t at logging time; ADIF export flags uncertain time */
    uint8_t  flags;        /* bit0 QSOF_NO_RST, bits1..6 free for the caller, bit7 owned by the ring */
    uint16_t crc;          /* owned by the ring (CRC16-CCITT seeded with the clear epoch) */
} QsoRec;                  /* 32 bytes */
#ifdef _MSC_VER
  #pragma pack(pop)
#endif
typedef char qsorec_size_must_be_32[(sizeof(QsoRec) == 32) ? 1 : -1];

#define QSOF_NO_RST     0x01u   /* no signal reports were exchanged */
#define QSOF_CONTEST    0x02u   /* contest QSO: 599 both ways; grid = exchange received (up to 4 characters),
                                 * rst_sent + rst_rcvd = serial number sent, low byte first (0 = none) */
#define QSOF_RING_MASK  0x80u   /* lap parity, set by Log_Append, hidden from Log_Get */
#define QSO_RST_NONE    ((int8_t)-128)

static inline void Qso_SetSentSerial(QsoRec* r, uint16_t n)
{
    r->rst_sent = (int8_t)(uint8_t)(n & 0xFFu);
    r->rst_rcvd = (int8_t)(uint8_t)(n >> 8);
}
static inline uint16_t Qso_SentSerial(const QsoRec* r)
{
    return (uint16_t)((uint8_t)r->rst_sent | ((uint16_t)(uint8_t)r->rst_rcvd << 8));
}

typedef enum {
    LOGERR_OK = 0,
    LOGERR_NOT_INIT,      /* Log_Init not called or failed */
    LOGERR_NO_STORAGE,    /* no supported EEPROM, or too small */
    LOGERR_TX,            /* transmitting: refused, try again in RX */
    LOGERR_IO,            /* EEPROM access failed */
    LOGERR_RANGE,         /* index out of range */
    LOGERR_CORRUPT,       /* record CRC bad */
    LOGERR_TOKEN          /* Log_Clear without the confirmation token */
} LogErr;

#define LOG_CLEAR_TOKEN 0xC1EA2014u

#define LOG_AREA_START  0x2000u
#define LOG_AREA_LIMIT  0x20000u   /* ring never extends beyond 128 KB */

/* Set by the firmware to a function returning true while transmitting (NULL = never). */
extern bool (*qsolog_is_tx)(void);
bool     Log_Busy(void);                /* true while TX: callers must postpone EEPROM work */

bool     Log_Init(void);                /* bounded: ~15 EEPROM reads. false = log disabled, see Log_LastError */
bool     Log_Append(const QsoRec* r);   /* RX only, never during TX (shared I2C bus with codec) */
LogErr   Log_AppendEx(const QsoRec* r); /* same, returns the reason */
uint16_t Log_Count(void);
bool     Log_Get(uint16_t i, QsoRec* r);/* 0 = oldest; ring/flags bits are masked out */
bool     Log_Clear(uint32_t token);     /* token must be LOG_CLEAR_TOKEN; 2 page writes, no erase loop */
LogErr   Log_LastError(void);
uint16_t Log_Capacity(void);            /* slots in the ring, 0 if disabled */
uint16_t Log_Crc16(uint16_t crc, const void* data, uint32_t len); /* CCITT-FALSE, init 0xFFFF by the caller */

bool     Log_ExportAdif(void);          /* USB stick, LOG.ADI (blocking wrapper of the job in log_usb.h) */
bool     Config_BackupToUsb(void);
bool     Config_RestoreFromUsb(void);
#endif
