# P7 integration - exact changes in files this package must not touch

Build order is irrelevant: `drivers/log/*.c` is compiled automatically; without the changes below the firmware is
byte-identical in size (nothing references the log yet, `.text/.data/.bss/.ccm` delta = 0).

## 1. Enable the USB drive (`mchf-eclipse/hardware/uhsdr_board_config.h`, line ~167)

```c
#define USE_USBHOST
#ifdef USE_USBHOST
    #define USE_USBDRIVE        // was commented out
    #define USE_USBKEYBOARD     // only ONE host class can be active: see note
#endif
```
Only one USB host port: stick **or** keyboard. `MX_USB_HOST_Init()` registers `USBH_MSC_CLASS` under
`USE_USBDRIVE` and `USBH_HID_CLASS` under `USE_USBKEYBOARD`; with both registered the library enumerates whichever is
plugged, but the menu must not assume a keyboard while a stick is mounted. `MX_FATFS_Init()` is already called from
`basesw/mcHF/Src/main.c` (line ~134) under `USE_USBDRIVE`, and `MX_USB_HOST_Process()` is already called from
`ui_driver.c` (~7382): no change there. Enabling MSC+FatFs pulls the FatFs/MSC code into the image (flash cost to be
measured by the integrator; RAM ~1.1 KB FatFs + 0.6 KB job state).

## 2. Time stamps (`basesw/mcHF/Src/fatfs.c`)

```c
#include "log_usb.h"
#include "timesync.h"
DWORD get_fattime(void)
{
    return Ea2oy_GetFatTime((uint32_t)(Timesync_NowMs() / 1000u));   /* 0 -> 2000-01-01 */
}
```
(add `-I drivers/log -I drivers/timesync` is already in the include path of the main Makefile.)

## 3. Init and main loop (`drivers/ui/ui_driver.c` or wherever the 10 ms scheduler lives)

At boot, after `ts.ser_eeprom_type` is detected (config_storage.c ~190) and after Timesync_Init:
```c
#include "qso_log.h"
#include "log_usb.h"
static bool ea2oy_is_tx(void) { return ts.txrx_mode == TRX_MODE_TX; }   /* adapt to the real TX flag */
...
qsolog_is_tx = ea2oy_is_tx;
Log_Init();            /* ~15 EEPROM reads, false if EEPROM unsupported: log menu entries stay disabled */
```
Each main-loop pass, next to `MX_USB_HOST_Process();`:
```c
#ifdef USE_USBDRIVE
    UsbDrive_Poll();
    UsbJob_Step();         /* returns immediately when idle or while transmitting */
#endif
```
Logging a QSO (any module, RX only; on `LOGERR_TX` keep the record in RAM and retry later):
```c
QsoRec r = {0};
r.utc_s = (uint32_t)(Timesync_NowMs()/1000); r.freq_hz = f; r.band = Log_BandFromHz(f);
r.mode = QM_FT8; r.time_src = (uint8_t)Timesync_Source();
Log_CallNormalize(call_in, r.call); Log_GridNormalize(grid_in, r.grid);   /* check return values */
r.rst_sent = snr_sent; r.rst_rcvd = snr_rcvd;
LogErr e = Log_AppendEx(&r);
```

## 4. Menu entries ("Export log", "Backup config", "Restore config", "Clear log")

Add four action items in the system/debug menu (`drivers/ui/menu/ui_menu.h` enum + `ui_menu.c` switch, same pattern
as the existing action entries). Handler bodies (each only *starts* a job; progress is shown with `UsbJob_Percent()`):
```c
case MENU_LOG_EXPORT:  if (!LogExport_Start())      msg = "No USB stick"; break;
case MENU_CFG_BACKUP:  if (!ConfigBackup_Start())   msg = "No USB stick"; break;
case MENU_CFG_RESTORE: /* ask for confirmation first (overwrites 8 KB of configuration) */
                       if (!ConfigRestore_Start())  msg = "No USB stick"; break;
case MENU_LOG_CLEAR:   /* confirm twice */ Log_Clear(LOG_CLEAR_TOKEN); break;
```
Status line while `UsbJob_Status()==UJ_RUNNING`: `"%s %u%%"`, kind from `UsbJob_Kind()`; on `UJ_DONE` show
`UsbJob_FileName()` (export) and call `UsbJob_Reset()`; on `UJ_ERROR` map `UsbJob_Error()`
(NO_STICK, FILE, IO, BAD_IMAGE "Bad backup file", NO_EEPROM) and `UsbJob_Reset()`.
After `UJ_DONE` of a restore: `if (ConfigRestore_RebootRequired()) { /* show "Restored, rebooting" */ NVIC_SystemReset(); }`
**without** running the normal power-off config save (the RAM config is stale and would overwrite the restored one).
Restore should be refused by the UI while TX or while a QSO log write is pending.

## 5. CAT log dump (`drivers/cat/cat_driver.c`)

Unused FT-817 opcode `0xD1` (not in the FT-817 command set, not in `Ft817_CatCmd_t`):
```c
#include "log_cat.h"
FT817_LOG_DUMP = 0xd1,          /* in enum Ft817_CatCmd_t */
static LogCatIter  cat_log_it;  /* ~330 B .bss */
static bool        cat_log_active;
...
case FT817_LOG_DUMP:            /* in the request switch (~1030): P1..P4 ignored */
    LogCat_Start(&cat_log_it);
    cat_log_active = true;
    resp[0] = 0; bc = 1;        /* ack like the other commands */
    break;
```
In `CatDriver_HandleProtocol()` (called repeatedly), in the `CAT_CAT` state before request parsing:
```c
if (cat_log_active)
{
    char chunk[64];
    int n = LogCat_Next(&cat_log_it, chunk, sizeof chunk);   /* one EEPROM read at most */
    if (n > 0)                    { CatDriver_BlockSend((uint8_t*)chunk, (size_t)n); }
    else if (n != LOGCAT_PAUSED)  { cat_log_active = false; }   /* DONE or ERROR; PAUSED = TX, retry */
}
```
The stream is plain ADIF text (header, then one `<EOR>` record per QSO); the PC side ends at EOF/idle. If the
interface buffer can overflow, only call `LogCat_Next` when `CatDriver_InterfaceBufferHasData()` is false
(the existing clone-out code uses the same pacing). `LogCat_Next` returns `LOGCAT_PAUSED` during TX without touching
the EEPROM.

## 6. Things the integrator must still decide

* `ts.txrx_mode` name for `qsolog_is_tx` (see 3); also set it before `Log_Init` is not required.
* EEPROM clear paths: "reset configuration" only clears 0x000-0x35F, so the log survives; a full-chip erase tool would
  wipe it.
* The restore overwrites 0x1000 (keyer macros) and 0x1800 (clock estimate) as well, by design (0x0000-0x1FFF image);
  restoring a backup from another firmware version is not detected (the header version is the image format only).
* Hot-plug: `UsbDrive_Poll` retries mounting once per insertion; a failed mount (e.g. exFAT, no FAT partition) shows
  as "No USB stick".
