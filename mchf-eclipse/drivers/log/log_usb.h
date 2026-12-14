/* EA2OY fork - USB stick export/backup as short, resumable jobs. GPLv3.
 * Compiled with the real job engine only if USE_USBDRIVE is defined; otherwise every start
 * function returns false and the status is UJ_IDLE (the firmware builds unchanged). */
#ifndef LOG_USB_H
#define LOG_USB_H
#include <stdint.h>
#include <stdbool.h>

typedef enum { UJ_IDLE = 0, UJ_RUNNING, UJ_DONE, UJ_ERROR } UsbJobState;
typedef enum { UJK_NONE = 0, UJK_EXPORT, UJK_BACKUP, UJK_RESTORE } UsbJobKind;
typedef enum {
    UJE_NONE = 0, UJE_NO_STICK, UJE_BUSY, UJE_FILE, UJE_IO, UJE_BAD_IMAGE, UJE_NO_EEPROM, UJE_ABORTED
} UsbJobErr;

/* ---- always available (pure) */
#define CFG_IMG_START   0x0000u
#define CFG_IMG_LEN     0x2000u      /* EEPROM 0x0000..0x1FFF */
#define CFG_IMG_HDR_LEN 24u          /* "EA2OYCFG", ver u16, hdrlen u16, len u32, crc32 u32, rsvd u32 (LE) */
#define CFG_IMG_VERSION 1u
void     CfgImage_MakeHeader(uint8_t hdr[CFG_IMG_HDR_LEN], uint32_t payload_crc32);
bool     CfgImage_ParseHeader(const uint8_t hdr[CFG_IMG_HDR_LEN], uint32_t* payload_crc32);
uint32_t Crc32_Update(uint32_t state, const void* data, uint32_t len);  /* state starts 0xFFFFFFFF; result ^ 0xFFFFFFFF */
/* FatFs packed timestamp for get_fattime(): pass Timesync_NowMs()/1000 (seconds since 2000-01-01) */
uint32_t Ea2oy_GetFatTime(uint32_t utc_s);

/* ---- job engine */
void        UsbDrive_Poll(void);          /* main loop: mount / unmount tracking, ~free when idle */
bool        UsbDrive_IsReady(void);
bool        LogExport_Start(void);        /* LOG.ADI, or LOGnnnn.ADI if it already exists */
bool        ConfigBackup_Start(void);     /* CFGBAK.BIN (written via CFGBAK.TMP) */
bool        ConfigRestore_Start(void);    /* CFGBAK.BIN, fully validated before the first EEPROM write */
void        UsbJob_Step(void);            /* one slice, <= ~20 ms; call from the main loop in RX */
#define     LogExport_Step() UsbJob_Step()
UsbJobState UsbJob_Status(void);
#define     LogExport_Status() UsbJob_Status()
UsbJobKind  UsbJob_Kind(void);
UsbJobErr   UsbJob_Error(void);
uint8_t     UsbJob_Percent(void);
const char* UsbJob_FileName(void);        /* name created by an export, "" otherwise */
void        UsbJob_Reset(void);           /* acknowledge DONE/ERROR, abort a running job */
bool        ConfigRestore_RebootRequired(void); /* true after a restore: reset WITHOUT saving config */
#endif
